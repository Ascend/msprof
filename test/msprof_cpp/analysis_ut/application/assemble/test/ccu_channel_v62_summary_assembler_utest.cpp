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

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/application/summary/ccu_channel_v62_summary_assembler.h"
#include "analysis/csrc/application/summary/summary_constant.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/ccu_channel_v62_data.h"
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "analysis/csrc/infrastructure/utils/file.h"

namespace Analysis
{
namespace Application
{
namespace
{
const std::string BASE_PATH = "./ccu_channel_v62_summary_assembler_utest";
const std::string PROF_PATH = Utils::File::PathJoin({BASE_PATH, "PROF_0"});
const std::string RESULT_PATH = Utils::File::PathJoin({PROF_PATH, Common::OUTPUT_PATH});

class CCUChannelV62SummaryAssemblerUTest : public testing::Test
{
   protected:
    void SetUp() override
    {
        Infra::DataInventory::GetInstance().Reset();
        ASSERT_TRUE(Utils::File::CreateDir(BASE_PATH));
        ASSERT_TRUE(Utils::File::CreateDir(PROF_PATH));
        ASSERT_TRUE(Utils::File::CreateDir(RESULT_PATH));
    }

    void TearDown() override
    {
        Infra::DataInventory::GetInstance().Reset();
        ASSERT_TRUE(Utils::File::RemoveDir(BASE_PATH, 0));
    }
};

TEST_F(CCUChannelV62SummaryAssemblerUTest, ShouldExportChannelDelayAndLocalTimestamp)
{
    Domain::CCUChannelV62SummaryData first;
    first.deviceId = 0;
    first.channelId = 17;
    first.dieId = 1;
    first.timestamp = 1500000;
    first.avgDelay = 10;
    first.maxDelay = 50;
    Domain::CCUChannelV62SummaryData second;
    second.deviceId = 1;
    second.channelId = 21;
    second.dieId = 0;
    second.timestamp = 2500000;
    second.avgDelay = 100;
    second.maxDelay = 500;
    auto& inventory = Infra::DataInventory::GetInstance();
    ASSERT_TRUE(
        inventory.Inject(std::make_shared<std::vector<Domain::CCUChannelV62SummaryData>>(
            std::vector<Domain::CCUChannelV62SummaryData>{first, second})));
    CCUChannelV62SummaryAssembler assembler(PROCESSOR_NAME_CCU_CHANNEL, PROF_PATH);

    ASSERT_TRUE(assembler.Run());
    const auto files = Utils::File::GetOriginData(RESULT_PATH, {CCU_CHANNEL_SUMMARY_NAME}, {});
    ASSERT_EQ(1UL, files.size());
    Utils::FileReader reader(files[0]);
    std::vector<std::string> lines;
    ASSERT_EQ(ANALYSIS_OK, reader.ReadText(lines));
    ASSERT_EQ(3UL, lines.size());
    EXPECT_EQ("Device_id,Channel Id,Die Id,Timestamp(us),Avg Delay,Max Delay", lines[0]);
    EXPECT_EQ("0,17,1,1500.000\t,10,50", lines[1]);
    EXPECT_EQ("1,21,0,2500.000\t,100,500", lines[2]);
}

TEST_F(CCUChannelV62SummaryAssemblerUTest, ShouldExportRowsAcrossCsvBatches)
{
    std::vector<Domain::CCUChannelV62SummaryData> rows;
    rows.reserve(CSV_ROW_BATCH + 1);
    for (std::size_t i = 0; i < CSV_ROW_BATCH + 1; ++i)
    {
        Domain::CCUChannelV62SummaryData row;
        row.deviceId = 0;
        row.channelId = static_cast<uint16_t>(i);
        row.dieId = 1;
        row.timestamp = 1500000;
        row.avgDelay = 10;
        row.maxDelay = 50;
        rows.push_back(row);
    }
    auto& inventory = Infra::DataInventory::GetInstance();
    ASSERT_TRUE(inventory.Inject(
        std::make_shared<std::vector<Domain::CCUChannelV62SummaryData>>(std::move(rows))));
    CCUChannelV62SummaryAssembler assembler(PROCESSOR_NAME_CCU_CHANNEL, PROF_PATH);

    ASSERT_TRUE(assembler.Run());
    const auto files = Utils::File::GetOriginData(RESULT_PATH, {CCU_CHANNEL_SUMMARY_NAME}, {});
    ASSERT_EQ(1UL, files.size());
    Utils::FileReader reader(files[0]);
    std::vector<std::string> lines;
    ASSERT_EQ(ANALYSIS_OK, reader.ReadText(lines));
    ASSERT_EQ(CSV_ROW_BATCH + 2, lines.size());
    EXPECT_EQ("0,0,1,1500.000\t,10,50", lines[1]);
    EXPECT_EQ("0,8191,1,1500.000\t,10,50", lines[CSV_ROW_BATCH]);
    EXPECT_EQ("0,8192,1,1500.000\t,10,50", lines.back());
}

TEST_F(CCUChannelV62SummaryAssemblerUTest, ShouldSkipMissingDataAndFailOnEmptyData)
{
    auto& inventory = Infra::DataInventory::GetInstance();
    CCUChannelV62SummaryAssembler assembler(PROCESSOR_NAME_CCU_CHANNEL, PROF_PATH);
    EXPECT_TRUE(assembler.Run());
    EXPECT_TRUE(Utils::File::GetOriginData(RESULT_PATH, {CCU_CHANNEL_SUMMARY_NAME}, {}).empty());

    ASSERT_TRUE(inventory.Inject(std::make_shared<std::vector<Domain::CCUChannelV62SummaryData>>()));
    EXPECT_FALSE(assembler.Run());
    EXPECT_TRUE(Utils::File::GetOriginData(RESULT_PATH, {CCU_CHANNEL_SUMMARY_NAME}, {}).empty());
}
}  // namespace
}  // namespace Application
}  // namespace Analysis
