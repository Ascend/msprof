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

#include <algorithm>

#include "analysis/csrc/application/summary/summary_factory.h"
#include "analysis/csrc/application/summary/summary_manager.h"
#include "analysis/csrc/domain/data_process/system/sys_io_processor.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"
using namespace Analysis::Common;
using namespace Analysis::Domain;
using namespace Analysis::Infra;
using namespace Analysis::Utils;
using namespace Analysis::Application;
namespace
{
const std::string PROF = "./sys_io_summary_export_test";
const std::string HEADER =
    "Device_id,Timestamp(us),Bandwidth(MB/s),Rx Bandwidth efficiency(%),rxPacket/s,rxError rate(%),"
    "rxDropped rate(%),Tx Bandwidth efficiency(%),txPacket/s,txError rate(%),txDropped rate(%),funcId";

class SysIOSummaryExportUTest : public testing::Test
{
   protected:
    void SetUp() override
    {
        DataInventory::GetInstance().Reset();

        ASSERT_TRUE(File::CreateDir(PROF));
        ASSERT_TRUE(File::CreateDir(File::PathJoin({PROF, OUTPUT_PATH})));
        nlohmann::json info = {{"startCollectionTimeBegin", "1000"},
                               {"endCollectionTimeEnd", "1000000"},
                               {"startClockMonotonicRaw", "100000"},
                               {"hostMonotonic", "0"},
                               {"devMonotonic", "0"},
                               {"CPU", {{{"Frequency", "1000"}}}}};
        MOCKER_CPP(&Environment::Context::GetInfoByDeviceId).stubs().will(returnValue(info));
        DeliverableConsumer::Instance().ResetOk();
    }

    void TearDown() override
    {
        GlobalMockObject::verify();
        DeliverableConsumer::Instance().ResetOk();
        EXPECT_TRUE(File::RemoveDir(PROF, 0));
    }

    void CreateReport(uint16_t deviceId, Database &db, const std::string &prefix,
                      const std::string &values)
    {
        const auto path = File::PathJoin({PROF, DEVICE_PREFIX + std::to_string(deviceId)});
        ASSERT_TRUE(File::CreateDir(path));
        ASSERT_TRUE(File::CreateDir(File::PathJoin({path, SQLITE})));
        DBRunner runner(File::PathJoin({path, SQLITE, db.GetDBName()}));
        const auto original = prefix + "OriginalData";
        const auto report = prefix + "ReportData";
        ASSERT_TRUE(runner.CreateTable(original, db.GetTableCols(original)));
        ASSERT_TRUE(runner.UpdateData("INSERT INTO " + original +
                                     " VALUES (" + std::to_string(deviceId) + ",0,150000,10000,0,0,0,0,0,0,0,0,0,0,0,0,1)"));
        ASSERT_TRUE(runner.CreateTable(report, db.GetTableCols(report)));
        ASSERT_TRUE(runner.UpdateData("INSERT INTO " + report + " VALUES " + values));
    }

    void CheckReport(const std::string &name, const std::string &processor,
                     const std::vector<std::string> &expected)
    {
        const TopoNodeId expectedRoot{TopoNodeStage::SUMMARY_GENERATION, processor};
        std::vector<TopoNodeId> roots;
        ASSERT_TRUE(SummaryManager::GetTopologyRoots({}, roots));
        EXPECT_EQ(1, std::count(roots.begin(), roots.end(), expectedRoot));
        roots.clear();
        ASSERT_TRUE(SummaryManager::GetTopologyRoots({name}, roots));
        EXPECT_EQ((std::vector<TopoNodeId>{expectedRoot}), roots);
        auto assembler = SummaryFactory::GetAssemblerByName(processor, PROF);
        ASSERT_NE(nullptr, assembler);
        ASSERT_TRUE(assembler->Run());
        const auto files = File::GetOriginData(File::PathJoin({PROF, OUTPUT_PATH}), {name}, {});
        ASSERT_EQ(1U, files.size());
        std::vector<std::string> lines;
        ASSERT_EQ(Analysis::ANALYSIS_OK, FileReader(files.front()).ReadText(lines));
        EXPECT_EQ(expected, lines);
    }
};
}  // namespace

TEST_F(SysIOSummaryExportUTest, EmptyInventoryDoesNotCreateNetworkReports)
{
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    for (const auto &name : {PROCESSOR_NAME_NIC, PROCESSOR_NAME_ROCE})
    {
        auto assembler = SummaryFactory::GetAssemblerByName(name, PROF);
        ASSERT_NE(nullptr, assembler);
        EXPECT_TRUE(assembler->Run());
    }
    EXPECT_TRUE(File::GetOriginData(File::PathJoin({PROF, OUTPUT_PATH}), {"nic", "roce"}, {}).empty());
}

TEST_F(SysIOSummaryExportUTest, NicKeepsShortDurationsAndSeparatesReceiveAndTransmitColumns)
{
    NicDB db;
    CreateReport(0, db, "Nic",
                 "(0,0,200000,1.1256,5,2,3,4,6,7,8,3),(0,1001,8.2,0,0,0,0,0,0,0,0,1)");
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(NicReportProcessor(PROF).Run(PROCESSOR_NAME_NIC_REPORT));
    ASSERT_NE(nullptr, inventory.GetPtr<std::vector<NicReportData>>());
    CheckReport("nic", PROCESSOR_NAME_NIC,
                {HEADER, "0,900.000\t,200000.0,1.126,2.0,3.0,4.0,5.0,6.0,7.0,8.0,3",
                 "0,901.001\t,8.2,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,1"});
}

TEST_F(SysIOSummaryExportUTest, RoceExportsEachDeviceInDirectoryOrder)
{
    RoceDB db;
    CreateReport(2, db, "Roce", "(2,2000,40000,2,6,3,4,5,7,8,9,1)");
    CreateReport(1, db, "Roce", "(1,3000,20000,1,5,2,3,4,6,7,8,0)");
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(RoCEReportProcessor(PROF).Run(PROCESSOR_NAME_ROCE_REPORT));
    CheckReport("roce", PROCESSOR_NAME_ROCE,
                {HEADER, "1,903.000\t,20000.0,1.0,2.0,3.0,4.0,5.0,6.0,7.0,8.0,0",
                 "2,902.000\t,40000.0,2.0,3.0,4.0,5.0,6.0,7.0,8.0,9.0,1"});
}
