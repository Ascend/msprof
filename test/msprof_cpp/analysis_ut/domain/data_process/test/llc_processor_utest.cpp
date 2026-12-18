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
#include "analysis/csrc/domain/data_process/system/llc_processor.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"
#include "reserve_mock_utils.h"

using namespace Analysis::Domain;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Common;
using namespace Analysis;

namespace
{
const std::string LLC_DIR = "./llc";
const std::string DEVICE_SUFFIX = "device_0";
const std::string DB_SUFFIX = "llc.db";
const std::string PROF_DIR = File::PathJoin({LLC_DIR, "./PROF_0"});
const std::string TABLE_NAME = "LLCMetrics";
// device_id, l3tid, timestamp, hitrate, throughput
using LLcDataFormat = std::vector<std::tuple<uint32_t, uint32_t, double, double, double>>;
const LLcDataFormat LLC_DATA = {{0, 3, 1746926653520, 0.24780535338553, 46125.86192964499},
                                {0, 3, 1746947297520, 0.18461538461538, 109.36894497190467},
                                {0, 3, 1746965912520, 0.17953667953668, 108.06976900349181},
                                {0, 3, 1746984498520, 0.19827586206897, 97.30946680296998},
                                {0, 3, 1747003061520, 0.18028169014085, 74.70337499326618}};

// 数据中心命中用例自己建立 device_info 的 mock，保证每个用例可单独运行、不依赖其它用例残留的 mock
nlohmann::json MakeLlcDeviceInfo()
{
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069323851824"},
        {"endCollectionTimeEnd", "1701069338041681"},
        {"startClockMonotonicRaw", "36470610791630"},
        {"hostMonotonic", "36471130547330"},
        {"devMonotonic", "36471130547330"},
        {"CPU", {{{"Frequency", "100.000000"}}}},
        {"llc_profiling", "read"},
        {"platform_version", "5"},
    };
    return record;
}

void StubLlcDeviceInfo()
{
    nlohmann::json record = MakeLlcDeviceInfo();
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
}

// 中间库行(device_id, l3tid, timestamp, hitrate, throughput) -> 数据中心交接结构体；
// 与 LoadData 的读法保持一致，保证两条路径拿到完全相同的输入。
std::vector<LlcMetricData> ToLlcSamples(const LLcDataFormat &rows, uint32_t deviceId)
{
    std::vector<LlcMetricData> samples;
    samples.reserve(rows.size());
    for (const auto &row : rows)
    {
        LlcMetricData sample;
        sample.deviceId = deviceId;
        sample.l3tid = std::get<1>(row);
        sample.timestamp = std::get<2>(row);
        sample.hitRate = std::get<3>(row);
        sample.throughput = std::get<4>(row);
        samples.emplace_back(sample);
    }
    return samples;
}
}  // namespace
class LLcProcessorUTest : public testing::Test
{
   protected:
    static void SetUpTestCase()
    {
        GlobalMockObject::verify();
        EXPECT_TRUE(File::CreateDir(LLC_DIR));
        EXPECT_TRUE(File::CreateDir(PROF_DIR));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_DIR, DEVICE_SUFFIX})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_DIR, DEVICE_SUFFIX, SQLITE})));
        EXPECT_TRUE(CreateLLCDB(File::PathJoin({PROF_DIR, DEVICE_SUFFIX, SQLITE, DB_SUFFIX})));
        nlohmann::json record = {
            {"startCollectionTimeBegin", "1701069323851824"},
            {"endCollectionTimeEnd", "1701069338041681"},
            {"startClockMonotonicRaw", "36470610791630"},
            {"hostMonotonic", "36471130547330"},
            {"devMonotonic", "36471130547330"},
            {"CPU", {{{"Frequency", "100.000000"}}}},
            {"llc_profiling", "read"},
            {"platform_version", "5"},
        };
        MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    }

    static bool CreateLLCDB(const std::string &dbPath)
    {
        std::shared_ptr<LLCDB> database;
        MAKE_SHARED0_RETURN_VALUE(database, LLCDB, false);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VALUE(dbRunner, DBRunner, false, dbPath);
        EXPECT_TRUE(dbRunner->CreateTable(TABLE_NAME, database->GetTableCols(TABLE_NAME)));
        EXPECT_TRUE(dbRunner->InsertData(TABLE_NAME, LLC_DATA));
        return true;
    }

    static void TearDownTestCase()
    {
        EXPECT_TRUE(File::RemoveDir(LLC_DIR, 0));
        GlobalMockObject::verify();
    }
};

TEST_F(LLcProcessorUTest, TestRunShouldReturnTrueWhenRunSuccess)
{
    DataInventory::GetInstance().Reset();
    auto processor = LLcProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_LLC));
}

TEST_F(LLcProcessorUTest, SummaryAverageUsesOneVotePerLlcId)
{
    DataInventory::GetInstance().Reset();
    const std::string profPath = File::PathJoin({LLC_DIR, "PROF_summary_average"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_SUFFIX});
    const std::string sqlitePath = File::PathJoin({devicePath, SQLITE});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    ASSERT_TRUE(File::CreateDir(sqlitePath));
    auto database = std::make_shared<LLCDB>();
    DBRunner runner(File::PathJoin({sqlitePath, DB_SUFFIX}));
    ASSERT_TRUE(runner.CreateTable(TABLE_NAME, database->GetTableCols(TABLE_NAME)));
    const LLcDataFormat rows = {
        {0, 0, 1746926653520, 0.1234567, 10.1234}, {0, 0, 1746947297520, 0.1234567, 30.1234},
        {0, 1, 1746965912520, 0.8, 100},           {0, 2, 1746970000000, 0.1234565, 60},
        {1, 0, 1746984498520, 0.9, 1000},          {1, 2, 1747003061520, 0.5, 500},
    };
    ASSERT_TRUE(runner.InsertData(TABLE_NAME, rows));

    LLcProcessor processor(profPath);
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_LLC));
    const auto summary = inventory.GetPtr<std::vector<LLcSummaryData>>();
    ASSERT_NE(nullptr, summary);
    ASSERT_EQ(4UL, summary->size());
    EXPECT_TRUE(summary->at(0).isAverage);
    EXPECT_NEAR(34.8971066666667, summary->at(0).hitRate, 1e-12);
    EXPECT_NEAR(60.0411333333333, summary->at(0).throughput, 1e-12);
    EXPECT_EQ(0, summary->at(1).llcId);
    EXPECT_NEAR(12.34567, summary->at(1).hitRate, 1e-12);
    EXPECT_DOUBLE_EQ(20.1234, summary->at(1).throughput);
    EXPECT_EQ(1, summary->at(2).llcId);
    EXPECT_DOUBLE_EQ(80.0, summary->at(2).hitRate);
    EXPECT_EQ(2, summary->at(3).llcId);
    EXPECT_NEAR(12.34565, summary->at(3).hitRate, 1e-12);
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}

TEST_F(LLcProcessorUTest, ShouldPreserveLlcIdsAcrossUint8Boundary)
{
    DataInventory::GetInstance().Reset();
    const std::string profPath = File::PathJoin({LLC_DIR, "PROF_llc_id_boundary"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_SUFFIX});
    const std::string sqlitePath = File::PathJoin({devicePath, SQLITE});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    ASSERT_TRUE(File::CreateDir(sqlitePath));
    auto database = std::make_shared<LLCDB>();
    DBRunner runner(File::PathJoin({sqlitePath, DB_SUFFIX}));
    ASSERT_TRUE(runner.CreateTable(TABLE_NAME, database->GetTableCols(TABLE_NAME)));
    ASSERT_TRUE(runner.InsertData(TABLE_NAME, LLcDataFormat{
                                                  {0, 255, 1746926653520, 0.2, 10},
                                                  {0, 256, 1746947297520, 0.4, 20},
                                              }));

    LLcProcessor processor(profPath);
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_LLC));
    const auto summary = inventory.GetPtr<std::vector<LLcSummaryData>>();
    ASSERT_NE(nullptr, summary);
    ASSERT_EQ(3UL, summary->size());
    EXPECT_TRUE(summary->at(0).isAverage);
    EXPECT_EQ(255U, summary->at(1).llcId);
    EXPECT_EQ(256U, summary->at(2).llcId);
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}

TEST_F(LLcProcessorUTest, ShouldNotGenerateSummaryWhenOnlyAnotherDeviceHasMetrics)
{
    DataInventory::GetInstance().Reset();
    const std::string profPath = File::PathJoin({LLC_DIR, "PROF_other_device_only"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_SUFFIX});
    const std::string sqlitePath = File::PathJoin({devicePath, SQLITE});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    ASSERT_TRUE(File::CreateDir(sqlitePath));
    auto database = std::make_shared<LLCDB>();
    DBRunner runner(File::PathJoin({sqlitePath, DB_SUFFIX}));
    ASSERT_TRUE(runner.CreateTable(TABLE_NAME, database->GetTableCols(TABLE_NAME)));
    ASSERT_TRUE(runner.InsertData(TABLE_NAME, LLcDataFormat{{1, 0, 1746926653520, 0.5, 100}}));

    LLcProcessor processor(profPath);
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_LLC));
    EXPECT_EQ(nullptr, inventory.GetPtr<std::vector<LLcSummaryData>>());
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}

TEST_F(LLcProcessorUTest, ShouldFailWhenLlcMetricsQueryFails)
{
    DataInventory::GetInstance().Reset();
    const std::string profPath = File::PathJoin({LLC_DIR, "PROF_invalid_metrics"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_SUFFIX});
    const std::string sqlitePath = File::PathJoin({devicePath, SQLITE});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    ASSERT_TRUE(File::CreateDir(sqlitePath));
    DBRunner runner(File::PathJoin({sqlitePath, DB_SUFFIX}));
    ASSERT_TRUE(runner.UpdateData("CREATE TABLE LLCMetrics (device_id INTEGER)"));

    LLcProcessor processor(profPath);
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_LLC));
    EXPECT_EQ(nullptr, inventory.GetPtr<std::vector<LLcSummaryData>>());
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}

TEST_F(LLcProcessorUTest, TestRunShouldReturnFalseWhenProcessorFail)
{
    DataInventory::GetInstance().Reset();
    auto processor = LLcProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_LLC));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();
    // make DBRunner shared ptr failed
    MOCKER_CPP(&DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_LLC));
    MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();
    // db里面表不存在
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).stubs().will(returnValue(CHECK_FAILED));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_LLC));
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).reset();

    MOCKER_CPP(&DataProcessor::SaveToDataInventory<LLcData>).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_LLC));
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<LLcData>).reset();
}

TEST_F(LLcProcessorUTest, TestRunShouldReturnFalseWhenProcessSingleDeviceFailed)
{
    DataInventory::GetInstance().Reset();
    auto processor = LLcProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();

    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).stubs().will(returnValue(static_cast<uint16_t>(UINT16_MAX)));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_LLC));
    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).reset();
}

TEST_F(LLcProcessorUTest, TestFormatDataShouldReturnFalseWhenProcessDataFailed)
{
    DataInventory::GetInstance().Reset();
    auto processor = LLcProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    // LoadData failed
    MOCKER_CPP(&OriLLcData::empty).stubs().will(returnValue(true));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_LLC));
    MOCKER_CPP(&OriLLcData::empty).reset();
    // Reserve failed
    Analysis::Test::StubReserveFailureForVector<std::vector<LLcData>>();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_LLC));
    Analysis::Test::ResetReserveFailureForVector<std::vector<LLcData>>();
}

TEST_F(LLcProcessorUTest, TestRunShouldScaleSummaryHitRateByPercentagePerLlcId)
{
    DataInventory::GetInstance().Reset();
    auto processor = LLcProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_LLC));
    auto res = dataInventory.GetPtr<std::vector<LLcSummaryData>>();
    ASSERT_NE(res, nullptr);
    // 第一行为全表均值，其后每个 l3tid 一行
    ASSERT_EQ(res->size(), 2UL);

    const auto &average = (*res)[0];
    // 平均行由 isAverage 标识，llcId 不参与分组
    EXPECT_TRUE(average.isAverage);
    EXPECT_EQ(average.llcId, UINT32_MAX);
    EXPECT_EQ(average.deviceId, 0);
    EXPECT_EQ(average.mode, "read");
    // 平均行的 hitRate 与分组行同为百分数，throughput 不做百分比换算
    EXPECT_NEAR(average.hitRate, 19.8103, 1e-3);
    EXPECT_NEAR(average.throughput, 9303.0627, 1e-3);

    const auto &byLlcId = (*res)[1];
    EXPECT_FALSE(byLlcId.isAverage);
    EXPECT_EQ(byLlcId.llcId, 3);
    EXPECT_EQ(byLlcId.deviceId, 0);
    EXPECT_EQ(byLlcId.mode, "read");
    // db 中 hitrate 为小数，summary 分组行乘以 PERCENTAGE(100) 后变成百分数
    EXPECT_NEAR(byLlcId.hitRate, 19.8103, 1e-3);
    EXPECT_NEAR(byLlcId.throughput, 9303.0627, 1e-3);
}

TEST_F(LLcProcessorUTest, TestRunShouldScaleDetailHitRateByPercentage)
{
    DataInventory::GetInstance().Reset();
    const auto profile = File::PathJoin({LLC_DIR, "PROF_detail"});
    const auto device = File::PathJoin({profile, DEVICE_SUFFIX});
    const auto sqliteDir = File::PathJoin({device, SQLITE});
    ASSERT_TRUE(File::CreateDir(profile));
    ASSERT_TRUE(File::CreateDir(device));
    ASSERT_TRUE(File::CreateDir(sqliteDir));
    // 明细行会被 FilterDataByStartTime 按采集开始时间过滤，这里使用与真实采集同量级的本地时间戳
    const uint64_t baseTs = 1701069400000000000ULL;
    const LLcDataFormat detailData = {{0, 3, static_cast<double>(baseTs), 0.25, 100.0},
                                      {0, 3, static_cast<double>(baseTs + 1024), 0.5, 200.0}};
    const auto dbPath = File::PathJoin({sqliteDir, DB_SUFFIX});
    std::shared_ptr<LLCDB> database;
    MAKE_SHARED0_RETURN_VOID(database, LLCDB);
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dbPath);
    ASSERT_TRUE(dbRunner->CreateTable(TABLE_NAME, database->GetTableCols(TABLE_NAME)));
    ASSERT_TRUE(dbRunner->InsertData(TABLE_NAME, detailData));

    auto processor = LLcProcessor(profile);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_LLC));
    auto res = dataInventory.GetPtr<std::vector<LLcData>>();
    ASSERT_NE(res, nullptr);
    ASSERT_EQ(res->size(), detailData.size());

    EXPECT_EQ((*res)[0].llcID, 3);
    EXPECT_EQ((*res)[0].deviceId, 0);
    EXPECT_EQ((*res)[0].mode, "read");
    EXPECT_NEAR((*res)[0].hitRate, 25.0, 1e-6);
    EXPECT_NEAR((*res)[0].throughput, 100.0, 1e-6);
    EXPECT_NEAR((*res)[1].hitRate, 50.0, 1e-6);
    EXPECT_NEAR((*res)[1].throughput, 200.0, 1e-6);
    // 明细时间戳应落在采集开始时间之后，否则会被过滤丢弃
    EXPECT_GT((*res)[0].timestamp, 1701069323851824000ULL);
    EXPECT_TRUE(File::RemoveDir(profile, 0));
}

// P0：数据中心命中路径与中间库回退路径的输出必须逐字段一致（明细 + 汇总）
TEST_F(LLcProcessorUTest, InventoryHitMatchesDbPath)
{
    DataInventory::GetInstance().Reset();
    StubLlcDeviceInfo();
    const std::string profPath = File::PathJoin({LLC_DIR, "PROF_inventory_hit"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_SUFFIX});
    const std::string sqlitePath = File::PathJoin({devicePath, SQLITE});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    ASSERT_TRUE(File::CreateDir(sqlitePath));
    auto database = std::make_shared<LLCDB>();
    DBRunner runner(File::PathJoin({sqlitePath, DB_SUFFIX}));
    ASSERT_TRUE(runner.CreateTable(TABLE_NAME, database->GetTableCols(TABLE_NAME)));
    // timestamp 需晚于采集开始时间(1701069323851824000ns)，否则会被 FilterDataByStartTime 全部过滤掉
    const double baseTs = 1701069400000000000.0;
    const LLcDataFormat rows = {{0, 3, baseTs, 0.25, 100.0},
                                {0, 3, baseTs + 1024, 0.5, 200.0},
                                {0, 4, baseTs + 2048, 0.125, 300.0}};
    ASSERT_TRUE(runner.InsertData(TABLE_NAME, rows));

    // 1) 中间库回退路径基线
    LLcProcessor dbProcessor(profPath);
    DataInventory& dbInventory = DataInventory::GetInstance();
    dbInventory.Reset();
    ASSERT_TRUE(dbProcessor.Run(PROCESSOR_NAME_LLC));
    const auto dbDetail = dbInventory.GetPtr<std::vector<LLcData>>();
    const auto dbSummary = dbInventory.GetPtr<std::vector<LLcSummaryData>>();
    ASSERT_NE(nullptr, dbDetail);
    ASSERT_NE(nullptr, dbSummary);
    ASSERT_EQ(rows.size(), dbDetail->size());
    ASSERT_FALSE(dbSummary->empty());

    // 2) 数据中心命中路径：注入与中间库完全相同的数据
    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    ASSERT_EQ(static_cast<uint16_t>(0), deviceId);
    auto samples = std::make_shared<std::vector<LlcMetricData>>(ToLlcSamples(rows, deviceId));
    DataInventory& dcInventory = DataInventory::GetInstance();
    dcInventory.Reset();
    ASSERT_TRUE(dcInventory.Inject(std::move(samples), deviceId));
    LLcProcessor dcProcessor(profPath);
    ASSERT_TRUE(dcProcessor.Run(PROCESSOR_NAME_LLC));
    const auto dcDetail = dcInventory.GetPtr<std::vector<LLcData>>();
    const auto dcSummary = dcInventory.GetPtr<std::vector<LLcSummaryData>>();
    ASSERT_NE(nullptr, dcDetail);
    ASSERT_NE(nullptr, dcSummary);

    ASSERT_EQ(dbDetail->size(), dcDetail->size());
    for (std::size_t i = 0; i < dbDetail->size(); ++i)
    {
        const auto &expected = dbDetail->at(i);
        const auto &actual = dcDetail->at(i);
        EXPECT_EQ(expected.timestamp, actual.timestamp);
        EXPECT_EQ(expected.deviceId, actual.deviceId);
        EXPECT_EQ(expected.llcID, actual.llcID);
        EXPECT_DOUBLE_EQ(expected.hitRate, actual.hitRate);
        EXPECT_DOUBLE_EQ(expected.throughput, actual.throughput);
        EXPECT_EQ(expected.mode, actual.mode);
    }

    ASSERT_EQ(dbSummary->size(), dcSummary->size());
    for (std::size_t i = 0; i < dbSummary->size(); ++i)
    {
        const auto &expected = dbSummary->at(i);
        const auto &actual = dcSummary->at(i);
        EXPECT_EQ(expected.isAverage, actual.isAverage);
        EXPECT_EQ(expected.llcId, actual.llcId);
        EXPECT_EQ(expected.deviceId, actual.deviceId);
        EXPECT_DOUBLE_EQ(expected.hitRate, actual.hitRate);
        EXPECT_DOUBLE_EQ(expected.throughput, actual.throughput);
        EXPECT_EQ(expected.mode, actual.mode);
    }
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}

// P1：注入命中后即使中间库文件不存在，Run 仍应成功且输出非空（证明没有依赖 DB）
TEST_F(LLcProcessorUTest, InventoryHitOmitsDbRead)
{
    DataInventory::GetInstance().Reset();
    StubLlcDeviceInfo();
    const std::string profPath = File::PathJoin({LLC_DIR, "PROF_inventory_hit_no_db"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_SUFFIX});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    // 故意不建 sqlite/llc.db
    const std::string dbPath = File::PathJoin({devicePath, SQLITE, DB_SUFFIX});
    ASSERT_FALSE(File::Exist(dbPath));

    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    const double baseTs = 1701069400000000000.0;
    const LLcDataFormat rows = {{0, 3, baseTs, 0.25, 100.0}, {0, 3, baseTs + 1024, 0.5, 200.0}};
    auto samples = std::make_shared<std::vector<LlcMetricData>>(ToLlcSamples(rows, deviceId));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(inventory.Inject(std::move(samples), deviceId));

    LLcProcessor processor(profPath);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_LLC));
    const auto detail = inventory.GetPtr<std::vector<LLcData>>();
    const auto summary = inventory.GetPtr<std::vector<LLcSummaryData>>();
    ASSERT_NE(nullptr, detail);
    ASSERT_NE(nullptr, summary);
    EXPECT_EQ(rows.size(), detail->size());
    EXPECT_FALSE(summary->empty());
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}
