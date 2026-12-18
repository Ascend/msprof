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
#include "analysis/csrc/domain/data_process/ai_task/metric_processor.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/metric_summary.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"

using namespace Analysis::Application;
using namespace Analysis::Utils;
using namespace Analysis::Domain;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Common;
using namespace Analysis;

const std::string METRIC_DIR = "./metric";
const std::string METRIC_SUMMARY_DB = "metric_summary.db";
const std::string PROF_PATH_A1 = File::PathJoin({METRIC_DIR, "PROF_PLATFORM_1"});
const std::string PROF_PATH_A2 = File::PathJoin({METRIC_DIR, "PROF_PLATFORM_5"});
const std::string TASK_BASED = "task-based";
const std::string SAMPLE_BASED = "sample-based";

using TempTaskFormatA1 = std::vector<std::tuple<double, double, double, double, double, double, double, double, double,
                                                double, uint32_t, uint32_t, double, double, uint32_t>>;

using TempTaskFormat = std::vector<std::tuple<double, double, double, double, double, double, double, double, double,
                                              double, double, uint32_t, uint32_t, uint32_t, double, double, uint32_t>>;

// end_time 低于 startClockMonotonicRaw(36470610791630) 的行是 warmup，取数后应被丢掉。
// 保留行的 end_time 高于该阈值，GetLocalTime 之后结束时间不早于采集开始。
const TempTaskFormatA1 TASK_DATA_A1 = {
    {1.0, 1, 1, 0.1, 1, 0.1, 1, 0.1, 1, 0.1, 1, 1, 1, 1, 0},
    {318.36, 14135332, 160, 0.5025757004648825, 180, 0.5653976630229928, 200, 0.6282196255811032, 300,
     0.9423294383716547, 20, 68, 36470610791630.0, 36470610891630.0, 0},
    {327.19, 14527061, 160, 0.489012500382041, 180, 0.5501390629297961, 200, 0.6112656254775513, 300,
     0.9168984382163269, 21, 68, 36470610791630.0, 36470610991630.0, 0},
    {313.94, 13939056, 160, 0.5096515257692553, 180, 0.5733579664904122, 200, 0.6370644072115691, 300,
     0.9555966108173536, 22, 68, 36470610791630.0, 36470611091630.0, 0},
    {315.17, 13993558, 160, 0.5076625313322969, 180, 0.571120347748834, 200, 0.6345781641653711, 300,
     0.9518672462480566, 23, 68, 36470610791630.0, 36470611191630.0, 0},
};

// 非stars的表头 当前C化代码不适用,仅用于检验memoryBound
const TableColumns TASK_METRIC_SUMMARY_A1 = {
    {"total_time", SQL_NUMERIC_TYPE}, {"total_cycles", SQL_NUMERIC_TYPE}, {"mac_time", SQL_NUMERIC_TYPE},
    {"mac_ratio", SQL_NUMERIC_TYPE},  {"vec_time", SQL_NUMERIC_TYPE},     {"vec_ratio", SQL_NUMERIC_TYPE},
    {"mte2_time", SQL_NUMERIC_TYPE},  {"mte2_ratio", SQL_NUMERIC_TYPE},   {"mte3_time", SQL_NUMERIC_TYPE},
    {"mte3_ratio", SQL_NUMERIC_TYPE}, {"task_id", SQL_INTEGER_TYPE},      {"stream_id", SQL_INTEGER_TYPE},
    {"start_time", SQL_NUMERIC_TYPE}, {"end_time", SQL_NUMERIC_TYPE},     {"batch_id", SQL_INTEGER_TYPE},
};

const TempTaskFormat TASK_DATA_A2 = {
    {1, 1, 1, 0.1, 1, 0.1, 1, 1, 0.1, 0.1, 0, 1, 1, 1, 1, 1, 0},
    {318.36, 14135332, 197.9849315375118, 0.62189009780598, 160, 0.5025757004648825, 75.1, 6668981, 0.87503179271316,
     0.01165155516263, 0, 22, 68, 2344, 36470610791630.0, 36470610891630.0, 0},
    {327.19, 14527061, 197.98020025179216, 0.60509245469541, 160, 0.489012500382041, 76.41, 6785309, 0.87503201991243,
     0.01145179976328, 0, 22, 68, 2356, 36470610791630.0, 36470610991630.0, 0},
    {313.94, 13939056, 197.98647121440646, 0.63065066960058, 160, 0.5096515257692553, 61.91, 5497563, 0.8750522076782,
     0.01413426276334, 0, 22, 68, 2357, 36470610791630.0, 36470611091630.0, 0},
    {315.17, 13993558, 197.98357473417414, 0.62818026694855, 160, 0.5076625313322969, 61.88, 5495101, 0.87502004421757,
     0.01414059541399, 0, 22, 68, 2358, 36470610791630.0, 36470611191630.0, 0},
};

const TableColumns TASK_METRIC_SUMMARY_A2 = {
    {"aic_total_time", SQL_NUMERIC_TYPE},
    {"aic_total_cycles", SQL_NUMERIC_TYPE},
    {"aic_mac_time", SQL_NUMERIC_TYPE},
    {"aic_mac_ratio_extra", SQL_NUMERIC_TYPE},
    {"aic_mte1_time", SQL_NUMERIC_TYPE},
    {"aic_mte1_ratio", SQL_NUMERIC_TYPE},
    {"aiv_total_time", SQL_NUMERIC_TYPE},
    {"aiv_total_cycles", SQL_NUMERIC_TYPE},
    {"aiv_vec_time", SQL_NUMERIC_TYPE},
    {"aiv_vec_ratio", SQL_NUMERIC_TYPE},
    {"aiv_icache_miss_rate", SQL_NUMERIC_TYPE},
    {"task_id", SQL_INTEGER_TYPE},
    {"stream_id", SQL_INTEGER_TYPE},
    {"subtask_id", SQL_INTEGER_TYPE},
    {"start_time", SQL_NUMERIC_TYPE},
    {"end_time", SQL_NUMERIC_TYPE},
    {"batch_id", SQL_INTEGER_TYPE},
};

class MetricProcessorUTest : public testing::Test
{
   protected:
    static void SetUpTestCase()
    {
        EXPECT_TRUE(File::CreateDir(METRIC_DIR));
        EXPECT_TRUE(File::CreateDir(PROF_PATH_A1));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_A1, DEVICE_PREFIX + "0"})));
        EXPECT_TRUE(CreateMetricSummaryDBA1(File::PathJoin({PROF_PATH_A1, DEVICE_PREFIX + "0", SQLITE})));
        EXPECT_TRUE(File::CreateDir(PROF_PATH_A2));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_A2, DEVICE_PREFIX + "0"})));
        EXPECT_TRUE(CreateMetricSummaryDBA2(File::PathJoin({PROF_PATH_A2, DEVICE_PREFIX + "0", SQLITE})));
    }

    // 两张表的表结构不一样 没法复用create函数
    static bool CreateMetricSummaryDBA1(const std::string& sqlitePath)
    {
        EXPECT_TRUE(File::CreateDir(sqlitePath));
        std::shared_ptr<DBRunner> metricRunner;
        MAKE_SHARED_RETURN_VALUE(metricRunner, DBRunner, false, File::PathJoin({sqlitePath, "metric_summary.db"}));
        EXPECT_TRUE(metricRunner->CreateTable("MetricSummary", TASK_METRIC_SUMMARY_A1));
        EXPECT_TRUE(metricRunner->InsertData("MetricSummary", TASK_DATA_A1));
        return true;
    }

    static bool CreateMetricSummaryDBA2(const std::string& sqlitePath)
    {
        EXPECT_TRUE(File::CreateDir(sqlitePath));
        std::shared_ptr<DBRunner> metricRunner;
        MAKE_SHARED_RETURN_VALUE(metricRunner, DBRunner, false, File::PathJoin({sqlitePath, "metric_summary.db"}));
        EXPECT_TRUE(metricRunner->CreateTable("MetricSummary", TASK_METRIC_SUMMARY_A2));
        EXPECT_TRUE(metricRunner->InsertData("MetricSummary", TASK_DATA_A2));
        return true;
    }

    static void TearDownTestCase() { EXPECT_TRUE(File::RemoveDir(METRIC_DIR, 0)); }

    virtual void SetUp() {
        DataInventory::GetInstance().Reset();
}

    virtual void TearDown() { GlobalMockObject::verify(); }
};

TEST_F(MetricProcessorUTest, TestTaskRunShouldReturnTrueWhenRunA1SuccessToOnlyCheckMemoryBound)
{
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069323851824"},
        {"endCollectionTimeEnd", "1701069338041681"},
        {"startClockMonotonicRaw", "36470610791630"},
        {"DeviceInfo", {{{"aic_frequency", "1000"}}}},  // 未设置aicore num, cube usage 流程中会被置NA
        {"ai_core_profiling_mode", TASK_BASED},
        {"platform_version", "1"},
    };
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = MetricProcessor(PROF_PATH_A1);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_METRIC_SUMMARY));
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
    auto metricSummary = dataInventory.GetPtr<MetricSummary>();
    EXPECT_NE(metricSummary, nullptr);
    std::vector<std::string> headers;
    std::vector<std::string> expectedHeaders{"aicore_time(us)", "total_cycles", "mac_time(us)",  "mac_ratio",
                                             "vec_time(us)",    "vec_ratio",    "mte2_time(us)", "mte2_ratio",
                                             "mte3_time(us)",   "mte3_ratio",   "memory_bound",  "cube_utilization(%)"};
    headers.insert(headers.end(), metricSummary->labels.begin(), metricSummary->labels.end());
    EXPECT_EQ(expectedHeaders, headers);
    std::vector<std::vector<std::string>> metricData;
    std::vector<std::vector<std::string>> expectedMetricData{{"318.36", "14135332", "160.0", "0.503", "180.0", "0.565",
                                                              "200.0", "0.628", "300.0", "0.942", "1.111504", "N/A"},
                                                             {"327.19", "14527061", "160.0", "0.489", "180.0", "0.55",
                                                              "200.0", "0.611", "300.0", "0.917", "1.110909", "N/A"},
                                                             {"313.94", "13939056", "160.0", "0.51", "180.0", "0.573",
                                                              "200.0", "0.637", "300.0", "0.956", "1.111693", "N/A"},
                                                             {"315.17", "13993558", "160.0", "0.508", "180.0", "0.571",
                                                              "200.0", "0.635", "300.0", "0.952", "1.112084", "N/A"}};
    for (auto processedDatum : metricSummary->data)
    {
        for (auto lineData : processedDatum.second)
        {
            metricData.emplace_back(lineData);
        }
    }
    EXPECT_EQ(expectedMetricData, metricData);
}

TEST_F(MetricProcessorUTest, TestTaskRunShouldReturnTrueWhenRunA2Success)
{
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069323851824"},
        {"endCollectionTimeEnd", "1701069338041681"},
        {"startClockMonotonicRaw", "36470610791630"},
        {"DeviceInfo", {{{"aic_frequency", "1000"}, {"ai_core_num", 24}}}},
        {"ai_core_profiling_mode", TASK_BASED},
        {"platform_version", "5"},
    };
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = MetricProcessor(PROF_PATH_A2);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_METRIC_SUMMARY));
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
    auto metricSummary = dataInventory.GetPtr<MetricSummary>();
    EXPECT_NE(metricSummary, nullptr);
    std::vector<std::string> headers;
    std::vector<std::string> expectedHeaders{"aicore_time(us)", "aic_total_cycles",     "aic_mac_time(us)",
                                             "aic_mac_ratio",   "aic_mte1_time(us)",    "aic_mte1_ratio",
                                             "aiv_time(us)",    "aiv_total_cycles",     "aiv_vec_time(us)",
                                             "aiv_vec_ratio",   "aiv_icache_miss_rate", "cube_utilization(%)"};
    headers.insert(headers.end(), metricSummary->labels.begin(), metricSummary->labels.end());
    EXPECT_EQ(expectedHeaders, headers);
    std::vector<std::vector<std::string>> metricData;
    std::vector<std::vector<std::string>> expectedMetricData{
        {"318.36", "14135332", "197.985", "0.622", "160.0", "0.503", "75.1", "6668981", "0.875", "0.012", "0.0",
         "58897.216667"},
        {"327.19", "14527061", "197.98", "0.605", "160.0", "0.489", "76.41", "6785309", "0.875", "0.011", "0.0",
         "60529.420833"},
        {"313.94", "13939056", "197.986", "0.631", "160.0", "0.51", "61.91", "5497563", "0.875", "0.014", "0.0",
         "58079.400000"},
        {"315.17", "13993558", "197.984", "0.628", "160.0", "0.508", "61.88", "5495101", "0.875", "0.014", "0.0",
         "58306.491667"}};
    for (auto processedDatum : metricSummary->data)
    {
        for (auto lineData : processedDatum.second)
        {
            metricData.emplace_back(lineData);
        }
    }
    EXPECT_EQ(expectedMetricData, metricData);
}

TEST_F(MetricProcessorUTest, TestTaskRunShouldReturnTrueWhenSampleBased)
{
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069323851824"}, {"endCollectionTimeEnd", "1701069338041681"},
        {"startClockMonotonicRaw", "36470610791630"},     {"DeviceInfo", {{{"aic_frequency", "1000"}}}},
        {"ai_core_profiling_mode", SAMPLE_BASED},         {"platform_version", "5"},
    };
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = MetricProcessor(PROF_PATH_A2);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_METRIC_SUMMARY));
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
}

TEST_F(MetricProcessorUTest, TestTaskRunShouldReturnFALSEWhenGetMetricModeFailed)
{
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069323851824"}, {"endCollectionTimeEnd", "1701069338041681"},
        {"startClockMonotonicRaw", "36470610791630"},     {"DeviceInfo", {{{"aic_frequency", "1000"}}}},
        {"ai_core_profiling_mode", TASK_BASED},           {"platform_version", "5"},
    };
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    MOCKER_CPP(&Context::GetMetricMode).stubs().will(returnValue(false));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = MetricProcessor(PROF_PATH_A2);
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_METRIC_SUMMARY));

    MOCKER_CPP(&Context::GetMetricMode).reset();
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
}

TEST_F(MetricProcessorUTest, TestTaskRunShouldReturnFalseWhenCheckColumnsFailed)
{
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069323851824"}, {"endCollectionTimeEnd", "1701069338041681"},
        {"startClockMonotonicRaw", "36470610791630"},     {"DeviceInfo", {{{"aic_frequency", "1000"}}}},
        {"ai_core_profiling_mode", TASK_BASED},           {"platform_version", "5"},
    };
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));

    // GetAndCheckTableColumns false
    std::vector<std::string> emptyHeaders;
    MOCKER_CPP(&MetricProcessor::GetAndCheckTableColumns).stubs().will(returnValue(emptyHeaders));
    auto processor1 = MetricProcessor(PROF_PATH_A2);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_FALSE(processor1.Run(PROCESSOR_NAME_METRIC_SUMMARY));

    MOCKER_CPP(&MetricProcessor::GetAndCheckTableColumns).reset();
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
}

TEST_F(MetricProcessorUTest, TestTaskRunShouldReturnFalseWhenUpdateColumnsFailed)
{
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069323851824"}, {"endCollectionTimeEnd", "1701069338041681"},
        {"startClockMonotonicRaw", "36470610791630"},     {"DeviceInfo", {{{"aic_frequency", "1000"}}}},
        {"ai_core_profiling_mode", TASK_BASED},           {"platform_version", "5"},
    };
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));

    // ModifySummaryHeaders failed
    std::vector<std::string> emptyHeaders;
    MOCKER_CPP(&MetricProcessor::ModifySummaryHeaders).stubs().will(returnValue(emptyHeaders));
    auto processor1 = MetricProcessor(PROF_PATH_A2);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_FALSE(processor1.Run(PROCESSOR_NAME_METRIC_SUMMARY));

    MOCKER_CPP(&MetricProcessor::ModifySummaryHeaders).reset();
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
}

TEST_F(MetricProcessorUTest, TestTaskRunShouldReturnFalseWhenDeviceIDInvalid)
{
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069323851824"}, {"endCollectionTimeEnd", "1701069338041681"},
        {"startClockMonotonicRaw", "36470610791630"},     {"DeviceInfo", {{{"aic_frequency", "1000"}}}},
        {"ai_core_profiling_mode", TASK_BASED},           {"platform_version", "5"},
    };
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));

    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).stubs().will(returnValue(static_cast<uint16_t>(UINT16_MAX)));
    auto processor1 = MetricProcessor(PROF_PATH_A2);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_FALSE(processor1.Run(PROCESSOR_NAME_METRIC_SUMMARY));

    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).reset();
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
}
TEST_F(MetricProcessorUTest, TestTaskRunShouldReturnFalseWhenCheckPathAndTableNotExist)
{
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069323851824"}, {"endCollectionTimeEnd", "1701069338041681"},
        {"startClockMonotonicRaw", "36470610791630"},     {"DeviceInfo", {{{"aic_frequency", "1000"}}}},
        {"ai_core_profiling_mode", TASK_BASED},           {"platform_version", "5"},
    };
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));

    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&MetricProcessor::CheckPathAndTable).stubs().will(returnValue(1));

    auto processor1 = MetricProcessor(PROF_PATH_A2);
    EXPECT_TRUE(processor1.Run(PROCESSOR_NAME_METRIC_SUMMARY));

    MOCKER_CPP(&MetricProcessor::CheckPathAndTable).reset();
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
}

TEST_F(MetricProcessorUTest, TestTaskRunShouldReturnFalseWhenCheckPathAndTableFailed)
{
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069323851824"}, {"endCollectionTimeEnd", "1701069338041681"},
        {"startClockMonotonicRaw", "36470610791630"},     {"DeviceInfo", {{{"aic_frequency", "1000"}}}},
        {"ai_core_profiling_mode", TASK_BASED},           {"platform_version", "5"},
    };
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));

    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    const uint8_t CHECK_FAILED = 2;
    MOCKER_CPP(&MetricProcessor::CheckPathAndTable).stubs().will(returnValue(CHECK_FAILED));

    auto processor1 = MetricProcessor(PROF_PATH_A2);
    EXPECT_FALSE(processor1.Run(PROCESSOR_NAME_METRIC_SUMMARY));

    MOCKER_CPP(&MetricProcessor::CheckPathAndTable).reset();
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
}

TEST_F(MetricProcessorUTest, TestTaskRunShouldReturnTrueWhenNoMetricSummaryDB)
{
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069323851824"}, {"endCollectionTimeEnd", "1701069338041681"},
        {"startClockMonotonicRaw", "36470610791630"},     {"DeviceInfo", {{{"aic_frequency", "1000"}}}},
        {"ai_core_profiling_mode", TASK_BASED},           {"platform_version", "5"},
    };
    EXPECT_TRUE(File::RemoveDir(File::PathJoin({PROF_PATH_A2, DEVICE_PREFIX + "0"}), 0));

    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = MetricProcessor(PROF_PATH_A2);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_METRIC_SUMMARY));
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
}

const TableColumns MEMORY_ACCESS_METRIC_SUMMARY = {{"aicore_time", SQL_NUMERIC_TYPE},
                                                   {"aic_total_cycles", SQL_NUMERIC_TYPE},
                                                   {"aic_read_main_memory_datas", SQL_NUMERIC_TYPE},
                                                   {"aic_write_main_memory_datas", SQL_NUMERIC_TYPE},
                                                   {"aic_GM_to_L1_datas", SQL_NUMERIC_TYPE},
                                                   {"aic_L0C_to_L1_datas", SQL_NUMERIC_TYPE},
                                                   {"aic_L0C_to_GM_datas", SQL_NUMERIC_TYPE},
                                                   {"aic_GM_to_UB_datas", SQL_NUMERIC_TYPE},
                                                   {"aic_UB_to_GM_datas", SQL_NUMERIC_TYPE},
                                                   {"aiv_total_time", SQL_NUMERIC_TYPE},
                                                   {"aiv_total_cycles", SQL_NUMERIC_TYPE},
                                                   {"aiv_read_main_memory_datas", SQL_NUMERIC_TYPE},
                                                   {"aiv_write_main_memory_datas", SQL_NUMERIC_TYPE},
                                                   {"aiv_GM_to_L1_datas", SQL_NUMERIC_TYPE},
                                                   {"aiv_L0C_to_L1_datas", SQL_NUMERIC_TYPE},
                                                   {"aiv_L0C_to_GM_datas", SQL_NUMERIC_TYPE},
                                                   {"aiv_GM_to_UB_datas", SQL_NUMERIC_TYPE},
                                                   {"aiv_UB_to_GM_datas", SQL_NUMERIC_TYPE},
                                                   {"task_id", SQL_INTEGER_TYPE},
                                                   {"stream_id", SQL_INTEGER_TYPE},
                                                   {"subtask_id", SQL_INTEGER_TYPE},
                                                   {"start_time", SQL_NUMERIC_TYPE},
                                                   {"end_time", SQL_NUMERIC_TYPE},
                                                   {"batch_id", SQL_INTEGER_TYPE}};

using MS_TYPE = std::vector<
    std::tuple<double, double, double, double, double, double, double, double, double, double, double, double, double,
               double, double, double, double, double, uint32_t, uint32_t, uint32_t, double, double, uint16_t>>;

const MS_TYPE MS_DATA = {{9.9,
                          1,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0,
                          9,
                          9,
                          1,
                          1,
                          1,
                          0},
                         {3.515,
                          2812,
                          1.125,
                          0.125,
                          0.5,
                          0,
                          0.125,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0,
                          1,
                          2,
                          UINT32_MAX,
                          36470610791630.0,
                          36470610891630.0,
                          0},
                         {3.515,
                          2812,
                          1.125,
                          0.125,
                          0.5,
                          0,
                          0.125,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0,
                          2,
                          2,
                          UINT32_MAX,
                          36470610791630.0,
                          36470610991630.0,
                          0}};

TEST_F(MetricProcessorUTest, TestTaskRunShouldReturnTrueWhenRunMemoryAccessSuccess)
{
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069323851824"}, {"endCollectionTimeEnd", "1701069338041681"},
        {"startClockMonotonicRaw", "36470610791630"},     {"DeviceInfo", {{{"aic_frequency", "1000"}}}},
        {"ai_core_profiling_mode", TASK_BASED},           {"platform_version", "5"},
    };
    auto path = File::PathJoin({PROF_PATH_A2, DEVICE_PREFIX + "0", SQLITE});
    std::shared_ptr<DBRunner> metricRunner;
    MAKE_SHARED_NO_OPERATION(metricRunner, DBRunner, File::PathJoin({path, "metric_summary.db"}));
    if (File::Check(METRIC_DIR))
    {
        EXPECT_TRUE(File::RemoveDir(METRIC_DIR, 0));
    }
    EXPECT_TRUE(File::CreateDir(METRIC_DIR));
    EXPECT_TRUE(File::CreateDir(PROF_PATH_A2));
    EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_A2, DEVICE_PREFIX + "0"})));
    EXPECT_TRUE(File::CreateDir(path));
    EXPECT_TRUE(metricRunner->CreateTable("MetricSummary", MEMORY_ACCESS_METRIC_SUMMARY));
    EXPECT_TRUE(metricRunner->InsertData("MetricSummary", MS_DATA));
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = MetricProcessor(PROF_PATH_A2);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_METRIC_SUMMARY));
    auto metricSummary = dataInventory.GetPtr<MetricSummary>();
    ASSERT_NE(metricSummary, nullptr);
    size_t rowCount = 0;
    for (const auto &item : metricSummary->data)
    {
        rowCount += item.second.size();
    }
    EXPECT_EQ(2u, rowCount);
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
    MOCKER_CPP(&Context::IsChipV1).stubs().will(returnValue(true));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_METRIC_SUMMARY));
    MOCKER_CPP(&Context::IsChipV1).reset();
}

TEST_F(MetricProcessorUTest, TestRunShouldReturnFalseWhenConstructDBRunnerFailed)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = MetricProcessor(PROF_PATH_A2);
    MOCKER_CPP(&DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_METRIC_SUMMARY));
    MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();
}

TEST_F(MetricProcessorUTest, TestRemoveNeedlessColumnsShouldReturnEmptyWhenDataIsEmpty)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = MetricProcessor(PROF_PATH_A2);
    std::vector<TableColumn> tableColumns;
    ASSERT_EQ(processor.RemoveNeedlessColumns(tableColumns).size(), 0ul);
}

TEST_F(MetricProcessorUTest, TestFormatTaskBasedDataShouldReturnFalseWhenDataIsEmpty)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = MetricProcessor(PROF_PATH_A2);
    std::vector<std::vector<std::string>> oriData;
    std::map<TaskId, std::vector<std::vector<std::string>>> processedData;
    uint16_t deviceId;
    EXPECT_FALSE(processor.FormatTaskBasedData(oriData, processedData, deviceId));
}

TEST_F(MetricProcessorUTest, TestRunShouldReturnFalseWhenTaskBasedProcessByDeviceFailed)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = MetricProcessor(PROF_PATH_A2);
    MOCKER_CPP(&MetricProcessor::TaskBasedProcessByDevice).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_METRIC_SUMMARY));
    MOCKER_CPP(&MetricProcessor::TaskBasedProcessByDevice).reset();
}

TEST_F(MetricProcessorUTest, TestRunShouldReturnFalseWhenFormatTaskBasedDataFailed)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = MetricProcessor(PROF_PATH_A2);
    MOCKER_CPP(&MetricProcessor::FormatTaskBasedData).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_METRIC_SUMMARY));
    MOCKER_CPP(&MetricProcessor::FormatTaskBasedData).reset();
}

// 老生产者(create_metric_table，如 V1/V5 的 python 侧 aic pmu)建出的 MetricSummary 没有 end_time 列，
// 此时不能下推时间过滤，否则每一列查询都会失败并把整张表当失败处理
const std::string PROF_PATH_NO_END_TIME = File::PathJoin({METRIC_DIR, "PROF_PLATFORM_6_NO_END_TIME"});
const TableColumns NO_END_TIME_METRIC_SUMMARY = {{"total_time", SQL_NUMERIC_TYPE},
                                                 {"total_cycles", SQL_NUMERIC_TYPE},
                                                 {"task_id", SQL_INTEGER_TYPE},
                                                 {"stream_id", SQL_INTEGER_TYPE},
                                                 {"core_type", SQL_INTEGER_TYPE},
                                                 {"batch_id", SQL_INTEGER_TYPE}};
using NoEndTimeFormat = std::vector<std::tuple<double, double, uint32_t, uint32_t, uint32_t, uint32_t>>;
const NoEndTimeFormat NO_END_TIME_DATA = {{3.515, 2812, 1, 2, 0, 0}, {4.515, 3812, 3, 4, 0, 0}};

// 全部行都是 warmup(end_time 早于 startClockMonotonicRaw)时按"无数据"成功返回，而不是当失败
const std::string PROF_PATH_ALL_WARMUP = File::PathJoin({METRIC_DIR, "PROF_PLATFORM_6_ALL_WARMUP"});
const TableColumns WARMUP_ONLY_METRIC_SUMMARY = {{"aic_total_time", SQL_NUMERIC_TYPE},
                                                 {"aic_total_cycles", SQL_NUMERIC_TYPE},
                                                 {"task_id", SQL_INTEGER_TYPE},
                                                 {"stream_id", SQL_INTEGER_TYPE},
                                                 {"subtask_id", SQL_INTEGER_TYPE},
                                                 {"start_time", SQL_NUMERIC_TYPE},
                                                 {"end_time", SQL_NUMERIC_TYPE},
                                                 {"batch_id", SQL_INTEGER_TYPE}};
using WarmupOnlyFormat = std::vector<std::tuple<double, double, uint32_t, uint32_t, uint32_t, double, double, uint32_t>>;
const WarmupOnlyFormat ALL_WARMUP_DATA = {
    {1.0, 1, 1, 1, UINT32_MAX, 1, 1, 0},  // end_time(1) 远早于 startClockMonotonicRaw(36470610791630)
    {2.0, 2, 2, 2, UINT32_MAX, 2, 2, 0},
};

namespace
{
size_t CountMetricRows(const std::shared_ptr<const MetricSummary> &metricSummary)
{
    size_t rowCount = 0;
    for (const auto &item : metricSummary->data)
    {
        rowCount += item.second.size();
    }
    return rowCount;
}
}  // namespace

TEST_F(MetricProcessorUTest, TestTaskRunShouldReturnTrueWhenMetricSummaryHasNoEndTimeColumn)
{
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069323851824"},
        {"endCollectionTimeEnd", "1701069338041681"},
        {"startClockMonotonicRaw", "36470610791630"},
        {"DeviceInfo", {{{"aic_frequency", "1000"}, {"ai_core_num", 24}}}},
        {"ai_core_profiling_mode", TASK_BASED},
        {"platform_version", "15"},  // 非 chipV4：subtask_id 用 'N/A' 补齐，表里不需要该列
    };
    auto sqlitePath = File::PathJoin({PROF_PATH_NO_END_TIME, DEVICE_PREFIX + "0", SQLITE});
    // File::CreateDir 不递归建目录，需要逐级创建
    EXPECT_TRUE(File::CreateDir(PROF_PATH_NO_END_TIME));
    EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_NO_END_TIME, DEVICE_PREFIX + "0"})));
    EXPECT_TRUE(File::CreateDir(sqlitePath));
    std::shared_ptr<DBRunner> metricRunner;
    MAKE_SHARED_NO_OPERATION(metricRunner, DBRunner, File::PathJoin({sqlitePath, METRIC_SUMMARY_DB}));
    ASSERT_NE(metricRunner, nullptr);
    EXPECT_TRUE(metricRunner->CreateTable("MetricSummary", NO_END_TIME_METRIC_SUMMARY));
    EXPECT_TRUE(metricRunner->InsertData("MetricSummary", NO_END_TIME_DATA));
    // 先释放连接，避免后面清理目录时文件句柄仍被占用
    metricRunner.reset();

    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = MetricProcessor(PROF_PATH_NO_END_TIME);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_METRIC_SUMMARY));
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();

    auto metricSummary = dataInventory.GetPtr<MetricSummary>();
    ASSERT_NE(metricSummary, nullptr);
    // 没有 end_time 列时不做时间过滤，两行都要保留
    EXPECT_EQ(2u, CountMetricRows(metricSummary));
}

TEST_F(MetricProcessorUTest, TestTaskRunShouldReturnTrueWhenAllRowsAreWarmup)
{
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069323851824"},
        {"endCollectionTimeEnd", "1701069338041681"},
        {"startClockMonotonicRaw", "36470610791630"},
        {"DeviceInfo", {{{"aic_frequency", "1000"}, {"ai_core_num", 24}}}},
        {"ai_core_profiling_mode", TASK_BASED},
        {"platform_version", "15"},
    };
    auto sqlitePath = File::PathJoin({PROF_PATH_ALL_WARMUP, DEVICE_PREFIX + "0", SQLITE});
    // File::CreateDir 不递归建目录，需要逐级创建
    EXPECT_TRUE(File::CreateDir(PROF_PATH_ALL_WARMUP));
    EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_ALL_WARMUP, DEVICE_PREFIX + "0"})));
    EXPECT_TRUE(File::CreateDir(sqlitePath));
    std::shared_ptr<DBRunner> metricRunner;
    MAKE_SHARED_NO_OPERATION(metricRunner, DBRunner, File::PathJoin({sqlitePath, METRIC_SUMMARY_DB}));
    ASSERT_NE(metricRunner, nullptr);
    EXPECT_TRUE(metricRunner->CreateTable("MetricSummary", WARMUP_ONLY_METRIC_SUMMARY));
    EXPECT_TRUE(metricRunner->InsertData("MetricSummary", ALL_WARMUP_DATA));
    metricRunner.reset();

    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = MetricProcessor(PROF_PATH_ALL_WARMUP);
    // 行全被 end_time 条件过滤掉属于正常情况(采集开始前的 warmup)，不应按失败处理
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_METRIC_SUMMARY));
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();

    auto metricSummary = dataInventory.GetPtr<MetricSummary>();
    ASSERT_NE(metricSummary, nullptr);
    EXPECT_EQ(0u, CountMetricRows(metricSummary));
}

namespace
{
// 数据中心命中的 MetricSummary 表列序按写方(hal_metric.h 注释)生成：
// 算子 id 列在前，AIC 的 PMU 列夹在 aic_total_cycles 与 aiv_total_time 之间，
// AIV 的 PMU 列夹在 aiv_total_cycles 与 end_time 之间。
const TableColumns INVENTORY_HIT_METRIC_COLUMNS = {
    {"task_id", SQL_INTEGER_TYPE},
    {"stream_id", SQL_INTEGER_TYPE},
    {"subtask_id", SQL_INTEGER_TYPE},
    {"batch_id", SQL_INTEGER_TYPE},
    {"aic_total_time", SQL_NUMERIC_TYPE},
    {"aic_total_cycles", SQL_INTEGER_TYPE},
    {"aic_mac_time", SQL_NUMERIC_TYPE},
    {"aic_mte1_time", SQL_NUMERIC_TYPE},
    {"aiv_total_time", SQL_NUMERIC_TYPE},
    {"aiv_total_cycles", SQL_INTEGER_TYPE},
    {"aiv_vec_time", SQL_NUMERIC_TYPE},
    {"aiv_mte2_time", SQL_NUMERIC_TYPE},
    {"end_time", SQL_INTEGER_TYPE},
};

// 与 INVENTORY_HIT_METRIC_COLUMNS 同序：task_id, stream_id, subtask_id, batch_id,
// aic_total_time, aic_total_cycles, aic_mac_time, aic_mte1_time,
// aiv_total_time, aiv_total_cycles, aiv_vec_time, aiv_mte2_time, end_time
// 取值都取二进制精确的短小数，保证 SELECT ROUND(col, 3) 的文本与交接行文本化结果逐格一致。
using InventoryHitMetricRow =
    std::tuple<uint32_t, uint32_t, uint32_t, uint32_t, double, uint64_t, double, double, double, uint64_t, double,
               double, uint64_t>;
using InventoryHitMetricRows = std::vector<InventoryHitMetricRow>;

const InventoryHitMetricRows INVENTORY_HIT_METRIC_ROWS = {
    {22, 68, 2344, 0, 1.5, 14135332, 2.25, 0.5, 3.0, 6668981, 0.75, 0.25, 36470610891630ULL},
    {23, 68, 2356, 0, 2.5, 14527061, 3.25, 0.75, 4.0, 6785309, 0.5, 0.125, 36470610991630ULL},
    {24, 68, 2357, 0, 3.5, 13939056, 4.25, 0.25, 1.0, 5497563, 0.25, 0.5, 36470611091630ULL},
};

// 数据中心命中用例自己建立 device info 的 mock，保证每个用例可单独运行、不依赖其它用例残留的 mock
nlohmann::json MakeInventoryHitDeviceInfo()
{
    return nlohmann::json{
        {"startCollectionTimeBegin", "1701069323851824"},
        {"endCollectionTimeEnd", "1701069338041681"},
        {"startClockMonotonicRaw", "36470610791630"},
        {"DeviceInfo", {{{"aic_frequency", "1000"}, {"ai_core_num", 24}}}},
        {"ai_core_profiling_mode", TASK_BASED},
        {"platform_version", "5"},
    };
}

void StubInventoryHitDeviceInfo()
{
    nlohmann::json record = MakeInventoryHitDeviceInfo();
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
}

// 中间库行 -> 数据中心交接结构体；与写方落库口径一致，保证两条路径拿到完全相同的输入。
std::vector<MetricSummaryRow> ToInventoryHitSamples(const InventoryHitMetricRows &rows, uint16_t deviceId)
{
    std::vector<MetricSummaryRow> samples;
    samples.reserve(rows.size());
    for (const auto &row : rows)
    {
        MetricSummaryRow sample;
        sample.deviceId = deviceId;
        sample.taskId = std::get<0>(row);
        sample.streamId = std::get<1>(row);
        sample.subtaskId = std::get<2>(row);
        sample.batchId = std::get<3>(row);
        sample.aicTotalTime = std::get<4>(row);
        sample.aicTotalCycles = std::get<5>(row);
        sample.aicPmuResult = {std::get<6>(row), std::get<7>(row)};
        sample.aivTotalTime = std::get<8>(row);
        sample.aivTotalCycles = std::get<9>(row);
        sample.aivPmuResult = {std::get<10>(row), std::get<11>(row)};
        sample.endTime = std::get<12>(row);
        samples.push_back(sample);
    }
    return samples;
}

bool CreateInventoryHitMetricDb(const std::string &sqlitePath, const InventoryHitMetricRows &rows)
{
    std::shared_ptr<DBRunner> metricRunner =
        std::make_shared<DBRunner>(File::PathJoin({sqlitePath, METRIC_SUMMARY_DB}));
    if (!metricRunner->CreateTable("MetricSummary", INVENTORY_HIT_METRIC_COLUMNS))
    {
        return false;
    }
    // 只建表、不落数据行时用于验证数据中心命中不再读中间库数据
    return rows.empty() ? true : metricRunner->InsertData("MetricSummary", rows);
}

void PrepareInventoryHitProfPath(const std::string &profPath)
{
    ASSERT_TRUE(File::CreateDir(METRIC_DIR));
    if (File::Exist(profPath))
    {
        ASSERT_TRUE(File::RemoveDir(profPath, 0));
    }
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(File::PathJoin({profPath, DEVICE_PREFIX + "0"})));
}

void ExpectMetricSummaryEqual(const MetricSummary &expected, const MetricSummary &actual)
{
    EXPECT_EQ(expected.labels, actual.labels);
    ASSERT_EQ(expected.data.size(), actual.data.size());
    auto expectedIt = expected.data.begin();
    auto actualIt = actual.data.begin();
    for (; expectedIt != expected.data.end(); ++expectedIt, ++actualIt)
    {
        EXPECT_EQ(expectedIt->first.deviceId, actualIt->first.deviceId);
        EXPECT_EQ(expectedIt->first.streamId, actualIt->first.streamId);
        EXPECT_EQ(expectedIt->first.taskId, actualIt->first.taskId);
        EXPECT_EQ(expectedIt->first.contextId, actualIt->first.contextId);
        EXPECT_EQ(expectedIt->first.batchId, actualIt->first.batchId);
        ASSERT_EQ(expectedIt->second.size(), actualIt->second.size());
        for (std::size_t line = 0; line < expectedIt->second.size(); ++line)
        {
            EXPECT_EQ(expectedIt->second[line], actualIt->second[line]);
        }
    }
}
}  // namespace

// P0：数据中心命中路径与中间库回退路径的输出必须逐字段一致
TEST_F(MetricProcessorUTest, InventoryHitMatchesDbPath)
{
    StubInventoryHitDeviceInfo();
    const std::string profPath = File::PathJoin({METRIC_DIR, "PROF_inventory_hit"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_PREFIX + "0"});
    const std::string sqlitePath = File::PathJoin({devicePath, SQLITE});
    PrepareInventoryHitProfPath(profPath);
    ASSERT_TRUE(File::CreateDir(sqlitePath));
    ASSERT_TRUE(CreateInventoryHitMetricDb(sqlitePath, INVENTORY_HIT_METRIC_ROWS));
    // deviceId 由采集目录名解析，不硬编码
    const uint16_t deviceId = Utils::GetDeviceIdByDevicePath(devicePath);
    ASSERT_NE(INVALID_DEVICE_ID, deviceId);

    // 1) 中间库回退路径基线
    DataInventory& dbInventory = DataInventory::GetInstance();
    dbInventory.Reset();
    MetricProcessor dbProcessor(profPath);
    ASSERT_TRUE(dbProcessor.Run(PROCESSOR_NAME_METRIC_SUMMARY));
    const auto dbSummary = dbInventory.GetPtr<MetricSummary>();
    ASSERT_NE(nullptr, dbSummary);
    // 先对基线条数硬断言，避免两条路径都为空时"逐字段一致"假通过
    ASSERT_EQ(INVENTORY_HIT_METRIC_ROWS.size(), CountMetricRows(dbSummary));

    // 2) 数据中心命中路径：中间库只保留表结构、不留数据行（证明取数不依赖中间库数据行），
    //    再注入与中间库完全同内容的交接行
    ASSERT_TRUE(File::RemoveDir(sqlitePath, 0));
    ASSERT_TRUE(File::CreateDir(sqlitePath));
    ASSERT_TRUE(CreateInventoryHitMetricDb(sqlitePath, InventoryHitMetricRows{}));
    auto samples =
        std::make_shared<std::vector<MetricSummaryRow>>(ToInventoryHitSamples(INVENTORY_HIT_METRIC_ROWS, deviceId));
    DataInventory& dcInventory = DataInventory::GetInstance();
    dcInventory.Reset();
    ASSERT_TRUE(dcInventory.Inject(std::move(samples), deviceId));
    MetricProcessor dcProcessor(profPath);
    ASSERT_TRUE(dcProcessor.Run(PROCESSOR_NAME_METRIC_SUMMARY));
    const auto dcSummary = dcInventory.GetPtr<MetricSummary>();
    ASSERT_NE(nullptr, dcSummary);

    ExpectMetricSummaryEqual(*dbSummary, *dcSummary);
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}

// P1：注入命中后不再读中间库数据行，Run 仍应成功且输出非空、条数与注入行数一致
// 说明：MetricProcessor 的表头与 PMU 列区间来自中间库表结构（交接行本身不带列序），
// 因此这里保留空表结构、一行不落，验证取数完全不依赖中间库数据行。
TEST_F(MetricProcessorUTest, InventoryHitOmitsDbRead)
{
    StubInventoryHitDeviceInfo();
    const std::string profPath = File::PathJoin({METRIC_DIR, "PROF_inventory_hit_no_db"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_PREFIX + "0"});
    const std::string sqlitePath = File::PathJoin({devicePath, SQLITE});
    PrepareInventoryHitProfPath(profPath);
    ASSERT_TRUE(File::CreateDir(sqlitePath));
    ASSERT_TRUE(CreateInventoryHitMetricDb(sqlitePath, InventoryHitMetricRows{}));
    const uint16_t deviceId = Utils::GetDeviceIdByDevicePath(devicePath);
    ASSERT_NE(INVALID_DEVICE_ID, deviceId);

    auto samples =
        std::make_shared<std::vector<MetricSummaryRow>>(ToInventoryHitSamples(INVENTORY_HIT_METRIC_ROWS, deviceId));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(inventory.Inject(std::move(samples), deviceId));

    MetricProcessor processor(profPath);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_METRIC_SUMMARY));
    const auto metricSummary = inventory.GetPtr<MetricSummary>();
    ASSERT_NE(nullptr, metricSummary);
    EXPECT_FALSE(metricSummary->data.empty());
    EXPECT_EQ(INVENTORY_HIT_METRIC_ROWS.size(), CountMetricRows(metricSummary));
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}

TEST_F(MetricProcessorUTest, TestTaskRunShouldPreserveCustomPmuHeadersAndValues)
{
    const std::string profPath = File::PathJoin({METRIC_DIR, "PROF_CUSTOM_PMU"});
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069323851824"},
        {"endCollectionTimeEnd", "1701069338041681"},
        {"startClockMonotonicRaw", "36470610791630"},
        {"DeviceInfo", {{{"aic_frequency", "1000"}, {"ai_core_num", 24}}}},
        {"ai_core_profiling_mode", TASK_BASED},
        {"platform_version", "5"},
    };
    const TableColumns customCols = {
        {"task_id", SQL_INTEGER_TYPE},
        {"stream_id", SQL_INTEGER_TYPE},
        {"subtask_id", SQL_INTEGER_TYPE},
        {"batch_id", SQL_INTEGER_TYPE},
        {"aic_total_time", SQL_NUMERIC_TYPE},
        {"aic_total_cycles", SQL_NUMERIC_TYPE},
        {"aic_r49", SQL_NUMERIC_TYPE},
        {"aic_r4a", SQL_NUMERIC_TYPE},
        {"aiv_total_time", SQL_NUMERIC_TYPE},
        {"aiv_total_cycles", SQL_NUMERIC_TYPE},
        {"aiv_r10", SQL_NUMERIC_TYPE},
        {"end_time", SQL_INTEGER_TYPE},
    };
    const std::vector<std::tuple<uint32_t, uint32_t, uint32_t, uint32_t, double, uint64_t, double, double, double,
                                 uint64_t, double, uint64_t>>
        rows = {{3, 1, 4, 2, 12.5, 100, 11.0, 22.0, 25.0, 200, 33.0, 36470610792000ULL}};

    auto sqlitePath = File::PathJoin({profPath, DEVICE_PREFIX + "0", SQLITE});
    EXPECT_TRUE(File::CreateDir(profPath));
    EXPECT_TRUE(File::CreateDir(File::PathJoin({profPath, DEVICE_PREFIX + "0"})));
    EXPECT_TRUE(File::CreateDir(sqlitePath));
    {
        DBRunner metricRunner(File::PathJoin({sqlitePath, METRIC_SUMMARY_DB}));
        ASSERT_TRUE(metricRunner.CreateTable("MetricSummary", customCols));
        ASSERT_TRUE(metricRunner.InsertData("MetricSummary", rows));
    }

    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = MetricProcessor(profPath);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_METRIC_SUMMARY));
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();

    auto metricSummary = dataInventory.GetPtr<MetricSummary>();
    ASSERT_NE(metricSummary, nullptr);
    const std::vector<std::string> expectedLabels = {
        "aicore_time(us)", "aic_total_cycles", "aic_r49", "aic_r4a",
        "aiv_time(us)", "aiv_total_cycles", "aiv_r10"
    };
    EXPECT_EQ(expectedLabels, metricSummary->labels);
    ASSERT_EQ(1u, CountMetricRows(metricSummary));
    const TaskId expectedKey{1, 2, 3, 4, 0};
    ASSERT_EQ(1u, metricSummary->data.count(expectedKey));
    const auto& row = metricSummary->data.at(expectedKey).front();
    ASSERT_EQ(expectedLabels.size(), row.size());
    EXPECT_EQ("11.0", row[2]);
    EXPECT_EQ("22.0", row[3]);
    EXPECT_EQ("33.0", row[6]);
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}
