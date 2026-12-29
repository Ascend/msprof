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

#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/data_process/ai_task/ccu_mission_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/ccu_summary_processor.h"
#include "analysis/csrc/domain/data_process/data_processor.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"

using namespace Analysis::Domain;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Infra;
using namespace Analysis::Utils;
using namespace Analysis::Application;
using namespace Analysis::Common;

namespace
{
const int DEPTH = 0;
const std::string BASE_PATH = "./ccu_processor_test";
const std::string PROF_PATH = File::PathJoin({BASE_PATH, "PROF_0"});
const std::string DEVICE_PATH = File::PathJoin({PROF_PATH, "device_0"});
const std::string DEVICE_SQLITE_PATH = File::PathJoin({DEVICE_PATH, SQLITE});
const std::string HOST_SQLITE_PATH = File::PathJoin({PROF_PATH, HOST, SQLITE});
const std::string CCU_DB_PATH = File::PathJoin({DEVICE_SQLITE_PATH, "ccu.db"});
const std::string CCU_ADD_INFO_DB_PATH = File::PathJoin({HOST_SQLITE_PATH, "ccu_add_info.db"});

const std::string MISSION_TABLE = "OriginMission";
const std::string CHANNEL_TABLE = "OriginChannel";
const std::string WAIT_TABLE = "CCUWaitSignalInfo";
const std::string GROUP_TABLE = "CCUGroupInfo";

using MissionSeedData =
    std::vector<std::tuple<uint32_t, uint32_t, uint16_t, uint16_t, uint32_t, uint64_t, uint64_t, uint64_t, uint64_t>>;
using ChannelSeedData = std::vector<std::tuple<uint16_t, uint64_t, uint64_t, uint64_t, uint64_t>>;
using WaitSeedData = OriCCUWaitSignalData;
using GroupSeedData =
    std::vector<std::tuple<uint32_t, uint32_t, uint16_t, uint16_t, std::string, std::string, std::string, uint64_t>>;

MissionSeedData BuildMissionData()
{
    return {{1, 10, 100, 200, 5, 0, 1000, 0, 4000},
            {1, 10, 100, 200, 6, 2000, 0, 6000, 0},
            {1, 10, 100, 200, 9, 2500, 0, 8000, 0}};
}

ChannelSeedData BuildChannelData()
{
    return {{4, 9000, 0, 0, 999}, {3, 3000, 0, 0, 88}, {4, 7500, 0, 0, 120}, {5, 9000, 0, 0, 999}};
}

WaitSeedData BuildWaitData() { return {{1, 10, 200, 0, 255, 3, 17}, {1, 10, 200, 0, 255, 4, 0}}; }

GroupSeedData BuildGroupData() { return {{1, 10, 100, 0, "SUM", "FP16", "FP16", 1024}}; }

nlohmann::json BuildContextRecord()
{
    return {// Use a tiny, self-consistent time base so fake syscnt data (1000~8000) won't be filtered out.
            {"startCollectionTimeBegin", "0"},
            {"endCollectionTimeEnd", "999999"},
            {"startClockMonotonicRaw", "0"},
            {"hostCntvct", "0"},
            {"devCntvct", "0"},
            {"CPU", {{{"Frequency", "1000.000000"}}}},
            {"DeviceInfo", {{{"hwts_frequency", "1000.000000"}}}},
            {"hostMonotonic", "0"},
            {"hostCntvctDiff", "0"}};
}

const CCUMissionTimelineData *FindByType(const std::vector<CCUMissionTimelineData> &datas, const std::string &type)
{
    for (const auto &data : datas)
    {
        if (data.timeType == type)
        {
            return &data;
        }
    }
    return nullptr;
}

const CCUMissionTimelineData *FindByStreamAndType(const std::vector<CCUMissionTimelineData> &datas, uint32_t streamId,
                                                  const std::string &type)
{
    for (const auto &data : datas)
    {
        if (data.streamId == streamId && data.timeType == type)
        {
            return &data;
        }
    }
    return nullptr;
}
}  // namespace

class CCUMissionProcessorUTest : public testing::Test
{
   protected:
    void SetUp() override
    {
        DataInventory::GetInstance().Reset();

        RebuildBaseDir();
        CreateCcuDb(BuildMissionData(), BuildChannelData(), true, true);
        CreateCcuAddInfoDb(BuildWaitData(), BuildGroupData(), true, true);
        MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(BuildContextRecord()));
    }

    void TearDown() override
    {
        GlobalMockObject::verify();
        MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
        MOCKER_CPP(&Context::GetSyscntConversionParams).reset();
        MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();
        MOCKER_CPP(&DataProcessor::SaveToDataInventory<CCUMissionTimelineData>).reset();
        MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();
        if (File::Check(BASE_PATH))
        {
            EXPECT_TRUE(File::RemoveDir(BASE_PATH, DEPTH));
        }
    }

    static void RebuildBaseDir()
    {
        if (File::Check(BASE_PATH))
        {
            File::RemoveDir(BASE_PATH, DEPTH);
        }
        EXPECT_TRUE(File::CreateDir(BASE_PATH));
        EXPECT_TRUE(File::CreateDir(PROF_PATH));
        EXPECT_TRUE(File::CreateDir(DEVICE_PATH));
        EXPECT_TRUE(File::CreateDir(DEVICE_SQLITE_PATH));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH, HOST})));
        EXPECT_TRUE(File::CreateDir(HOST_SQLITE_PATH));
    }

    static void CreateCcuDb(const MissionSeedData &missionData, const ChannelSeedData &channelData,
                            bool createMissionTable, bool createChannelTable)
    {
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, CCU_DB_PATH);
        if (createMissionTable)
        {
            std::vector<TableColumn> missionCols{
                {"stream_id", SQL_INTEGER_TYPE},     {"task_id", SQL_INTEGER_TYPE},
                {"lp_instr_id", SQL_INTEGER_TYPE},   {"setckebit_instr_id", SQL_INTEGER_TYPE},
                {"rel_id", SQL_INTEGER_TYPE},        {"setckebit_start_time", SQL_INTEGER_TYPE},
                {"lp_start_time", SQL_INTEGER_TYPE}, {"rel_end_time", SQL_INTEGER_TYPE},
                {"lp_end_time", SQL_INTEGER_TYPE}};
            EXPECT_TRUE(dbRunner->CreateTable(MISSION_TABLE, missionCols));
            if (!missionData.empty())
            {
                EXPECT_TRUE(dbRunner->InsertData(MISSION_TABLE, missionData));
            }
        }
        if (createChannelTable)
        {
            std::vector<TableColumn> channelCols{{"channel_id", SQL_INTEGER_TYPE},
                                                 {"timestamp", SQL_INTEGER_TYPE},
                                                 {"max_bw", SQL_INTEGER_TYPE},
                                                 {"min_bw", SQL_INTEGER_TYPE},
                                                 {"avg_bw", SQL_INTEGER_TYPE}};
            EXPECT_TRUE(dbRunner->CreateTable(CHANNEL_TABLE, channelCols));
            if (!channelData.empty())
            {
                EXPECT_TRUE(dbRunner->InsertData(CHANNEL_TABLE, channelData));
            }
        }
    }

    static void CreateCcuAddInfoDb(const WaitSeedData &waitData, const GroupSeedData &groupData, bool createWaitTable,
                                   bool createGroupTable)
    {
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, CCU_ADD_INFO_DB_PATH);
        if (createWaitTable)
        {
            std::vector<TableColumn> waitCols{{"stream_id", SQL_INTEGER_TYPE}, {"task_id", SQL_INTEGER_TYPE},
                                              {"instr_id", SQL_INTEGER_TYPE},  {"die_id", SQL_INTEGER_TYPE},
                                              {"mask", SQL_INTEGER_TYPE},      {"channel_id", SQL_INTEGER_TYPE},
                                              {"remote_rank_id", SQL_INTEGER_TYPE}};
            EXPECT_TRUE(dbRunner->CreateTable(WAIT_TABLE, waitCols));
            if (!waitData.empty())
            {
                EXPECT_TRUE(dbRunner->InsertData(WAIT_TABLE, waitData));
            }
        }
        if (createGroupTable)
        {
            std::vector<TableColumn> groupCols{{"stream_id", SQL_INTEGER_TYPE},     {"task_id", SQL_INTEGER_TYPE},
                                               {"instr_id", SQL_INTEGER_TYPE},      {"die_id", SQL_INTEGER_TYPE},
                                               {"reduce_op_type", SQL_TEXT_TYPE},   {"input_data_type", SQL_TEXT_TYPE},
                                               {"output_data_type", SQL_TEXT_TYPE}, {"data_size", SQL_INTEGER_TYPE}};
            EXPECT_TRUE(dbRunner->CreateTable(GROUP_TABLE, groupCols));
            if (!groupData.empty())
            {
                EXPECT_TRUE(dbRunner->InsertData(GROUP_TABLE, groupData));
            }
        }
    }
};

TEST_F(CCUMissionProcessorUTest, TestRunShouldReturnTrueWhenProcessorRunSuccess)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    CCUMissionProcessor processor(PROF_PATH);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_CCU_MISSION));

    auto ccuData = dataInventory.GetPtr<std::vector<CCUMissionTimelineData>>();
    ASSERT_NE(nullptr, ccuData);
    ASSERT_EQ(2ul, ccuData->size());

    const auto *loopData = FindByType(*ccuData, CCU_TIME_TYPE_LOOP_GROUP);
    ASSERT_NE(nullptr, loopData);
    EXPECT_EQ(100, loopData->instructionId);
    EXPECT_TRUE(loopData->hasDataSize);
    EXPECT_EQ(1024u, loopData->dataSize);
    EXPECT_TRUE(loopData->hasReduceInfo);
    EXPECT_EQ("SUM", loopData->reduceOpType);

    const auto *waitData = FindByType(*ccuData, CCU_TIME_TYPE_WAIT);
    ASSERT_NE(nullptr, waitData);
    EXPECT_EQ(200, waitData->instructionId);
    EXPECT_EQ((std::vector<uint32_t>{17, 0}), waitData->notifyRankIds);
    EXPECT_TRUE(waitData->hasMask);
    EXPECT_EQ(255u, waitData->mask);
    EXPECT_TRUE(waitData->hasDelayChannel);
    EXPECT_EQ(4, waitData->maxDelayChannel);
    EXPECT_EQ(120u, waitData->maxChannelDelay);
}

TEST_F(CCUMissionProcessorUTest, MissionSummaryKeepsRawRowsAndMatchesRanksInReportOrder)
{
    CCUMissionProcessor processor(PROF_PATH);
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_CCU_MISSION));
    const auto rows = DataInventory::GetInstance().GetPtr<std::vector<CCUMissionSummaryData>>();
    ASSERT_NE(nullptr, rows);
    ASSERT_EQ(3U, rows->size());
    EXPECT_EQ(1000U, rows->at(0).timestamp);
    EXPECT_DOUBLE_EQ(3.0, rows->at(0).durationUs);
    EXPECT_TRUE(rows->at(0).notifyRankIds.empty());
    EXPECT_EQ(0U, rows->at(1).timestamp);
    EXPECT_EQ(200U, rows->at(1).notifyInstrId);
    EXPECT_EQ("17,0", rows->at(1).notifyRankIds);
    EXPECT_EQ("17,0", rows->at(2).notifyRankIds);
    EXPECT_DOUBLE_EQ(4.0, rows->at(1).notifyDurationUs);
    EXPECT_DOUBLE_EQ(5.5, rows->at(2).notifyDurationUs);

    const auto events = DataInventory::GetInstance().GetPtr<std::vector<CCUMissionTimelineData>>();
    ASSERT_NE(nullptr, events);
    ASSERT_EQ(2U, events->size());
    const auto *wait = FindByType(*events, CCU_TIME_TYPE_WAIT);
    ASSERT_NE(nullptr, wait);
    EXPECT_EQ(2500U, wait->timestamp);
    EXPECT_DOUBLE_EQ(5500.0, wait->duration);
    EXPECT_EQ((std::vector<uint32_t>{17, 0}), wait->notifyRankIds);
}

TEST_F(CCUMissionProcessorUTest, SummaryAndTimelineShareRawSamplesWithoutLosingEitherTimeRange)
{
    auto &inventory = DataInventory::GetInstance();
    auto missions = std::make_shared<std::vector<CcuMissionRow>>();
    missions->push_back({1, 10, 100, 1234, 2456, 200, 2500, 8000});
    missions->push_back({1, 10, 101, 0, 0, 201, 0, 0});
    missions->push_back({2, 10, 102, 0, 0, 200, 5000, 5500});
    ASSERT_TRUE(inventory.Inject(std::move(missions), 0));
    auto signals = std::make_shared<std::vector<CcuWaitSignalRow>>();
    signals->push_back({1, 10, 200, 0, 255, 3, UINT32_MAX});
    signals->push_back({1, 10, 200, 0, 255, 4, 0});
    signals->push_back({1, 11, 200, 0, 255, 5, 6});
    ASSERT_TRUE(inventory.Inject(std::move(signals), HOST_ID));

    ASSERT_TRUE(CCUMissionProcessor(PROF_PATH).Run(PROCESSOR_NAME_CCU_MISSION));
    const auto rows = inventory.GetPtr<std::vector<CCUMissionSummaryData>>();
    ASSERT_NE(nullptr, rows);
    ASSERT_EQ(3U, rows->size());
    EXPECT_EQ(1234U, rows->front().timestamp);
    EXPECT_DOUBLE_EQ(1.222, rows->front().durationUs);
    EXPECT_DOUBLE_EQ(5.5, rows->front().notifyDurationUs);
    EXPECT_EQ("0", rows->front().notifyRankIds);
    EXPECT_TRUE(rows->at(1).notifyRankIds.empty());
    EXPECT_TRUE(rows->at(2).notifyRankIds.empty());

    const auto events = inventory.GetPtr<std::vector<CCUMissionTimelineData>>();
    ASSERT_NE(nullptr, events);
    ASSERT_EQ(2U, events->size());
    const auto *wait = FindByStreamAndType(*events, 1, CCU_TIME_TYPE_WAIT);
    ASSERT_NE(nullptr, wait);
    EXPECT_EQ(2500U, wait->timestamp);
}

TEST_F(CCUMissionProcessorUTest, ChannelSummaryUsesInverseDelayAndSkipsZeroTimestamps)
{
    RebuildBaseDir();
    CreateCcuDb({}, {{3, 0, 50, 10, 30}, {4, 1500, 4000, 1000, 3000}, {5, 2000, 0, 0, 0}}, false, true);
    ASSERT_TRUE(CCUChannelSummaryProcessor(PROF_PATH).Run(PROCESSOR_NAME_CCU_CHANNEL));
    const auto rows = DataInventory::GetInstance().GetPtr<std::vector<CCUChannelSummaryData>>();
    ASSERT_NE(nullptr, rows);
    ASSERT_EQ(2U, rows->size());
    EXPECT_EQ(4U, rows->front().channelId);
    EXPECT_EQ(1500U, rows->front().timestamp);
    EXPECT_DOUBLE_EQ(4096.0, rows->front().maxBandwidth);
    EXPECT_DOUBLE_EQ(1024.0, rows->front().minBandwidth);
    EXPECT_DOUBLE_EQ(4096.0 / 3, rows->front().avgBandwidth);
    EXPECT_DOUBLE_EQ(0.0, rows->back().avgBandwidth);
    ASSERT_TRUE(CCUMissionProcessor(PROF_PATH).Run(PROCESSOR_NAME_CCU_MISSION));
    EXPECT_EQ(nullptr, DataInventory::GetInstance().GetPtr<std::vector<CCUMissionSummaryData>>());
}

TEST_F(CCUMissionProcessorUTest, SummaryPrefersCachedChannelAndAllowsMissingWaitInfo)
{
    RebuildBaseDir();
    CreateCcuDb(BuildMissionData(), BuildChannelData(), true, true);
    auto &inventory = DataInventory::GetInstance();
    auto channels = std::make_shared<std::vector<CcuChannelRow>>();
    channels->push_back({7, 3000, 8000, 2000, 4000});
    ASSERT_TRUE(inventory.Inject(std::move(channels), 0));
    ASSERT_TRUE(CCUChannelSummaryProcessor(PROF_PATH).Run(PROCESSOR_NAME_CCU_CHANNEL));
    const auto rows = inventory.GetPtr<std::vector<CCUChannelSummaryData>>();
    ASSERT_NE(nullptr, rows);
    ASSERT_EQ(1U, rows->size());
    EXPECT_EQ(7U, rows->front().channelId);
    EXPECT_DOUBLE_EQ(2048.0, rows->front().maxBandwidth);
    EXPECT_DOUBLE_EQ(512.0, rows->front().minBandwidth);
    ASSERT_TRUE(CCUMissionProcessor(PROF_PATH).Run(PROCESSOR_NAME_CCU_MISSION));
    const auto missions = inventory.GetPtr<std::vector<CCUMissionSummaryData>>();
    ASSERT_NE(nullptr, missions);
    ASSERT_EQ(3U, missions->size());
    EXPECT_TRUE(missions->back().notifyRankIds.empty());
}

TEST_F(CCUMissionProcessorUTest, ShouldUseCachedMissionWithDatabaseChannel)
{
    auto &inventory = DataInventory::GetInstance();
    auto missions = std::make_shared<std::vector<CcuMissionRow>>();
    missions->push_back({1, 10, 100, 0, 0, 200, 2500, 8000});
    ASSERT_TRUE(inventory.Inject(std::move(missions), 0));

    CCUMissionProcessor processor(PROF_PATH);
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_CCU_MISSION));
    const auto events = inventory.GetPtr<std::vector<CCUMissionTimelineData>>();
    ASSERT_NE(nullptr, events);
    ASSERT_EQ(1U, events->size());
    EXPECT_EQ(CCU_TIME_TYPE_WAIT, events->front().timeType);
    EXPECT_EQ(120U, events->front().maxChannelDelay);
}

TEST_F(CCUMissionProcessorUTest, EmptyMissionCacheShouldSupersedePersistedRowsForBothOutputs)
{
    auto &inventory = DataInventory::GetInstance();
    ASSERT_TRUE(inventory.Inject(std::make_shared<std::vector<CcuMissionRow>>(), 0));
    ASSERT_TRUE(CCUMissionProcessor(PROF_PATH).Run(PROCESSOR_NAME_CCU_MISSION));
    EXPECT_EQ(nullptr, inventory.GetPtr<std::vector<CCUMissionTimelineData>>());
    EXPECT_EQ(nullptr, inventory.GetPtr<std::vector<CCUMissionSummaryData>>());
}

TEST_F(CCUMissionProcessorUTest, InvalidDevicePathShouldFailBeforeUsingTheDefaultInventoryKey)
{
    ASSERT_TRUE(File::RemoveDir(DEVICE_PATH, DEPTH));
    ASSERT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH, DEVICE_PREFIX + std::to_string(INVALID_DEVICE_ID)})));
    ASSERT_TRUE(DataInventory::GetInstance().Inject(std::make_shared<std::vector<CcuMissionRow>>()));
    EXPECT_FALSE(CCUMissionProcessor(PROF_PATH).Run(PROCESSOR_NAME_CCU_MISSION));
}

TEST_F(CCUMissionProcessorUTest, ShouldUseCachedChannelWithDatabaseMission)
{
    auto &inventory = DataInventory::GetInstance();
    auto channels = std::make_shared<std::vector<CcuChannelRow>>();
    channels->push_back({3, 3000, 0, 0, 333});
    ASSERT_TRUE(inventory.Inject(std::move(channels), 0));

    CCUMissionProcessor processor(PROF_PATH);
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_CCU_MISSION));
    const auto events = inventory.GetPtr<std::vector<CCUMissionTimelineData>>();
    ASSERT_NE(nullptr, events);
    const auto *wait = FindByType(*events, CCU_TIME_TYPE_WAIT);
    ASSERT_NE(nullptr, wait);
    EXPECT_EQ(3, wait->maxDelayChannel);
    EXPECT_EQ(333U, wait->maxChannelDelay);
}

TEST_F(CCUMissionProcessorUTest, ShouldPreferInventoryRanksWhenWaitTableHasDifferentRanks)
{
    auto &inventory = DataInventory::GetInstance();
    auto signals = std::make_shared<std::vector<CcuWaitSignalRow>>();
    signals->push_back({1, 10, 200, 0, 255, 3, 7});
    ASSERT_TRUE(inventory.Inject(std::move(signals), HOST_ID));

    CCUMissionProcessor processor(PROF_PATH);
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_CCU_MISSION));
    const auto events = inventory.GetPtr<std::vector<CCUMissionTimelineData>>();
    ASSERT_NE(nullptr, events);
    const auto *wait = FindByType(*events, CCU_TIME_TYPE_WAIT);
    ASSERT_NE(nullptr, wait);
    EXPECT_EQ((std::vector<uint32_t>{7}), wait->notifyRankIds);
}

TEST_F(CCUMissionProcessorUTest, ShouldOmitNullRankAndKeepRankZeroWhenReadingWaitTable)
{
    DBRunner runner(CCU_ADD_INFO_DB_PATH);
    ASSERT_TRUE(runner.UpdateData("UPDATE " + WAIT_TABLE + " SET remote_rank_id = NULL WHERE channel_id = 3"));

    CCUMissionProcessor processor(PROF_PATH);
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_CCU_MISSION));
    const auto events = DataInventory::GetInstance().GetPtr<std::vector<CCUMissionTimelineData>>();
    ASSERT_NE(nullptr, events);
    const auto *wait = FindByType(*events, CCU_TIME_TYPE_WAIT);
    ASSERT_NE(nullptr, wait);
    EXPECT_EQ((std::vector<uint32_t>{0}), wait->notifyRankIds);
    const auto summary = DataInventory::GetInstance().GetPtr<std::vector<CCUMissionSummaryData>>();
    ASSERT_NE(nullptr, summary);
    ASSERT_EQ(3U, summary->size());
    EXPECT_EQ("0", summary->at(1).notifyRankIds);
    EXPECT_EQ("0", summary->at(2).notifyRankIds);
}

TEST_F(CCUMissionProcessorUTest, TestRunShouldUsePrefixMaxDelayForChannelZero)
{
    std::shared_ptr<DBRunner> ccuDbRunner;
    MAKE_SHARED_RETURN_VOID(ccuDbRunner, DBRunner, CCU_DB_PATH);
    ChannelSeedData channelData{{0, 7900, 0, 0, 77},  {4, 7500, 0, 0, 150}, {0, 7000, 0, 0, 75},  {0, 7000, 0, 0, 150},
                                {0, 8000, 0, 0, 999}, {0, 8000, 0, 0, 500}, {0, 9000, 0, 0, 1000}};
    EXPECT_TRUE(ccuDbRunner->DeleteData("DELETE FROM " + CHANNEL_TABLE));
    EXPECT_TRUE(ccuDbRunner->InsertData(CHANNEL_TABLE, channelData));

    std::shared_ptr<DBRunner> addInfoDbRunner;
    MAKE_SHARED_RETURN_VOID(addInfoDbRunner, DBRunner, CCU_ADD_INFO_DB_PATH);
    WaitSeedData waitData{{1, 10, 200, 0, 255, 4, 17}, {1, 10, 200, 0, 255, 0, 0}, {1, 10, 200, 0, 255, 0, 17}};
    EXPECT_TRUE(addInfoDbRunner->DeleteData("DELETE FROM " + WAIT_TABLE));
    EXPECT_TRUE(addInfoDbRunner->InsertData(WAIT_TABLE, waitData));

    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    CCUMissionProcessor processor(PROF_PATH);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_CCU_MISSION));

    auto ccuData = dataInventory.GetPtr<std::vector<CCUMissionTimelineData>>();
    ASSERT_NE(nullptr, ccuData);
    const auto *waitTimelineData = FindByType(*ccuData, CCU_TIME_TYPE_WAIT);
    ASSERT_NE(nullptr, waitTimelineData);
    EXPECT_EQ((std::vector<uint32_t>{17, 0, 17}), waitTimelineData->notifyRankIds);
    EXPECT_TRUE(waitTimelineData->hasDelayChannel);
    EXPECT_EQ(0, waitTimelineData->maxDelayChannel);
    EXPECT_EQ(150u, waitTimelineData->maxChannelDelay);
}

TEST_F(CCUMissionProcessorUTest, TestRunShouldIncludeStreamIdWhenAssociatingHostAddInfo)
{
    std::shared_ptr<DBRunner> ccuDbRunner;
    MAKE_SHARED_RETURN_VOID(ccuDbRunner, DBRunner, CCU_DB_PATH);
    MissionSeedData missionData{{1, 10, 100, 0, 0, 0, 1000, 0, 4000},
                                {1, 10, 0, 200, 5, 2000, 0, 6000, 0},
                                {70000, 10, 100, 0, 0, 0, 1000, 0, 4000},
                                {70000, 10, 0, 200, 6, 2000, 0, 6000, 0}};
    EXPECT_TRUE(ccuDbRunner->DeleteData("DELETE FROM " + MISSION_TABLE));
    EXPECT_TRUE(ccuDbRunner->InsertData(MISSION_TABLE, missionData));

    std::shared_ptr<DBRunner> addInfoDbRunner;
    MAKE_SHARED_RETURN_VOID(addInfoDbRunner, DBRunner, CCU_ADD_INFO_DB_PATH);
    WaitSeedData waitData{{70000, 10, 200, 0, 255, 3, 0}, {70000, 10, 200, 0, 255, 4, UINT32_MAX}};
    GroupSeedData groupData{{70000, 10, 100, 0, "SUM", "FP16", "FP16", 1024}};
    EXPECT_TRUE(addInfoDbRunner->DeleteData("DELETE FROM " + WAIT_TABLE));
    EXPECT_TRUE(addInfoDbRunner->InsertData(WAIT_TABLE, waitData));
    EXPECT_TRUE(addInfoDbRunner->DeleteData("DELETE FROM " + GROUP_TABLE));
    EXPECT_TRUE(addInfoDbRunner->InsertData(GROUP_TABLE, groupData));

    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    CCUMissionProcessor processor(PROF_PATH);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_CCU_MISSION));

    auto ccuData = dataInventory.GetPtr<std::vector<CCUMissionTimelineData>>();
    ASSERT_NE(nullptr, ccuData);
    ASSERT_EQ(4ul, ccuData->size());
    const auto *streamOneLoop = FindByStreamAndType(*ccuData, 1, CCU_TIME_TYPE_LOOP_GROUP);
    const auto *streamLargeLoop = FindByStreamAndType(*ccuData, 70000, CCU_TIME_TYPE_LOOP_GROUP);
    const auto *streamOneWait = FindByStreamAndType(*ccuData, 1, CCU_TIME_TYPE_WAIT);
    const auto *streamLargeWait = FindByStreamAndType(*ccuData, 70000, CCU_TIME_TYPE_WAIT);
    ASSERT_NE(nullptr, streamOneLoop);
    ASSERT_NE(nullptr, streamLargeLoop);
    ASSERT_NE(nullptr, streamOneWait);
    ASSERT_NE(nullptr, streamLargeWait);
    EXPECT_FALSE(streamOneLoop->hasDataSize);
    EXPECT_TRUE(streamLargeLoop->hasDataSize);
    EXPECT_FALSE(streamOneWait->hasMask);
    EXPECT_TRUE(streamOneWait->notifyRankIds.empty());
    EXPECT_EQ((std::vector<uint32_t>{0}), streamLargeWait->notifyRankIds);
    EXPECT_TRUE(streamLargeWait->hasMask);
}

TEST_F(CCUMissionProcessorUTest, TestRunShouldOmitLoopBandwidthForNonpositiveDuration)
{
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, CCU_DB_PATH);
    MissionSeedData missionData{{1, 10, 100, 0, 0, 0, 4000, 0, 1000}};
    EXPECT_TRUE(dbRunner->DeleteData("DELETE FROM " + MISSION_TABLE));
    EXPECT_TRUE(dbRunner->InsertData(MISSION_TABLE, missionData));

    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    CCUMissionProcessor processor(PROF_PATH);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_CCU_MISSION));

    auto ccuData = dataInventory.GetPtr<std::vector<CCUMissionTimelineData>>();
    ASSERT_NE(nullptr, ccuData);
    ASSERT_EQ(1ul, ccuData->size());
    EXPECT_DOUBLE_EQ(0.0, ccuData->front().duration);
    EXPECT_TRUE(ccuData->front().hasDataSize);
    EXPECT_FALSE(ccuData->front().hasBandwidth);
}

TEST_F(CCUMissionProcessorUTest, TestRunShouldIgnoreChannelSamplesAtOrAfterMissionEnd)
{
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, CCU_DB_PATH);
    ChannelSeedData channelData{{3, 8000, 0, 0, 88}, {4, 9000, 0, 0, 120}};
    EXPECT_TRUE(dbRunner->DeleteData("DELETE FROM " + CHANNEL_TABLE));
    EXPECT_TRUE(dbRunner->InsertData(CHANNEL_TABLE, channelData));

    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    CCUMissionProcessor processor(PROF_PATH);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_CCU_MISSION));

    auto ccuData = dataInventory.GetPtr<std::vector<CCUMissionTimelineData>>();
    ASSERT_NE(nullptr, ccuData);
    const auto *waitData = FindByType(*ccuData, CCU_TIME_TYPE_WAIT);
    ASSERT_NE(nullptr, waitData);
    EXPECT_FALSE(waitData->hasDelayChannel);
}

TEST_F(CCUMissionProcessorUTest, TestRunShouldReturnFalseWhenGetSyscntConversionParamsFailed)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    CCUMissionProcessor processor(PROF_PATH);
    MOCKER_CPP(&Context::GetSyscntConversionParams).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_CCU_MISSION));
}

TEST_F(CCUMissionProcessorUTest, TestRunShouldReturnFalseWhenGetProfTimeRecordInfoFailed)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    CCUMissionProcessor processor(PROF_PATH);
    MOCKER_CPP(&Context::GetSyscntConversionParams).stubs().will(returnValue(true));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_CCU_MISSION));
}

TEST_F(CCUMissionProcessorUTest, TestRunShouldReturnTrueWhenMissionTableNotExist)
{
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, CCU_DB_PATH);
    EXPECT_TRUE(dbRunner->DropTable(MISSION_TABLE));

    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    CCUMissionProcessor processor(PROF_PATH);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_CCU_MISSION));
    auto ccuData = dataInventory.GetPtr<std::vector<CCUMissionTimelineData>>();
    EXPECT_EQ(nullptr, ccuData);
}

TEST_F(CCUMissionProcessorUTest, TestRunShouldReturnTrueWhenOriginChannelTableNotExist)
{
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, CCU_DB_PATH);
    EXPECT_TRUE(dbRunner->DropTable(CHANNEL_TABLE));

    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    CCUMissionProcessor processor(PROF_PATH);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_CCU_MISSION));

    auto ccuData = dataInventory.GetPtr<std::vector<CCUMissionTimelineData>>();
    ASSERT_NE(nullptr, ccuData);
    const auto *waitData = FindByType(*ccuData, CCU_TIME_TYPE_WAIT);
    ASSERT_NE(nullptr, waitData);
    EXPECT_FALSE(waitData->hasDelayChannel);
}

TEST_F(CCUMissionProcessorUTest, TestRunShouldReturnTrueWhenLoopGroupWithoutGroupInfo)
{
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, CCU_ADD_INFO_DB_PATH);
    EXPECT_TRUE(dbRunner->DropTable(GROUP_TABLE));

    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    CCUMissionProcessor processor(PROF_PATH);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_CCU_MISSION));

    auto ccuData = dataInventory.GetPtr<std::vector<CCUMissionTimelineData>>();
    ASSERT_NE(nullptr, ccuData);
    const auto *loopData = FindByType(*ccuData, CCU_TIME_TYPE_LOOP_GROUP);
    ASSERT_NE(nullptr, loopData);
    EXPECT_FALSE(loopData->hasDataSize);
    EXPECT_FALSE(loopData->hasReduceInfo);
    EXPECT_FALSE(loopData->hasBandwidth);
}

TEST_F(CCUMissionProcessorUTest, TestRunShouldReturnTrueWhenLoopGroupWithReservedReduceOpType)
{
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, CCU_ADD_INFO_DB_PATH);
    GroupSeedData reservedGroup{{1, 10, 100, 0, "RESERVED", "FP16", "FP16", 1024}};
    EXPECT_TRUE(dbRunner->DeleteData("DELETE FROM " + GROUP_TABLE));
    EXPECT_TRUE(dbRunner->InsertData(GROUP_TABLE, reservedGroup));

    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    CCUMissionProcessor processor(PROF_PATH);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_CCU_MISSION));

    auto ccuData = dataInventory.GetPtr<std::vector<CCUMissionTimelineData>>();
    ASSERT_NE(nullptr, ccuData);
    const auto *loopData = FindByType(*ccuData, CCU_TIME_TYPE_LOOP_GROUP);
    ASSERT_NE(nullptr, loopData);
    EXPECT_TRUE(loopData->hasDataSize);
    EXPECT_FALSE(loopData->hasReduceInfo);
}

TEST_F(CCUMissionProcessorUTest, TestRunShouldReturnFalseWhenSaveDataFailed)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    CCUMissionProcessor processor(PROF_PATH);
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<CCUMissionTimelineData>).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_CCU_MISSION));
}

TEST_F(CCUMissionProcessorUTest, TestRunShouldReturnFalseWhenConstructDBRunnerFailed)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    CCUMissionProcessor processor(PROF_PATH);
    MOCKER_CPP(&DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_CCU_MISSION));
}
