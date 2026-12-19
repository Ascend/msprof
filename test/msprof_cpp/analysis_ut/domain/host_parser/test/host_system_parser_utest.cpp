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
#include <vector>

#include "analysis/csrc/domain/entities/viewer_data/system/include/host_system_profile_data.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/domain/services/parser/host/system/host_network_usage_parser.h"
#include "analysis/csrc/domain/services/parser/host/system/os_runtime_statistic_parser.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "gtest/gtest.h"

using namespace Analysis::Domain;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Domain::Host::System;
using namespace Analysis::Utils;

namespace
{
const std::string HSP_ROOT_DIR = "./host_system_parser_utest";
const std::string HOST_DIR = "host";
const std::string DATA_DIR = "data";

void WriteTextFile(const std::string &dir, const std::string &name, const std::string &content)
{
    (void)File::CreateDir(dir);
    FileWriter writer(File::PathJoin({dir, name}));
    ASSERT_TRUE(writer.IsOpen());
    writer.WriteText(content);
}

std::string InfoJson(const std::string &netCards)
{
    return R"({"platform_version": "7", "pid": "1234", "CPU": [{"Frequency": "1000.000000"}],)"
           R"("DeviceInfo": [{"hwts_frequency": "49.000000", "aic_frequency": "1850", "ai_core_num": 20}],)"
           R"("hostname": "localhost", "memoryTotal": 1024, "netCard": )" +
           netCards + "}";
}

// Builds a PROF directory the shared context can load, returns the host directory.
std::string PrepareProf(const std::string &caseName, const std::string &netCards, const std::string &rawNs)
{
    const auto profDir = File::PathJoin({HSP_ROOT_DIR, caseName});
    const auto hostDir = File::PathJoin({profDir, HOST_DIR});
    (void)File::CreateDir(HSP_ROOT_DIR);
    (void)File::CreateDir(profDir);
    (void)File::CreateDir(hostDir);
    (void)File::CreateDir(File::PathJoin({hostDir, DATA_DIR}));
    WriteTextFile(hostDir, "info.json", InfoJson(netCards));
    WriteTextFile(hostDir, "sample.json", R"({"ai_core_profiling_mode": "task-based", "llc_profiling": "read"})");
    WriteTextFile(hostDir, "start_info",
                  R"({"clockMonotonicRaw": ")" + rawNs + R"(", "collectionTimeBegin": "1700902984041176"})");
    WriteTextFile(hostDir, "end_info",
                  R"({"clockMonotonicRaw": "8721930460279", "collectionTimeEnd": "1700902986330096"})");
    WriteTextFile(hostDir, "host_start.log",
                  "[Host]\nclock_monotonic_raw: 36471130547330\ncntvct: 3666503140109\ncntvct_diff: 0\n");
    return hostDir;
}

void WriteData(const std::string &hostDir, const std::string &name, const std::string &content)
{
    WriteTextFile(File::PathJoin({hostDir, DATA_DIR}), name, content);
}

bool LoadContext(const std::string &hostDir)
{
    Context::GetInstance().Clear();
    return Context::GetInstance().Load({File::ParentPath(hostDir)});
}

std::shared_ptr<HostRuntimeApiRaw> FindRecord(const std::vector<std::shared_ptr<HostRuntimeApiRaw>> &data,
                                              const std::string &name)
{
    for (const auto &item : data)
    {
        if (item != nullptr && item->name == name)
        {
            return item;
        }
    }
    return nullptr;
}
}  // namespace

class HostSystemParserUTest : public testing::Test
{
   protected:
    void TearDown() override { Context::GetInstance().Clear(); }
};

TEST_F(HostSystemParserUTest, ParseHostNetworkUsage)
{
    const auto hostDir = PrepareProf("network_basic", R"([{"netCardName": "eth0", "speed": 1000}])", "1000000000");
    WriteData(hostDir, "host_network.data.slice_0",
              "time 1000000000\n"
              "eth0: 100 1 0 0 0 0 0 0 200 2 0\n"
              "time 2000000000\n"
              "eth0: 300 1 0 0 0 0 0 0 400 2 0\n"
              "time 3000000000\n"
              "eth0: 600 1 0 0 0 0 0 0 700 2 0\n");
    ASSERT_TRUE(LoadContext(hostDir));

    HostNetworkUsageParser parser(hostDir);
    auto data = parser.ParseData<HostNetworkUsageRaw>();
    // Slices are parsed inside ProduceData, so the parser status stays NOT_EXIST here
    EXPECT_NE(parser.GetStatus(), ParserStatus::ERROR);
    ASSERT_EQ(data.size(), 2U);

    // 200 rx + 200 tx bytes over one second
    EXPECT_DOUBLE_EQ(data[0]->startTime, 1e9);
    EXPECT_DOUBLE_EQ(data[0]->endTime, 2e9);
    EXPECT_NEAR(data[0]->speed, 400.0 / 1024.0, 1e-6);
    // speed 400 B/s against a 1000 Mbits/s NIC
    EXPECT_NEAR(data[0]->usage, 0.00032, 1e-9);

    EXPECT_DOUBLE_EQ(data[1]->startTime, 2e9);
    EXPECT_DOUBLE_EQ(data[1]->endTime, 3e9);
    EXPECT_NEAR(data[1]->speed, 600.0 / 1024.0, 1e-6);
}

TEST_F(HostSystemParserUTest, ParseHostNetworkUsageWithoutNetCard)
{
    const auto hostDir = PrepareProf("network_no_netcard", "[]", "1000000000");
    WriteTextFile(File::PathJoin({File::ParentPath(hostDir), HOST_DIR}), "info.json",
                  R"({"platform_version": "7", "pid": "1234"})");
    WriteData(hostDir, "host_network.data.slice_0",
              "time 1000000000\neth0: 0 1 0 0 0 0 0 0 0 2 0\n"
              "time 2000000000\neth0: 100 1 0 0 0 0 0 0 100 2 0\n");
    // netCard is required by the context, so the load is expected to fail and no NIC is usable
    EXPECT_FALSE(LoadContext(hostDir));

    HostNetworkUsageParser parser(hostDir);
    auto data = parser.ParseData<HostNetworkUsageRaw>();
    EXPECT_TRUE(data.empty());
}

TEST_F(HostSystemParserUTest, ParseHostNetworkUsageResetsStatePerSlice)
{
    const auto hostDir =
        PrepareProf("network_multi_slice", R"([{"netCardName": "eth0", "speed": 1000}])", "1000000000");
    WriteData(hostDir, "host_network.data.slice_0",
              "time 1000000000\n"
              "eth0: 100 1 0 0 0 0 0 0 200 2 0\n"
              "time 2000000000\n"
              "eth0: 300 1 0 0 0 0 0 0 400 2 0\n");
    WriteData(hostDir, "host_network.data.slice_1",
              "time 5000000000\n"
              "eth0: 1000 1 0 0 0 0 0 0 2000 2 0\n"
              "time 6000000000\n"
              "eth0: 1300 1 0 0 0 0 0 0 2400 2 0\n");
    ASSERT_TRUE(LoadContext(hostDir));

    HostNetworkUsageParser parser(hostDir);
    auto data = parser.ParseData<HostNetworkUsageRaw>();
    // Slices are parsed inside ProduceData, so the parser status stays NOT_EXIST here
    EXPECT_NE(parser.GetStatus(), ParserStatus::ERROR);
    // One record per slice, no delta across slices
    ASSERT_EQ(data.size(), 2U);
    EXPECT_DOUBLE_EQ(data[0]->startTime, 1e9);
    EXPECT_DOUBLE_EQ(data[0]->endTime, 2e9);
    EXPECT_NEAR(data[0]->speed, 400.0 / 1024.0, 1e-6);
    EXPECT_DOUBLE_EQ(data[1]->startTime, 5e9);
    EXPECT_DOUBLE_EQ(data[1]->endTime, 6e9);
    EXPECT_NEAR(data[1]->speed, 700.0 / 1024.0, 1e-6);
}

TEST_F(HostSystemParserUTest, ParseHostNetworkUsageUsesTotalInterfaceSpeed)
{
    // Two NICs with different speeds: usage must use the total capacity, so the line order (ethB then
    // ethA) cannot change the result.
    const auto hostDir =
        PrepareProf("network_total_speed",
                    R"([{"netCardName": "ethA", "speed": 1000}, {"netCardName": "ethB", "speed": 100}])", "1000000000");
    WriteData(hostDir, "host_network.data.slice_0",
              "time 1000000000\n"
              "ethB: 0 1 0 0 0 0 0 0 0 2 0\n"
              "ethA: 0 1 0 0 0 0 0 0 0 2 0\n"
              "time 2000000000\n"
              "ethB: 100 1 0 0 0 0 0 0 100 2 0\n"
              "ethA: 100 1 0 0 0 0 0 0 100 2 0\n");
    ASSERT_TRUE(LoadContext(hostDir));

    HostNetworkUsageParser parser(hostDir);
    auto data = parser.ParseData<HostNetworkUsageRaw>();
    // Slices are parsed inside ProduceData, so the parser status stays NOT_EXIST here
    EXPECT_NE(parser.GetStatus(), ParserStatus::ERROR);
    ASSERT_EQ(data.size(), 1U);
    // 400 bytes over 1 s = 200 B/s per NIC on average; total throughput 400 B/s against the
    // 1100 Mbits/s combined capacity.
    EXPECT_NEAR(data[0]->usage, 400.0 * 100.0 / (1100.0 * 125000.0), 1e-6);
    EXPECT_NEAR(data[0]->speed, 200.0 * 2 / 1024.0, 1e-6);
}

TEST_F(HostSystemParserUTest, ParseHostNetworkUsageZeroSpeedProducesNoRecord)
{
    // A NIC whose speed is unknown (0) cannot contribute to a ratio: the sample is skipped instead of
    // dividing by a zero capacity.
    const auto hostDir = PrepareProf("network_zero_speed", R"([{"netCardName": "eth0", "speed": 0}])", "1000000000");
    WriteData(hostDir, "host_network.data.slice_0",
              "time 1000000000\n"
              "eth0: 100 1 0 0 0 0 0 0 200 2 0\n"
              "time 2000000000\n"
              "eth0: 300 1 0 0 0 0 0 0 400 2 0\n");
    ASSERT_TRUE(LoadContext(hostDir));

    HostNetworkUsageParser parser(hostDir);
    auto data = parser.ParseData<HostNetworkUsageRaw>();
    EXPECT_NE(parser.GetStatus(), ParserStatus::ERROR);
    EXPECT_TRUE(data.empty());
}

TEST_F(HostSystemParserUTest, ParseHostNetworkUsageReadsLaterSliceWhenFirstSliceEmpty)
{
    const auto hostDir =
        PrepareProf("network_empty_first_slice", R"([{"netCardName": "eth0", "speed": 1000}])", "1000000000");
    WriteData(hostDir, "host_network.data.slice_0", "");
    WriteData(hostDir, "host_network.data.slice_1",
              "time 1000000000\n"
              "eth0: 100 1 0 0 0 0 0 0 200 2 0\n"
              "time 2000000000\n"
              "eth0: 300 1 0 0 0 0 0 0 400 2 0\n");
    ASSERT_TRUE(LoadContext(hostDir));

    HostNetworkUsageParser parser(hostDir);
    auto data = parser.ParseData<HostNetworkUsageRaw>();
    ASSERT_EQ(data.size(), 1U);
    EXPECT_DOUBLE_EQ(data[0]->startTime, 1e9);
    EXPECT_NEAR(data[0]->speed, 400.0 / 1024.0, 1e-6);
}

TEST_F(HostSystemParserUTest, ParseOsRuntimeStatistic)
{
    const auto hostDir = PrepareProf("osrt_basic", "[]", "1000000000");
    WriteData(hostDir, "host_syscall.data.slice_0",
              "1001.500000 ( 0.200 ms): python3/1234 read(fd=3)\n"
              "1001.600000 ( 0.300 ms): python3/1234 pthread_cond_wait(cond=0x1)\n");
    WriteData(hostDir, "host_pthreadcall.data.slice_0", "[pid 1234] 1002.000000 python->futex 0x1 0 <0.010>\n");
    ASSERT_TRUE(LoadContext(hostDir));

    OsRuntimeStatisticParser parser(hostDir);
    auto data = parser.ParseData<HostRuntimeApiRaw>();
    // Slices are parsed inside ProduceData, so the parser status stays NOT_EXIST here
    EXPECT_NE(parser.GetStatus(), ParserStatus::ERROR);
    ASSERT_EQ(data.size(), 3U);

    auto readApi = FindRecord(data, "read");
    ASSERT_NE(readApi, nullptr);
    EXPECT_EQ(readApi->comm, "python3");
    EXPECT_EQ(readApi->pid, 1234U);
    EXPECT_EQ(readApi->tid, 1234U);
    EXPECT_DOUBLE_EQ(readApi->startTime, 1001.5 * 1e6);
    EXPECT_DOUBLE_EQ(readApi->endTime, 1001.7 * 1e6);
    EXPECT_NEAR(readApi->duration, 2e5, 1.0);
    EXPECT_NEAR(readApi->transStart, 1e9, 1.0);
    EXPECT_NEAR(readApi->transEnd, 1e9 + 2e5, 1.0);

    auto futexApi = FindRecord(data, "futex");
    ASSERT_NE(futexApi, nullptr);
    EXPECT_EQ(futexApi->tid, 1234U);
    EXPECT_NEAR(futexApi->duration, 1e7, 1.0);
    EXPECT_NEAR(futexApi->transStart, 1e9, 1.0);
    EXPECT_NEAR(futexApi->transEnd, 1.01e9, 1.0);
}

TEST_F(HostSystemParserUTest, ParseOsRuntimeStatisticDropsPthreadLineWithoutDurationBracket)
{
    // A duration is only recognized when the last token ends with '>'
    const auto hostDir = PrepareProf("osrt_no_bracket", "[]", "1000000000");
    WriteData(hostDir, "host_pthreadcall.data.slice_0",
              "[pid 1234] 1002.000000 python->futex 0x1 0 <0.010>\n"
              "[pid 1234] 1002.100000 python->read 0x1 0 0.040\n");
    ASSERT_TRUE(LoadContext(hostDir));

    OsRuntimeStatisticParser parser(hostDir);
    auto data = parser.ParseData<HostRuntimeApiRaw>();
    // Slices are parsed inside ProduceData, so the parser status stays NOT_EXIST here
    EXPECT_NE(parser.GetStatus(), ParserStatus::ERROR);
    ASSERT_EQ(data.size(), 1U);
    EXPECT_EQ(data[0]->name, "futex");
}

TEST_F(HostSystemParserUTest, ParseOsRuntimeStatisticWithUnsupportedLine)
{
    const auto hostDir = PrepareProf("osrt_unsupported", "[]", "1000000000");
    WriteData(hostDir, "host_syscall.data.slice_0",
              "1001.500000 ( 0.200 ms): python3/1234 read(fd=3)\n"
              "1001.600000 ( 0.300 ms): python3/1234 pthread_cond_wait(cond=0x1)\n");
    WriteData(hostDir, "host_syscall.data.slice_1",
              "1003.500000 ( 0.200 ms): python3/1234 unsupported_api(a=1)\n"
              "no time information line\n");
    ASSERT_TRUE(LoadContext(hostDir));

    OsRuntimeStatisticParser parser(hostDir);
    auto data = parser.ParseData<HostRuntimeApiRaw>();
    // Slices are parsed inside ProduceData, so the parser status stays NOT_EXIST here
    EXPECT_NE(parser.GetStatus(), ParserStatus::ERROR);
    // Only whitelisted syscall names are kept
    EXPECT_EQ(FindRecord(data, "unsupported_api"), nullptr);
    EXPECT_EQ(data.size(), 2U);
}

// A syscall whose arguments contain blanks must not be dropped: the name is the head of the second token.
TEST_F(HostSystemParserUTest, ParseOsRuntimeStatisticKeepsCallWithSpaceInArguments)
{
    const auto hostDir = PrepareProf("osrt_space_arg", "[]", "1000000000");
    WriteData(hostDir, "host_syscall.data.slice_0", "1001.500000 ( 0.200 ms): python3/1234 write(fd=3, buf=\"a b\")\n");

    ASSERT_TRUE(LoadContext(hostDir));
    OsRuntimeStatisticParser parser(hostDir);
    auto data = parser.ParseData<HostRuntimeApiRaw>();
    ASSERT_EQ(data.size(), 1U);
    EXPECT_EQ(data[0]->name, "write");
    EXPECT_EQ(data[0]->comm, "python3");
    EXPECT_EQ(data[0]->pid, 1234U);
    EXPECT_EQ(data[0]->tid, 1234U);
}

TEST_F(HostSystemParserUTest, ParseHostNetworkUsageSortsSlicesNumerically)
{
    const auto hostDir =
        PrepareProf("network_slice_order", R"([{"netCardName": "eth0", "speed": 1000}])", "1000000000");
    WriteData(hostDir, "host_network.data.slice_2",
              "time 1000000000\neth0: 100 1 0 0 0 0 0 0 200 2 0\n"
              "time 2000000000\neth0: 300 1 0 0 0 0 0 0 400 2 0\n");
    WriteData(hostDir, "host_network.data.slice_10",
              "time 5000000000\neth0: 100 1 0 0 0 0 0 0 200 2 0\n"
              "time 6000000000\neth0: 300 1 0 0 0 0 0 0 400 2 0\n");
    ASSERT_TRUE(LoadContext(hostDir));

    HostNetworkUsageParser parser(hostDir);
    auto data = parser.ParseData<HostNetworkUsageRaw>();
    ASSERT_EQ(data.size(), 2U);
    EXPECT_DOUBLE_EQ(data[0]->startTime, 1e9);
    EXPECT_DOUBLE_EQ(data[1]->startTime, 5e9);
}

TEST_F(HostSystemParserUTest, ParseOsRuntimeStatisticSortsSlicesNumerically)
{
    const auto hostDir = PrepareProf("osrt_slice_order", "[]", "1000000000");
    WriteData(hostDir, "host_syscall.data.slice_2", "1001.500000 ( 0.200 ms): python3/1234 read(fd=3)\n");
    WriteData(hostDir, "host_syscall.data.slice_10", "1003.500000 ( 0.200 ms): python3/1234 read(fd=4)\n");
    ASSERT_TRUE(LoadContext(hostDir));

    OsRuntimeStatisticParser parser(hostDir);
    auto data = parser.ParseData<HostRuntimeApiRaw>();
    ASSERT_EQ(data.size(), 2U);
    EXPECT_DOUBLE_EQ(data[0]->startTime, 1001.5 * 1e6);
    EXPECT_DOUBLE_EQ(data[1]->startTime, 1003.5 * 1e6);
}
