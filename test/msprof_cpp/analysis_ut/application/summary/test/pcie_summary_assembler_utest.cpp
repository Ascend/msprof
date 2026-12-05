/* -------------------------------------------------------------------------
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This file is part of the MindStudio project.
 *
 * MindStudio is licensed under Mulan PSL v2.
 * You can use this software according to the terms and conditions of the Mulan PSL v2.
 * You may obtain a copy of Mulan PSL v2 at:
 *
 *    http://license.coscl.org.cn/MulanPSL2
 *
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
 * EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
 * MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
 * See the Mulan PSL v2 for more details.
 * -------------------------------------------------------------------------*/

#include "analysis/csrc/application/summary/pcie_summary_assembler.h"
#include "analysis/csrc/application/summary/summary_constant.h"
#include "analysis/csrc/application/summary/summary_factory.h"
#include "analysis/csrc/application/summary/summary_manager.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/pcie_data.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "gtest/gtest.h"

using namespace Analysis::Application;
using namespace Analysis::Domain;
using namespace Analysis::Utils;

class PcieSummaryAssemblerUTest : public testing::Test
{
   protected:
    const std::string path = "./pcie_summary_test";
    void SetUp() override
    {
        ASSERT_TRUE(File::CreateDir(path));
        ASSERT_TRUE(File::CreateDir(File::PathJoin({path, Analysis::Common::OUTPUT_PATH})));
    }
    void TearDown() override { EXPECT_TRUE(File::RemoveDir(path, 0)); }
};

TEST_F(PcieSummaryAssemblerUTest, EmptyInventoryDoesNotCreateCsv)
{
    PcieSummaryAssembler assembler(PROCESSOR_NAME_PCIE, path);
    DataInventory inventory;
    EXPECT_TRUE(assembler.Run(inventory));
    EXPECT_TRUE(File::GetOriginData(File::PathJoin({path, Analysis::Common::OUTPUT_PATH}), {"pcie"}, {}).empty());
}

TEST_F(PcieSummaryAssemblerUTest, ExistingFactoryExportsSevenRowsWithPythonUnitsAndPrecision)
{
    PCIeSummaryData data;
    data.deviceId = 2;
    data.txPost.min = 1.25;
    data.txPost.max = 7;
    data.txPost.avg = 3.1254;
    data.txNonpostLatency.min = 1234;
    data.txNonpostLatency.max = 3000;
    data.txNonpostLatency.avg = 2345.6;
    DataInventory inventory;
    inventory.Inject(std::make_shared<std::vector<PCIeSummaryData>>(std::vector<PCIeSummaryData>{data}));
    auto assembler = SummaryFactory::GetAssemblerByName(PROCESSOR_NAME_PCIE, path);
    ASSERT_NE(assembler, nullptr);
    ASSERT_TRUE(assembler->Run(inventory));
    auto files = File::GetOriginData(File::PathJoin({path, Analysis::Common::OUTPUT_PATH}), {"pcie"}, {});
    ASSERT_EQ(files.size(), 1UL);
    FileReader reader(files.front());
    std::vector<std::string> lines;
    ASSERT_EQ(reader.ReadText(lines), Analysis::ANALYSIS_OK);
    ASSERT_EQ(lines.size(), 8UL);
    EXPECT_EQ(lines[0], "Device_id,Mode,Min,Max,Avg");
    EXPECT_EQ(lines[1], "2,Tx_p_avg(MB/s),1.25,7.0,3.125");
    EXPECT_EQ(lines[4], "2,Tx_latency_avg(us),1.234,3.0,2.346");
    EXPECT_EQ(lines[7], "2,Rx_cpl_avg(MB/s),0.0,0.0,0.0");
}

TEST_F(PcieSummaryAssemblerUTest, ReportSelectionUsesExistingPcieNode)
{
    std::vector<TopoNodeId> roots;
    ASSERT_TRUE(SummaryManager::GetTopologyRoots({"pcie"}, roots));
    ASSERT_EQ(roots.size(), 1UL);
    EXPECT_EQ(roots.front(), (TopoNodeId{TopoNodeStage::SUMMARY_GENERATION, PROCESSOR_NAME_PCIE}));
}

TEST_F(PcieSummaryAssemblerUTest, BatchBoundaryPreservesAllRowsAndOrder)
{
    const size_t devices = CSV_ROW_BATCH / 7 + 1;
    auto data = std::make_shared<std::vector<PCIeSummaryData>>(devices);
    for (size_t i = 0; i < devices; ++i)
    {
        data->at(i).deviceId = static_cast<uint16_t>(i);
    }
    DataInventory inventory;
    inventory.Inject(std::move(data));
    PcieSummaryAssembler assembler(PROCESSOR_NAME_PCIE, path);
    ASSERT_TRUE(assembler.Run(inventory));
    const auto files = File::GetOriginData(File::PathJoin({path, Analysis::Common::OUTPUT_PATH}), {"pcie"}, {});
    ASSERT_EQ(files.size(), 1UL);
    FileReader reader(files.front());
    std::vector<std::string> lines;
    ASSERT_EQ(reader.ReadText(lines), Analysis::ANALYSIS_OK);
    ASSERT_EQ(lines.size(), devices * 7 + 1);
    EXPECT_EQ(lines.front(), "Device_id,Mode,Min,Max,Avg");
    const std::vector<std::string> modes = {"Tx_p_avg(MB/s)",     "Tx_np_avg(MB/s)", "Tx_cpl_avg(MB/s)",
                                            "Tx_latency_avg(us)", "Rx_p_avg(MB/s)",  "Rx_np_avg(MB/s)",
                                            "Rx_cpl_avg(MB/s)"};
    for (size_t row = 0; row < devices * 7; ++row)
    {
        EXPECT_EQ(lines[row + 1], std::to_string(row / 7) + "," + modes[row % 7] + ",0.0,0.0,0.0");
    }
}
