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

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "analysis/csrc/application/summary/summary_constant.h"
#include "analysis/csrc/application/summary/summary_factory.h"
#include "analysis/csrc/application/summary/summary_manager.h"
#include "analysis/csrc/domain/entities/hal/include/hal_llc_pcie.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"

using namespace Analysis::Application;
using namespace Analysis::Domain;
using namespace Analysis::Utils;

namespace
{
// 显式限定，避免与 Infra::Context 混淆。
using EnvironmentContext = Analysis::Domain::Environment::Context;
const uint16_t NON_V4_VERSION = static_cast<uint16_t>(Analysis::Domain::Environment::Chip::CHIP_V6_1_0);
const uint16_t V4_VERSION = static_cast<uint16_t>(Analysis::Domain::Environment::Chip::CHIP_V4_1_0);

// 交接层样本字段序：timestamp, deviceId, 21 个原始 uint32 指标列（无缩放、无截断、无时间过滤）。
// 21 列顺序为 tx_p, tx_np, tx_cpl, tx_latency, rx_p, rx_np, rx_cpl，每 3 列一组 min/max/avg。
const std::vector<HalPcieData> AVERAGE_SAMPLES = {
    // 合法样本
    {100, 3, 100, 200, 300, 400, 500, 600, 700, 800, 900, 1000, 2000, 3000, 1100, 1200, 1300, 1400, 1500, 1600,
     1700, 1800, 1900},
    {200, 3, 101, 201, 301, 401, 501, 601, 701, 801, 901, 3000, 4000, 5000, 1101, 1201, 1301, 1401, 1501, 1601,
     1701, 1801, 1901},
    // 异常样本：tx_p_bandwidth_max < tx_p_bandwidth_min，非 V4 必须被过滤掉，不能参与平均
    {300, 3, 500, 400, 450, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
};

// V4 取 timestamp 最大的一行且不过滤 max < min：最新行（400）虽然异常仍应被选中；
// timestamp 并列（400/400、300/300）时取样本中先出现的一行。
const std::vector<HalPcieData> V4_SAMPLES = {
    {100, 4, 1, 2, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {300, 4, 11, 21, 31, 0, 0, 0, 0, 0, 0, 1001, 2001, 3001, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {300, 4, 41, 51, 61, 0, 0, 0, 0, 0, 0, 4001, 5001, 6001, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {400, 4, 9, 1, 5, 0, 0, 0, 0, 0, 0, 1004, 2004, 3004, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {400, 4, 71, 81, 91, 0, 0, 0, 0, 0, 0, 7001, 8001, 9001, 0, 0, 0, 0, 0, 0, 0, 0, 0},
};

HalPcieData MakeSample(uint64_t timestamp, uint32_t deviceId)
{
    HalPcieData sample{};
    sample.timestamp = timestamp;
    sample.deviceId = deviceId;
    return sample;
}
}  // namespace

class PcieSummaryAssemblerUTest : public testing::Test
{
   protected:
    const std::string path = "./pcie_summary_test";
    void SetUp() override
    {
        DataInventory::GetInstance().Reset();

        ASSERT_TRUE(File::CreateDir(path));
        ASSERT_TRUE(File::CreateDir(File::PathJoin({path, Analysis::Common::OUTPUT_PATH})));
    }
    void TearDown() override
    {
        GlobalMockObject::verify();
        EXPECT_TRUE(File::RemoveDir(path, 0));
    }

    static std::vector<std::string> ReadCsvLines(const std::string &root)
    {
        std::vector<std::string> lines;
        const auto files = File::GetOriginData(File::PathJoin({root, Analysis::Common::OUTPUT_PATH}), {"pcie"}, {});
        if (files.size() != 1UL)
        {
            return lines;
        }
        FileReader reader(files.front());
        reader.ReadText(lines);
        return lines;
    }

    // 交接层按 deviceId 分槽注入
    static void InjectSamples(const std::vector<HalPcieData> &samples, uint16_t deviceId)
    {
        DataInventory& inventory = DataInventory::GetInstance();
        inventory.Inject(std::make_shared<std::vector<HalPcieData>>(samples), deviceId);
    }
};

TEST_F(PcieSummaryAssemblerUTest, EmptyInventoryDoesNotCreateCsv)
{
    PcieSummaryAssembler assembler(PROCESSOR_NAME_PCIE, path);
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    EXPECT_TRUE(assembler.Run());
    EXPECT_TRUE(File::GetOriginData(File::PathJoin({path, Analysis::Common::OUTPUT_PATH}), {"pcie"}, {}).empty());
}

// 非 V4：过滤 max < min 的样本，21 列按样本顺序求平均后末端 round6；时延列按 ns 除以 1000 输出 us。
TEST_F(PcieSummaryAssemblerUTest, AverageComesFromRawSamples)
{
    MOCKER_CPP(&EnvironmentContext::GetPlatformVersion).stubs().will(returnValue(NON_V4_VERSION));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    InjectSamples(AVERAGE_SAMPLES, 3);
    auto assembler = SummaryFactory::GetAssemblerByName(PROCESSOR_NAME_PCIE, path);
    ASSERT_NE(assembler, nullptr);
    ASSERT_TRUE(assembler->Run());

    const auto lines = ReadCsvLines(path);
    ASSERT_EQ(lines.size(), 8UL);
    EXPECT_EQ(lines[0], "Device_id,Mode,Min,Max,Avg");
    EXPECT_EQ(lines[1], "3,Tx_p_avg(MB/s),100.5,200.5,300.5");
    EXPECT_EQ(lines[2], "3,Tx_np_avg(MB/s),400.5,500.5,600.5");
    EXPECT_EQ(lines[3], "3,Tx_cpl_avg(MB/s),700.5,800.5,900.5");
    EXPECT_EQ(lines[4], "3,Tx_latency_avg(us),2.0,3.0,4.0");
    EXPECT_EQ(lines[5], "3,Rx_p_avg(MB/s),1100.5,1200.5,1300.5");
    EXPECT_EQ(lines[6], "3,Rx_np_avg(MB/s),1400.5,1500.5,1600.5");
    EXPECT_EQ(lines[7], "3,Rx_cpl_avg(MB/s),1700.5,1800.5,1900.5");
}

// 非 V4：全部样本都被 max >= min 过滤时不出行。
TEST_F(PcieSummaryAssemblerUTest, DeviceWithoutEligibleSampleHasNoRow)
{
    MOCKER_CPP(&EnvironmentContext::GetPlatformVersion).stubs().will(returnValue(NON_V4_VERSION));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    InjectSamples({AVERAGE_SAMPLES.back()}, 3);
    PcieSummaryAssembler assembler(PROCESSOR_NAME_PCIE, path);
    EXPECT_TRUE(assembler.Run());
    EXPECT_TRUE(File::GetOriginData(File::PathJoin({path, Analysis::Common::OUTPUT_PATH}), {"pcie"}, {}).empty());
}

// V4：取 timestamp 最大的一行，不过滤 max < min；timestamp 并列时取先出现的一行。
TEST_F(PcieSummaryAssemblerUTest, V4TakesLatestSampleWithFirstWinsTieBreak)
{
    MOCKER_CPP(&EnvironmentContext::GetPlatformVersion).stubs().will(returnValue(V4_VERSION));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    InjectSamples(V4_SAMPLES, 4);
    PcieSummaryAssembler assembler(PROCESSOR_NAME_PCIE, path);
    ASSERT_TRUE(assembler.Run());

    const auto lines = ReadCsvLines(path);
    ASSERT_EQ(lines.size(), 8UL);
    // 最新行 timestamp=400 的两条并列样本中，先出现的第 4 条（异常行 max < min）被选中。
    EXPECT_EQ(lines[1], "4,Tx_p_avg(MB/s),9.0,1.0,5.0");
    EXPECT_EQ(lines[4], "4,Tx_latency_avg(us),1.004,2.004,3.004");
}

// 与原汇总实现一致：仅 min 恰为 0xFFFFF 时置 0（对齐 Python 侧 get_domains_element）。
TEST_F(PcieSummaryAssemblerUTest, SentinelMinimumIsNormalizedToZero)
{
    MOCKER_CPP(&EnvironmentContext::GetPlatformVersion).stubs().will(returnValue(NON_V4_VERSION));
    HalPcieData sample = MakeSample(100, 5);
    sample.txNpBandwidthMin = 0xFFFFF;
    sample.txNpBandwidthMax = 0xFFFFF;
    sample.txNpBandwidthAvg = 0xFFFFF;
    sample.rxNpBandwidthMin = 0xFFFFF - 1;
    sample.rxNpBandwidthMax = 0xFFFFF;
    sample.rxNpBandwidthAvg = 0xFFFFF;
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    InjectSamples({sample}, 5);
    PcieSummaryAssembler assembler(PROCESSOR_NAME_PCIE, path);
    ASSERT_TRUE(assembler.Run());

    const auto lines = ReadCsvLines(path);
    ASSERT_EQ(lines.size(), 8UL);
    EXPECT_EQ(lines[2], "5,Tx_np_avg(MB/s),0.0,1048575.0,1048575.0");
    EXPECT_EQ(lines[6], "5,Rx_np_avg(MB/s),1048574.0,1048575.0,1048575.0");
}

// 设备行序与 processor 的 std::sort(deviceList) 一致：device_10 排在 device_2 之前。
TEST_F(PcieSummaryAssemblerUTest, DeviceOrderMatchesProcessorDirectoryOrder)
{
    MOCKER_CPP(&EnvironmentContext::GetPlatformVersion).stubs().will(returnValue(NON_V4_VERSION));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    for (const uint16_t deviceId : {2, 10, 0})
    {
        InjectSamples({MakeSample(100 + deviceId, deviceId)}, deviceId);
    }
    PcieSummaryAssembler assembler(PROCESSOR_NAME_PCIE, path);
    ASSERT_TRUE(assembler.Run());

    const auto lines = ReadCsvLines(path);
    ASSERT_EQ(lines.size(), 22UL);
    EXPECT_EQ(lines[1], "0,Tx_p_avg(MB/s),0.0,0.0,0.0");
    EXPECT_EQ(lines[8], "10,Tx_p_avg(MB/s),0.0,0.0,0.0");
    EXPECT_EQ(lines[15], "2,Tx_p_avg(MB/s),0.0,0.0,0.0");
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
    MOCKER_CPP(&EnvironmentContext::GetPlatformVersion).stubs().will(returnValue(NON_V4_VERSION));
    const size_t devices = CSV_ROW_BATCH / 7 + 1;
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    std::vector<HalPcieData> samples;
    std::vector<uint16_t> expectedDevices;
    for (size_t i = 0; i < devices; ++i)
    {
        samples.clear();
        samples.push_back(MakeSample(100, static_cast<uint32_t>(i)));
        inventory.Inject(std::make_shared<std::vector<HalPcieData>>(samples), static_cast<uint16_t>(i));
        expectedDevices.push_back(static_cast<uint16_t>(i));
    }
    // 设备行序与 processor 的 std::sort(deviceList) 一致：按设备目录名（device_<id>）字典序。
    std::sort(expectedDevices.begin(), expectedDevices.end(), [](uint16_t lhs, uint16_t rhs)
              { return std::to_string(lhs) < std::to_string(rhs); });
    PcieSummaryAssembler assembler(PROCESSOR_NAME_PCIE, path);
    ASSERT_TRUE(assembler.Run());
    const auto lines = ReadCsvLines(path);
    ASSERT_EQ(lines.size(), devices * 7 + 1);
    EXPECT_EQ(lines.front(), "Device_id,Mode,Min,Max,Avg");
    const std::vector<std::string> modes = {"Tx_p_avg(MB/s)",     "Tx_np_avg(MB/s)", "Tx_cpl_avg(MB/s)",
                                            "Tx_latency_avg(us)", "Rx_p_avg(MB/s)",  "Rx_np_avg(MB/s)",
                                            "Rx_cpl_avg(MB/s)"};
    for (size_t row = 0; row < devices * 7; ++row)
    {
        EXPECT_EQ(lines[row + 1], std::to_string(expectedDevices[row / 7]) + "," + modes[row % 7] + ",0.0,0.0,0.0");
    }
}

// 混合复用：device_0 只有中间库（本次未跑 parser/persistence），device_1 有交接层样本。
// 逐设备择优后两台设备都要出行（改造前整层判断会静默丢掉 device_0 的行）。
TEST_F(PcieSummaryAssemblerUTest, MixedReuseFallsBackToIntermediateDbPerDevice)
{
    MOCKER_CPP(&EnvironmentContext::GetPlatformVersion).stubs().will(returnValue(NON_V4_VERSION));
    const std::string dev0 = File::PathJoin({path, "device_0"});
    ASSERT_TRUE(File::CreateDir(dev0));
    ASSERT_TRUE(File::CreateDir(File::PathJoin({dev0, "sqlite"})));
    {
        Analysis::Infra::DBRunner runner(File::PathJoin({dev0, "sqlite", "pcie.db"}));
        ASSERT_TRUE(runner.UpdateData(
            "CREATE TABLE PcieOriginalData(timestamp INTEGER,"
            "tx_p_bandwidth_min REAL, tx_p_bandwidth_max REAL, tx_p_bandwidth_avg REAL,"
            "tx_np_bandwidth_min REAL, tx_np_bandwidth_max REAL, tx_np_bandwidth_avg REAL,"
            "tx_cpl_bandwidth_min REAL, tx_cpl_bandwidth_max REAL, tx_cpl_bandwidth_avg REAL,"
            "tx_np_latency_min REAL, tx_np_latency_max REAL, tx_np_latency_avg REAL,"
            "rx_p_bandwidth_min REAL, rx_p_bandwidth_max REAL, rx_p_bandwidth_avg REAL,"
            "rx_np_bandwidth_min REAL, rx_np_bandwidth_max REAL, rx_np_bandwidth_avg REAL,"
            "rx_cpl_bandwidth_min REAL, rx_cpl_bandwidth_max REAL, rx_cpl_bandwidth_avg REAL)"));
        ASSERT_TRUE(runner.UpdateData(
            "INSERT INTO PcieOriginalData VALUES (100,"
            "100,100,100, 100,100,100, 100,100,100, 100,100,100, 100,100,100, 100,100,100, 100,100,100)"));
    }
    const std::string dev1 = File::PathJoin({path, "device_1"});
    ASSERT_TRUE(File::CreateDir(dev1));

    HalPcieData sample = MakeSample(100, 1);
    sample.txPBandwidthMin = 11;
    sample.txPBandwidthMax = 12;
    sample.txPBandwidthAvg = 13;
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    InjectSamples({sample}, 1);
    PcieSummaryAssembler assembler(PROCESSOR_NAME_PCIE, path);
    ASSERT_TRUE(assembler.Run());

    const auto lines = ReadCsvLines(path);
    // header + device_0 的 7 行（来自 pcie.db）+ device_1 的 7 行（来自交接层样本）
    ASSERT_EQ(lines.size(), 15UL);
    EXPECT_EQ(lines[1], "0,Tx_p_avg(MB/s),100.0,100.0,100.0");
    EXPECT_EQ(lines[4], "0,Tx_latency_avg(us),0.1,0.1,0.1");
    EXPECT_EQ(lines[8], "1,Tx_p_avg(MB/s),11.0,12.0,13.0");
    EXPECT_EQ(lines[9], "1,Tx_np_avg(MB/s),0.0,0.0,0.0");
}
