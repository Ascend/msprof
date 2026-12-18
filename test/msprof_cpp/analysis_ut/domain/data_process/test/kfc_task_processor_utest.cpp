/*
 * -------------------------------------------------------------------------
 * This file is part of the MindStudio project.
 * Copyright (c) 2026 Huawei Technologies Co.,Ltd.
 *
 * MindStudio is licensed under Mulan PSL v2.
 * You can use this software according to the terms and conditions of the Mulan PSL v2.
 * You may obtain a copy of Mulan PSL v2 at:
 *
 *          http://license.coscl.org.cn/MulanPSL2
 *
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
 * EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
 * MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
 * See the Mulan PSL v2 for more details.
 * -------------------------------------------------------------------------
 */

#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/data_process/ai_task/kfc_task_processor.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"

using namespace Analysis::Domain;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Application;
using namespace Analysis::Common;
using namespace Analysis;

namespace
{
const int DEPTH = 0;
const std::string BASE_PATH = "./kfc_task_inventory";
const std::string DEVICE_SUFFIX = "device_0";
const std::string DB_SUFFIX = "kfc_info.db";
const std::string COMM_TABLE_NAME = "KfcCommTurn";
const std::string COMPUTE_TABLE_NAME = "KfcComputeTurn";
// comm 每条展开 6 个阶段、compute 每条展开 2 个阶段；fixture 中两类各 2 条
const std::size_t EXPECTED_TURN_COUNT = 16;

// 落库列序：device_id, stream_id, task_id, comm_turn, current_turn, server_start_time, wait_msg_start_time,
// kfc_alg_exe_start_time, send_task_start_time, send_sqe_finish_time, rtsq_exe_end_time, server_end_time
using OriKfcCommData = std::vector<std::tuple<uint16_t, uint32_t, uint32_t, uint16_t, uint16_t, uint64_t, uint64_t,
                                              uint64_t, uint64_t, uint64_t, uint64_t, uint64_t>>;
// 落库列序：device_id, stream_id, task_id, compute_turn, current_turn,
// wait_compute_start_time, compute_start_time, compute_exe_end_time
using OriKfcComputeData =
    std::vector<std::tuple<uint16_t, uint32_t, uint32_t, uint16_t, uint16_t, uint64_t, uint64_t, uint64_t>>;

const OriKfcCommData KFC_COMM_DATA = {{0, 12, 22, 1, 0, 2955608765089, 2955608765983, 2955608924505, 2955608937462,
                                       2955608924950, 2955609324419, 2955612508700},
                                      {0, 12, 22, 1, 0, 2955608765089, 2955608765983, 2955608924505, 2955608937462,
                                       2955608924950, 2955609324419, 2955612508700}};

const OriKfcComputeData KFC_COMPUTE_DATA = {{0, 12, 22, 1, 0, 2955608765089, 2955608765983, 2955608924505},
                                            {0, 12, 22, 1, 0, 2955608765089, 2955608765983, 2955608924505}};

// 中间库行 -> 数据中心交接结构体：字段序与读库 SQL / 落库列序一致，保证两条路径输入完全相同。
std::vector<KfcCommTurnRow> ToCommSamples(uint16_t deviceId)
{
    std::vector<KfcCommTurnRow> samples;
    samples.reserve(KFC_COMM_DATA.size());
    for (const auto &row : KFC_COMM_DATA)
    {
        KfcCommTurnRow sample;
        std::tie(sample.deviceId, sample.streamId, sample.taskId, sample.commTurn, sample.currentTurn,
                 sample.serverStartTime, sample.waitMsgStartTime, sample.kfcAlgExeStartTime, sample.sendTaskStartTime,
                 sample.sendSqeFinishTime, sample.rtsqExeEndTime, sample.serverEndTime) = row;
        // 落库的 device_id 是上报的 rankId，读方用设备号覆盖该列，注入时同样按设备号补齐
        sample.deviceId = deviceId;
        samples.emplace_back(sample);
    }
    return samples;
}

std::vector<KfcComputeTurnRow> ToComputeSamples()
{
    std::vector<KfcComputeTurnRow> samples;
    samples.reserve(KFC_COMPUTE_DATA.size());
    for (const auto &row : KFC_COMPUTE_DATA)
    {
        KfcComputeTurnRow sample;
        std::tie(sample.deviceId, sample.streamId, sample.taskId, sample.computeTurn, sample.currentTurn,
                 sample.waitComputeStartTime, sample.computeStartTime, sample.computeExeEndTime) = row;
        samples.emplace_back(sample);
    }
    return samples;
}

// 建一套独立的 PROF 目录与中间库（两张 turn 表），用例内会删 sqlite 目录
bool CreateKfcProf(const std::string &profPath)
{
    const std::string devicePath = File::PathJoin({profPath, DEVICE_SUFFIX});
    if (!File::CreateDir(profPath) || !File::CreateDir(devicePath) ||
        !File::CreateDir(File::PathJoin({devicePath, SQLITE})))
    {
        return false;
    }
    std::shared_ptr<KfcInfoDB> database;
    MAKE_SHARED0_RETURN_VALUE(database, KfcInfoDB, false);
    const std::string dbPath = File::PathJoin({devicePath, SQLITE, DB_SUFFIX});
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED_RETURN_VALUE(dbRunner, DBRunner, false, dbPath);
    return dbRunner->CreateTable(COMM_TABLE_NAME, database->GetTableCols(COMM_TABLE_NAME)) &&
           dbRunner->InsertData(COMM_TABLE_NAME, KFC_COMM_DATA) &&
           dbRunner->CreateTable(COMPUTE_TABLE_NAME, database->GetTableCols(COMPUTE_TABLE_NAME)) &&
           dbRunner->InsertData(COMPUTE_TABLE_NAME, KFC_COMPUTE_DATA);
}
}  // namespace

class KfcTaskProcessorInventoryUTest : public testing::Test
{
   protected:
    static void SetUpTestCase()
    {
        if (File::Check(BASE_PATH))
        {
            File::RemoveDir(BASE_PATH, DEPTH);
        }
        EXPECT_TRUE(File::CreateDir(BASE_PATH));
    }

    static void TearDownTestCase()
    {
        GlobalMockObject::verify();
        EXPECT_TRUE(File::RemoveDir(BASE_PATH, DEPTH));
    }

    virtual void SetUp()
    {
        DataInventory::GetInstance().Reset();

        nlohmann::json record = {
            {"startCollectionTimeBegin", "1701069324370978"},
            {"endCollectionTimeEnd", "1701069338159976"},
            {"startClockMonotonicRaw", "36471129942580"},
            {"pid", "10"},
            {"hostCntvct", "65177261204177"},
            {"CPU", {{{"Frequency", "100.000000"}}}},
            {"DeviceInfo", {{{"hwts_frequency", "100.000000"}}}},
            {"hostMonotonic", "651599377155020"},
        };
        MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    }

    virtual void TearDown() { GlobalMockObject::verify(); }
};

// P0：数据中心命中路径与中间库回退路径的输出必须逐字段一致
TEST_F(KfcTaskProcessorInventoryUTest, InventoryHitMatchesDbPath)
{
    const std::string profPath = File::PathJoin({BASE_PATH, "PROF_inventory_hit"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_SUFFIX});
    const std::string sqlitePath = File::PathJoin({devicePath, SQLITE});
    ASSERT_TRUE(CreateKfcProf(profPath));

    // 1) 中间库回退路径基线
    KfcTaskProcessor dbProcessor(profPath);
    DataInventory& dbInventory = DataInventory::GetInstance();
    dbInventory.Reset();
    ASSERT_TRUE(dbProcessor.Run(PROCESSOR_NAME_KFC_TASK));
    const auto dbData = dbInventory.GetPtr<std::vector<KfcTurnData>>();
    ASSERT_NE(nullptr, dbData);
    // 先硬断言条数，避免两条路径都为空时逐字段比较形同虚设
    ASSERT_EQ(EXPECTED_TURN_COUNT, dbData->size());

    // 2) 数据中心命中路径：第二轮前删掉 sqlite 目录，证明该路径完全不依赖中间库
    ASSERT_TRUE(File::RemoveDir(sqlitePath, 0));
    ASSERT_FALSE(File::Exist(File::PathJoin({sqlitePath, DB_SUFFIX})));
    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    ASSERT_EQ(static_cast<uint16_t>(0), deviceId);
    auto commSamples = std::make_shared<std::vector<KfcCommTurnRow>>(ToCommSamples(deviceId));
    auto computeSamples = std::make_shared<std::vector<KfcComputeTurnRow>>(ToComputeSamples());
    DataInventory& dcInventory = DataInventory::GetInstance();
    dcInventory.Reset();
    ASSERT_TRUE(dcInventory.Inject(std::move(commSamples), deviceId));
    ASSERT_TRUE(dcInventory.Inject(std::move(computeSamples), deviceId));

    KfcTaskProcessor dcProcessor(profPath);
    ASSERT_TRUE(dcProcessor.Run(PROCESSOR_NAME_KFC_TASK));
    const auto dcData = dcInventory.GetPtr<std::vector<KfcTurnData>>();
    ASSERT_NE(nullptr, dcData);
    ASSERT_EQ(dbData->size(), dcData->size());
    for (std::size_t i = 0; i < dbData->size(); ++i)
    {
        const auto &expected = dbData->at(i);
        const auto &actual = dcData->at(i);
        EXPECT_EQ(expected.timestamp, actual.timestamp);
        EXPECT_EQ(expected.deviceId, actual.deviceId);
        EXPECT_EQ(expected.streamId, actual.streamId);
        EXPECT_EQ(expected.taskId, actual.taskId);
        EXPECT_EQ(expected.opName, actual.opName);
        EXPECT_DOUBLE_EQ(expected.duration, actual.duration);
    }
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}

// P1：注入命中后即使中间库文件不存在，Run 仍应成功且输出非空（证明没有依赖 DB）
TEST_F(KfcTaskProcessorInventoryUTest, InventoryHitOmitsDbRead)
{
    const std::string profPath = File::PathJoin({BASE_PATH, "PROF_inventory_hit_no_db"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_SUFFIX});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    // 故意不建 sqlite/kfc_info.db
    ASSERT_FALSE(File::Exist(File::PathJoin({devicePath, SQLITE, DB_SUFFIX})));

    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    auto commSamples = std::make_shared<std::vector<KfcCommTurnRow>>(ToCommSamples(deviceId));
    auto computeSamples = std::make_shared<std::vector<KfcComputeTurnRow>>(ToComputeSamples());
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(inventory.Inject(std::move(commSamples), deviceId));
    ASSERT_TRUE(inventory.Inject(std::move(computeSamples), deviceId));

    KfcTaskProcessor processor(profPath);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_KFC_TASK));
    const auto data = inventory.GetPtr<std::vector<KfcTurnData>>();
    ASSERT_NE(nullptr, data);
    EXPECT_EQ(EXPECTED_TURN_COUNT, data->size());
    for (const auto &item : *data)
    {
        EXPECT_EQ(deviceId, item.deviceId);
    }
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}
