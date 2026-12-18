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
#include <algorithm>
#include <set>
#include <vector>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/data_process/ai_task/task_processor.h"
#include "analysis/csrc/domain/data_process/system/block_detail_processor.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/kfc_turn_data.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"
#include "reserve_mock_utils.h"

using namespace Analysis::Application;
using namespace Analysis::Domain;
using namespace Analysis::Utils;
namespace
{
const int DEPTH = 0;
const std::string TASK_PATH = "./task_path";
const std::string DEVICE_SUFFIX = "device_0";
const std::string DB_SUFFIX = "ascend_task.db";
const std::string SQLITE_SUFFIX = "sqlite";
const std::string PROF_PATH_A = File::PathJoin({TASK_PATH, "./PROF_000001_20231125090304037_02333394MBJNQLKJ"});
const std::string PROF_PATH_B = File::PathJoin({TASK_PATH, "./PROF_000001_20231125090304037_02333394MBJNQLK2"});
const std::string TABLE_NAME = "AscendTask";

using DbDataType = std::vector<std::tuple<uint32_t, int32_t, int32_t, uint32_t, uint32_t, uint32_t, double, double,
        std::string, std::string, uint32_t, double>>;

DbDataType DATA_A{{4294967295, -1, 37, 1, 3, 0, 8719911184665.1, 680.013671875, "UNKNOWN", "MIX_AIC", 1, 0},
                  {4294967295, -1, 37, 2, 5, 0, 8719911184665.1, 680.013671875, "FFTS_PLUS", "Write Value", 2, 0},
                  {4294967295, -1, 37, 3, 5, 0, 8719911182265.1, 680.013671875, "UNKNOWN", "11", 3, 125},
                  {4294967295, -1, 37, 4, 5, 0, 8719911184665.1, 680.013671875, "UNKNOWN", "88", 4, 281},
                  {4294967295, -1, 37, 5, 7, 0, 8719911184965.1, 680.013671875, "KERNEL_AICORE", "AI_CORE", 5, 378}};
// device_task_type 全为 UNKNOWN，会被 LoadData 中 "device_task_type != 'UNKNOWN'" 的条件过滤掉
DbDataType DATA_B{{4294967295, -1, 37, 1, 3, 0, 8719911184665.1, 680.013671875, "KERNEL_AICORE", "UNKNOWN", 1, 0},
                  {4294967295, -1, 37, 2, 5, 0, 8719911182265.1, 680.013671875, "FFTS_PLUS", "UNKNOWN", 2, 0}};
}  // namespace

class TaskProcessorUTest : public testing::Test
{
   protected:
    static void SetUpTestCase()
    {
        if (File::Check(TASK_PATH))
        {
            File::RemoveDir(TASK_PATH, DEPTH);
        }
        EXPECT_TRUE(File::CreateDir(TASK_PATH));
        EXPECT_TRUE(File::CreateDir(PROF_PATH_A));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE_SUFFIX})));
        CreateAscendTask(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE_SUFFIX, DB_SUFFIX}), DATA_A);
        EXPECT_TRUE(File::CreateDir(PROF_PATH_B));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_B, DEVICE_SUFFIX})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_B, DEVICE_SUFFIX, SQLITE_SUFFIX})));
        CreateAscendTask(File::PathJoin({PROF_PATH_B, DEVICE_SUFFIX, SQLITE_SUFFIX, DB_SUFFIX}), DATA_B);
    }
    static void TearDownTestCase() { EXPECT_TRUE(File::RemoveDir(TASK_PATH, DEPTH)); }
    virtual void TearDown() { GlobalMockObject::verify(); }
    static void CreateAscendTask(const std::string& dbPath, DbDataType& data)
    {
        std::shared_ptr<AscendTaskDB> database;
        MAKE_SHARED0_RETURN_VOID(database, AscendTaskDB);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dbPath);
        auto cols = database->GetTableCols(TABLE_NAME);
        dbRunner->CreateTable(TABLE_NAME, cols);
        dbRunner->InsertData(TABLE_NAME, data);
    }
};

TEST_F(TaskProcessorUTest, ShouldSelectSqeTypesByChip)
{
    DataInventory::GetInstance().Reset();
    TaskProcessor processor(PROF_PATH_A);
    using Analysis::Domain::Environment::Chip;
    const std::map<std::string, std::string> expected{
        {"1", "AIV_SQE"}, {"2", "FUSION"}, {"4", "AICPU_H"}, {"5", "AICPU_D"},
        {"9", "UBDMA"}, {"10", "ASYNCDMA"}, {"15", "CMO_SQE"}, {"16", "CCU_SQE"},
        {"20", "CONDITION_SQE"}, {"21", "END_SQE"}};
    for (const auto chip : {Chip::CHIP_V6_1_0, Chip::CHIP_V6_1_1, Chip::CHIP_V6_2_0}) {
        const auto version = static_cast<uint16_t>(chip);
        for (const auto& type : expected) {
            EXPECT_EQ(type.second, processor.GetTaskType("UNKNOWN", type.first, version));
        }
        EXPECT_EQ("Other", processor.GetTaskType("UNKNOWN", "17", version));
        EXPECT_EQ("KERNEL_AICORE", processor.GetTaskType("KERNEL_AICORE", "1", version));
        EXPECT_EQ("Write Value", processor.GetTaskType("FFTS_PLUS", "Write Value", version));
    }
    EXPECT_EQ("AI_CPU", processor.GetTaskType("UNKNOWN", "1", static_cast<uint16_t>(Chip::CHIP_V4_1_0)));
    EXPECT_EQ("SDMA_SQE", processor.GetTaskType("UNKNOWN", "9", static_cast<uint16_t>(Chip::CHIP_V3_1_0)));
}

TEST_F(TaskProcessorUTest, ShouldReadLegacyTaskTableWithoutWriteLatency)
{
    DataInventory::GetInstance().Reset();
    auto path = File::PathJoin({TASK_PATH, "legacy_task.db"});
    DBInfo info("legacy_task.db", "AscendTask");
    ASSERT_TRUE(info.ConstructDBRunner(path));
    AscendTaskDB schema;
    auto columns = schema.GetTableCols("AscendTask");
    columns.erase(std::remove_if(columns.begin(), columns.end(),
                                [](const Analysis::Infra::TableColumn &c) { return c.name == "write_latency"; }),
                  columns.end());
    ASSERT_TRUE(info.dbRunner->CreateTable("AscendTask", columns));
    using LegacyRows = std::vector<std::tuple<uint32_t, int32_t, int32_t, uint32_t, uint32_t, uint32_t,
                                             double, double, std::string, std::string, uint32_t>>;
    LegacyRows input{{0, -1, 37, 1, 3, 0, 1000, 200, "KERNEL_AICORE", "AI_CORE", 1}};
    ASSERT_TRUE(info.dbRunner->InsertData("AscendTask", input));
    const auto rows = TaskProcessor(PROF_PATH_A).LoadData(info, path);
    ASSERT_EQ(1ul, rows.size());
    EXPECT_DOUBLE_EQ(1000, std::get<0>(rows.front()));
    EXPECT_DOUBLE_EQ(0, std::get<11>(rows.front()));
}

TEST_F(TaskProcessorUTest, ShouldReadLegacyPmuTableWithoutFakeEndTime)
{
    DataInventory::GetInstance().Reset();
    auto path = File::PathJoin({TASK_PATH, "legacy_pmu.db"});
    DBInfo info("legacy_pmu.db", "V6BlockPmu");
    ASSERT_TRUE(info.ConstructDBRunner(path));
    std::vector<Analysis::Infra::TableColumn> columns;
    for (const auto &name : {"stream_id", "task_id", "subtask_id", "batch_id", "start_time", "duration",
                             "core_type", "core_id"})
    {
        columns.emplace_back(name, "INTEGER");
    }
    ASSERT_TRUE(info.dbRunner->CreateTable(info.tableName, columns));
    std::vector<std::tuple<int, int, int, int, int, int, int, int>> input{{7, 42, 5, 3, 1000, 200, 0, 1}};
    ASSERT_TRUE(info.dbRunner->InsertData(info.tableName, input));
    const auto rows = BlockDetailProcessor(PROF_PATH_A).LoadData(path, info);
    ASSERT_EQ(1ul, rows.size());
    EXPECT_EQ(1000ul, std::get<4>(rows.front()));
    EXPECT_EQ(0ul, std::get<8>(rows.front()));
}

TEST_F(TaskProcessorUTest, TestRunShouldReturnTrueWhenProcessorRunSuccess)
{
    DataInventory::GetInstance().Reset();
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = TaskProcessor(PROF_PATH_A);
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetProfTimeRecordInfo).stubs().will(returnValue(true));
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_TASK));
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetProfTimeRecordInfo).reset();
}

TEST_F(TaskProcessorUTest, TestRunShouldReturnTrueWhenOriginalDataAllFilteredByLoadData)
{
    DataInventory::GetInstance().Reset();
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetProfTimeRecordInfo).stubs().will(returnValue(true));
    auto processor = TaskProcessor(PROF_PATH_B);
    // LoadData 带有 device_task_type != 'UNKNOWN' 的过滤条件，过滤后为空属于正常场景，不应中断分析
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_TASK));
    EXPECT_EQ(nullptr, dataInventory.GetPtr<std::vector<AscendTaskData>>());
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetProfTimeRecordInfo).reset();
}

TEST_F(TaskProcessorUTest, TestRunShouldReturnFalseWhenSourceTableNotExist)
{
    DataInventory::GetInstance().Reset();
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetProfTimeRecordInfo).stubs().will(returnValue(true));
    MOCKER_CPP(&DBRunner::CheckTableExists).stubs().will(returnValue(false));
    auto processor = TaskProcessor(PROF_PATH_A);
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_TASK));
}

TEST_F(TaskProcessorUTest, TestRunShouldReturnTrueWhenCheckPathNotExists)
{
    DataInventory::GetInstance().Reset();
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = TaskProcessor(PROF_PATH_A);
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetProfTimeRecordInfo).stubs().will(returnValue(true));
    MOCKER_CPP(&Analysis::Utils::File::Exist).stubs().will(returnValue(false));
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_TASK));
    MOCKER_CPP(&Analysis::Utils::File::Exist).reset();
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetProfTimeRecordInfo).reset();
}

TEST_F(TaskProcessorUTest, TestRunShouldReturnFalseWhenReserveFailed)
{
    DataInventory::GetInstance().Reset();
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = TaskProcessor(PROF_PATH_A);
    Analysis::Test::StubReserveFailureForVector<std::vector<AscendTaskData>>();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_TASK));
    Analysis::Test::ResetReserveFailureForVector<std::vector<AscendTaskData>>();
}

TEST_F(TaskProcessorUTest, TestRunShouldReturnFalseWhenGetProfTimeRecordInfoFailed)
{
    DataInventory::GetInstance().Reset();
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = TaskProcessor(PROF_PATH_A);
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetProfTimeRecordInfo).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_TASK));
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetProfTimeRecordInfo).reset();
}

TEST_F(TaskProcessorUTest, TestRunShouldReturnFalseWhenGetSyscntConversionParamsFailed)
{
    DataInventory::GetInstance().Reset();
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = TaskProcessor(PROF_PATH_A);
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetSyscntConversionParams).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_TASK));
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetSyscntConversionParams).reset();
}

TEST_F(TaskProcessorUTest, TestRunShouldReturnFalseWhenSaveToDataInventoryFailed)
{
    DataInventory::GetInstance().Reset();
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = TaskProcessor(PROF_PATH_A);
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<KfcTurnData>).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_TASK));
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<KfcTurnData>).reset();
}

namespace
{
// AscendTask 表建表/插入列序：model_id, index_id, stream_id, task_id, context_id, batch_id,
// start_time, duration, host_task_type, device_task_type, connection_id, write_latency
// start_time 取与采集时间同量级的 ns 值，避免被 FilterDataByStartTime 全部过滤；
// device_task_type 不能为 UNKNOWN，否则读方 RemoveUnknownDeviceTaskType 会先把它过滤掉。
DbDataType INV_DATA{{1, -1, 37, 1, 3, 0, 1701069400000000000.0, 680.013671875, "UNKNOWN", "MIX_AIC", 1, 0},
                    {1, -1, 37, 2, 3, 0, 1701069400000001024.0, 500.0, "FFTS_PLUS", "Write Value", 2, 0},
                    {1, -1, 37, 3, 3, 0, 1701069400000002048.0, 500.0, "KERNEL_AICORE", "AI_CORE", 3, 125}};

// 数据中心命中用例自己建立 device_info 的 mock，保证每个用例可单独运行、不依赖其它用例残留的 mock
nlohmann::json MakeTaskDeviceInfo()
{
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069323851824"},
        {"endCollectionTimeEnd", "1701069338041681"},
        {"startClockMonotonicRaw", "36470610791630"},
        {"platform_version", "5"},
        {"CPU", {{{"Frequency", "100.000000"}}}},
    };
    return record;
}

void StubTaskDeviceInfo()
{
    nlohmann::json record = MakeTaskDeviceInfo();
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetInfoByDeviceId).reset();
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetInfoByDeviceId).stubs().will(returnValue(record));
}

// 落库行 -> 数据中心交接结构体（列序与读方 SELECT 一致），保证两条路径拿到完全相同的输入
std::vector<AscendTaskRow> ToAscendTaskSamples()
{
    std::vector<AscendTaskRow> samples;
    samples.reserve(INV_DATA.size());
    for (const auto &row : INV_DATA)
    {
        AscendTaskRow sample;
        sample.startTime = std::get<6>(row);
        sample.duration = std::get<7>(row);
        sample.modelId = std::get<0>(row);
        sample.indexId = std::get<1>(row);
        sample.streamId = std::get<2>(row);
        sample.taskId = std::get<3>(row);
        sample.contextId = std::get<4>(row);
        sample.batchId = std::get<5>(row);
        sample.connectionId = std::get<10>(row);
        sample.hostTaskType = std::get<8>(row);
        sample.deviceTaskType = std::get<9>(row);
        sample.writeLatency = std::get<11>(row);
        samples.emplace_back(std::move(sample));
    }
    return samples;
}
}  // namespace

// P0：数据中心命中（按 deviceId 命中）与中间库回退两条路径输出必须逐字段一致
TEST_F(TaskProcessorUTest, InventoryHitMatchesDbPath)
{
    DataInventory::GetInstance().Reset();
    StubTaskDeviceInfo();
    const std::string profPath = File::PathJoin({TASK_PATH, "PROF_inventory_hit"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_SUFFIX});
    const std::string sqlitePath = File::PathJoin({devicePath, SQLITE_SUFFIX});
    const std::string dbPath = File::PathJoin({sqlitePath, DB_SUFFIX});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    ASSERT_TRUE(File::CreateDir(sqlitePath));
    CreateAscendTask(dbPath, INV_DATA);

    // 1) 中间库回退路径基线
    auto dbProcessor = TaskProcessor(profPath);
    DataInventory& dbInventory = DataInventory::GetInstance();
    dbInventory.Reset();
    ASSERT_TRUE(dbProcessor.Run(PROCESSOR_NAME_TASK));
    const auto dbData = dbInventory.GetPtr<std::vector<AscendTaskData>>();
    ASSERT_NE(nullptr, dbData);
    // 先硬断言基线条数，避免「两条路径都为空」时比较失去意义
    ASSERT_EQ(INV_DATA.size(), dbData->size());

    // 2) 数据中心命中路径：删掉中间库目录后注入与中间库完全同内容的样本
    ASSERT_TRUE(File::RemoveDir(sqlitePath, DEPTH));
    ASSERT_FALSE(File::Exist(dbPath));
    // 数据中心键即设备号，从 device 目录名解析，不硬编码
    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    ASSERT_EQ(static_cast<uint16_t>(0), deviceId);
    auto samples = std::make_shared<std::vector<AscendTaskRow>>(ToAscendTaskSamples());
    DataInventory& dcInventory = DataInventory::GetInstance();
    dcInventory.Reset();
    ASSERT_TRUE(dcInventory.Inject(std::move(samples), deviceId));
    auto dcProcessor = TaskProcessor(profPath);
    ASSERT_TRUE(dcProcessor.Run(PROCESSOR_NAME_TASK));
    const auto dcData = dcInventory.GetPtr<std::vector<AscendTaskData>>();
    ASSERT_NE(nullptr, dcData);

    ASSERT_EQ(dbData->size(), dcData->size());
    for (std::size_t i = 0; i < dbData->size(); ++i)
    {
        const auto &expected = dbData->at(i);
        const auto &actual = dcData->at(i);
        EXPECT_EQ(expected.timestamp, actual.timestamp);
        EXPECT_EQ(expected.end, actual.end);
        EXPECT_DOUBLE_EQ(expected.duration, actual.duration);
        EXPECT_EQ(expected.deviceId, actual.deviceId);
        EXPECT_EQ(expected.modelId, actual.modelId);
        EXPECT_EQ(expected.indexId, actual.indexId);
        EXPECT_EQ(expected.streamId, actual.streamId);
        EXPECT_EQ(expected.taskId, actual.taskId);
        EXPECT_EQ(expected.contextId, actual.contextId);
        EXPECT_EQ(expected.batchId, actual.batchId);
        EXPECT_EQ(expected.connectionId, actual.connectionId);
        EXPECT_EQ(expected.hostType, actual.hostType);
        EXPECT_EQ(expected.deviceType, actual.deviceType);
        EXPECT_EQ(expected.taskType, actual.taskType);
        EXPECT_DOUBLE_EQ(expected.writeLatency, actual.writeLatency);
    }
    EXPECT_TRUE(File::RemoveDir(profPath, DEPTH));
}

// P1：注入命中后即使中间库文件不存在，Run 仍应成功且输出非空（证明没有依赖 DB）
TEST_F(TaskProcessorUTest, InventoryHitOmitsDbRead)
{
    DataInventory::GetInstance().Reset();
    StubTaskDeviceInfo();
    const std::string profPath = File::PathJoin({TASK_PATH, "PROF_inventory_hit_no_db"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_SUFFIX});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    // 故意不建 sqlite/ascend_task.db
    const std::string dbPath = File::PathJoin({devicePath, SQLITE_SUFFIX, DB_SUFFIX});
    ASSERT_FALSE(File::Exist(dbPath));

    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    auto samples = std::make_shared<std::vector<AscendTaskRow>>(ToAscendTaskSamples());
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(inventory.Inject(std::move(samples), deviceId));

    auto processor = TaskProcessor(profPath);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_TASK));
    const auto res = inventory.GetPtr<std::vector<AscendTaskData>>();
    ASSERT_NE(nullptr, res);
    EXPECT_EQ(INV_DATA.size(), res->size());
    EXPECT_TRUE(File::RemoveDir(profPath, DEPTH));
}
