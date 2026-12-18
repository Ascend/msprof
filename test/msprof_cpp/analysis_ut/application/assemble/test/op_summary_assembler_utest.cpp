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

#include <iostream>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/application/summary/op_summary_assembler.h"
#include "analysis/csrc/application/summary/summary_constant.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/ascend_task_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/associated_task_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/communication_info_data.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"

using namespace Analysis::Utils;
using namespace Analysis::Domain;
using namespace Analysis::Application;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Common;

namespace
{
const int DEPTH = 0;
const std::string BASE_PATH = "./op_summary_test";
const std::string PROF_PATH = File::PathJoin(std::vector<std::string>{BASE_PATH, "PROF_0"});
const std::string RESULT_PATH = File::PathJoin(std::vector<std::string>{PROF_PATH, Analysis::Common::OUTPUT_PATH});
}  // namespace

class OpSummaryAssemblerUTest : public testing::Test
{
    virtual void TearDown()
    {
        EXPECT_TRUE(File::RemoveDir(BASE_PATH, DEPTH));
        GlobalMockObject::verify();
    }
    virtual void SetUp()
    {
        DataInventory::GetInstance().Reset();

        if (File::Check(BASE_PATH))
        {
            File::RemoveDir(BASE_PATH, DEPTH);
        }
        EXPECT_TRUE(File::CreateDir(BASE_PATH));
        EXPECT_TRUE(File::CreateDir(PROF_PATH));
        EXPECT_TRUE(File::CreateDir(RESULT_PATH));
    }
};

static std::vector<AscendTaskData> GenerateTaskData()
{
    std::vector<AscendTaskData> res;
    AscendTaskData data;
    data.deviceId = 0;                     // device id 0
    data.indexId = -1;                     // index_id -1
    data.streamId = 1;                     // streamId 1
    data.taskId = 10;                      // taskId 10
    data.contextId = 1;                    // contextId 1
    data.batchId = 1;                      // batchId 1
    data.connectionId = 2345;              // connectionId 2345
    data.timestamp = 1717575960208020758;  // start 1717575960208020758
    data.end = 1717575960208171758;        // end 1717575960208171758
    data.duration = 151000.0;              // dur 151000.0
    data.hostType = "KERNEL_AICORE";
    data.deviceType = "AI_CORE";
    res.push_back(data);                   // 有taskInfo
    data.timestamp = 1717575960208040758;  // start 1717575960208040758
    data.end = 1717575960208050758;        // start 1717575960208050758
    res.push_back(data);                   // 无taskInfo
    data.deviceId = 0;                     // device id 0
    data.indexId = -1;                     // index_id -1
    data.streamId = 1;                     // streamId 1
    data.taskId = 12;                      // taskId 12
    data.contextId = UINT32_MAX;           // contextId UINT32_MAX
    data.batchId = 1;                      // batchId 1
    data.connectionId = 2500;              // connectionId 2500
    data.timestamp = 1717575960208070758;  // start 1717575960208070758
    data.end = 1717575960208085758;        // end 1717575960208085758
    data.duration = 15000.0;               // dur 15000.0
    res.push_back(data);                   // 有taskInfo
    data.deviceId = 0;                     // device id 0
    data.indexId = -1;                     // index_id -1
    data.streamId = 1;                     // streamId 1
    data.taskId = 13;                      // taskId 13
    data.contextId = UINT32_MAX;           // contextId UINT32_MAX
    data.batchId = 1;                      // batchId 1
    data.connectionId = 2550;              // connectionId 2550
    data.timestamp = 1717575960208090758;  // start 1717575960208090758
    data.end = 1717575960208090758;        // end 1717575960208090758
    data.duration = 0.0;                   // dur 0.0
    res.push_back(data);                   // 有taskInfo
    return res;
}

static std::vector<TaskInfoData> GenerateTaskInfoData()
{
    std::vector<TaskInfoData> res;
    TaskInfoData data;
    data.deviceId = 0;   // deviceId 0
    data.streamId = 1;   // streamId 1
    data.taskId = 10;    // taskId 10
    data.contextId = 1;  // contextId 1
    data.batchId = 1;    // batchId 1
    data.opName = "MatMulV3";
    res.push_back(data);
    data.deviceId = 0;            // deviceId 0
    data.streamId = 1;            // streamId 1
    data.taskId = 12;             // taskId 12
    data.contextId = UINT32_MAX;  // contextId UINT32_MAX
    data.batchId = 1;             // batchId 1
    data.opName = "MatMulV3_1";
    res.push_back(data);
    data.deviceId = 0;            // deviceId 0
    data.streamId = 1;            // streamId 1
    data.taskId = 13;             // taskId 13
    data.contextId = UINT32_MAX;  // contextId UINT32_MAX
    data.batchId = 1;             // batchId 1
    data.opName = "MatMulV3_2";
    res.push_back(data);
    return res;
}

static std::vector<CommunicationOpData> GenerateOpData()
{
    std::vector<CommunicationOpData> res;
    CommunicationOpData data;
    data.deviceId = 0;  // deviceId 0
    data.modelId = UINT32_MAX;
    data.opName = "hcom_broadcast__515_1_1";
    data.opType = NA;
    data.timestamp = 1717575960208030858;  // start 1717575960208030858
    data.end = 1717575960208031858;        // end 1717575960208031858
    res.push_back(data);
    return res;
}

static AssociatedTaskCollection generateAssociatedTaskData()
{
    std::shared_ptr<std::vector<TaskInfoData>> taskInfoData;
    std::shared_ptr<std::vector<AscendTaskData>> ascendTaskData;
    MAKE_SHARED_NO_OPERATION(taskInfoData, std::vector<TaskInfoData>, GenerateTaskInfoData());
    MAKE_SHARED_NO_OPERATION(ascendTaskData, std::vector<AscendTaskData>, GenerateTaskData());

    AssociatedTaskCollection associatedTasks;
    associatedTasks.taskInfoData = taskInfoData;
    associatedTasks.ascendTaskData = ascendTaskData;
    associatedTasks.records = {{&associatedTasks.taskInfoData->at(0), &associatedTasks.ascendTaskData->at(0), true},
                               {&associatedTasks.taskInfoData->at(0), &associatedTasks.ascendTaskData->at(1), true},
                               {&associatedTasks.taskInfoData->at(1), &associatedTasks.ascendTaskData->at(2), true},
                               {&associatedTasks.taskInfoData->at(2), &associatedTasks.ascendTaskData->at(3), true},
                               {&associatedTasks.taskInfoData->at(0), &associatedTasks.ascendTaskData->at(0), false}};
    return associatedTasks;
}

static MetricSummary GenerateMetricSummary()
{
    MetricSummary summary;
    std::map<TaskId, std::vector<std::vector<std::string>>> data;
    std::vector<std::string> row{"140.106", "5043798", "33.09", "0.236",    "7.419", "0.053", "81.861",
                                 "0.584",   "83.023",  "0.593", "17.645",   "0.126", "0.006", "0.0",
                                 "0",       "0.0",     "0.0",   "0.0",      "0.0",   "0.0",   "0.0",
                                 "0.0",     "0.0",     "0.0",   "14010.535"};
    data[{1, 1, 10, 1, 0}].emplace_back(row);
    row = {"140.106", "5043798", "33.09", "0.236", "7.419", "0.053", "81.861", "0.584", "83.023",
           "0.593",   "17.645",  "0.126", "0.006", "0.0",   "0",     "0.0",    "0.0",   "0.0",
           "0.0",     "0.0",     "0.0",   "0.0",   "0.0",   "0.0",   "N/A"};
    data[{1, 1, 12, UINT32_MAX, 0}].emplace_back(row);
    row = {"140.106", "5043798", "33.09", "0.236", "7.419", "0.053", "81.861",   "0.584", "83.023",
           "0.593",   "17.645",  "0.126", "0.006", "0.0",   "0",     "0.0",      "0.0",   "0.0",
           "0.0",     "0.0",     "0.0",   "0.0",   "0.0",   "0.0",   "14010.535"};
    data[{1, 1, 13, UINT32_MAX, 0}].emplace_back(row);
    summary.data = data;
    summary.labels = {"aicore_time(us)",      "aic_total_cycles",    "aic_mac_time(us)",     "aic_mac_ratio",
                      "aic_scalar_time(us)",  "aic_scalar_ratio",    "aic_mte1_time(us)",    "aic_mte1_ratio",
                      "aic_mte2_time(us)",    "aic_mte2_ratio",      "aic_fixpipe_time(us)", "aic_fixpipe_ratio",
                      "aic_icache_miss_rate", "aiv_time(us)",        "aiv_total_cycles",     "aiv_vec_time(us)",
                      "aiv_vec_ratio",        "aiv_scalar_time(us)", "aiv_scalar_ratio",     "aiv_mte2_time(us)",
                      "aiv_mte2_ratio",       "aiv_mte3_time(us)",   "aiv_mte3_ratio",       "aiv_icache_miss_rate",
                      "cube_utilization(%)"};
    return summary;
}

TEST_F(OpSummaryAssemblerUTest, ShouldReturnTrueWhenDataNotExist)
{
    OpSummaryAssembler assembler(PROCESSOR_OP_SUMMARY, PROF_PATH);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(assembler.Run());
    auto files = File::GetOriginData(RESULT_PATH, {"op_summary"}, {});
    EXPECT_EQ(0ul, files.size());
}

// 非Stars芯片HCCL+Task（L0，L1一样）
TEST_F(OpSummaryAssemblerUTest, ShouldReturnTrueWhenTaskAndHcclExistWithNoStars)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    std::shared_ptr<AssociatedTaskCollection> associatedTasksPtr;
    std::shared_ptr<std::vector<CommunicationOpData>> opDataS;
    auto associatedTasks = generateAssociatedTaskData();
    auto opData = GenerateOpData();
    MAKE_SHARED_NO_OPERATION(associatedTasksPtr, AssociatedTaskCollection, associatedTasks);
    MAKE_SHARED_NO_OPERATION(opDataS, std::vector<CommunicationOpData>, opData);
    dataInventory.Inject(std::move(associatedTasksPtr));
    dataInventory.Inject(std::move(opDataS));
    OpSummaryAssembler assembler(PROCESSOR_OP_SUMMARY, PROF_PATH);
    EXPECT_TRUE(assembler.Run());
    auto files = File::GetOriginData(RESULT_PATH, {"op_summary"}, {});
    EXPECT_EQ(1ul, files.size());
    FileReader reader(files.back());
    std::vector<std::string> res;
    EXPECT_EQ(Analysis::ANALYSIS_OK, reader.ReadText(res));
    EXPECT_EQ(6ul, res.size());
    std::string expectHeader{
        "Device_id,Model ID,Task ID,Stream ID,Op Name,OP Type,OP State,Task Type,"
        "Task Start Time(us),Task Duration(us),Task Wait Time(us),Block Num,HF32 Eligible,"
        "Input Shapes,Input Data Types,Input Formats,Output Shapes,Output Data Types,"
        "Output Formats"};
    EXPECT_EQ(expectHeader, res[0]);
}

// Stars芯片HCCL（L0,L1一样）
TEST_F(OpSummaryAssemblerUTest, ShouldReturnTrueWhenOnlyHcclWithStars)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    std::shared_ptr<std::vector<CommunicationOpData>> opDataS;
    auto opData = GenerateOpData();
    MAKE_SHARED_NO_OPERATION(opDataS, std::vector<CommunicationOpData>, opData);
    dataInventory.Inject(std::move(opDataS));
    OpSummaryAssembler assembler(PROCESSOR_OP_SUMMARY, PROF_PATH);
    MOCKER_CPP(&Context::IsStarsChip).stubs().will(returnValue(true));
    EXPECT_TRUE(assembler.Run());
    auto files = File::GetOriginData(RESULT_PATH, {"op_summary"}, {});
    EXPECT_EQ(1ul, files.size());
    FileReader reader(files.back());
    std::vector<std::string> res;
    EXPECT_EQ(Analysis::ANALYSIS_OK, reader.ReadText(res));
    EXPECT_EQ(2ul, res.size());
    std::string expectHeader{
        "Device_id,Model ID,Task ID,Stream ID,Op Name,OP Type,OP State,Task Type,"
        "Task Start Time(us),Task Duration(us),Task Wait Time(us),Context ID"};
    EXPECT_EQ(expectHeader, res[0]);
}

// Stars芯片HCCL+Task+Pmu（最长的表头）
TEST_F(OpSummaryAssemblerUTest, ShouldReturnTrueWhenTaskAndHcclAndPmuExistWithStars)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    std::shared_ptr<AssociatedTaskCollection> associatedTasksPtr;
    std::shared_ptr<std::vector<CommunicationOpData>> opDataS;
    std::shared_ptr<MetricSummary> metricDataS;
    auto associatedTasks = generateAssociatedTaskData();
    auto opData = GenerateOpData();
    auto metricSummary = GenerateMetricSummary();
    MAKE_SHARED_NO_OPERATION(associatedTasksPtr, AssociatedTaskCollection, associatedTasks);
    MAKE_SHARED_NO_OPERATION(opDataS, std::vector<CommunicationOpData>, opData);
    MAKE_SHARED_NO_OPERATION(metricDataS, MetricSummary, metricSummary);
    dataInventory.Inject(std::move(associatedTasksPtr));
    dataInventory.Inject(std::move(opDataS));
    dataInventory.Inject(std::move(metricDataS));
    OpSummaryAssembler assembler(PROCESSOR_OP_SUMMARY, PROF_PATH);
    nlohmann::json record = {
        {"DeviceInfo", {{{"hwts_frequency", "1800"}, {"aic_frequency", "1800"}, {"ai_core_num", 20}}}},
        {"platform_version", "5"},
    };
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    EXPECT_TRUE(assembler.Run());
    auto files = File::GetOriginData(RESULT_PATH, {"op_summary"}, {});
    EXPECT_EQ(1ul, files.size());
    FileReader reader(files.back());
    std::vector<std::string> res;
    EXPECT_EQ(Analysis::ANALYSIS_OK, reader.ReadText(res));
    EXPECT_EQ(6ul, res.size());
    std::string expectHeader{
        "Device_id,Model ID,Task ID,Stream ID,Op Name,OP Type,OP State,Task Type,"
        "Task Start Time(us),Task Duration(us),Task Wait Time(us),Block Num,Mix Block Num,"
        "HF32 Eligible,Input Shapes,Input Data Types,Input Formats,Output Shapes,"
        "Output Data Types,Output Formats,Context ID,aicore_time(us),aic_total_cycles,"
        "aic_mac_time(us),aic_mac_ratio,aic_scalar_time(us),aic_scalar_ratio,aic_mte1_time(us),"
        "aic_mte1_ratio,aic_mte2_time(us),aic_mte2_ratio,aic_fixpipe_time(us),aic_fixpipe_ratio,"
        "aic_icache_miss_rate,aiv_time(us),aiv_total_cycles,aiv_vec_time(us),aiv_vec_ratio,"
        "aiv_scalar_time(us),aiv_scalar_ratio,aiv_mte2_time(us),aiv_mte2_ratio,aiv_mte3_time(us),"
        "aiv_mte3_ratio,aiv_icache_miss_rate,cube_utilization(%)"};
    EXPECT_EQ(expectHeader, res[0]);  // 0 表头
    std::string expectRowOne{
        "0,4294967295,10,1,MatMulV3,,,,1717575960208020.758\t,151.000,0,4294967295"
        ",4294967295,,,,,,,,1,140.106,5043798,33.09,0.236,7.419,0.053,81.861,0.584,83.023,0.593,"
        "17.645,0.126,0.006,0.0,0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,92.785"};
    EXPECT_EQ(expectRowOne, res[1]);  // 1 首条数据 MatMulV3 正常的算子

    expectRowOne =
        "0,4294967295,12,1,MatMulV3_1,,,,1717575960208070.758\t,15.000,20.000000"
        ",4294967295,4294967295,,,,,,,,N/A,140.106,5043798,33.09,0.236,7.419,0.053,81.861,0.584,"
        "83.023,0.593,17.645,0.126,0.006,0.0,0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,N/A";
    EXPECT_EQ(expectRowOne, res[4]);  // 4  第四条数据 MatMulV3_1 cube_utilization 为NA

    expectRowOne =
        "0,4294967295,13,1,MatMulV3_2,,,,1717575960208090.758\t,0.000,5.000000,4294967295,"
        "4294967295,,,,,,,,N/A,140.106,5043798,33.09,0.236,7.419,0.053,81.861,0.584,83.023,"
        "0.593,17.645,0.126,0.006,0.0,0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0";
    EXPECT_EQ(expectRowOne, res[5]);  // 5 第五条数据MatMulV3_2 task_dur 为0
}

// Device 10 is entered first and its timestamp is the smallest. Within device 2 the
// 1000.000us row is entered before 999.000us. Sort is numeric device id, then timestamp.
TEST_F(OpSummaryAssemblerUTest, ShouldSortByDeviceIdThenNumericTimestamp)
{
    std::shared_ptr<std::vector<TaskInfoData>> taskInfoData;
    std::shared_ptr<std::vector<AscendTaskData>> ascendTaskData;
    MAKE_SHARED_NO_OPERATION(taskInfoData, std::vector<TaskInfoData>);
    MAKE_SHARED_NO_OPERATION(ascendTaskData, std::vector<AscendTaskData>);
    auto add = [&](uint16_t deviceId, uint32_t taskId, uint64_t timestamp, const std::string &opName)
    {
        TaskInfoData info;
        info.deviceId = deviceId;
        info.streamId = 1;
        info.taskId = taskId;
        info.contextId = 1;
        info.batchId = 1;
        info.opName = opName;
        taskInfoData->push_back(info);
        AscendTaskData task;
        task.deviceId = deviceId;
        task.streamId = 1;
        task.taskId = taskId;
        task.contextId = 1;
        task.batchId = 1;
        task.timestamp = timestamp;
        task.end = timestamp + 1000;
        task.duration = 1000.0;
        ascendTaskData->push_back(task);
    };
    add(10, 10, 500000, "Dev10");
    add(2, 20, 1000000, "Dev2Wide");
    add(2, 21, 999000, "Dev2Narrow");

    AssociatedTaskCollection associatedTasks;
    associatedTasks.taskInfoData = taskInfoData;
    associatedTasks.ascendTaskData = ascendTaskData;
    for (size_t i = 0; i < ascendTaskData->size(); ++i)
    {
        associatedTasks.records.push_back(AssociatedTaskData(&(*taskInfoData)[i], &(*ascendTaskData)[i], true));
    }
    std::shared_ptr<AssociatedTaskCollection> associatedTasksPtr;
    MAKE_SHARED_NO_OPERATION(associatedTasksPtr, AssociatedTaskCollection, associatedTasks);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    dataInventory.Inject(std::move(associatedTasksPtr));
    OpSummaryAssembler assembler(PROCESSOR_OP_SUMMARY, PROF_PATH);
    EXPECT_TRUE(assembler.Run());
    auto files = File::GetOriginData(RESULT_PATH, {"op_summary"}, {});
    ASSERT_EQ(1ul, files.size());
    FileReader reader(files.back());
    std::vector<std::string> res;
    ASSERT_EQ(Analysis::ANALYSIS_OK, reader.ReadText(res));
    ASSERT_EQ(4ul, res.size());
    const std::string expectHeader{
        "Device_id,Model ID,Task ID,Stream ID,Op Name,OP Type,OP State,Task Type,"
        "Task Start Time(us),Task Duration(us),Task Wait Time(us),Block Num,HF32 Eligible,"
        "Input Shapes,Input Data Types,Input Formats,Output Shapes,Output Data Types,"
        "Output Formats"};
    EXPECT_EQ(expectHeader, res[0]);
    const auto deviceId = [](const std::string &line) { return line.substr(0, line.find(',')); };
    EXPECT_EQ("2", deviceId(res[1]));
    EXPECT_NE(res[1].find("Dev2Narrow"), std::string::npos);
    EXPECT_NE(res[1].find("999.000\t"), std::string::npos);
    EXPECT_EQ("2", deviceId(res[2]));
    EXPECT_NE(res[2].find("Dev2Wide"), std::string::npos);
    EXPECT_NE(res[2].find("1000.000\t"), std::string::npos);
    EXPECT_EQ("10", deviceId(res[3]));
    EXPECT_NE(res[3].find("Dev10"), std::string::npos);
    EXPECT_NE(res[3].find("500.000\t"), std::string::npos);
}
