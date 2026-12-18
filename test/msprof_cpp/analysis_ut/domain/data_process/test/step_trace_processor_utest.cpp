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
#include "analysis/csrc/domain/data_process/ai_task/step_trace_processor.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"
#include "reserve_mock_utils.h"

using namespace Analysis::Utils;
using namespace Analysis::Domain;
using namespace Analysis::Application;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Common;
using namespace Analysis;
namespace
{
const int DEPTH = 0;
const std::string BASE_PATH = "./step";
const std::string DEVICE = "device_0";
const std::string DB_NAME = "trace.db";
const std::string PROF_PATH_A = File::PathJoin({BASE_PATH, "PROF_0"});
}  // namespace
using ReduceDataType = std::vector<std::tuple<uint16_t, uint32_t, uint32_t, uint64_t, uint64_t, uint64_t>>;
using GetNextDataType = std::vector<std::tuple<uint32_t, uint32_t, uint64_t, uint64_t>>;
using TraceDataType = std::vector<
    std::tuple<uint16_t, uint32_t, uint32_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t>>;
ReduceDataType reduce{{0, 2, 1, 313056236532, 313055200207, 313055459640},
                      {0, 2, 2, 318016202377, 318015356897, 318015374534}};
GetNextDataType next{{2, 1, 313055463171, 313055464468}, {2, 2, 318015397631, 318015399357}};
TraceDataType trace{{0, 1, 1, 306258517346, 306258521644, 306258522140, 292028, 4298, 496, 0},
                    {0, 2, 1, 313055197979, 313056220356, 313056236532, 1044232, 1022377, 16176, 6796675839},
                    {0, 3, 1, 0, 317098454510, 317099294827, 75569326, 0, 840317, 0}};

class StepTraceProcessorUTest : public testing::Test
{
   protected:
    static void SetUpTestCase()
    {
        if (File::Check(BASE_PATH))
        {
            File::RemoveDir(BASE_PATH, DEPTH);
        }
        EXPECT_TRUE(File::CreateDir(BASE_PATH));
        EXPECT_TRUE(File::CreateDir(PROF_PATH_A));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_A, DEVICE})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_A, DEVICE, SQLITE})));
        EXPECT_TRUE(CreateReduceData(File::PathJoin({PROF_PATH_A, DEVICE, SQLITE, DB_NAME}), reduce, "all_reduce"));
        EXPECT_TRUE(CreateNextData(File::PathJoin({PROF_PATH_A, DEVICE, SQLITE, DB_NAME}), next, "get_next"));
        EXPECT_TRUE(CreateTraceData(File::PathJoin({PROF_PATH_A, DEVICE, SQLITE, DB_NAME}), trace, "training_trace"));
    }
    static void TearDownTestCase() { EXPECT_TRUE(File::RemoveDir(BASE_PATH, DEPTH)); }
    virtual void TearDown() { GlobalMockObject::verify(); }

    static bool CreateReduceData(const std::string &dbPath, ReduceDataType &data, const std::string &&tableName)
    {
        std::shared_ptr<TraceDB> database;
        MAKE_SHARED_RETURN_VALUE(database, TraceDB, false);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VALUE(dbRunner, DBRunner, false, dbPath);
        auto cols = database->GetTableCols(tableName);
        dbRunner->CreateTable(tableName, cols);
        dbRunner->InsertData(tableName, data);
        return true;
    }
    static bool CreateNextData(const std::string &dbPath, GetNextDataType &data, const std::string &&tableName)
    {
        std::shared_ptr<TraceDB> database;
        MAKE_SHARED_RETURN_VALUE(database, TraceDB, false);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VALUE(dbRunner, DBRunner, false, dbPath);
        auto cols = database->GetTableCols(tableName);
        dbRunner->CreateTable(tableName, cols);
        dbRunner->InsertData(tableName, data);
        return true;
    }
    static bool CreateTraceData(const std::string &dbPath, TraceDataType &data, const std::string &&tableName)
    {
        std::shared_ptr<TraceDB> database;
        MAKE_SHARED_RETURN_VALUE(database, TraceDB, false);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VALUE(dbRunner, DBRunner, false, dbPath);
        auto cols = database->GetTableCols(tableName);
        dbRunner->CreateTable(tableName, cols);
        dbRunner->InsertData(tableName, data);
        return true;
    }
};

TEST_F(StepTraceProcessorUTest, ShouldReturnOKWhenProcessRunSuccess)
{
    DataInventory::GetInstance().Reset();
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = StepTraceProcessor(PROF_PATH_A);
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069324370978"},
        {"endCollectionTimeEnd", "1701069338159976"},
        {"startClockMonotonicRaw", "0"},
        {"pid", "10"},
        {"hostCntvct", "65177261204177"},
        {"CPU", {{{"Frequency", "100.000000"}}}},
        {"hostMonotonic", "651599377155020"},
    };
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    MOCKER_CPP(&Context::GetSyscntConversionParams).stubs().will(returnValue(true));
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_STEP_TRACE));
    auto resReduce = dataInventory.GetPtr<std::vector<AllReduceData>>();
    auto resNext = dataInventory.GetPtr<std::vector<GetNextData>>();
    auto resTrace = dataInventory.GetPtr<std::vector<TrainTraceData>>();
    EXPECT_EQ(2ul, resReduce->size());
    EXPECT_EQ(2ul, resNext->size());
    EXPECT_EQ(3ul, resTrace->size());
}

TEST_F(StepTraceProcessorUTest, ShouldReturnFalseWhenReserveException)
{
    DataInventory::GetInstance().Reset();
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = StepTraceProcessor(PROF_PATH_A);
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(true));
    MOCKER_CPP(&Context::GetSyscntConversionParams).stubs().will(returnValue(true));
    Analysis::Test::StubReserveFailureForVector<std::vector<AllReduceData>>();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_STEP_TRACE));
    Analysis::Test::ResetReserveFailureForVector<std::vector<AllReduceData>>();
    Analysis::Test::StubReserveFailureForVector<std::vector<GetNextData>>();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_STEP_TRACE));
    Analysis::Test::ResetReserveFailureForVector<std::vector<GetNextData>>();
    Analysis::Test::StubReserveFailureForVector<std::vector<TrainTraceData>>();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_STEP_TRACE));
    Analysis::Test::ResetReserveFailureForVector<std::vector<TrainTraceData>>();
}

TEST_F(StepTraceProcessorUTest, ShouldReturnFalseWhenCheckFailed)
{
    DataInventory::GetInstance().Reset();
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = StepTraceProcessor(PROF_PATH_A);
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_STEP_TRACE));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();

    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(true));
    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).stubs().will(returnValue(static_cast<uint16_t>(HOST_ID)));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_STEP_TRACE));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();
    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).reset();

    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(true));
    MOCKER_CPP(&Context::GetSyscntConversionParams).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_STEP_TRACE));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();
    MOCKER_CPP(&Context::GetSyscntConversionParams).reset();

    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(true));
    MOCKER_CPP(&Context::GetSyscntConversionParams).stubs().will(returnValue(true));
    MOCKER_CPP(&Utils::FileReader::Check).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_STEP_TRACE));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();
    MOCKER_CPP(&Context::GetSyscntConversionParams).reset();
    MOCKER_CPP(&Utils::FileReader::Check).reset();
}

TEST_F(StepTraceProcessorUTest, ShouldSkipWhenTableNotExists)
{
    DataInventory::GetInstance().Reset();
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = StepTraceProcessor(PROF_PATH_A);
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(true));
    MOCKER_CPP(&Context::GetSyscntConversionParams).stubs().will(returnValue(true));
    MOCKER_CPP(&DBRunner::CheckTableExists).stubs().will(returnValue(false));
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_STEP_TRACE));
    EXPECT_EQ(nullptr, dataInventory.GetPtr<std::vector<AllReduceData>>());
    EXPECT_EQ(nullptr, dataInventory.GetPtr<std::vector<GetNextData>>());
    EXPECT_EQ(nullptr, dataInventory.GetPtr<std::vector<TrainTraceData>>());
}

namespace
{
// 数据中心命中用例自己建立 device info 的 mock：补齐 DeviceInfo/devCntvct 等时间换算字段，
// 保证两条路径的时间换算完全一致，且时间戳都晚于采集开始时间、不会被 FilterDataByStartTime 过滤。
nlohmann::json MakeStepTraceDeviceInfo()
{
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069324370978"},
        {"endCollectionTimeEnd", "1701069338159976"},
        {"startClockMonotonicRaw", "0"},
        {"pid", "10"},
        {"hostCntvct", "0"},
        {"devCntvct", "0"},
        {"CPU", {{{"Frequency", "100.000000"}}}},
        {"DeviceInfo", {{{"hwts_frequency", "100.000000"}}}},
        {"hostMonotonic", "651599377155020"},
    };
    return record;
}

void StubStepTraceDeviceInfo()
{
    nlohmann::json record = MakeStepTraceDeviceInfo();
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
}

// 三张表的落库列序与读库列序不同，这里按读库 SQL 的列序逐字段搬运，保证两条路径输入完全相同。
// all_reduce 落库列序：device_id, model_id, index_id, iteration_end, start, end
std::vector<TraceAllReduceRow> ToAllReduceSamples(const ReduceDataType &rows)
{
    std::vector<TraceAllReduceRow> samples;
    samples.reserve(rows.size());
    for (const auto &row : rows)
    {
        TraceAllReduceRow sample;
        sample.modelId = std::get<1>(row);
        sample.indexId = std::get<2>(row);
        sample.iterEnd = std::get<3>(row);
        sample.start = std::get<4>(row);
        sample.end = std::get<5>(row);
        samples.emplace_back(sample);
    }
    return samples;
}

// get_next 落库列序与读库列序一致：model_id, index_id, start_time, end_time
std::vector<TraceGetNextRow> ToGetNextSamples(const GetNextDataType &rows)
{
    std::vector<TraceGetNextRow> samples;
    samples.reserve(rows.size());
    for (const auto &row : rows)
    {
        TraceGetNextRow sample;
        sample.modelId = std::get<0>(row);
        sample.indexId = std::get<1>(row);
        sample.startTime = std::get<2>(row);
        sample.endTime = std::get<3>(row);
        samples.emplace_back(sample);
    }
    return samples;
}

// training_trace 落库列序：device_id, model_id, iteration_id, FP_start, BP_end, iteration_end,
// iteration_time, fp_bp_time, grad_refresh_bound, data_aug_bound
std::vector<TraceTrainingRow> ToTrainingSamples(const TraceDataType &rows)
{
    std::vector<TraceTrainingRow> samples;
    samples.reserve(rows.size());
    for (const auto &row : rows)
    {
        TraceTrainingRow sample;
        sample.modelId = std::get<1>(row);
        sample.indexId = std::get<2>(row);
        sample.fpStart = std::get<3>(row);
        sample.bpEnd = std::get<4>(row);
        sample.iterEnd = std::get<5>(row);
        sample.iterTime = std::get<6>(row);
        sample.fpBpTime = std::get<7>(row);
        sample.gradRefreshBound = std::get<8>(row);
        sample.dataAugBound = std::get<9>(row);
        samples.emplace_back(sample);
    }
    return samples;
}

// 建一套独立的 PROF 目录与中间库（三张表），避免动 fixture 共用的 PROF_PATH_A（用例内会删 sqlite 目录）
bool CreateStepTraceProf(const std::string &profPath)
{
    const std::string devicePath = File::PathJoin({profPath, DEVICE});
    if (!File::CreateDir(profPath) || !File::CreateDir(devicePath) ||
        !File::CreateDir(File::PathJoin({devicePath, SQLITE})))
    {
        return false;
    }
    std::shared_ptr<TraceDB> database;
    MAKE_SHARED0_RETURN_VALUE(database, TraceDB, false);
    const std::string dbPath = File::PathJoin({devicePath, SQLITE, DB_NAME});
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED_RETURN_VALUE(dbRunner, DBRunner, false, dbPath);
    return dbRunner->CreateTable("all_reduce", database->GetTableCols("all_reduce")) &&
           dbRunner->InsertData("all_reduce", reduce) &&
           dbRunner->CreateTable("get_next", database->GetTableCols("get_next")) &&
           dbRunner->InsertData("get_next", next) &&
           dbRunner->CreateTable("training_trace", database->GetTableCols("training_trace")) &&
           dbRunner->InsertData("training_trace", trace);
}
}  // namespace

// P0：数据中心命中路径与中间库回退路径的输出必须逐字段一致（三张表分别校验）
TEST_F(StepTraceProcessorUTest, InventoryHitMatchesDbPath)
{
    DataInventory::GetInstance().Reset();
    StubStepTraceDeviceInfo();
    const std::string profPath = File::PathJoin({BASE_PATH, "PROF_inventory_hit"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE});
    const std::string sqlitePath = File::PathJoin({devicePath, SQLITE});
    ASSERT_TRUE(CreateStepTraceProf(profPath));

    // 1) 中间库回退路径基线
    StepTraceProcessor dbProcessor(profPath);
    DataInventory& dbInventory = DataInventory::GetInstance();
    dbInventory.Reset();
    ASSERT_TRUE(dbProcessor.Run(PROCESSOR_NAME_STEP_TRACE));
    const auto dbReduce = dbInventory.GetPtr<std::vector<AllReduceData>>();
    const auto dbNext = dbInventory.GetPtr<std::vector<GetNextData>>();
    const auto dbTrace = dbInventory.GetPtr<std::vector<TrainTraceData>>();
    ASSERT_NE(nullptr, dbReduce);
    ASSERT_NE(nullptr, dbNext);
    ASSERT_NE(nullptr, dbTrace);
    // 先硬断言条数，避免两条路径都为空时逐字段比较形同虚设
    ASSERT_EQ(reduce.size(), dbReduce->size());
    ASSERT_EQ(next.size(), dbNext->size());
    ASSERT_EQ(trace.size(), dbTrace->size());

    // 2) 数据中心命中路径：第二轮前删掉 sqlite 目录，证明该路径完全不依赖中间库
    ASSERT_TRUE(File::RemoveDir(sqlitePath, 0));
    ASSERT_FALSE(File::Exist(File::PathJoin({sqlitePath, DB_NAME})));
    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    ASSERT_EQ(static_cast<uint16_t>(0), deviceId);
    // 三张表的数据分别注入，servedIds 也是各自独立的
    auto reduceSamples = std::make_shared<std::vector<TraceAllReduceRow>>(ToAllReduceSamples(reduce));
    auto nextSamples = std::make_shared<std::vector<TraceGetNextRow>>(ToGetNextSamples(next));
    auto traceSamples = std::make_shared<std::vector<TraceTrainingRow>>(ToTrainingSamples(trace));
    DataInventory& dcInventory = DataInventory::GetInstance();
    dcInventory.Reset();
    ASSERT_TRUE(dcInventory.Inject(std::move(reduceSamples), deviceId));
    ASSERT_TRUE(dcInventory.Inject(std::move(nextSamples), deviceId));
    ASSERT_TRUE(dcInventory.Inject(std::move(traceSamples), deviceId));

    StepTraceProcessor dcProcessor(profPath);
    ASSERT_TRUE(dcProcessor.Run(PROCESSOR_NAME_STEP_TRACE));
    const auto dcReduce = dcInventory.GetPtr<std::vector<AllReduceData>>();
    const auto dcNext = dcInventory.GetPtr<std::vector<GetNextData>>();
    const auto dcTrace = dcInventory.GetPtr<std::vector<TrainTraceData>>();
    ASSERT_NE(nullptr, dcReduce);
    ASSERT_NE(nullptr, dcNext);
    ASSERT_NE(nullptr, dcTrace);

    ASSERT_EQ(dbReduce->size(), dcReduce->size());
    for (std::size_t i = 0; i < dbReduce->size(); ++i)
    {
        EXPECT_EQ(dbReduce->at(i).timestamp, dcReduce->at(i).timestamp);
        EXPECT_EQ(dbReduce->at(i).deviceId, dcReduce->at(i).deviceId);
        EXPECT_EQ(dbReduce->at(i).modelId, dcReduce->at(i).modelId);
        EXPECT_EQ(dbReduce->at(i).indexId, dcReduce->at(i).indexId);
        EXPECT_EQ(dbReduce->at(i).iterEnd, dcReduce->at(i).iterEnd);
        EXPECT_EQ(dbReduce->at(i).end, dcReduce->at(i).end);
    }

    ASSERT_EQ(dbNext->size(), dcNext->size());
    for (std::size_t i = 0; i < dbNext->size(); ++i)
    {
        EXPECT_EQ(dbNext->at(i).timestamp, dcNext->at(i).timestamp);
        EXPECT_EQ(dbNext->at(i).deviceId, dcNext->at(i).deviceId);
        EXPECT_EQ(dbNext->at(i).modelId, dcNext->at(i).modelId);
        EXPECT_EQ(dbNext->at(i).indexId, dcNext->at(i).indexId);
        EXPECT_EQ(dbNext->at(i).end, dcNext->at(i).end);
    }

    ASSERT_EQ(dbTrace->size(), dcTrace->size());
    for (std::size_t i = 0; i < dbTrace->size(); ++i)
    {
        EXPECT_EQ(dbTrace->at(i).timestamp, dcTrace->at(i).timestamp);
        EXPECT_EQ(dbTrace->at(i).deviceId, dcTrace->at(i).deviceId);
        EXPECT_EQ(dbTrace->at(i).modelId, dcTrace->at(i).modelId);
        EXPECT_EQ(dbTrace->at(i).indexId, dcTrace->at(i).indexId);
        EXPECT_EQ(dbTrace->at(i).fpStart, dcTrace->at(i).fpStart);
        EXPECT_EQ(dbTrace->at(i).bpEnd, dcTrace->at(i).bpEnd);
        EXPECT_EQ(dbTrace->at(i).iterEnd, dcTrace->at(i).iterEnd);
        EXPECT_EQ(dbTrace->at(i).iterTime, dcTrace->at(i).iterTime);
        EXPECT_EQ(dbTrace->at(i).fpBpTime, dcTrace->at(i).fpBpTime);
        EXPECT_EQ(dbTrace->at(i).gradRefreshBound, dcTrace->at(i).gradRefreshBound);
        EXPECT_EQ(dbTrace->at(i).dataAugBound, dcTrace->at(i).dataAugBound);
    }
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}

// P1：注入命中后即使中间库文件不存在，Run 仍应成功且三份输出都非空（证明没有依赖 DB）
TEST_F(StepTraceProcessorUTest, InventoryHitOmitsDbRead)
{
    DataInventory::GetInstance().Reset();
    StubStepTraceDeviceInfo();
    const std::string profPath = File::PathJoin({BASE_PATH, "PROF_inventory_hit_no_db"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    // 故意不建 sqlite/trace.db
    ASSERT_FALSE(File::Exist(File::PathJoin({devicePath, SQLITE, DB_NAME})));

    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    auto reduceSamples = std::make_shared<std::vector<TraceAllReduceRow>>(ToAllReduceSamples(reduce));
    auto nextSamples = std::make_shared<std::vector<TraceGetNextRow>>(ToGetNextSamples(next));
    auto traceSamples = std::make_shared<std::vector<TraceTrainingRow>>(ToTrainingSamples(trace));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(inventory.Inject(std::move(reduceSamples), deviceId));
    ASSERT_TRUE(inventory.Inject(std::move(nextSamples), deviceId));
    ASSERT_TRUE(inventory.Inject(std::move(traceSamples), deviceId));

    StepTraceProcessor processor(profPath);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_STEP_TRACE));
    const auto resReduce = inventory.GetPtr<std::vector<AllReduceData>>();
    const auto resNext = inventory.GetPtr<std::vector<GetNextData>>();
    const auto resTrace = inventory.GetPtr<std::vector<TrainTraceData>>();
    ASSERT_NE(nullptr, resReduce);
    ASSERT_NE(nullptr, resNext);
    ASSERT_NE(nullptr, resTrace);
    EXPECT_EQ(reduce.size(), resReduce->size());
    EXPECT_EQ(next.size(), resNext->size());
    EXPECT_EQ(trace.size(), resTrace->size());
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}
