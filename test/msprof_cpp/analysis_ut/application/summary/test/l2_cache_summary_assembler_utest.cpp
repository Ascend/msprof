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

#include <gtest/gtest.h>

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "analysis/csrc/application/deliverable_consumer.h"
#include "analysis/csrc/application/summary/l2_cache_summary_assembler.h"
#include "analysis/csrc/application/summary/summary_constant.h"
#include "analysis/csrc/domain/data_process/system/l2_cache_processor.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/utils/file.h"

namespace Analysis
{
namespace Application
{
namespace
{
const std::string ROOT = "./l2_cache_summary_assembler_utest";
const std::string OUTPUT = Utils::File::PathJoin({ROOT, Common::OUTPUT_PATH});
const std::string HEADER = "Device_id,Stream Id,Task Id,Hit Rate,Victim Rate";

class L2CacheSummaryAssemblerUTest : public testing::Test
{
   protected:
    void SetUp() override
    {
        Infra::DataInventory::GetInstance().Reset();

        DeliverableConsumer::Instance().ResetOk();
        ASSERT_TRUE(Utils::File::CreateDir(ROOT));
        ASSERT_TRUE(Utils::File::CreateDir(OUTPUT));
    }

    void TearDown() override
    {
        EXPECT_TRUE(Utils::File::RemoveDir(ROOT, 0));
        DeliverableConsumer::Instance().ResetOk();
    }

    void ExpectCsv(const std::vector<Domain::L2CacheSummaryData> &data, const std::vector<std::string> &expected)
    {
        Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
        inventory.Reset();
        ASSERT_TRUE(inventory.Inject(std::make_shared<std::vector<Domain::L2CacheSummaryData>>(data)));
        L2CacheSummaryAssembler assembler(PROCESSOR_NAME_L2_CACHE, ROOT);
        ASSERT_TRUE(assembler.Run());
        const auto files = Utils::File::GetOriginData(OUTPUT, {"l2_cache"}, {});
        ASSERT_EQ(1U, files.size());
        Utils::FileReader reader(files[0]);
        std::vector<std::string> lines;
        ASSERT_EQ(ANALYSIS_OK, reader.ReadText(lines));
        EXPECT_EQ(expected, lines);
    }
};

TEST_F(L2CacheSummaryAssemblerUTest, ExportsHeaderRatesWideTaskIdAndZeroWithoutOpNames)
{
    Domain::L2CacheSummaryData device;
    device.deviceId = 2;
    device.rows = {{"11", "4045620583", "N/A", "0.2"}, {"3", "4", "0", "0"}};
    const std::vector<std::string> expected{HEADER, "2,11,4045620583,N/A,0.2", "2,3,4,0,0"};
    ASSERT_NO_FATAL_FAILURE(ExpectCsv({device}, expected));
}

TEST_F(L2CacheSummaryAssemblerUTest, AddsOpNameColumnForAllDevicesAndPadsMissingNames)
{
    Domain::L2CacheSummaryData unnamed;
    unnamed.deviceId = 0;
    unnamed.rows = {{"1", "2", "0.8", "0.2"}};
    Domain::L2CacheSummaryData named;
    named.deviceId = 1;
    named.hasOpName = true;
    named.rows = {{"3", "4", "0.6", "0.4", "MatMul"}, {"5", "6", "0", "0", "N/A"}};
    const std::vector<std::string> expected{HEADER + ",Op Name", "0,1,2,0.8,0.2,N/A", "1,3,4,0.6,0.4,MatMul",
                                            "1,5,6,0,0,N/A"};
    ASSERT_NO_FATAL_FAILURE(ExpectCsv({unnamed, named}, expected));
}

TEST_F(L2CacheSummaryAssemblerUTest, KeepsEveryRowInOrderAcrossCsvBatches)
{
    Domain::L2CacheSummaryData device;
    device.deviceId = 0;
    std::vector<std::string> expected{HEADER};
    for (std::size_t i = 0; i <= CSV_ROW_BATCH; ++i)
    {
        const auto task = std::to_string(i);
        device.rows.push_back({"11", task, "0.8", "0.2"});
        expected.push_back("0,11," + task + ",0.8,0.2");
    }
    ASSERT_NO_FATAL_FAILURE(ExpectCsv({device}, expected));
}

TEST_F(L2CacheSummaryAssemblerUTest, MissingAndEmptyInventoryProduceNoCsv)
{
    L2CacheSummaryAssembler assembler(PROCESSOR_NAME_L2_CACHE, ROOT);
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    EXPECT_TRUE(assembler.Run());
    EXPECT_TRUE(Utils::File::GetOriginData(OUTPUT, {"l2_cache"}, {}).empty());
    ASSERT_TRUE(inventory.Inject(std::make_shared<std::vector<Domain::L2CacheSummaryData>>()));
    EXPECT_TRUE(assembler.Run());
    EXPECT_TRUE(Utils::File::GetOriginData(OUTPUT, {"l2_cache"}, {}).empty());
}

TEST_F(L2CacheSummaryAssemblerUTest, DeviceWithNoRowsProducesNoCsv)
{
    Domain::L2CacheSummaryData device;
    device.deviceId = 0;
    device.hasOpName = true;
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    const std::vector<Domain::L2CacheSummaryData> data{device};
    ASSERT_TRUE(inventory.Inject(std::make_shared<std::vector<Domain::L2CacheSummaryData>>(data)));
    L2CacheSummaryAssembler assembler(PROCESSOR_NAME_L2_CACHE, ROOT);
    EXPECT_TRUE(assembler.Run());
    EXPECT_TRUE(Utils::File::GetOriginData(OUTPUT, {"l2_cache"}, {}).empty());
}
}  // namespace
}  // namespace Application
}  // namespace Analysis
