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

#include <cstdint>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_sys_io.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/sys_io_data.h"
#include "analysis/csrc/domain/services/device_context/device_context.h"
#include "analysis/csrc/domain/services/parser/sys_io/include/sys_io_parser.h"
#include "analysis/csrc/domain/services/persistence/device/sys_io_persistence.h"
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/resource/chip_id.h"
#include "analysis/csrc/infrastructure/utils/file.h"

namespace Analysis
{
namespace Domain
{
namespace
{
const std::string ROOT_DIR = "./sys_io_parser_utest";
const std::string DATA_DIR = Utils::File::PathJoin({ROOT_DIR, "data"});
const std::string SQLITE_DIR = Utils::File::PathJoin({ROOT_DIR, "sqlite"});

DeviceContext CreateContext()
{
    DeviceContext context;
    context.deviceContextInfo.deviceFilePath = ROOT_DIR;
    context.deviceContextInfo.deviceInfo.chipID = CHIP_V4_1_0;
    context.deviceContextInfo.deviceInfo.deviceId = 3;
    return context;
}

void WriteText(const std::string &name, const std::string &content)
{
    Utils::FileWriter writer(Utils::File::PathJoin({DATA_DIR, name}));
    ASSERT_TRUE(writer.IsOpen());
    writer.WriteText(content);
}
}  // namespace

class SysIoParserUTest : public testing::Test
{
   protected:
    void SetUp() override
    {
        Infra::DataInventory::GetInstance().Reset();
        ASSERT_TRUE(Utils::File::CreateDir(ROOT_DIR));
        ASSERT_TRUE(Utils::File::CreateDir(DATA_DIR));
        ASSERT_TRUE(Utils::File::CreateDir(SQLITE_DIR));
    }

    void TearDown() override
    {
        Infra::DataInventory::GetInstance().Reset();
        ASSERT_TRUE(Utils::File::RemoveDir(ROOT_DIR, 0));
    }
};

TEST_F(SysIoParserUTest, ParsesNicRawAndPersistsCompatibleTables)
{
    WriteText("nic.data.0.slice_0",
              "rxPacket/s rxError rate\n"
              "176168:476067240 100000 100 1000 10 2000 1 2 50 500 5 600 3 4 7\n");
    const auto context = CreateContext();

    SysIoParser parser;
    SysIoPersistence persistence;
    ASSERT_EQ(ANALYSIS_OK, parser.Run(context));
    auto parsed = Infra::DataInventory::GetInstance().GetPtr<HalNicData>(context.GetDeviceId());
    ASSERT_NE(nullptr, parsed);
    ASSERT_EQ(1U, parsed->rows.size());
    const auto &row = parsed->rows.front();
    EXPECT_EQ(176168476067240ULL, row.timestamp);
    EXPECT_EQ(100000U, row.bandwidth);
    EXPECT_DOUBLE_EQ(100.0, row.rxPacket);
    EXPECT_EQ(10ULL, row.rxPackets);
    EXPECT_EQ(1ULL, row.rxErrors);
    EXPECT_EQ(7U, row.funcId);

    ASSERT_EQ(ANALYSIS_OK, persistence.Run(context));

    auto handoff = Infra::DataInventory::GetInstance().GetPtr<SysIoPersistenceData>(context.GetDeviceId());
    ASSERT_NE(nullptr, handoff);
    ASSERT_EQ(1U, handoff->nicOriginal.size());
    ASSERT_EQ(1U, handoff->nicReport.size());
    ASSERT_EQ(1U, handoff->nicReceive.size());
    EXPECT_EQ(176168476067240ULL, handoff->nicOriginal.front().timestamp);
    EXPECT_DOUBLE_EQ(100.0, handoff->nicReport.front().rxPacketRate);
    EXPECT_DOUBLE_EQ(0.1, handoff->nicReceive.front().rxErrorRate);

    Infra::DBRunner nicRunner(Utils::File::PathJoin({SQLITE_DIR, "nic.db"}));
    std::vector<std::tuple<double, double, double, double, double, double, double, double, double, double,
                           uint64_t>> reports;
    ASSERT_TRUE(nicRunner.QueryData(
        "SELECT duration, bandwidth, rxbandwidth, txbandwidth, rxpacket, rxerrorrate, rxdroppedrate, txpacket, "
        "txerrorrate, txdroppedrate, funcid FROM NicReportData",
        reports));
    ASSERT_EQ(1U, reports.size());
    EXPECT_DOUBLE_EQ(0.0, std::get<0>(reports[0]));
    EXPECT_DOUBLE_EQ(100000.0, std::get<1>(reports[0]));
    EXPECT_DOUBLE_EQ(100.0, std::get<4>(reports[0]));
    EXPECT_DOUBLE_EQ(10.0, std::get<5>(reports[0]));
    EXPECT_DOUBLE_EQ(20.0, std::get<6>(reports[0]));
    EXPECT_DOUBLE_EQ(50.0, std::get<7>(reports[0]));
    EXPECT_DOUBLE_EQ(60.0, std::get<8>(reports[0]));
    EXPECT_DOUBLE_EQ(80.0, std::get<9>(reports[0]));
    EXPECT_EQ(7U, std::get<10>(reports[0]));

    Infra::DBRunner receiveRunner(Utils::File::PathJoin({SQLITE_DIR, "nicreceivesend_table.db"}));
    std::vector<std::tuple<double, double, double, double, double, double, double, double, double, uint64_t>> receives;
    ASSERT_TRUE(receiveRunner.QueryData(
        "SELECT timestamp, rx_bandwidth_efficiency, rx_packets, rx_error_rate, rx_dropped_rate, "
        "tx_bandwidth_efficiency, tx_packets, tx_error_rate, tx_dropped_rate, func_id FROM NicReceiveSend",
        receives));
    ASSERT_EQ(1U, receives.size());
    EXPECT_DOUBLE_EQ(176168476067240.0, std::get<0>(receives[0]));
    EXPECT_DOUBLE_EQ(0.1, std::get<3>(receives[0]));
    EXPECT_DOUBLE_EQ(0.2, std::get<4>(receives[0]));
    EXPECT_DOUBLE_EQ(0.6, std::get<7>(receives[0]));
    EXPECT_DOUBLE_EQ(0.8, std::get<8>(receives[0]));
    EXPECT_EQ(7U, std::get<9>(receives[0]));
}

TEST_F(SysIoParserUTest, CalculatesRatesFromCounterDeltasAfterSortingSamples)
{
    WriteText("nic.data.0.slice_0",
              "rxPacket/s rxError rate\n"
              "2:000000000 10 300 900 1100 2000000 12 25 150 900 550 1000000 21 34 7\n"
              "1:000000000 10 200 900 1000 1000000 10 20 250 900 500 500000 20 30 7\n"
              "3:000000000 10 400 900 10 1000 1 2 500 900 650 2500000 26 39 7\n");
    const auto context = CreateContext();

    SysIoParser parser;
    SysIoPersistence persistence;
    ASSERT_EQ(ANALYSIS_OK, parser.Run(context));
    ASSERT_EQ(ANALYSIS_OK, persistence.Run(context));

    Infra::DBRunner nicRunner(Utils::File::PathJoin({SQLITE_DIR, "nic.db"}));
    std::vector<std::tuple<double, double, double, double, double, double, double, double, double, double,
                           uint64_t>> reports;
    ASSERT_TRUE(nicRunner.QueryData(
        "SELECT duration, bandwidth, rxbandwidth, txbandwidth, rxpacket, rxerrorrate, rxdroppedrate, txpacket, "
        "txerrorrate, txdroppedrate, funcid FROM NicReportData",
        reports));
    ASSERT_EQ(1U, reports.size());
    const auto &report = reports[0];
    EXPECT_DOUBLE_EQ(2000000000.0, std::get<0>(report));
    EXPECT_DOUBLE_EQ(10.0, std::get<1>(report));
    EXPECT_DOUBLE_EQ(80.0, std::get<2>(report));
    EXPECT_DOUBLE_EQ(80.0, std::get<3>(report));
    EXPECT_DOUBLE_EQ(100.0, std::get<4>(report));
    EXPECT_DOUBLE_EQ(2.0, std::get<5>(report));
    EXPECT_DOUBLE_EQ(5.0, std::get<6>(report));
    EXPECT_DOUBLE_EQ(75.0, std::get<7>(report));
    EXPECT_DOUBLE_EQ(4.0, std::get<8>(report));
    EXPECT_DOUBLE_EQ(6.0, std::get<9>(report));
    EXPECT_EQ(7U, std::get<10>(report));
}

TEST_F(SysIoParserUTest, KeepsTxMetricsWhenRxCountersResetWithNoValidInterval)
{
    WriteText("nic.data.0.slice_0",
              "1:000000000 10 100 1000 1000 1000000 10 20 50 500 500 500000 20 30 7\n"
              "2:000000000 10 100 1000 10 1000 1 2 50 500 550 1000000 21 34 7\n");
    const auto context = CreateContext();

    SysIoParser parser;
    SysIoPersistence persistence;
    ASSERT_EQ(ANALYSIS_OK, parser.Run(context));
    ASSERT_EQ(ANALYSIS_OK, persistence.Run(context));

    Infra::DBRunner nicRunner(Utils::File::PathJoin({SQLITE_DIR, "nic.db"}));
    std::vector<std::tuple<double, double, double>> reports;
    ASSERT_TRUE(nicRunner.QueryData("SELECT rxbandwidth, rxpacket, txpacket FROM NicReportData", reports));
    ASSERT_EQ(1U, reports.size());
    EXPECT_DOUBLE_EQ(0.0, std::get<0>(reports[0]));
    EXPECT_DOUBLE_EQ(0.0, std::get<1>(reports[0]));
    EXPECT_DOUBLE_EQ(50.0, std::get<2>(reports[0]));
}

TEST_F(SysIoParserUTest, ReportsZeroRatesForIdleCountersAndInjectsConsistentHandoff)
{
    WriteText("nic.data.0.slice_0",
              "1:000000000 200000 0 0 0 0 0 0 0 0 0 0 0 0 0\n"
              "2:000000000 200000 0 0 0 0 0 0 0 0 0 0 0 0 0\n");
    const auto context = CreateContext();

    SysIoParser parser;
    SysIoPersistence persistence;
    ASSERT_EQ(ANALYSIS_OK, parser.Run(context));
    ASSERT_EQ(ANALYSIS_OK, persistence.Run(context));

    auto handoff = Infra::DataInventory::GetInstance().GetPtr<SysIoPersistenceData>(context.GetDeviceId());
    ASSERT_NE(nullptr, handoff);
    ASSERT_TRUE(handoff->nicProcessed);
    ASSERT_EQ(1U, handoff->nicReport.size());
    const auto &report = handoff->nicReport.front();
    EXPECT_DOUBLE_EQ(0.0, report.rxBandwidthEfficiency);
    EXPECT_DOUBLE_EQ(0.0, report.rxPacketRate);
    EXPECT_DOUBLE_EQ(0.0, report.rxErrorRate);
    EXPECT_DOUBLE_EQ(0.0, report.rxDroppedRate);
    EXPECT_DOUBLE_EQ(0.0, report.txBandwidthEfficiency);
    EXPECT_DOUBLE_EQ(0.0, report.txPacketRate);
    EXPECT_DOUBLE_EQ(0.0, report.txErrorRate);
    EXPECT_DOUBLE_EQ(0.0, report.txDroppedRate);

    Infra::DBRunner nicRunner(Utils::File::PathJoin({SQLITE_DIR, "nic.db"}));
    std::vector<std::tuple<double, double, double, double, double, double, double, double>> reports;
    ASSERT_TRUE(nicRunner.QueryData(
        "SELECT rxbandwidth, rxpacket, rxerrorrate, rxdroppedrate, txbandwidth, txpacket, txerrorrate, "
        "txdroppedrate FROM NicReportData",
        reports));
    ASSERT_EQ(1U, reports.size());
    EXPECT_DOUBLE_EQ(0.0, std::get<0>(reports[0]));
    EXPECT_DOUBLE_EQ(0.0, std::get<1>(reports[0]));
    EXPECT_DOUBLE_EQ(0.0, std::get<2>(reports[0]));
    EXPECT_DOUBLE_EQ(0.0, std::get<3>(reports[0]));
    EXPECT_DOUBLE_EQ(0.0, std::get<4>(reports[0]));
    EXPECT_DOUBLE_EQ(0.0, std::get<5>(reports[0]));
    EXPECT_DOUBLE_EQ(0.0, std::get<6>(reports[0]));
    EXPECT_DOUBLE_EQ(0.0, std::get<7>(reports[0]));
}

TEST_F(SysIoParserUTest, ReportsZeroSnapshotRatesForSingleIdleSample)
{
    WriteText("nic.data.0.slice_0", "1:000000000 200000 0 0 0 0 0 0 0 0 0 0 0 0 0\n");
    const auto context = CreateContext();

    SysIoParser parser;
    SysIoPersistence persistence;
    ASSERT_EQ(ANALYSIS_OK, parser.Run(context));
    ASSERT_EQ(ANALYSIS_OK, persistence.Run(context));

    auto handoff = Infra::DataInventory::GetInstance().GetPtr<SysIoPersistenceData>(context.GetDeviceId());
    ASSERT_NE(nullptr, handoff);
    ASSERT_EQ(1U, handoff->nicReport.size());
    const auto &report = handoff->nicReport.front();
    EXPECT_DOUBLE_EQ(0.0, report.rxBandwidthEfficiency);
    EXPECT_DOUBLE_EQ(0.0, report.rxPacketRate);
    EXPECT_DOUBLE_EQ(0.0, report.rxErrorRate);
    EXPECT_DOUBLE_EQ(0.0, report.rxDroppedRate);
    EXPECT_DOUBLE_EQ(0.0, report.txBandwidthEfficiency);
    EXPECT_DOUBLE_EQ(0.0, report.txPacketRate);
    EXPECT_DOUBLE_EQ(0.0, report.txErrorRate);
    EXPECT_DOUBLE_EQ(0.0, report.txDroppedRate);
}

TEST_F(SysIoParserUTest, PreservesLargeIntegersThroughPersistence)
{
    WriteText("nic.data.0.slice_0",
              "9007199:254740993 100000 100 1000 9007199254740992 5000000000 4294967298 4294967299 50 500 6000000000 "
              "7000000000 4294967302 4294967303 7\n");
    const auto context = CreateContext();

    SysIoParser parser;
    ASSERT_EQ(ANALYSIS_OK, parser.Run(context));
    auto parsed = Infra::DataInventory::GetInstance().GetPtr<HalNicData>(context.GetDeviceId());
    ASSERT_NE(nullptr, parsed);
    ASSERT_EQ(1U, parsed->rows.size());

    const auto &row = parsed->rows.front();
    EXPECT_EQ(100000U, row.bandwidth);
    EXPECT_EQ(9007199254740993ULL, row.timestamp);
    EXPECT_EQ(9007199254740992ULL, row.rxPackets);
    EXPECT_EQ(5000000000ULL, row.rxBytes);
    EXPECT_EQ(4294967298ULL, row.rxErrors);
    EXPECT_EQ(4294967299ULL, row.rxDropped);
    EXPECT_EQ(6000000000ULL, row.txPackets);
    EXPECT_EQ(7000000000ULL, row.txBytes);
    EXPECT_EQ(4294967302ULL, row.txErrors);
    EXPECT_EQ(4294967303ULL, row.txDropped);

    SysIoPersistence persistence;
    ASSERT_EQ(ANALYSIS_OK, persistence.Run(context));
    Infra::DBRunner runner(Utils::File::PathJoin({SQLITE_DIR, "nic.db"}));
    std::vector<std::tuple<uint64_t, uint64_t>> stored;
    ASSERT_TRUE(runner.QueryData("SELECT timestamp, rxpackets FROM NicOriginalData", stored));
    ASSERT_EQ(1U, stored.size());
    EXPECT_EQ(9007199254740993ULL, std::get<0>(stored.front()));
    EXPECT_EQ(9007199254740992ULL, std::get<1>(stored.front()));
}

TEST_F(SysIoParserUTest, PreservesLegacyPortDefaultAndAcceptsTrailingTypeId)
{
    WriteText("nic.data.0.slice_0", "1:000000000 10 100 1000 10 2000 1 2 50 500 5 600 3 4\n");
    WriteText("roce.data.0.slice_0", "2:000000000 10 100 1000 10 2000 1 2 50 500 5 600 3 4 7 1\n");
    const auto context = CreateContext();
    SysIoParser parser;
    ASSERT_EQ(ANALYSIS_OK, parser.Run(context));

    auto &inventory = Infra::DataInventory::GetInstance();
    const auto nic = inventory.GetPtr<HalNicData>(context.GetDeviceId());
    const auto roce = inventory.GetPtr<HalRoceData>(context.GetDeviceId());
    ASSERT_NE(nullptr, nic);
    ASSERT_NE(nullptr, roce);
    ASSERT_EQ(1U, nic->rows.size());
    ASSERT_EQ(1U, roce->rows.size());
    EXPECT_EQ(0U, nic->rows.front().funcId);
    EXPECT_EQ(7U, roce->rows.front().funcId);
}

TEST_F(SysIoParserUTest, DistinguishesMissingNicInputFromHeaderOnlyRoceInput)
{
    WriteText("roce.data.0.slice_0", "rxPacket/s rxError rate\n");
    const auto context = CreateContext();
    SysIoParser parser;
    ASSERT_EQ(ANALYSIS_OK, parser.Run(context));

    auto &inventory = Infra::DataInventory::GetInstance();
    EXPECT_EQ(nullptr, inventory.GetPtr<HalNicData>(context.GetDeviceId()));
    const auto roce = inventory.GetPtr<HalRoceData>(context.GetDeviceId());
    ASSERT_NE(nullptr, roce);
    EXPECT_TRUE(roce->rows.empty());
}

TEST_F(SysIoParserUTest, PersistsProcessedEmptyReportForHeaderOnlyRoceInput)
{
    WriteText("roce.data.0.slice_0", "rxPacket/s rxError rate\n");
    const auto context = CreateContext();

    SysIoParser parser;
    SysIoPersistence persistence;
    ASSERT_EQ(ANALYSIS_OK, parser.Run(context));
    ASSERT_EQ(ANALYSIS_OK, persistence.Run(context));

    auto handoff = Infra::DataInventory::GetInstance().GetPtr<SysIoPersistenceData>(context.GetDeviceId());
    ASSERT_NE(nullptr, handoff);
    EXPECT_TRUE(handoff->roceProcessed);
    EXPECT_TRUE(handoff->roceReport.empty());
}

TEST_F(SysIoParserUTest, ReturnsErrorWhenAllDataLinesFailToParse)
{
    WriteText("nic.data.0.slice_0", "rxPacket/s rxError rate\ninvalid data line\n");
    const auto context = CreateContext();

    SysIoParser parser;
    EXPECT_EQ(ANALYSIS_ERROR, parser.Run(context));
    auto parsed = Infra::DataInventory::GetInstance().GetPtr<HalNicData>(context.GetDeviceId());
    EXPECT_EQ(nullptr, parsed);
}
}  // namespace Domain
}  // namespace Analysis
