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
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/application/summary/ccu_summary_assembler.h"
#include "analysis/csrc/application/summary/summary_constant.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/ccu_summary_data.h"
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

class CCUSummaryAssemblerUTest : public testing::Test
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

TEST_F(CCUSummaryAssemblerUTest, ShouldWriteV61MissionWithQuotedRanksAndPreciseDurations)
{
    CCUMissionSummaryAssembler assembler(PROCESSOR_NAME_CCU_MISSION, PROF_PATH);
    ASSERT_TRUE(assembler.Run());
    EXPECT_TRUE(Utils::File::GetOriginData(RESULT_PATH, {CCU_MISSION_SUMMARY_NAME}, {}).empty());
    auto rows = std::make_shared<std::vector<Domain::CCUMissionSummaryData>>();
    rows->push_back({0, 1, 10, 100, 1234, 1.25, 200, "17,0", 0.00125});
    rows->push_back({1, 2, 20, 101, 0, 0.0, 201, "", 0.0});
    rows->push_back({1, 2, 20, 101, 0, 0.0, 201, "0", 3.0});
    rows->push_back({1, 2, 20, 102, 0, 1.0 / 3, 202, "17", 0.000001});
    ASSERT_TRUE(Infra::DataInventory::GetInstance().Inject(std::move(rows)));

    ASSERT_TRUE(assembler.Run());
    const auto files = Utils::File::GetOriginData(RESULT_PATH, {CCU_MISSION_SUMMARY_NAME}, {});
    ASSERT_EQ(1UL, files.size());
    std::vector<std::string> lines;
    ASSERT_EQ(ANALYSIS_OK, Utils::FileReader(files[0]).ReadText(lines));
    ASSERT_EQ(5UL, lines.size());
    EXPECT_EQ("Device_id,Stream ID,Task Id,Instruction ID,Instruction Start Time(us),Instruction Duration(us),"
              "Notify Instruction ID,Notify Rank ID,Notify Duration(us)", lines[0]);
    EXPECT_EQ("0,1,10,100,1.234\t,1.25\t,200,\"17,0\",0.00125\t", lines[1]);
    EXPECT_EQ("1,2,20,101,0.000\t,0.0\t,201,N/A,0.0\t", lines[2]);
    EXPECT_EQ("1,2,20,101,0.000\t,0.0\t,201,0,3.0\t", lines[3]);
    EXPECT_EQ("1,2,20,102,0.000\t,0.3333333333333333\t,202,17,1e-06\t", lines[4]);
}

TEST_F(CCUSummaryAssemblerUTest, ShouldRejectNonFiniteDurationsBeforeWritingMissionCsv)
{
    CCUMissionSummaryAssembler assembler(PROCESSOR_NAME_CCU_MISSION, PROF_PATH);
    auto rows = std::make_shared<std::vector<Domain::CCUMissionSummaryData>>();
    rows->push_back({0, 1, 10, 100, 1234, 1.25, 200, "17,0", 0.00125});
    rows->push_back({1, 2, 20, 101, 0, 0.0, 201, "0", std::numeric_limits<double>::infinity()});
    ASSERT_TRUE(Infra::DataInventory::GetInstance().Inject(std::move(rows)));
    EXPECT_FALSE(assembler.Run());
    EXPECT_TRUE(Utils::File::GetOriginData(RESULT_PATH, {CCU_MISSION_SUMMARY_NAME}, {}).empty());
}

TEST_F(CCUSummaryAssemblerUTest, ShouldWriteV61ChannelBandwidthWithThreeDecimalRounding)
{
    auto rows = std::make_shared<std::vector<Domain::CCUChannelSummaryData>>();
    rows->push_back({0, 4, 1500, 4096.0, 1024.0, 4096.0 / 3});
    rows->push_back({1, 7, 2000, 0.0, 0.0, 0.0});
    ASSERT_TRUE(Infra::DataInventory::GetInstance().Inject(std::move(rows)));
    CCUChannelSummaryAssembler assembler(PROCESSOR_NAME_CCU_CHANNEL, PROF_PATH);
    ASSERT_TRUE(assembler.Run());
    const auto files = Utils::File::GetOriginData(RESULT_PATH, {CCU_CHANNEL_SUMMARY_NAME}, {});
    ASSERT_EQ(1UL, files.size());
    std::vector<std::string> lines;
    ASSERT_EQ(ANALYSIS_OK, Utils::FileReader(files[0]).ReadText(lines));
    ASSERT_EQ(3UL, lines.size());
    EXPECT_EQ("Device_id,Channel Id,Timestamp(us),Max Bandwidth(MB/s),Min Bandwidth(MB/s),Avg Bandwidth(MB/s)",
              lines[0]);
    EXPECT_EQ("0,4,1.500\t,4096.0,1024.0,1365.333", lines[1]);
    EXPECT_EQ("1,7,2.000\t,0,0,0", lines[2]);
}

TEST_F(CCUSummaryAssemblerUTest, ShouldExportChannelDelayAndLocalTimestamp)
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
    CCUChannelSummaryAssembler assembler(PROCESSOR_NAME_CCU_CHANNEL, PROF_PATH);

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

TEST_F(CCUSummaryAssemblerUTest, ShouldExportRowsAcrossCsvBatches)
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
    CCUChannelSummaryAssembler assembler(PROCESSOR_NAME_CCU_CHANNEL, PROF_PATH);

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

TEST_F(CCUSummaryAssemblerUTest, ShouldSkipMissingDataAndFailOnEmptyData)
{
    auto& inventory = Infra::DataInventory::GetInstance();
    CCUChannelSummaryAssembler assembler(PROCESSOR_NAME_CCU_CHANNEL, PROF_PATH);
    EXPECT_TRUE(assembler.Run());
    EXPECT_TRUE(Utils::File::GetOriginData(RESULT_PATH, {CCU_CHANNEL_SUMMARY_NAME}, {}).empty());

    ASSERT_TRUE(inventory.Inject(std::make_shared<std::vector<Domain::CCUChannelV62SummaryData>>()));
    EXPECT_FALSE(assembler.Run());
    EXPECT_TRUE(Utils::File::GetOriginData(RESULT_PATH, {CCU_CHANNEL_SUMMARY_NAME}, {}).empty());
}
}  // namespace
}  // namespace Application
}  // namespace Analysis
