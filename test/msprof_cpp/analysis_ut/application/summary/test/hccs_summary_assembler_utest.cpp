/* -------------------------------------------------------------------------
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
 * -------------------------------------------------------------------------*/

#include <gtest/gtest.h>

#include <memory>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "analysis/csrc/application/summary/summary_factory.h"
#include "analysis/csrc/domain/data_process/system/hccs_processor.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/hccs_data.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "mockcpp/mockcpp.hpp"

using namespace Analysis::Application;
using namespace Analysis::Common;
using namespace Analysis::Domain;
using namespace Analysis::Infra;
using namespace Analysis::Utils;

namespace
{
const std::string BASE = "./hccs_summary_export_utest";
const std::string PROF = File::PathJoin({BASE, "PROF_0"});
const std::string OUTPUT = File::PathJoin({PROF, Analysis::Common::OUTPUT_PATH});
using Rows = std::vector<std::tuple<uint32_t, double, double, double>>;

class HccsSummaryExportUTest : public testing::Test
{
   protected:
    void SetUp() override
    {
        DataInventory::GetInstance().Reset();

        DeliverableConsumer::Instance().ResetOk();
        ASSERT_TRUE(File::CreateDir(BASE));
        ASSERT_TRUE(File::CreateDir(PROF));
        ASSERT_TRUE(File::CreateDir(OUTPUT));
        nlohmann::json record = {
            {"startCollectionTimeBegin", "1701069323851824"},
            {"endCollectionTimeEnd", "1701069338041681"},
            {"startClockMonotonicRaw", "36470610791630"},
            {"hostMonotonic", "36471130547330"},
            {"devMonotonic", "36471130547330"},
            {"CPU", {{{"Frequency", "100.000000"}}}},
        };
        MOCKER_CPP(&Environment::Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    }

    void TearDown() override
    {
        DeliverableConsumer::Instance().SetBeforeWriteForTest({});
        DeliverableConsumer::Instance().ResetOk();
        GlobalMockObject::verify();
        EXPECT_TRUE(File::RemoveDir(BASE, 0));
    }

    std::string DeviceDb(uint16_t id)
    {
        const std::string device = File::PathJoin({PROF, "device_" + std::to_string(id)});
        EXPECT_TRUE(File::CreateDir(device));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({device, SQLITE})));
        return File::PathJoin({device, SQLITE, "hccs.db"});
    }

    void CreateDevice(uint16_t id, const Rows &rows)
    {
        DBRunner runner(DeviceDb(id));
        HCCSDB schema;
        ASSERT_TRUE(runner.CreateTable("HCCSEventsData", schema.GetTableCols("HCCSEventsData")));
        ASSERT_TRUE(runner.InsertData("HCCSEventsData", rows));
    }

    bool Export()
    {
        HCCSProcessor processor(PROF);
        if (!processor.Run(PROCESSOR_NAME_HCCS))
        {
            return false;
        }
        auto assembler = SummaryFactory::GetAssemblerByName(PROCESSOR_NAME_HCCS, PROF);
        return assembler != nullptr && assembler->Run();
    }

    std::vector<std::string> ReadCsv()
    {
        const auto files = File::GetOriginData(OUTPUT, {HCCS_SUMMARY_NAME}, {});
        EXPECT_EQ(1UL, files.size());
        std::vector<std::string> lines;
        if (files.size() == 1)
        {
            FileReader reader(files.front());
            EXPECT_EQ(Analysis::ANALYSIS_OK, reader.ReadText(lines));
        }
        return lines;
    }

    void ExpectNoCsv() { EXPECT_TRUE(File::GetOriginData(OUTPUT, {HCCS_SUMMARY_NAME}, {}).empty()); }
};

TEST_F(HccsSummaryExportUTest, ShouldExportInWindowSamplesInDeviceAndDirectionOrder)
{
    // Create directories out of order to verify the CSV follows the device directory order.
    CreateDevice(2, {{2, 331124176903000, 9.87654, 2}});
    CreateDevice(10, {{10, 331124176903000, 0, 0}});
    CreateDevice(1, {{1, 0, 1.1111, 5.5555}, {1, 331124196902780, 2.2222, 7.7777}});
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(Export());
    const std::vector<std::string> expected{
        "Device_id,Mode,Max,Min,Average", "1,Tx (MB/s),2.222,2.222,2.222", "1,Rx (MB/s),7.778,7.778,7.778",
        "10,Tx (MB/s),0.0,0.0,0.0",       "10,Rx (MB/s),0.0,0.0,0.0",      "2,Tx (MB/s),9.877,9.877,9.877",
        "2,Rx (MB/s),2.0,2.0,2.0",
    };
    EXPECT_EQ(expected, ReadCsv());
}

TEST_F(HccsSummaryExportUTest, ShouldSkipMissingDatabase)
{
    DeviceDb(0);
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    EXPECT_TRUE(Export());
    EXPECT_EQ(nullptr, inventory.GetPtr<std::vector<HccsData>>());
    ExpectNoCsv();
}

TEST_F(HccsSummaryExportUTest, ShouldReportMissingTableWithoutWritingCsv)
{
    DBRunner other(DeviceDb(0));
    ASSERT_TRUE(other.CreateTable("Unrelated", {{"value", "INTEGER"}}));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    EXPECT_FALSE(Export());
    ExpectNoCsv();
}

TEST_F(HccsSummaryExportUTest, ShouldExportNextDeviceWhenFirstDeviceSamplesPrecedeCollectionStart)
{
    CreateDevice(0, {{0, 0, 5, 6}});
    CreateDevice(1, {{1, 331124176903000, 1, 2}});
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(Export());
    EXPECT_EQ((std::vector<std::string>{"Device_id,Mode,Max,Min,Average", "1,Tx (MB/s),1.0,1.0,1.0",
                                        "1,Rx (MB/s),2.0,2.0,2.0"}),
              ReadCsv());
}

TEST_F(HccsSummaryExportUTest, ShouldComputeTxAndRxStatisticsSeparately)
{
    CreateDevice(0, {{0, 331124176903000, 280146.575, 10.125}, {0, 331124196902780, 280146.903, 20.25},
                     {0, 331124216902500, 280146.937, 30.375}, {0, 331124236902500, 280146.26, 40.5}});
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(Export());
    EXPECT_EQ((std::vector<std::string>{"Device_id,Mode,Max,Min,Average",
                                        "0,Tx (MB/s),280146.937,280146.26,280146.669",
                                        "0,Rx (MB/s),40.5,10.125,25.313"}), ReadCsv());
}

TEST_F(HccsSummaryExportUTest, ShouldIncludeZeroThroughputInBothAverages)
{
    CreateDevice(0, {{0, 331124176903000, 0, 6}, {0, 331124196902780, 4, 0}});
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(Export());
    EXPECT_EQ((std::vector<std::string>{"Device_id,Mode,Max,Min,Average", "0,Tx (MB/s),4.0,0.0,2.0",
                                        "0,Rx (MB/s),6.0,0.0,3.0"}),
              ReadCsv());
}

TEST_F(HccsSummaryExportUTest, ShouldReportQueryFailureWithoutWritingCsv)
{
    DBRunner runner(DeviceDb(0));
    ASSERT_TRUE(runner.CreateTable("HCCSEventsData", {{"device_id", "INTEGER"}}));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    EXPECT_FALSE(Export());
    ExpectNoCsv();
}

TEST_F(HccsSummaryExportUTest, ShouldReportConsumerWriteFailure)
{
    CreateDevice(0, {{0, 331124176903000, 1, 2}});
    DeliverableConsumer::Instance().SetBeforeWriteForTest([]() { throw std::runtime_error("write failed"); });
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    EXPECT_FALSE(Export());
}

TEST_F(HccsSummaryExportUTest, ShouldReportMissingClockWithoutWritingCsv)
{
    CreateDevice(0, {{0, 331124176903000, 1.125, 8.75}});
    MOCKER_CPP(&Environment::Context::GetProfTimeRecordInfo).stubs().will(returnValue(false));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    EXPECT_FALSE(Export());
    ExpectNoCsv();
}

TEST_F(HccsSummaryExportUTest, ShouldKeepDirectionOrderAcrossBatches)
{
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    const size_t count = CSV_ROW_BATCH + 1;
    auto hccs = std::make_shared<std::vector<HccsData>>(count);
    for (size_t i = 0; i < count; ++i)
    {
        hccs->at(i).deviceId = i;
        hccs->at(i).txThroughput = 1.125;
        hccs->at(i).rxThroughput = 2.375;
    }
    ASSERT_TRUE(inventory.Inject(std::move(hccs)));
    ASSERT_TRUE(SummaryFactory::GetAssemblerByName(PROCESSOR_NAME_HCCS, PROF)->Run());
    const auto hccsLines = ReadCsv();
    ASSERT_EQ(count * 2 + 1, hccsLines.size());
    for (size_t i = 0; i < count; ++i)
    {
        const auto id = std::to_string(i);
        EXPECT_EQ(id + ",Tx (MB/s),1.125,1.125,1.125", hccsLines[i * 2 + 1]);
        EXPECT_EQ(id + ",Rx (MB/s),2.375,2.375,2.375", hccsLines[i * 2 + 2]);
    }
}
}  // namespace
