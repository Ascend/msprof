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
#include "analysis/csrc/domain/data_process/system/pcie_processor.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"
#include "reserve_mock_utils.h"

using namespace Analysis::Domain;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Common;
using namespace Analysis;
const std::string PCIE_DIR = "./pcie";
const std::string MSPROF = "msprof.db";
const std::string DB_PATH = File::PathJoin({PCIE_DIR, MSPROF});
const std::string PROF = File::PathJoin({PCIE_DIR, "PROF"});
using ProcessedDataFormat = std::vector<PCIeData>;
// 一条异常的数据
const PCIeDataFormat PCIE_INVALID_DATA = {
    {88698127877400, 0, 1048575, 0, 0, 1048575, 0, 0, 1048575, 0, 0, 1048575, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
};

const PCIeDataFormat PCIE_DATA = {
    {88698147865670, 0, 0, 0, 1236, 67, 0, 104, 1, 0, 0, 0, 318, 426, 237, 0, 28, 0, 0, 0, 0, 160, 0},
    {88698167865210, 0, 0, 0, 1236, 67, 0, 104, 0, 0, 2, 0, 318, 431, 288, 0, 96, 0, 0, 4, 0, 160, 0},
    {88698187865220, 0, 0, 0, 1236, 67, 0, 104, 0, 0, 22, 0, 318, 431, 323, 0, 96, 0, 0, 12, 0, 160, 0},
    {88698207898080, 0, 0, 0, 1236, 67, 0, 104, 0, 0, 22, 0, 318, 461, 353, 0, 96, 0, 0, 12, 0, 160, 0},
    {88698227865150, 0, 0, 0, 1236, 67, 0, 104, 0, 0, 22, 0, 318, 465, 380, 0, 96, 0, 0, 12, 0, 160, 0},
};

class PCIeProcessorUTest : public testing::Test
{
   protected:
    static bool CreatePCIeDB(const std::string& sqlitePath)
    {
        EXPECT_TRUE(File::CreateDir(sqlitePath));
        std::shared_ptr<PCIeDB> database;
        MAKE_SHARED0_RETURN_VALUE(database, PCIeDB, false);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VALUE(dbRunner, DBRunner, false, File::PathJoin({sqlitePath, database->GetDBName()}));
        EXPECT_TRUE(dbRunner->CreateTable("PcieOriginalData", database->GetTableCols("PcieOriginalData")));
        EXPECT_TRUE(dbRunner->InsertData("PcieOriginalData", PCIE_INVALID_DATA));
        EXPECT_TRUE(dbRunner->InsertData("PcieOriginalData", PCIE_DATA));
        return true;
    }

    virtual void SetUp()
    {
        ASSERT_TRUE(File::CreateDir(PCIE_DIR));
        ASSERT_TRUE(File::CreateDir(PROF));
        ASSERT_TRUE(File::CreateDir(File::PathJoin({PROF, DEVICE_PREFIX + "0"})));
        ASSERT_TRUE(CreatePCIeDB(File::PathJoin({PROF, DEVICE_PREFIX + "0", SQLITE})));
        nlohmann::json record = {
            {"platform_version", "5"},
            {"startCollectionTimeBegin", "1701069323851824"},
            {"endCollectionTimeEnd", "1701069338041681"},
            {"startClockMonotonicRaw", "36470610791630"},
            {"hostMonotonic", "80471130547330"},
            {"devMonotonic", "30471130547330"},
            {"CPU", {{{"Frequency", "100.000000"}}}},
        };
        MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    }

    virtual void TearDown()
    {
        GlobalMockObject::verify();
        EXPECT_TRUE(File::RemoveDir(PCIE_DIR, 0));
    }
};

TEST_F(PCIeProcessorUTest, TestRunShouldReturnTrueWhenRunSuccess)
{
    auto processor = PCIeProcessor(PROF);
    DataInventory dataInventory = DataInventory();
    EXPECT_TRUE(processor.Run(dataInventory, PROCESSOR_NAME_PCIE));
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED_NO_OPERATION(dbRunner, DBRunner, DB_PATH);
    uint16_t expectNum = PCIE_DATA.size();
    auto res = dataInventory.GetPtr<std::vector<PCIeData>>();
    EXPECT_EQ(expectNum, res->size());
}

TEST_F(PCIeProcessorUTest, TestProcessShouldReturnFalseWhenGetRecordOrCheckPathFailed)
{
    DataInventory dataInventory = DataInventory();
    // CheckPathAndTable failed
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).stubs().will(returnValue(CHECK_FAILED));
    auto processor1 = PCIeProcessor(PROF);
    EXPECT_FALSE(processor1.Run(dataInventory, PROCESSOR_NAME_PCIE));
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).reset();

    // GetProfTimeRecordInfo failed
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(false));
    auto processor2 = PCIeProcessor(PROF);
    EXPECT_FALSE(processor2.Run(dataInventory, PROCESSOR_NAME_PCIE));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();
}

TEST_F(PCIeProcessorUTest, TestFormatDataShouldReturnFalseWhenFormatDataFailed)
{
    DataInventory dataInventory = DataInventory();
    // No eligible Timeline samples is a valid empty result.
    MOCKER_CPP(&PCIeDataFormat::empty).stubs().will(returnValue(true));
    auto processor1 = PCIeProcessor(PROF);
    EXPECT_TRUE(processor1.Run(dataInventory, PROCESSOR_NAME_PCIE));
    MOCKER_CPP(&PCIeDataFormat::empty).reset();

    // Reserve failed
    Analysis::Test::StubReserveFailureForVector<ProcessedDataFormat>();
    auto processor2 = PCIeProcessor(PROF);
    EXPECT_FALSE(processor2.Run(dataInventory, PROCESSOR_NAME_PCIE));
    Analysis::Test::ResetReserveFailureForVector<ProcessedDataFormat>();

    // ProcessedDataFormat empty
    MOCKER_CPP(&ProcessedDataFormat::empty).stubs().will(returnValue(true));
    auto processor3 = PCIeProcessor(PROF);
    EXPECT_FALSE(processor3.Run(dataInventory, PROCESSOR_NAME_PCIE));
    MOCKER_CPP(&ProcessedDataFormat::empty).reset();
}

TEST_F(PCIeProcessorUTest, TestFormatDataShouldReturnFalseWhenGetDeviceIdByDevicePathFailed)
{
    DataInventory dataInventory = DataInventory();
    // GetDeviceIdByDevicePath get HOST_ID
    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).stubs().will(returnValue(static_cast<uint16_t>(HOST_ID)));
    auto processor = PCIeProcessor(PROF);
    EXPECT_FALSE(processor.Run(dataInventory, PROCESSOR_NAME_PCIE));
    MOCKER_CPP(&ProcessedDataFormat::empty).reset();
}

TEST_F(PCIeProcessorUTest, TestRunShouldReturnFalseWhenProcessFailed)
{
    DataInventory dataInventory;
    auto processor = PCIeProcessor(PROF);
    // GetDeviceIdByDevicePath get HOST_ID
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<PCIeData>).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(dataInventory, PROCESSOR_NAME_PCIE));
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<PCIeData>).reset();
}

TEST_F(PCIeProcessorUTest, TestRunShouldReturnFalseWhenProcessOneDeviceFailed)
{
    DataInventory dataInventory;
    auto processor = PCIeProcessor(PROF);

    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).stubs().will(returnValue(static_cast<uint16_t>(INVALID_DEVICE_ID)));
    EXPECT_FALSE(processor.Run(dataInventory, PROCESSOR_NAME_PCIE));
    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).reset();
}

TEST_F(PCIeProcessorUTest, TestLoadDataShouldReturnOriDataWhenDbIsNull)
{
    auto processor = PCIeProcessor(PROF);
    DBInfo pcieDB("pcie.db", "PcieOriginalData");
    pcieDB.dbRunner = nullptr;
    PCIeDataFormat data;
    EXPECT_FALSE(processor.LoadData("", pcieDB, data));
    EXPECT_TRUE(data.empty());
}

TEST_F(PCIeProcessorUTest, SummaryKeepsFractionalAveragesBeforeTimelineConversion)
{
    MOCKER_CPP(&Context::IsChipV4).stubs().will(returnValue(false));
    PCIeProcessor processor(PROF);
    DataInventory inventory;
    ASSERT_TRUE(processor.Run(inventory, PROCESSOR_NAME_PCIE));
    const auto summary = inventory.GetPtr<std::vector<PCIeSummaryData>>();
    const auto timeline = inventory.GetPtr<std::vector<PCIeData>>();
    ASSERT_NE(summary, nullptr);
    ASSERT_EQ(summary->size(), 1UL);
    ASSERT_NE(timeline, nullptr);
    EXPECT_EQ(timeline->size(), PCIE_DATA.size());
    EXPECT_DOUBLE_EQ(summary->front().txCpl.avg, 13.6);
    EXPECT_DOUBLE_EQ(summary->front().txPost.avg, 1236);
    EXPECT_EQ(timeline->front().txPost.avg, 1236 * MICRO_SECOND);
}

TEST_F(PCIeProcessorUTest, LatestSummaryKeepsSentinelRecordExcludedFromTimeline)
{
    MOCKER_CPP(&Context::GetPlatformVersion).stubs().will(returnValue(static_cast<uint16_t>(5)));
    MOCKER_CPP(&Context::IsChipV4).stubs().will(returnValue(true));
    DBInfo db("pcie.db", "PcieOriginalData");
    auto dbPath = File::PathJoin({PROF, DEVICE_PREFIX + "0", SQLITE, db.dbName});
    ASSERT_TRUE(db.ConstructDBRunner(dbPath));
    // Give the invalid sample the newest timestamp without changing its metric values.
    ASSERT_TRUE(
        db.dbRunner->UpdateData("UPDATE PcieOriginalData SET timestamp=999999 WHERE tx_p_bandwidth_min=1048575"));
    PCIeProcessor processor(PROF);
    std::vector<PCIeSummaryData> summary;
    EXPECT_TRUE(processor.ProcessSummaryData(0, db, summary));
    ASSERT_EQ(summary.size(), 1UL);
    EXPECT_DOUBLE_EQ(summary.front().txPost.min, 0);
    EXPECT_DOUBLE_EQ(summary.front().txPost.avg, 0);
}

TEST_F(PCIeProcessorUTest, SummaryDeviceOrderMatchesPythonDirectoryOrder)
{
    for (const auto device : {2, 10})
    {
        const auto devicePath = File::PathJoin({PROF, DEVICE_PREFIX + std::to_string(device)});
        ASSERT_TRUE(File::CreateDir(devicePath));
        ASSERT_TRUE(CreatePCIeDB(File::PathJoin({devicePath, SQLITE})));
    }
    PCIeProcessor processor(PROF);
    DataInventory inventory;
    ASSERT_TRUE(processor.Run(inventory, PROCESSOR_NAME_PCIE));
    const auto summary = inventory.GetPtr<std::vector<PCIeSummaryData>>();
    ASSERT_NE(summary, nullptr);
    ASSERT_EQ(summary->size(), 3UL);
    EXPECT_EQ(summary->at(0).deviceId, 0);
    EXPECT_EQ(summary->at(1).deviceId, 10);
    EXPECT_EQ(summary->at(2).deviceId, 2);
}

TEST_F(PCIeProcessorUTest, SummarySentinelConversionOnlyChangesExactMinimum)
{
    MOCKER_CPP(&Context::IsChipV4).stubs().will(returnValue(false));
    DBInfo db("pcie.db", "PcieOriginalData");
    auto dbPath = File::PathJoin({PROF, DEVICE_PREFIX + "0", SQLITE, db.dbName});
    ASSERT_TRUE(db.ConstructDBRunner(dbPath));
    ASSERT_TRUE(db.dbRunner->UpdateData(
        "UPDATE PcieOriginalData SET tx_np_bandwidth_min=1048575.5, tx_np_bandwidth_max=1048575, "
        "tx_np_bandwidth_avg=1048575, rx_np_bandwidth_min=1048575"));
    PCIeProcessor processor(PROF);
    std::vector<PCIeSummaryData> summary;
    ASSERT_TRUE(processor.ProcessSummaryData(0, db, summary));
    ASSERT_EQ(summary.size(), 1UL);
    EXPECT_DOUBLE_EQ(summary.front().txNonpost.min, 1048575.5);
    EXPECT_DOUBLE_EQ(summary.front().txNonpost.max, 1048575);
    EXPECT_DOUBLE_EQ(summary.front().txNonpost.avg, 1048575);
    EXPECT_DOUBLE_EQ(summary.front().rxNonpost.min, 0);
}

TEST_F(PCIeProcessorUTest, TimelineBandwidthConversionPreservesLargeSamples)
{
    DBInfo db("pcie.db", "PcieOriginalData");
    auto dbPath = File::PathJoin({PROF, DEVICE_PREFIX + "0", SQLITE, db.dbName});
    ASSERT_TRUE(db.ConstructDBRunner(dbPath));
    for (const uint32_t value : {4294U, 4295U, 4325U, 15754U, 32000U, UINT32_MAX})
    {
        for (const std::string field : {"tx_p_bandwidth", "tx_np_bandwidth", "tx_cpl_bandwidth", "rx_p_bandwidth",
                                        "rx_np_bandwidth", "rx_cpl_bandwidth"})
        {
            ASSERT_TRUE(db.dbRunner->UpdateData(
                "UPDATE PcieOriginalData SET " + field + "_min=" + std::to_string(value) + ", " + field +
                "_max=" + std::to_string(value) + ", " + field + "_avg=" + std::to_string(value)));
        }
        PCIeProcessor processor(PROF);
        DataInventory inventory;
        ASSERT_TRUE(processor.Run(inventory, PROCESSOR_NAME_PCIE));
        const auto data = inventory.GetPtr<std::vector<PCIeData>>();
        ASSERT_NE(data, nullptr);
        ASSERT_FALSE(data->empty());
        const auto& item = data->front();
        for (const auto* metric :
             {&item.txPost, &item.txNonpost, &item.txCpl, &item.rxPost, &item.rxNonpost, &item.rxCpl})
        {
            EXPECT_EQ(metric->min, static_cast<uint64_t>(value) * MICRO_SECOND);
            EXPECT_EQ(metric->max, static_cast<uint64_t>(value) * MICRO_SECOND);
            EXPECT_EQ(metric->avg, static_cast<uint64_t>(value) * MICRO_SECOND);
        }
    }
}

TEST_F(PCIeProcessorUTest, SummaryQueryFailureIsReported)
{
    DBInfo db("pcie.db", "MissingTable");
    auto dbPath = File::PathJoin({PROF, DEVICE_PREFIX + "0", SQLITE, db.dbName});
    ASSERT_TRUE(db.ConstructDBRunner(dbPath));
    PCIeProcessor processor(PROF);
    std::vector<PCIeSummaryData> summary;
    EXPECT_FALSE(processor.ProcessSummaryData(0, db, summary));
    EXPECT_TRUE(summary.empty());
}

TEST_F(PCIeProcessorUTest, MissingRequiredColumnFailsEvenWithUnchangedColumnCount)
{
    DBInfo db("pcie.db", "PcieOriginalData");
    auto dbPath = File::PathJoin({PROF, DEVICE_PREFIX + "0", SQLITE, db.dbName});
    ASSERT_TRUE(db.ConstructDBRunner(dbPath));
    ASSERT_TRUE(
        db.dbRunner->UpdateData("ALTER TABLE PcieOriginalData RENAME COLUMN tx_p_bandwidth_avg TO unsupported_metric"));
    PCIeProcessor processor(PROF);
    PCIeDataFormat data;
    EXPECT_FALSE(processor.LoadData(dbPath, db, data));
    EXPECT_TRUE(data.empty());
    DataInventory inventory;
    EXPECT_FALSE(processor.Run(inventory, PROCESSOR_NAME_PCIE));
    EXPECT_EQ(inventory.GetPtr<std::vector<PCIeSummaryData>>(), nullptr);
}

TEST_F(PCIeProcessorUTest, TestFormatDataShouldScaleBandwidthToBytePerSecond)
{
    auto processor = PCIeProcessor(PROF);
    LocaltimeContext context;
    context.hostMonotonic = 100;
    context.deviceMonotonic = 100;
    context.timeRecord = ProfTimeRecord(0, 0, 0);
    // device_id, timestamp, 之后依次是 tx_p/tx_np/tx_cpl/tx_np_latency/rx_p/rx_np/rx_cpl 各 min/max/avg
    const PCIeDataFormat pcieData = {
        {7, 1000, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21}};

    std::vector<PCIeData> processedData;
    ASSERT_TRUE(processor.FormatData(context, pcieData, processedData));
    ASSERT_EQ(processedData.size(), 1UL);
    const auto& data = processedData[0];
    EXPECT_EQ(data.deviceId, 7);
    EXPECT_EQ(data.timestamp, 1000UL);
    // 带宽单位 B/us -> B/s，乘以 MICRO_SECOND
    EXPECT_EQ(data.txPost.min, 1000000U);
    EXPECT_EQ(data.txPost.max, 2000000U);
    EXPECT_EQ(data.txPost.avg, 3000000U);
    EXPECT_EQ(data.txNonpost.avg, 6000000U);
    EXPECT_EQ(data.txCpl.avg, 9000000U);
    EXPECT_EQ(data.rxPost.avg, 15000000U);
    EXPECT_EQ(data.rxNonpost.avg, 18000000U);
    EXPECT_EQ(data.rxCpl.avg, 21000000U);
    // 时延本身即 ns，不参与换算
    EXPECT_EQ(data.txNonpostLatency.min, 10U);
    EXPECT_EQ(data.txNonpostLatency.max, 11U);
    EXPECT_EQ(data.txNonpostLatency.avg, 12U);
}

TEST_F(PCIeProcessorUTest, TestRunShouldScaleFixtureBandwidthAndDropInvalidRow)
{
    auto processor = PCIeProcessor(PROF);
    DataInventory dataInventory;
    ASSERT_TRUE(processor.Run(dataInventory, PROCESSOR_NAME_PCIE));
    auto res = dataInventory.GetPtr<std::vector<PCIeData>>();
    ASSERT_NE(res, nullptr);
    // WHERE tx_p_bandwidth_max >= tx_p_bandwidth_min 丢弃异常行后只剩 PCIE_DATA
    ASSERT_EQ(res->size(), PCIE_DATA.size());
    // 源表没有 ORDER BY，按字段定位首行而不依赖行序
    const PCIeData* firstRow = nullptr;
    for (const auto& data : *res)
    {
        EXPECT_EQ(data.txPost.min, 0U);
        EXPECT_EQ(data.txPost.avg, 1236000000U);
        if (data.txCpl.min != 0U)
        {
            firstRow = &data;
        }
    }
    ASSERT_NE(firstRow, nullptr);
    EXPECT_EQ(firstRow->txCpl.min, 1000000U);
    // 时延不参与换算，其原值已在 TestFormatDataShouldScaleBandwidthToBytePerSecond 中覆盖
}
