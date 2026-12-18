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
#include "analysis/csrc/domain/data_process/system/block_detail_processor.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/db/include/database.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"

using namespace Analysis;
using namespace Analysis::Domain;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Application;
using namespace Analysis::Infra;
using namespace Analysis::Utils;
using namespace Analysis::Common;

namespace
{
const std::string BLOCK_DETAIL_DIR = "./block_detail";
const std::string BLOCK_DETAIL_DB = "metric_summary.db";
const std::string BLOCK_DETAIL_TABLE = "V6BlockPmu";

// V6BlockPmu 表列序与写方(Infra::V6BlockPmu)一致：C++ 侧不落 fake_end_time 列。
const TableColumns V6_BLOCK_PMU_COLUMNS = {
    {"stream_id", SQL_INTEGER_TYPE},  {"task_id", SQL_INTEGER_TYPE},    {"subtask_id", SQL_INTEGER_TYPE},
    {"batch_id", SQL_INTEGER_TYPE},   {"start_time", SQL_INTEGER_TYPE}, {"duration", SQL_NUMERIC_TYPE},
    {"core_type", SQL_INTEGER_TYPE},  {"core_id", SQL_INTEGER_TYPE},
};

// 与 V6_BLOCK_PMU_COLUMNS 同序：stream_id, task_id, subtask_id, batch_id, start_time, duration, core_type, core_id
using V6BlockPmuDbRow = std::tuple<uint32_t, uint32_t, uint32_t, uint32_t, uint64_t, double, uint64_t, uint16_t>;
using V6BlockPmuDbRows = std::vector<V6BlockPmuDbRow>;

const V6BlockPmuDbRows V6_BLOCK_PMU_ROWS = {
    {68, 22, 2344, 0, 1701121739053206801ULL, 1.5, 0, 0},
    {68, 23, 2356, 0, 1701121739053206803ULL, 2.25, 0, 1},
    {69, 24, 2357, 0, 1701121739053206805ULL, 3.5, 1, 2},
};

// 数据中心命中用例自己建立 device info 的 mock，保证每个用例可单独运行、不依赖其它用例残留的 mock
nlohmann::json MakeBlockDetailDeviceInfo()
{
    return nlohmann::json{
        {"startCollectionTimeBegin", "1701069323851824"},
        {"endCollectionTimeEnd", "1701069338041681"},
        {"startClockMonotonicRaw", "36470610791630"},
        {"platform_version", "5"},
    };
}

void StubBlockDetailDeviceInfo()
{
    nlohmann::json record = MakeBlockDetailDeviceInfo();
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
}

// 中间库行 -> 数据中心交接结构体；与 LoadData 的读法保持一致，保证两条路径拿到完全相同的输入。
std::vector<V6BlockPmuRow> ToBlockPmuSamples(const V6BlockPmuDbRows &rows, uint16_t deviceId)
{
    std::vector<V6BlockPmuRow> samples;
    samples.reserve(rows.size());
    for (const auto &row : rows)
    {
        V6BlockPmuRow sample;
        sample.deviceId = deviceId;
        sample.streamId = std::get<0>(row);
        sample.taskId = std::get<1>(row);
        sample.subtaskId = std::get<2>(row);
        sample.batchId = std::get<3>(row);
        sample.startTime = std::get<4>(row);
        sample.duration = std::get<5>(row);
        sample.coreType = std::get<6>(row);
        sample.coreId = std::get<7>(row);
        // 写方不落 fake_end_time 列，交接行固定为 0，与读库在列缺失时补 0 的口径一致
        sample.fakeEndTime = 0;
        samples.push_back(sample);
    }
    return samples;
}

bool CreateBlockPmuDb(const std::string &sqlitePath, const V6BlockPmuDbRows &rows)
{
    std::shared_ptr<DBRunner> runner = std::make_shared<DBRunner>(File::PathJoin({sqlitePath, BLOCK_DETAIL_DB}));
    if (!runner->CreateTable(BLOCK_DETAIL_TABLE, V6_BLOCK_PMU_COLUMNS))
    {
        return false;
    }
    // 只建表、不落数据行时用于验证数据中心命中不再读中间库数据
    return rows.empty() ? true : runner->InsertData(BLOCK_DETAIL_TABLE, rows);
}

void PrepareProfPath(const std::string &profPath)
{
    ASSERT_TRUE(File::CreateDir(BLOCK_DETAIL_DIR));
    if (File::Exist(profPath))
    {
        ASSERT_TRUE(File::RemoveDir(profPath, 0));
    }
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(File::PathJoin({profPath, DEVICE_PREFIX + "0"})));
}

void ExpectBlockDetailEqual(const std::vector<BlockDetailData> &expected, const std::vector<BlockDetailData> &actual)
{
    ASSERT_EQ(expected.size(), actual.size());
    for (std::size_t i = 0; i < expected.size(); ++i)
    {
        EXPECT_EQ(expected[i].timestamp, actual[i].timestamp);
        EXPECT_EQ(expected[i].fakeEndTime, actual[i].fakeEndTime);
        EXPECT_EQ(expected[i].deviceId, actual[i].deviceId);
        EXPECT_EQ(expected[i].coreId, actual[i].coreId);
        EXPECT_EQ(expected[i].streamId, actual[i].streamId);
        EXPECT_EQ(expected[i].taskId, actual[i].taskId);
        EXPECT_EQ(expected[i].subtaskId, actual[i].subtaskId);
        EXPECT_EQ(expected[i].batchId, actual[i].batchId);
        EXPECT_EQ(expected[i].coreType, actual[i].coreType);
        EXPECT_DOUBLE_EQ(expected[i].duration, actual[i].duration);
    }
}
}  // namespace

class BlockDetailProcessorUTest : public testing::Test
{
   protected:
    virtual void SetUp() {
        DataInventory::GetInstance().Reset();
}

    virtual void TearDown() { GlobalMockObject::verify(); }
};

// P0：数据中心命中路径与中间库回退路径的输出必须逐字段一致
TEST_F(BlockDetailProcessorUTest, InventoryHitMatchesDbPath)
{
    StubBlockDetailDeviceInfo();
    const std::string profPath = File::PathJoin({BLOCK_DETAIL_DIR, "PROF_inventory_hit"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_PREFIX + "0"});
    const std::string sqlitePath = File::PathJoin({devicePath, SQLITE});
    PrepareProfPath(profPath);
    ASSERT_TRUE(File::CreateDir(sqlitePath));
    ASSERT_TRUE(CreateBlockPmuDb(sqlitePath, V6_BLOCK_PMU_ROWS));
    // deviceId 由采集目录名解析，不硬编码
    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    ASSERT_NE(INVALID_DEVICE_ID, deviceId);

    // 1) 中间库回退路径基线
    DataInventory& dbInventory = DataInventory::GetInstance();
    dbInventory.Reset();
    BlockDetailProcessor dbProcessor(profPath);
    ASSERT_TRUE(dbProcessor.Run(PROCESSOR_NAME_BLOCK_DETAIL));
    const auto dbData = dbInventory.GetPtr<std::vector<BlockDetailData>>();
    ASSERT_NE(nullptr, dbData);
    // 先对基线条数硬断言，避免两条路径都为空时"逐字段一致"假通过
    ASSERT_EQ(V6_BLOCK_PMU_ROWS.size(), dbData->size());

    // 2) 数据中心命中路径：删掉中间库(含 sqlite 目录)后注入与中间库完全同内容的交接行
    ASSERT_TRUE(File::RemoveDir(sqlitePath, 0));
    ASSERT_FALSE(File::Exist(sqlitePath));
    auto samples = std::make_shared<std::vector<V6BlockPmuRow>>(ToBlockPmuSamples(V6_BLOCK_PMU_ROWS, deviceId));
    DataInventory& dcInventory = DataInventory::GetInstance();
    dcInventory.Reset();
    ASSERT_TRUE(dcInventory.Inject(std::move(samples), deviceId));
    BlockDetailProcessor dcProcessor(profPath);
    ASSERT_TRUE(dcProcessor.Run(PROCESSOR_NAME_BLOCK_DETAIL));
    const auto dcData = dcInventory.GetPtr<std::vector<BlockDetailData>>();
    ASSERT_NE(nullptr, dcData);

    ExpectBlockDetailEqual(*dbData, *dcData);
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}

// P1：注入命中后即使中间库完全不存在，Run 仍应成功且输出非空（证明没有依赖 DB 读）
TEST_F(BlockDetailProcessorUTest, InventoryHitOmitsDbRead)
{
    StubBlockDetailDeviceInfo();
    const std::string profPath = File::PathJoin({BLOCK_DETAIL_DIR, "PROF_inventory_hit_no_db"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_PREFIX + "0"});
    PrepareProfPath(profPath);
    // 故意不建 sqlite/metric_summary.db
    ASSERT_FALSE(File::Exist(File::PathJoin({devicePath, SQLITE})));
    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    ASSERT_NE(INVALID_DEVICE_ID, deviceId);

    auto samples = std::make_shared<std::vector<V6BlockPmuRow>>(ToBlockPmuSamples(V6_BLOCK_PMU_ROWS, deviceId));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(inventory.Inject(std::move(samples), deviceId));

    BlockDetailProcessor processor(profPath);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_BLOCK_DETAIL));
    const auto data = inventory.GetPtr<std::vector<BlockDetailData>>();
    ASSERT_NE(nullptr, data);
    EXPECT_FALSE(data->empty());
    EXPECT_EQ(V6_BLOCK_PMU_ROWS.size(), data->size());
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}
