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

#include "analysis/csrc/application/summary/summary_factory.h"
#include "analysis/csrc/domain/data_process/system/ddr_processor.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"
using namespace Analysis::Common;
using namespace Analysis::Domain;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Infra;
using namespace Analysis::Utils;
using namespace Analysis::Application;
namespace
{
const std::string PROF = "./ddr_summary_export_test";
const std::string CREATE_DDR_TABLE =
    "CREATE TABLE DDRMetricData(device_id INT, timestamp REAL, flux_read REAL, flux_write REAL)";

class DdrSummaryExportUTest : public testing::Test
{
   protected:
    nlohmann::json info_;
    void SetUp() override
    {
        DataInventory::GetInstance().Reset();

        ASSERT_TRUE(File::CreateDir(PROF));
        info_ = {{"startCollectionTimeBegin", "0"},
                 {"endCollectionTimeEnd", "1000000"},
                 {"startClockMonotonicRaw", "0"},
                 {"hostMonotonic", "0"},
                 {"devMonotonic", "0"},
                 {"hostCntvct", "0"},
                 {"devCntvct", "0"},
                 {"CPU", {{{"Frequency", "1000"}}}},
                 {"DeviceInfo", {{{"hwts_frequency", "1000"}}}},
                 {"platform_version", "5"}};
        MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(info_));
        DeliverableConsumer::Instance().ResetOk();
    }
    void TearDown() override
    {
        GlobalMockObject::verify();
        DeliverableConsumer::Instance().ResetOk();
        EXPECT_TRUE(File::RemoveDir(PROF, 0));
    }
    DBRunner Db(const std::string &folder, const std::string &file)
    {
        const auto path = File::PathJoin({PROF, folder});
        EXPECT_TRUE(File::CreateDir(path));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({path, "sqlite"})));
        return DBRunner(File::PathJoin({path, "sqlite", file}));
    }
};

TEST_F(DdrSummaryExportUTest, ShouldWriteCsvFromSharedProcessor)
{
    auto ddr = Db("device_0", "ddr.db");
    ASSERT_TRUE(ddr.UpdateData(CREATE_DDR_TABLE));
    ASSERT_TRUE(ddr.UpdateData("INSERT INTO DDRMetricData VALUES (0,100,1.125,8.75),(0,200,3.625,0)"));
    auto second = Db("device_1", "ddr.db");
    ASSERT_TRUE(second.UpdateData(CREATE_DDR_TABLE));
    ASSERT_TRUE(second.UpdateData("INSERT INTO DDRMetricData VALUES (1,100,2.25,7.5)"));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(DDRProcessor(PROF).Run(PROCESSOR_NAME_DDR));
    ASSERT_TRUE(File::CreateDir(File::PathJoin({PROF, Analysis::Common::OUTPUT_PATH})));
    auto assembler = SummaryFactory::GetAssemblerByName(PROCESSOR_NAME_DDR, PROF);
    ASSERT_NE(nullptr, assembler);
    ASSERT_TRUE(assembler->Run());
    std::vector<std::string> lines;
    auto files = File::GetOriginData(File::PathJoin({PROF, Analysis::Common::OUTPUT_PATH}), {"ddr"}, {});
    ASSERT_EQ(1UL, files.size());
    ASSERT_EQ(Analysis::ANALYSIS_OK, FileReader(files.front()).ReadText(lines));
    EXPECT_EQ((std::vector<std::string>{"Device_id,Metric,Read(MB/s),Write(MB/s)", "0,Average,2.375,4.375",
                                        "1,Average,2.25,7.5"}),
              lines);
}

TEST_F(DdrSummaryExportUTest, ShouldAverageOnlySamplesAtOrAfterCollectionStart)
{
    GlobalMockObject::verify();
    info_["startCollectionTimeBegin"] = "1";
    info_["startClockMonotonicRaw"] = "100";
    info_["devMonotonic"] = "0";
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(info_));
    auto db = Db("device_0", "ddr.db");
    ASSERT_TRUE(db.UpdateData(CREATE_DDR_TABLE));
    ASSERT_TRUE(db.UpdateData("INSERT INTO DDRMetricData VALUES (0,0,1.125,8.75),(0,200,3.625,0)"));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(DDRProcessor(PROF).Run(PROCESSOR_NAME_DDR));
    const auto detail = inventory.GetPtr<std::vector<DDRData>>();
    ASSERT_NE(nullptr, detail);
    ASSERT_EQ(1UL, detail->size());
    EXPECT_EQ(1100UL, detail->front().timestamp);
    EXPECT_DOUBLE_EQ(3.625 * 1024 * 1024, detail->front().fluxRead);
    EXPECT_EQ(0, detail->front().deviceId);
    const auto output = File::PathJoin({PROF, Analysis::Common::OUTPUT_PATH});
    ASSERT_TRUE(File::CreateDir(output));
    ASSERT_TRUE(SummaryFactory::GetAssemblerByName(PROCESSOR_NAME_DDR, PROF)->Run());
    const auto files = File::GetOriginData(output, {DDR_SUMMARY_NAME}, {});
    ASSERT_EQ(1UL, files.size());
    std::vector<std::string> lines;
    ASSERT_EQ(Analysis::ANALYSIS_OK, FileReader(files.front()).ReadText(lines));
    EXPECT_EQ((std::vector<std::string>{"Device_id,Metric,Read(MB/s),Write(MB/s)", "0,Average,3.625,0.0"}), lines);
}

TEST_F(DdrSummaryExportUTest, SharedProcessorReportsMissingClockWithNonemptyMetrics)
{
    auto db = Db("device_0", "ddr.db");
    ASSERT_TRUE(db.UpdateData(CREATE_DDR_TABLE));
    ASSERT_TRUE(db.UpdateData("INSERT INTO DDRMetricData VALUES (0,100,1.125,8.75)"));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(false));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    EXPECT_FALSE(DDRProcessor(PROF).Run(PROCESSOR_NAME_DDR));
}

TEST_F(DdrSummaryExportUTest, DdrConsumersRejectMissingMetricColumn)
{
    auto db = Db("device_0", "ddr.db");
    ASSERT_TRUE(db.UpdateData("CREATE TABLE DDRMetricData(device_id INT, timestamp REAL, flux_read REAL)"));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    EXPECT_FALSE(DDRProcessor(PROF).Run(PROCESSOR_NAME_DDR));
    EXPECT_EQ(nullptr, inventory.GetPtr<std::vector<DDRData>>());
}

TEST_F(DdrSummaryExportUTest, ShouldKeepDeviceOrderAcrossBatches)
{
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    const size_t count = CSV_ROW_BATCH + 1;
    auto ddr = std::make_shared<std::vector<DDRData>>(count);
    for (size_t i = 0; i < count; ++i)
    {
        ddr->at(i).deviceId = i;
        ddr->at(i).fluxRead = 1.125 * BYTE_SIZE * BYTE_SIZE;
    }
    ASSERT_TRUE(inventory.Inject(std::move(ddr)));
    ASSERT_TRUE(File::CreateDir(File::PathJoin({PROF, Analysis::Common::OUTPUT_PATH})));
    ASSERT_TRUE(SummaryFactory::GetAssemblerByName(PROCESSOR_NAME_DDR, PROF)->Run());
    const auto files = File::GetOriginData(File::PathJoin({PROF, Analysis::Common::OUTPUT_PATH}), {DDR_SUMMARY_NAME}, {});
    ASSERT_EQ(1UL, files.size());
    std::vector<std::string> ddrLines;
    ASSERT_EQ(Analysis::ANALYSIS_OK, FileReader(files.front()).ReadText(ddrLines));
    ASSERT_EQ(count + 1, ddrLines.size());
    for (size_t i = 0; i < count; ++i)
    {
        const auto id = std::to_string(i);
        EXPECT_EQ(id + ",Average,1.125,0.0", ddrLines[i + 1]);
    }
}
}  // namespace
