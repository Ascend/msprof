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
#include "analysis/csrc/domain/data_process/system/netdev_stats_processor.h"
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
const std::string NETDEV_STATS_DIR = "./netdev_stats";
const std::string DEVICE_SUFFIX = "device_0";
const std::string DB_SUFFIX = "netdev_stats.db";
const std::string PROF_DIR = File::PathJoin({NETDEV_STATS_DIR, "./PROF_0"});
const std::string TABLE_NAME = "NetDevStatsOriginalData";
using NetDevStatsDbRow =
    std::tuple<uint32_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
               uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t>;
const std::vector<NetDevStatsDbRow> NETDEV_STATS_DATA = {
    {0, 980786977706530, 0, 0, 17796736595950, 17797559020889, 0, 0, 274242073, 274303721, 0, 0, 0, 0, 1, 204259156,
     973908035},
    {0, 980786998329570, 0, 0, 17796882062126, 17797704121835, 0, 0, 274277663, 274339400, 0, 0, 0, 0, 1, 204259156,
     973908095},
    {0, 980787018980370, 0, 0, 17797020908040, 17797843358981, 0, 0, 274313612, 274375272, 0, 0, 0, 0, 1, 204259156,
     973908155},
    {0, 980787039603220, 0, 0, 17797182596918, 17798005028585, 0, 0, 274331142, 274392820, 0, 0, 0, 0, 1, 204259156,
     973908215},
    {0, 980787060338640, 0, 0, 17797351380400, 17798173809359, 0, 0, 274396608, 274458312, 0, 0, 0, 0, 1, 204259156,
     973908215}};
}  // namespace
class NetDevStatsProcessorUTest : public testing::Test
{
   protected:
    static void SetUpTestCase()
    {
        GlobalMockObject::verify();
        EXPECT_TRUE(File::CreateDir(NETDEV_STATS_DIR));
        EXPECT_TRUE(File::CreateDir(PROF_DIR));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_DIR, DEVICE_SUFFIX})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_DIR, DEVICE_SUFFIX, SQLITE})));
        EXPECT_TRUE(CreateNetDevStatsDB(File::PathJoin({PROF_DIR, DEVICE_SUFFIX, SQLITE, DB_SUFFIX})));
        nlohmann::json record = {
            {"startCollectionTimeBegin", "1701069323851824"},
            {"endCollectionTimeEnd", "1701069338041681"},
            {"startClockMonotonicRaw", "36470610791630"},
            {"hostMonotonic", "36471130547330"},
            {"devMonotonic", "36471130547330"},
            {"CPU", {{{"Frequency", "100.000000"}}}},
        };
        MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    }

    static bool CreateNetDevStatsDB(const std::string &dbPath)
    {
        std::shared_ptr<NetDevStatsDB> database;
        MAKE_SHARED0_RETURN_VALUE(database, NetDevStatsDB, false);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VALUE(dbRunner, DBRunner, false, dbPath);
        EXPECT_TRUE(dbRunner->CreateTable(TABLE_NAME, database->GetTableCols(TABLE_NAME)));
        EXPECT_TRUE(dbRunner->InsertData(TABLE_NAME, NETDEV_STATS_DATA));
        return true;
    }

    static void TearDownTestCase()
    {
        EXPECT_TRUE(File::RemoveDir(NETDEV_STATS_DIR, 0));
        GlobalMockObject::verify();
    }
};

TEST_F(NetDevStatsProcessorUTest, TestRunShouldReturnTrueWhenRunSuccess)
{
    DataInventory::GetInstance().Reset();
    auto processor = NetDevStatsProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_NETDEV_STATS));
}

TEST_F(NetDevStatsProcessorUTest, FewerThanTwoSamplesCannotProduceEventData)
{
    DataInventory::GetInstance().Reset();
    for (size_t sampleCount : {0UL, 1UL})
    {
        const auto profile = File::PathJoin({NETDEV_STATS_DIR, "PROF_" + std::to_string(sampleCount) + "_samples"});
        const auto device = File::PathJoin({profile, DEVICE_SUFFIX});
        const auto sqliteDir = File::PathJoin({device, SQLITE});
        ASSERT_TRUE(File::CreateDir(profile));
        ASSERT_TRUE(File::CreateDir(device));
        ASSERT_TRUE(File::CreateDir(sqliteDir));
        NetDevStatsDB database;
        DBRunner runner(File::PathJoin({sqliteDir, DB_SUFFIX}));
        ASSERT_TRUE(runner.CreateTable(TABLE_NAME, database.GetTableCols(TABLE_NAME)));
        if (sampleCount == 1)
        {
            ASSERT_TRUE(runner.InsertData(TABLE_NAME, std::vector<NetDevStatsDbRow>{NETDEV_STATS_DATA.front()}));
        }

        NetDevStatsProcessor processor(profile);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NETDEV_STATS));
        EXPECT_EQ(nullptr, dataInventory.GetPtr<std::vector<NetDevStatsEventData>>());
        EXPECT_TRUE(File::RemoveDir(profile, 0));
    }
}

TEST_F(NetDevStatsProcessorUTest, MissingFormalTableAfterFailedParseFails)
{
    DataInventory::GetInstance().Reset();
    const auto profile = File::PathJoin({NETDEV_STATS_DIR, "PROF_missing_netdev"});
    const auto device = File::PathJoin({profile, DEVICE_SUFFIX});
    const auto sqliteDir = File::PathJoin({device, SQLITE});
    ASSERT_TRUE(File::CreateDir(profile));
    ASSERT_TRUE(File::CreateDir(device));
    ASSERT_TRUE(File::CreateDir(sqliteDir));
    DBRunner runner(File::PathJoin({sqliteDir, DB_SUFFIX}));
    ASSERT_TRUE(runner.CreateTable("NetDevStatsOriginalDataStage_interrupted", {{"value", "INTEGER"}}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    NetDevStatsProcessor processor(profile);
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NETDEV_STATS));
    EXPECT_TRUE(File::RemoveDir(profile, 0));
}

TEST_F(NetDevStatsProcessorUTest, TestRunShouldReturnFalseWhenGetOriginalDataFailed)
{
    DataInventory::GetInstance().Reset();
    auto processor = NetDevStatsProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NETDEV_STATS));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();
    // make DBRunner shared ptr failed
    MOCKER_CPP(&DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NETDEV_STATS));
    MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();
    // db里面表不存在
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).stubs().will(returnValue(CHECK_FAILED));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NETDEV_STATS));
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).reset();
}

TEST_F(NetDevStatsProcessorUTest, TestRunShouldReturnFalseWhenProcessDataFailed)
{
    DataInventory::GetInstance().Reset();
    auto processor = NetDevStatsProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    // QueryData failed
    // Keep the table-existence check successful so QueryCmd fails in ProcessData.
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).stubs().will(returnValue(CHECK_SUCCESS));
    MOCKER_CPP(&Analysis::Infra::Connection::QueryCmd).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NETDEV_STATS));
    MOCKER_CPP(&Analysis::Infra::Connection::QueryCmd).reset();
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).reset();
    // Reserve failed
    Analysis::Test::StubReserveFailureForVector<std::vector<NetDevStatsEventData>>();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NETDEV_STATS));
    Analysis::Test::ResetReserveFailureForVector<std::vector<NetDevStatsEventData>>();
    // SaveToDataInventory failed
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<NetDevStatsEventData>).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NETDEV_STATS));
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<NetDevStatsEventData>).reset();
}

TEST_F(NetDevStatsProcessorUTest, TestRunShouldReturnFalseWhenComputeEventDataFailed)
{
    DataInventory::GetInstance().Reset();
    auto processor = NetDevStatsProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    // 取到的数据为空
    MOCKER_CPP(&std::vector<NetDevStatsEventData>::empty).stubs().will(returnValue(true));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NETDEV_STATS));
    MOCKER_CPP(&std::vector<NetDevStatsEventData>::empty).reset();
}

TEST_F(NetDevStatsProcessorUTest, TestRunShouldReturnFalseWhenProcessSingleDeviceFailed)
{
    DataInventory::GetInstance().Reset();
    auto processor = NetDevStatsProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();

    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).stubs().will(returnValue(static_cast<uint16_t>(UINT16_MAX)));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NETDEV_STATS));
    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).reset();
}

TEST_F(NetDevStatsProcessorUTest, TestRunShouldComputeByteDiffAndBandwidthBetweenSamples)
{
    DataInventory::GetInstance().Reset();
    auto processor = NetDevStatsProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_NETDEV_STATS));
    auto res = dataInventory.GetPtr<std::vector<NetDevStatsEventData>>();
    ASSERT_NE(res, nullptr);
    // N 个采样产生 N-1 个相邻差分事件
    ASSERT_EQ(res->size(), NETDEV_STATS_DATA.size() - 1);

    // NetDevStatsDbRow: 0=device_id 1=timestamp 4=mac_tx_oct 5=mac_rx_oct 8=roce_tx_pkt
    // 9=roce_rx_pkt 15=nic_tx_oct 16=nic_rx_oct
    const auto &pre = NETDEV_STATS_DATA[0];
    const auto &cur = NETDEV_STATS_DATA[1];
    const double duration = static_cast<double>(std::get<1>(cur) - std::get<1>(pre)) / NS_TO_S;
    ASSERT_GT(duration, 0.0);

    const auto &first = (*res)[0];
    EXPECT_EQ(first.deviceId, 0);
    EXPECT_EQ(first.macTxByte, std::get<4>(cur) - std::get<4>(pre));
    EXPECT_EQ(first.macRxByte, std::get<5>(cur) - std::get<5>(pre));
    EXPECT_EQ(first.nicTxByte, std::get<15>(cur) - std::get<15>(pre));
    EXPECT_EQ(first.nicRxByte, std::get<16>(cur) - std::get<16>(pre));
    EXPECT_EQ(first.roceTxPkt, std::get<8>(cur) - std::get<8>(pre));
    EXPECT_EQ(first.roceRxPkt, std::get<9>(cur) - std::get<9>(pre));
    // 带宽 = 相邻字节差 / 采样间隔（秒）
    EXPECT_DOUBLE_EQ(first.macTxBandwidth, static_cast<double>(first.macTxByte) / duration);
    EXPECT_DOUBLE_EQ(first.macRxBandwidth, static_cast<double>(first.macRxByte) / duration);
    EXPECT_DOUBLE_EQ(first.nicTxBandwidth, static_cast<double>(first.nicTxByte) / duration);
    EXPECT_DOUBLE_EQ(first.nicRxBandwidth, static_cast<double>(first.nicRxByte) / duration);
    // 事件时间戳按采样时间递增
    for (size_t i = 1; i < res->size(); ++i)
    {
        EXPECT_GT((*res)[i].timestamp, (*res)[i - 1].timestamp);
    }
}

TEST_F(NetDevStatsProcessorUTest, TestRunShouldClampCounterResetAndSkipNonIncreasingSample)
{
    DataInventory::GetInstance().Reset();
    const auto profile = File::PathJoin({NETDEV_STATS_DIR, "PROF_counter_reset"});
    const auto device = File::PathJoin({profile, DEVICE_SUFFIX});
    const auto sqliteDir = File::PathJoin({device, SQLITE});
    ASSERT_TRUE(File::CreateDir(profile));
    ASSERT_TRUE(File::CreateDir(device));
    ASSERT_TRUE(File::CreateDir(sqliteDir));
    // 计数器回绕时差分应为 0；与上一条时间戳相同的重复采样应被跳过
    // 重复采样与上一条取值完全一致，避免 SQLite 未定义的同时间戳顺序影响期望值
    const uint64_t baseTs = 1701069400000000000ULL;
    const uint64_t intervalNs = 1000000000ULL;
    const std::vector<NetDevStatsDbRow> rows = {
        {0, baseTs, 0, 0, 1000, 2000, 0, 0, 10, 20, 0, 0, 0, 0, 0, 1000, 2000},
        {0, baseTs + intervalNs, 0, 0, 500, 2500, 0, 0, 30, 40, 0, 0, 0, 0, 0, 1500, 3000},
        {0, baseTs + intervalNs, 0, 0, 500, 2500, 0, 0, 30, 40, 0, 0, 0, 0, 0, 1500, 3000}};
    {
        NetDevStatsDB database;
        DBRunner runner(File::PathJoin({sqliteDir, DB_SUFFIX}));
        ASSERT_TRUE(runner.CreateTable(TABLE_NAME, database.GetTableCols(TABLE_NAME)));
        ASSERT_TRUE(runner.InsertData(TABLE_NAME, rows));
    }

    auto processor = NetDevStatsProcessor(profile);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_NETDEV_STATS));
    auto res = dataInventory.GetPtr<std::vector<NetDevStatsEventData>>();
    ASSERT_NE(res, nullptr);
    ASSERT_EQ(res->size(), 1UL);

    const auto &event = (*res)[0];
    // mac_tx_oct 由 1000 回退到 500，差分为 0，带宽也为 0
    EXPECT_EQ(event.macTxByte, 0UL);
    EXPECT_DOUBLE_EQ(event.macTxBandwidth, 0.0);
    // 其余计数正常累加，采样间隔 1s 故带宽与字节数同值
    EXPECT_EQ(event.macRxByte, 500UL);
    EXPECT_DOUBLE_EQ(event.macRxBandwidth, 500.0);
    EXPECT_EQ(event.nicTxByte, 500UL);
    EXPECT_DOUBLE_EQ(event.nicTxBandwidth, 500.0);
    EXPECT_EQ(event.nicRxByte, 1000UL);
    EXPECT_DOUBLE_EQ(event.nicRxBandwidth, 1000.0);
    EXPECT_EQ(event.roceTxPkt, 20UL);
    EXPECT_EQ(event.roceRxPkt, 20UL);
    EXPECT_TRUE(File::RemoveDir(profile, 0));
}

TEST_F(NetDevStatsProcessorUTest, TestRunShouldReturnTrueWhenCheckPathAndTableSuccess)
{
    DataInventory::GetInstance().Reset();
    auto processor = NetDevStatsProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();

    MOCKER_CPP(&DataProcessor::CheckPathAndTable).stubs().will(returnValue(NOT_EXIST));
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_NETDEV_STATS));
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).reset();
}
