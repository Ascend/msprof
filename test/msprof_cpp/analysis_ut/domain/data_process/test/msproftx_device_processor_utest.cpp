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
#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/data_process/ai_task/msproftx_device_processor.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"
#include "reserve_mock_utils.h"

using namespace Analysis::Application;
using namespace Analysis::Domain;
using namespace Analysis::Utils;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Test;
using namespace Analysis::Common;
using namespace Analysis;
namespace
{
const int DEPTH = 0;
const std::string DEVICE_TX_PATH = "./msprof_tx_device";
const std::string DEVICE_SUFFIX = "device_0";
const std::string DB_SUFFIX = "step_trace.db";
const std::string PROF_PATH_A = File::PathJoin({DEVICE_TX_PATH, "./PROF_0"});
const std::string TABLE_NAME = "StepTrace";

using DbDataType = std::vector<std::tuple<uint32_t, uint32_t, uint64_t, uint32_t, uint32_t, uint32_t>>;

DbDataType DATA_A{{0, 4294967295, 26248923229230, 2, 10, 11},
                  {0, 4294967295, 26248923229240, 2, 10, 11},  // mark data in aclgraph replay scene with index id 0
                  {1, 4294967295, 26248923229340, 2, 14, 12},
                  {1, 4294967295, 26248923229440, 2, 15, 12},
                  {2, 4294967295, 26248923229540, 2, 16, 12},
                  {2, 4294967295, 26248923229640, 2, 17, 12},
                  {1, 4294967295, 26248923229740, 2, 14, 12},  // range data in aclgraph replay scene with index id 1
                  {1, 4294967295, 26248923229840, 2, 15, 12}};
}  // namespace

class MsprofTxDeviceProcessorUTest : public testing::Test
{
   protected:
    static void SetUpTestCase()
    {
        if (File::Check(DEVICE_TX_PATH))
        {
            File::RemoveDir(DEVICE_TX_PATH, DEPTH);
        }
        EXPECT_TRUE(File::CreateDir(DEVICE_TX_PATH));
        EXPECT_TRUE(File::CreateDir(PROF_PATH_A));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE})));
        CreateStepTrace(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE, DB_SUFFIX}), DATA_A);
    }
    static void TearDownTestCase() { EXPECT_TRUE(File::RemoveDir(DEVICE_TX_PATH, DEPTH)); }
    virtual void TearDown() { GlobalMockObject::verify(); }
    static void CreateStepTrace(const std::string& dbPath, DbDataType& data)
    {
        std::shared_ptr<StepTraceDB> database;
        MAKE_SHARED0_RETURN_VOID(database, StepTraceDB);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dbPath);
        auto cols = database->GetTableCols(TABLE_NAME);
        dbRunner->CreateTable(TABLE_NAME, cols);
        dbRunner->InsertData(TABLE_NAME, data);
    }
};

TEST_F(MsprofTxDeviceProcessorUTest, ShouldReturnTrueWhenProcessorRunSuccessWhenCannVersionIsNewerThan900)
{
    DataInventory::GetInstance().Reset();
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = MsprofTxDeviceProcessor(PROF_PATH_A);
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069324370978"},
        {"endCollectionTimeEnd", "1701069338159976"},
        {"startClockMonotonicRaw", "10071129942580"},
        {"pid", "10"},
        {"hostCntvct", "65177261204177"},
        {"CPU", {{{"Frequency", "100.000000"}}}},
        {"hostMonotonic", "651599377155020"},
    };
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    MOCKER_CPP(&Context::GetSyscntConversionParams).stubs().will(returnValue(true));
    MOCKER_CPP(&Context::GetCannVersion).stubs().will(returnValue(std::vector<uint16_t>{9, 1, 0}));
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_TASK));
    auto res = dataInventory.GetPtr<std::vector<MsprofTxDeviceData>>();
    EXPECT_EQ(5ul, res->size());
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
    MOCKER_CPP(&Context::GetSyscntConversionParams).reset();
    MOCKER_CPP(&Context::GetCannVersion).reset();
}

TEST_F(MsprofTxDeviceProcessorUTest, ShouldReturnTrueWhenProcessorRunSuccessWhenCannVersionIsOlderThan900)
{
    DataInventory::GetInstance().Reset();
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = MsprofTxDeviceProcessor(PROF_PATH_A);
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069324370978"},
        {"endCollectionTimeEnd", "1701069338159976"},
        {"startClockMonotonicRaw", "10071129942580"},
        {"pid", "10"},
        {"hostCntvct", "65177261204177"},
        {"CPU", {{{"Frequency", "100.000000"}}}},
        {"hostMonotonic", "651599377155020"},
    };
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    MOCKER_CPP(&Context::GetSyscntConversionParams).stubs().will(returnValue(true));
    MOCKER_CPP(&Context::GetCannVersion).stubs().will(returnValue(std::vector<uint16_t>{}));
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_TASK));
    auto res = dataInventory.GetPtr<std::vector<MsprofTxDeviceData>>();
    EXPECT_EQ(3ul, res->size());
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
    MOCKER_CPP(&Context::GetSyscntConversionParams).reset();
    MOCKER_CPP(&Context::GetCannVersion).reset();
}

TEST_F(MsprofTxDeviceProcessorUTest, ShouldReturnFalseWhenCheckFailed)
{
    DataInventory::GetInstance().Reset();
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = MsprofTxDeviceProcessor(PROF_PATH_A);
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_TASK));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();

    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(true));
    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).stubs().will(returnValue(static_cast<uint16_t>(HOST_ID)));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_TASK));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();
    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).reset();

    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(true));
    MOCKER_CPP(&Utils::FileReader::Check).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_TASK));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();
    MOCKER_CPP(&Utils::FileReader::Check).reset();

    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(true));
    MOCKER_CPP(&Context::GetSyscntConversionParams).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_TASK));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();
    MOCKER_CPP(&Context::GetSyscntConversionParams).reset();
}

TEST_F(MsprofTxDeviceProcessorUTest, ShouldReturnFalseWhenReserveException)
{
    DataInventory::GetInstance().Reset();
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = MsprofTxDeviceProcessor(PROF_PATH_A);
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(true));
    MOCKER_CPP(&Context::GetSyscntConversionParams).stubs().will(returnValue(true));
    StubReserveFailureForVector<std::vector<MsprofTxDeviceData>>();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_TASK));
    ResetReserveFailureForVector<std::vector<MsprofTxDeviceData>>();
}

namespace
{
// 数据中心命中用例自己建立 device info 的 mock：补齐 DeviceInfo/devCntvct 等时间换算字段，
// 保证两条路径的时间换算完全一致，且时间戳都晚于采集开始时间、不会被 FilterDataByStartTime 过滤。
nlohmann::json MakeMsprofTxDeviceInfo()
{
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069324370978"},
        {"endCollectionTimeEnd", "1701069338159976"},
        {"startClockMonotonicRaw", "0"},
        {"pid", "10"},
        {"hostCntvct", "0"},
        {"devCntvct", "0"},
        {"cannVersion", "9.1.0"},
        {"CPU", {{{"Frequency", "100.000000"}}}},
        {"DeviceInfo", {{{"hwts_frequency", "100.000000"}}}},
        {"hostMonotonic", "651599377155020"},
    };
    return record;
}

void StubMsprofTxDeviceInfo()
{
    nlohmann::json record = MakeMsprofTxDeviceInfo();
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
}

// 中间库行(index_id, model_id, timestamp, stream_id, task_id, tag_id)
// -> 数据中心交接结构体；字段序与读库 SQL 一致，保证两条路径的输入完全相同。
std::vector<StepTraceRow> ToStepTraceSamples(const DbDataType &rows)
{
    std::vector<StepTraceRow> samples;
    samples.reserve(rows.size());
    for (const auto &row : rows)
    {
        StepTraceRow sample;
        sample.indexId = std::get<0>(row);
        sample.modelId = std::get<1>(row);
        sample.timestamp = std::get<2>(row);
        sample.streamId = std::get<3>(row);
        sample.taskId = std::get<4>(row);
        sample.tagId = std::get<5>(row);
        samples.emplace_back(sample);
    }
    return samples;
}

// 建一套独立的 PROF 目录与中间库，避免动 fixture 共用的 PROF_PATH_A（用例内会删 sqlite 目录）
bool CreateMsprofTxProf(const std::string &profPath, const DbDataType &rows)
{
    const std::string devicePath = File::PathJoin({profPath, DEVICE_SUFFIX});
    if (!File::CreateDir(profPath) || !File::CreateDir(devicePath) ||
        !File::CreateDir(File::PathJoin({devicePath, SQLITE})))
    {
        return false;
    }
    std::shared_ptr<StepTraceDB> database;
    MAKE_SHARED0_RETURN_VALUE(database, StepTraceDB, false);
    const std::string dbPath = File::PathJoin({devicePath, SQLITE, DB_SUFFIX});
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED_RETURN_VALUE(dbRunner, DBRunner, false, dbPath);
    return dbRunner->CreateTable(TABLE_NAME, database->GetTableCols(TABLE_NAME)) &&
           dbRunner->InsertData(TABLE_NAME, rows);
}
}  // namespace

// P0：数据中心命中路径与中间库回退路径的输出必须逐字段一致
TEST_F(MsprofTxDeviceProcessorUTest, InventoryHitMatchesDbPath)
{
    DataInventory::GetInstance().Reset();
    StubMsprofTxDeviceInfo();
    const std::string profPath = File::PathJoin({DEVICE_TX_PATH, "PROF_inventory_hit"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_SUFFIX});
    const std::string sqlitePath = File::PathJoin({devicePath, SQLITE});
    ASSERT_TRUE(CreateMsprofTxProf(profPath, DATA_A));

    // 1) 中间库回退路径基线
    MsprofTxDeviceProcessor dbProcessor(profPath);
    DataInventory& dbInventory = DataInventory::GetInstance();
    dbInventory.Reset();
    ASSERT_TRUE(dbProcessor.Run(PROCESSOR_NAME_TASK));
    const auto dbData = dbInventory.GetPtr<std::vector<MsprofTxDeviceData>>();
    ASSERT_NE(nullptr, dbData);
    // 先硬断言条数（2 条 mark + 3 对 range），避免两条路径都为空时逐字段比较形同虚设
    ASSERT_EQ(5UL, dbData->size());

    // 2) 数据中心命中路径：第二轮前删掉 sqlite 目录，证明该路径完全不依赖中间库
    ASSERT_TRUE(File::RemoveDir(sqlitePath, 0));
    ASSERT_FALSE(File::Exist(File::PathJoin({sqlitePath, DB_SUFFIX})));
    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    ASSERT_EQ(static_cast<uint16_t>(0), deviceId);
    auto samples = std::make_shared<std::vector<StepTraceRow>>(ToStepTraceSamples(DATA_A));
    DataInventory& dcInventory = DataInventory::GetInstance();
    dcInventory.Reset();
    ASSERT_TRUE(dcInventory.Inject(std::move(samples), deviceId));

    MsprofTxDeviceProcessor dcProcessor(profPath);
    ASSERT_TRUE(dcProcessor.Run(PROCESSOR_NAME_TASK));
    const auto dcData = dcInventory.GetPtr<std::vector<MsprofTxDeviceData>>();
    ASSERT_NE(nullptr, dcData);
    ASSERT_EQ(dbData->size(), dcData->size());
    for (std::size_t i = 0; i < dbData->size(); ++i)
    {
        const auto &expected = dbData->at(i);
        const auto &actual = dcData->at(i);
        EXPECT_EQ(expected.timestamp, actual.timestamp);
        EXPECT_EQ(expected.deviceId, actual.deviceId);
        EXPECT_EQ(expected.modelId, actual.modelId);
        EXPECT_EQ(expected.indexId, actual.indexId);
        EXPECT_EQ(expected.streamId, actual.streamId);
        EXPECT_EQ(expected.taskId, actual.taskId);
        EXPECT_EQ(expected.contextId, actual.contextId);
        EXPECT_EQ(expected.batchId, actual.batchId);
        EXPECT_EQ(expected.connectionId, actual.connectionId);
        EXPECT_DOUBLE_EQ(expected.duration, actual.duration);
        EXPECT_EQ(expected.taskType, actual.taskType);
    }
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}

// P1：注入命中后即使中间库文件不存在，Run 仍应成功且输出非空（证明没有依赖 DB）
TEST_F(MsprofTxDeviceProcessorUTest, InventoryHitOmitsDbRead)
{
    DataInventory::GetInstance().Reset();
    StubMsprofTxDeviceInfo();
    const std::string profPath = File::PathJoin({DEVICE_TX_PATH, "PROF_inventory_hit_no_db"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_SUFFIX});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    // 故意不建 sqlite/step_trace.db
    ASSERT_FALSE(File::Exist(File::PathJoin({devicePath, SQLITE, DB_SUFFIX})));

    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    auto samples = std::make_shared<std::vector<StepTraceRow>>(ToStepTraceSamples(DATA_A));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(inventory.Inject(std::move(samples), deviceId));

    MsprofTxDeviceProcessor processor(profPath);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_TASK));
    const auto data = inventory.GetPtr<std::vector<MsprofTxDeviceData>>();
    ASSERT_NE(nullptr, data);
    EXPECT_EQ(5UL, data->size());
    for (const auto &item : *data)
    {
        EXPECT_EQ(deviceId, item.deviceId);
    }
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}
