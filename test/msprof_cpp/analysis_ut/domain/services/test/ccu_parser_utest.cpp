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

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <fstream>
#include <limits>
#include <memory>
#include <string>
#include <tuple>
#include <typeindex>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_ccu.h"
#include "analysis/csrc/domain/services/device_context/device_context.h"
#include "analysis/csrc/domain/services/parser/ccu/include/ccu_parser.h"
#include "analysis/csrc/domain/services/persistence/device/ccu_persistence.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/process/include/process_control.h"
#include "analysis/csrc/infrastructure/process/include/topo_graph.h"
#include "analysis/csrc/infrastructure/resource/chip_id.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "gtest/gtest.h"

namespace Analysis
{
namespace Domain
{
using namespace Infra;
using namespace Application;
using namespace Utils;

namespace
{
const std::string TEST_ROOT = "./ccu_parser_utest";
const std::string DEVICE_PATH = File::PathJoin({TEST_ROOT, "device_0"});
const std::string DATA_PATH = File::PathJoin({DEVICE_PATH, "data"});
const std::string SQLITE_PATH = File::PathJoin({DEVICE_PATH, "sqlite"});
const std::string HOST_SQLITE_PATH = File::PathJoin({TEST_ROOT, "host", "sqlite"});
const std::string RUNTIME_DB_PATH = File::PathJoin({HOST_SQLITE_PATH, "runtime.db"});
const std::string CCU_DB_PATH = File::PathJoin({SQLITE_PATH, "ccu.db"});

std::atomic<size_t> nonCcuExecutions{0};
class NonCcuWriter : public Process
{
    uint32_t ProcessEntry(const Context&) override
    {
        ++nonCcuExecutions;
        return ANALYSIS_OK;
    }
};

template <typename T>
void PutLittleEndian(std::vector<uint8_t>& data, size_t offset, T value)
{
    for (size_t i = 0; i < sizeof(T); ++i)
    {
        data[offset + i] = static_cast<uint8_t>((value >> (i * 8)) & 0xff);
    }
}

std::vector<uint8_t> BuildMissionRecord(uint16_t streamId, uint16_t taskId, uint64_t setckeStart = 0)
{
    std::vector<uint8_t> data(64, 0);
    for (uint16_t i = 0; i < 16; ++i)
    {
        PutLittleEndian<uint16_t>(data, i * sizeof(uint16_t), static_cast<uint16_t>(i + 1));
    }
    PutLittleEndian<uint64_t>(data, 32, setckeStart);
    PutLittleEndian<uint16_t>(data, 40, 31);
    PutLittleEndian<uint64_t>(data, 42, 300);
    PutLittleEndian<uint64_t>(data, 50, 200);
    PutLittleEndian<uint16_t>(data, 58, 21);
    PutLittleEndian<uint16_t>(data, 60, streamId);
    PutLittleEndian<uint16_t>(data, 62, taskId);
    return data;
}

std::vector<uint8_t> BuildChannelRecord()
{
    std::vector<uint8_t> data(2816, 0);
    for (uint32_t i = 0; i < 704; ++i)
    {
        PutLittleEndian<uint32_t>(data, i * sizeof(uint32_t), 1000 + i);
    }
    return data;
}

std::vector<uint8_t> BuildChannelV62Record(uint32_t channelVid = UINT32_MAX, uint32_t syscntLow = 0x12345678U,
                                           uint32_t syscntHigh = 0x9U)
{
    std::vector<uint8_t> data(384, 0);
    std::array<uint16_t, 32> channelIds{};
    for (size_t i = 0; i < channelIds.size(); ++i)
    {
        channelIds[i] = static_cast<uint16_t>(100 + i);
    }
    for (size_t wordIndex = 0; wordIndex <= 10; ++wordIndex)
    {
        uint32_t word = channelIds[wordIndex * 3];
        word |= static_cast<uint32_t>(channelIds[wordIndex * 3 + 1]) << 10U;
        if (wordIndex < 10)
        {
            word |= static_cast<uint32_t>(channelIds[wordIndex * 3 + 2]) << 20U;
        }
        PutLittleEndian<uint32_t>(data, wordIndex * sizeof(uint32_t), word);
    }
    PutLittleEndian<uint32_t>(data, 11 * sizeof(uint32_t), channelVid);
    PutLittleEndian<uint32_t>(data, 12 * sizeof(uint32_t), syscntLow);
    PutLittleEndian<uint32_t>(data, 13 * sizeof(uint32_t), syscntHigh);
    for (uint32_t index = 0; index < 32; ++index)
    {
        PutLittleEndian<uint32_t>(data, (14 + index * 2) * sizeof(uint32_t), index * 2 + 1);
        PutLittleEndian<uint32_t>(data, (15 + index * 2) * sizeof(uint32_t), index * 2 + 2);
    }
    return data;
}

void WriteBytes(const std::string& path, const std::vector<uint8_t>& data)
{
    std::ofstream output(path, std::ios::out | std::ios::binary | std::ios::trunc);
    ASSERT_TRUE(output.is_open());
    output.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    ASSERT_TRUE(output.good());
}

using HostTaskRows = std::vector<std::tuple<uint32_t, uint32_t, uint32_t, uint64_t>>;

void CreateRuntimeDb(const HostTaskRows& rows)
{
    DBRunner runner(RUNTIME_DB_PATH);
    ASSERT_TRUE(runner.CreateTable("HostTask", {{"task_id", "INTEGER"}, {"stream_id", "INTEGER"},
                                                {"device_id", "INTEGER"}, {"timestamp", "NUMERIC"}}));
    ASSERT_TRUE(runner.InsertData("HostTask", rows));
}

template <typename T>
std::unique_ptr<Process> CreateProcess()
{
    return std::unique_ptr<Process>(new T);
}

template <typename T>
TopoNodeDefinition CCUDefinition(const char* name, std::vector<TopoNodeId> dependencies = {})
{
    TopoNodeDefinition definition;
    definition.id = TOPO_NODE(DEVICE_PROCESSING, name);
    definition.scopeKind = TopoScopeKind::DEVICE;
    definition.runtimeType = typeid(T);
    definition.mandatory = true;
    definition.chipIds = {CHIP_V6_1_0, CHIP_V6_1_1};
    definition.processDependencies = std::move(dependencies);
    definition.creatorFactory = [](const TopoBuildContext&) -> ProcessCreator { return CreateProcess<T>; };
    return definition;
}

void RegisterCcuTopologyForTest()
{
    // This partial business target supplies only the three CCU implementations.
    static const bool registered = []
    {
        TopoNodeRegistry::Register(CCUDefinition<CCUMissionParser>("CcuMissionParser"));
        TopoNodeRegistry::Register(CCUDefinition<CCUChannelParser>("CcuChannelParser"));
        auto persistence = CCUDefinition<CCUPersistence>("CcuPersistence",
                                                         TOPO_DEPS(TOPO_NODE(DEVICE_PROCESSING, "CcuMissionParser"),
                                                                   TOPO_NODE(DEVICE_PROCESSING, "CcuChannelParser")));
        persistence.id.stage = TopoNodeStage::DEVICE_PERSISTENCE;
        persistence.inputDataTypes = {typeid(CCUV61::MissionDataSet), typeid(CCUV61::ChannelDataSet)};
        return TopoNodeRegistry::Register(std::move(persistence));
    }();
    (void)registered;
}

bool RunCcuTopology(DeviceContext& context, ProcessControlOptions options = {})
{
    RegisterCcuTopologyForTest();
    TopoBuildContext bindings;
    const std::string scope = "device_0";
    bindings.scopeChips[scope] = context.GetChipID();
    bindings.scopePaths[scope] = DEVICE_PATH;
    bindings.scopeContexts[scope] = std::shared_ptr<Context>(&context, [](Context*) {});
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    if (!builder.Build(bindings, {{TopoNodeStage::DEVICE_PERSISTENCE, "CcuPersistence", scope}}, graph))
    {
        return false;
    }
    ProcessControl executor(graph, options);
    return executor.ExecuteProcess();
}

}  // namespace

class CCUParserUTest : public testing::Test
{
   protected:
    void SetUp() override
    {
        DataInventory::GetInstance().Reset();
        if (File::CheckDir(TEST_ROOT))
        {
            ASSERT_TRUE(File::RemoveDir(TEST_ROOT, 0));
        }
        ASSERT_TRUE(File::CreateDir(TEST_ROOT));
        ASSERT_TRUE(File::CreateDir(DEVICE_PATH));
        ASSERT_TRUE(File::CreateDir(DATA_PATH));
        ASSERT_TRUE(File::CreateDir(SQLITE_PATH));
        ASSERT_TRUE(File::CreateDir(File::PathJoin({TEST_ROOT, "host"})));
        ASSERT_TRUE(File::CreateDir(HOST_SQLITE_PATH));
        context_.deviceContextInfo.deviceFilePath = DEVICE_PATH;
        context_.deviceContextInfo.deviceInfo.chipID = CHIP_V6_1_0;
        context_.deviceContextInfo.deviceInfo.deviceId = 0;
    }

    void TearDown() override
    {
        DataInventory::GetInstance().Reset();
        ASSERT_TRUE(File::RemoveDir(TEST_ROOT, 0));
    }

    DeviceContext context_;
};

TEST_F(CCUParserUTest, MissionDecoderKeepsPythonFieldAndSlotOrder)
{
    const auto data = BuildMissionRecord(7, 9, 1000);
    std::vector<CCUV61::MissionRecord> records;

    ASSERT_TRUE(CCUMissionParser::DecodeV6_1(data.data(), data.size(), records));
    ASSERT_EQ(16UL, records.size());
    EXPECT_EQ(7U, records.front().streamId);
    EXPECT_EQ((9U << 16) | 7U, records.front().taskId);
    EXPECT_EQ(21U, records.front().lpInstrId);
    EXPECT_EQ(200U, records.front().lpStartTime);
    EXPECT_EQ(300U, records.front().lpEndTime);
    EXPECT_EQ(31U, records.front().setckeBitInstrId);
    EXPECT_EQ(1000U, records.front().setckeBitStartTime);
    EXPECT_EQ(15U, records.front().relId);
    EXPECT_EQ(1004U, records.front().relEndTime);
    EXPECT_EQ(0U, records.back().relId);
    EXPECT_EQ(1064U, records.back().relEndTime);
}

TEST_F(CCUParserUTest, MissionDecoderCreatesDefaultRowWithoutSetcke)
{
    const auto data = BuildMissionRecord(3, 2);
    std::vector<CCUV61::MissionRecord> records;

    ASSERT_TRUE(CCUMissionParser::DecodeV6_1(data.data(), data.size(), records));
    ASSERT_EQ(1UL, records.size());
    EXPECT_EQ(0U, records.front().relId);
    EXPECT_EQ(0U, records.front().relEndTime);
}

TEST_F(CCUParserUTest, MissionDecoderRejectsRelativeTimeOverflowWithoutPublishingPartialRows)
{
    const auto data = BuildMissionRecord(3, 2, std::numeric_limits<uint64_t>::max());
    std::vector<CCUV61::MissionRecord> records(1);

    EXPECT_FALSE(CCUMissionParser::DecodeV6_1(data.data(), data.size(), records));
    ASSERT_EQ(1UL, records.size());
    EXPECT_EQ(0U, records.front().taskId);
}

TEST_F(CCUParserUTest, ChannelDecoderKeepsV61SpecialOffsets)
{
    const auto data = BuildChannelRecord();
    std::vector<CCUV61::ChannelRecord> records;

    ASSERT_TRUE(CCUChannelParser::DecodeV6_1(data.data(), data.size(), records));
    ASSERT_EQ(128UL, records.size());
    EXPECT_EQ((static_cast<uint64_t>(1001) << 32) | 1000, records[0].timestamp);
    EXPECT_EQ(1004U, records[0].maxBw);
    EXPECT_EQ(1003U, records[0].minBw);
    EXPECT_EQ(1002U, records[0].avgBw);
    EXPECT_EQ((static_cast<uint64_t>(1647) << 32) | 1646, records[120].timestamp);
    EXPECT_EQ(1650U, records[120].maxBw);
    EXPECT_EQ((static_cast<uint64_t>(1679) << 32) | 1678, records[124].timestamp);
    EXPECT_EQ(1682U, records[124].maxBw);
}

TEST_F(CCUParserUTest, ChannelV62DecoderFiltersByChannelVidAndRestoresSyscnt)
{
    const uint32_t channelVid = (1U << 0) | (1U << 1) | (1U << 2) | (1U << 5);
    const auto data = BuildChannelV62Record(channelVid, 100, 2);
    std::vector<CCUV62::ChannelRecord> records;

    ASSERT_TRUE(CCUChannelParser::DecodeV6_2(data.data(), data.size(), 1, records));
    ASSERT_EQ(4UL, records.size());
    const uint64_t expectedSyscnt = ((static_cast<uint64_t>(2) << 32) | 100U) * 4U;
    EXPECT_EQ(100U, records[0].channelId);
    EXPECT_EQ(expectedSyscnt, records[0].syscnt);
    EXPECT_EQ(1U, records[0].avgDelay);
    EXPECT_EQ(2U, records[0].maxDelay);
    EXPECT_EQ(1U, records[0].dieId);
    EXPECT_EQ(102U, records[2].channelId);
    EXPECT_EQ(5U, records[2].avgDelay);
    EXPECT_EQ(6U, records[2].maxDelay);
    EXPECT_EQ(105U, records[3].channelId);
    EXPECT_EQ(11U, records[3].avgDelay);
    EXPECT_EQ(12U, records[3].maxDelay);
}

TEST_F(CCUParserUTest, ChannelV62DecoderRejectsIncompleteRecordAndSyscntOverflow)
{
    std::vector<CCUV62::ChannelRecord> records;
    std::vector<uint8_t> incomplete(383, 0);
    EXPECT_FALSE(CCUChannelParser::DecodeV6_2(incomplete.data(), incomplete.size(), 0, records));

    const auto overflow = BuildChannelV62Record(UINT32_MAX, std::numeric_limits<uint32_t>::max(),
                                                std::numeric_limits<uint32_t>::max());
    EXPECT_FALSE(CCUChannelParser::DecodeV6_2(overflow.data(), overflow.size(), 0, records));
    EXPECT_TRUE(records.empty());
}

TEST_F(CCUParserUTest, ChannelV62PersistenceWritesTextSyscntWithoutMarkers)
{
    auto dataset = std::make_shared<CCUV62::ChannelDataSet>();
    dataset->records = {{100, 155840502240ULL, 4, 3, 1}, {101, 800, 6, 5, 0}, {102, 0, 2, 1, 0}};
    dataset->hasSource = true;
    DeviceContext context;
    context.deviceContextInfo.deviceFilePath = DEVICE_PATH;
    context.deviceContextInfo.deviceInfo.chipID = CHIP_V6_2_0;
    context.deviceContextInfo.deviceInfo.deviceId = 0;
    auto& inventory = DataInventory::GetInstance();
    ASSERT_TRUE(inventory.Inject(std::move(dataset), context.GetDeviceId()));

    CCUPersistence persistence;
    EXPECT_EQ(ANALYSIS_OK, persistence.ProcessEntry(context));

    DBRunner runner(CCU_DB_PATH);
    std::vector<std::tuple<uint32_t, std::string, uint32_t, uint32_t, uint32_t>> rows;
    ASSERT_TRUE(runner.QueryData("SELECT channel_id, timestamp, max_delay, avg_delay, die_id "
                                 "FROM OriginChannelV62 ORDER BY rowid",
                                 rows));
    ASSERT_EQ(3UL, rows.size());
    EXPECT_EQ(100U, std::get<0>(rows[0]));
    EXPECT_EQ("155840502240", std::get<1>(rows[0]));
    EXPECT_EQ(4U, std::get<2>(rows[0]));
    EXPECT_EQ(3U, std::get<3>(rows[0]));
    EXPECT_EQ(1U, std::get<4>(rows[0]));
    EXPECT_EQ("800", std::get<1>(rows[1]));
    EXPECT_EQ("0", std::get<1>(rows[2]));
    EXPECT_FALSE(File::Exist(File::PathJoin({DATA_PATH, "ccu0.stat.7.slice_0.complete"})));

    const auto published = inventory.GetPtr<std::vector<CcuChannelV62Row>>(context.GetDeviceId());
    ASSERT_NE(nullptr, published);
    ASSERT_EQ(2UL, published->size());
    EXPECT_EQ(100U, (*published)[0].channelId);
    EXPECT_EQ(1U, (*published)[0].dieId);
    EXPECT_EQ(3U, (*published)[0].avgDelay);
    EXPECT_EQ(4U, (*published)[0].maxDelay);
    EXPECT_EQ(155840502240ULL, (*published)[0].syscnt);
    EXPECT_EQ(101U, (*published)[1].channelId);
    EXPECT_EQ(800ULL, (*published)[1].syscnt);
}

TEST_F(CCUParserUTest, ChannelV62PersistenceRejectsMissingParserOutput)
{
    DeviceContext context;
    context.deviceContextInfo.deviceFilePath = DEVICE_PATH;
    context.deviceContextInfo.deviceInfo.chipID = CHIP_V6_2_0;
    context.deviceContextInfo.deviceInfo.deviceId = 0;

    CCUPersistence persistence;
    EXPECT_EQ(ANALYSIS_ERROR, persistence.ProcessEntry(context));
    EXPECT_FALSE(File::Exist(CCU_DB_PATH));
}

TEST_F(CCUParserUTest, TopologyUsesEarliestStreamFromMinimalHostTaskWithDuplicateTaskIds)
{
    const uint32_t taskA = (9U << 16) | 7U;
    auto sourceA = BuildMissionRecord(7, 9);
    sourceA.insert(sourceA.begin(), {0xaa, 0xbb, 0xcc});
    const std::vector<uint8_t> sourceAHead(sourceA.begin(), sourceA.begin() + 20);
    const std::vector<uint8_t> sourceATail(sourceA.begin() + 20, sourceA.end());
    auto sourceB = BuildMissionRecord(3, 2);
    sourceB.insert(sourceB.begin(), 0xdd);

    WriteBytes(File::PathJoin({DATA_PATH, "ccu0.instr.7.slice_0"}), sourceAHead);
    WriteBytes(File::PathJoin({DATA_PATH, "ccu1.instr.8.slice_1"}), sourceB);
    WriteBytes(File::PathJoin({DATA_PATH, "ccu0.instr.7.slice_2"}), sourceATail);
    WriteBytes(File::PathJoin({DATA_PATH, "ccu0.stat.7.slice_0"}), BuildChannelRecord());
    CreateRuntimeDb({{taskA, 9, 0, 20}, {taskA, 70000, 0, 10}, {taskA, 3, 1, 5}});

    ProcessControlOptions options;
    options.maxWorkerThreads = 2;
    ASSERT_TRUE(RunCcuTopology(context_, options));

    using MissionRows =
        std::vector<std::tuple<uint32_t, uint32_t, uint32_t, uint64_t, uint64_t, uint32_t, uint64_t, uint32_t,
                               uint64_t>>;
    MissionRows missionRows;
    DBRunner runner(CCU_DB_PATH);
    ASSERT_TRUE(runner.QueryData("SELECT stream_id, task_id, lp_instr_id, lp_start_time, lp_end_time, "
                                 "setckebit_instr_id, setckebit_start_time, rel_id, rel_end_time "
                                 "FROM OriginMission ORDER BY rowid",
                                 missionRows));
    ASSERT_EQ(2UL, missionRows.size());
    EXPECT_EQ(65535U, std::get<0>(missionRows[0]));
    EXPECT_EQ((2U << 16) | 3U, std::get<1>(missionRows[0]));
    EXPECT_EQ(70000U, std::get<0>(missionRows[1]));
    EXPECT_EQ(taskA, std::get<1>(missionRows[1]));

    std::vector<std::tuple<uint32_t, uint64_t, uint32_t, uint32_t, uint32_t>> channelRows;
    ASSERT_TRUE(runner.QueryData("SELECT channel_id, timestamp, max_bw, min_bw, avg_bw "
                                 "FROM OriginChannel ORDER BY rowid",
                                 channelRows));
    ASSERT_EQ(128UL, channelRows.size());
    EXPECT_EQ(0U, std::get<0>(channelRows.front()));
    EXPECT_EQ(120U, std::get<0>(channelRows[120]));

    EXPECT_FALSE(File::Exist(File::PathJoin({DATA_PATH, "ccu0.instr.7.slice_0.complete"})));
    EXPECT_FALSE(File::Exist(File::PathJoin({DATA_PATH, "ccu1.instr.8.slice_1.complete"})));
    EXPECT_FALSE(File::Exist(File::PathJoin({DATA_PATH, "ccu0.instr.7.slice_2.complete"})));
    EXPECT_FALSE(File::Exist(File::PathJoin({DATA_PATH, "ccu0.stat.7.slice_0.complete"})));
}


TEST_F(CCUParserUTest, TopologyConsumesPrefixAcrossShortSlicesWithMixedLegacyMarkers)
{
    auto bytes = BuildMissionRecord(7, 9);
    bytes.insert(bytes.begin(), 7, 0xff);
    const std::vector<std::size_t> offsets = {0, 2, 5, bytes.size()};
    for (std::size_t i = 0; i < 3; ++i)
    {
        WriteBytes(File::PathJoin({DATA_PATH, "ccu0.instr.7.slice_" + std::to_string(i)}),
                   std::vector<uint8_t>(bytes.begin() + offsets[i], bytes.begin() + offsets[i + 1]));
    }
    WriteBytes(File::PathJoin({DATA_PATH, "ccu0.instr.7.slice_0.complete"}), {});
    ProcessControlOptions options;
    options.maxWorkerThreads = 2;
    ASSERT_TRUE(RunCcuTopology(context_, options));
    DBRunner runner(CCU_DB_PATH);
    std::vector<std::tuple<uint32_t>> rows;
    ASSERT_TRUE(runner.QueryData("SELECT task_id FROM OriginMission", rows));
    ASSERT_EQ(1U, rows.size());
    EXPECT_EQ((9U << 16) | 7U, std::get<0>(rows[0]));
    EXPECT_FALSE(File::Exist(File::PathJoin({DATA_PATH, "ccu0.instr.7.slice_1.complete"})));
}

TEST_F(CCUParserUTest, MissionPersistenceRejectsInsertIntoExistingEmptyTable)
{
    const auto source = File::PathJoin({DATA_PATH, "ccu0.instr.7.slice_0"});
    WriteBytes(source, {1});
    ASSERT_TRUE(RunCcuTopology(context_));
    EXPECT_FALSE(File::Exist(source + ".complete"));
    DBRunner runner(CCU_DB_PATH);
    ASSERT_TRUE(runner.CheckTableExists("OriginMission"));
    EXPECT_FALSE(runner.CheckTableExists("OriginChannel"));

    DataInventory::GetInstance().Reset();
    WriteBytes(source, BuildMissionRecord(7, 9));
    ASSERT_EQ(ANALYSIS_OK, CCUMissionParser().ProcessEntry(context_));
    ASSERT_EQ(ANALYSIS_OK, CCUChannelParser().ProcessEntry(context_));
    EXPECT_EQ(ANALYSIS_ERROR, CCUPersistence().ProcessEntry(context_));
    std::vector<std::tuple<uint64_t>> count;
    ASSERT_TRUE(runner.QueryData("SELECT COUNT(*) FROM OriginMission", count));
    ASSERT_EQ(1U, count.size());
    EXPECT_EQ(0U, std::get<0>(count[0]));
    EXPECT_EQ(nullptr, DataInventory::GetInstance().GetPtr<std::vector<CcuMissionRow>>(context_.GetDeviceId()));
}

TEST_F(CCUParserUTest, RepeatedMissionPersistenceRejectsDuplicateAndPreservesPublishedRows)
{
    const auto deviceId = context_.GetDeviceId();
    auto& inventory = DataInventory::GetInstance();
    WriteBytes(File::PathJoin({DATA_PATH, "ccu0.instr.7.slice_0"}), BuildMissionRecord(7, 9, 1000));
    ASSERT_EQ(ANALYSIS_OK, CCUMissionParser().ProcessEntry(context_));
    ASSERT_EQ(ANALYSIS_OK, CCUChannelParser().ProcessEntry(context_));
    ASSERT_EQ(ANALYSIS_OK, CCUPersistence().ProcessEntry(context_));
    const auto first = inventory.GetPtr<std::vector<CcuMissionRow>>(deviceId);
    ASSERT_NE(nullptr, first);
    ASSERT_EQ(16U, first->size());
    EXPECT_EQ(200U, first->front().lpStartTime);
    EXPECT_EQ(300U, first->front().lpEndTime);
    EXPECT_EQ(1000U, first->front().setckeBitStartTime);
    EXPECT_EQ(1004U, first->front().relEndTime);
    EXPECT_EQ(1064U, first->back().relEndTime);

    EXPECT_EQ(ANALYSIS_ERROR, CCUPersistence().ProcessEntry(context_));
    EXPECT_EQ(first, inventory.GetPtr<std::vector<CcuMissionRow>>(deviceId));
    std::vector<std::tuple<uint64_t>> rows;
    ASSERT_TRUE(DBRunner(CCU_DB_PATH).QueryData("SELECT rel_end_time FROM OriginMission ORDER BY rowid", rows));
    ASSERT_EQ(16U, rows.size());
    EXPECT_EQ(1004U, std::get<0>(rows.front()));
    EXPECT_EQ(1064U, std::get<0>(rows.back()));
}

TEST_F(CCUParserUTest, LegacyMarkersShouldNotPreventRebuildingMissingTables)
{
    const auto source = File::PathJoin({DATA_PATH, "ccu0.instr.7.slice_0"});
    WriteBytes(source, BuildMissionRecord(7, 9));
    WriteBytes(source + ".complete", {});
    WriteBytes(File::PathJoin({DATA_PATH, "ccu1.instr.8.slice_1"}), BuildMissionRecord(3, 2));
    ASSERT_TRUE(RunCcuTopology(context_));
    DBRunner runner(CCU_DB_PATH);
    std::vector<std::tuple<uint32_t>> rows;
    ASSERT_TRUE(runner.QueryData("SELECT task_id FROM OriginMission", rows));
    EXPECT_EQ(2U, rows.size());
    EXPECT_TRUE(File::Exist(source + ".complete"));
}

TEST_F(CCUParserUTest, ChannelCreationFailureLeavesNoPartialMissionTableOrSamples)
{
    WriteBytes(File::PathJoin({DATA_PATH, "ccu0.instr.7.slice_0"}), BuildMissionRecord(7, 9));
    WriteBytes(File::PathJoin({DATA_PATH, "ccu0.stat.7.slice_0"}), BuildChannelRecord());
    DBRunner runner(CCU_DB_PATH);
    // A view blocks creation of the second table without making the database reusable.
    ASSERT_TRUE(runner.UpdateData("CREATE VIEW OriginChannel AS SELECT 1 AS channel_id"));
    ASSERT_EQ(ANALYSIS_OK, CCUMissionParser().ProcessEntry(context_));
    ASSERT_EQ(ANALYSIS_OK, CCUChannelParser().ProcessEntry(context_));
    EXPECT_EQ(ANALYSIS_ERROR, CCUPersistence().ProcessEntry(context_));
    std::vector<std::tuple<std::string>> tables;
    ASSERT_TRUE(runner.QueryData("SELECT name FROM sqlite_master WHERE type='table'", tables));
    EXPECT_TRUE(tables.empty());
    EXPECT_EQ(nullptr, DataInventory::GetInstance().GetPtr<std::vector<CcuMissionRow>>(context_.GetDeviceId()));
    EXPECT_EQ(nullptr, DataInventory::GetInstance().GetPtr<std::vector<CcuChannelRow>>(context_.GetDeviceId()));
}

TEST_F(CCUParserUTest, MissingHostMappingShouldNotUseAnotherDeviceStream)
{
    WriteBytes(File::PathJoin({DATA_PATH, "ccu0.instr.7.slice_0"}), BuildMissionRecord(7, 9));
    CreateRuntimeDb({{(9U << 16) | 7U, 42, 1, 10}});
    ASSERT_TRUE(RunCcuTopology(context_));
    DBRunner runner(CCU_DB_PATH);
    std::vector<std::tuple<uint32_t>> rows;
    ASSERT_TRUE(runner.QueryData("SELECT stream_id FROM OriginMission", rows));
    ASSERT_EQ(1U, rows.size());
    EXPECT_EQ(65535U, std::get<0>(rows[0]));
}

TEST_F(CCUParserUTest, AbsentHostTaskShouldAllowDefaultStream)
{
    WriteBytes(File::PathJoin({DATA_PATH, "ccu0.instr.7.slice_0"}), BuildMissionRecord(7, 9));
    ASSERT_TRUE(DBRunner(RUNTIME_DB_PATH).CreateTable("OtherTable", {{"id", "INTEGER"}}));
    ASSERT_TRUE(RunCcuTopology(context_));
    std::vector<std::tuple<uint32_t>> rows;
    ASSERT_TRUE(DBRunner(CCU_DB_PATH).QueryData("SELECT stream_id FROM OriginMission", rows));
    ASSERT_EQ(1U, rows.size());
    EXPECT_EQ(65535U, std::get<0>(rows.front()));
}

TEST_F(CCUParserUTest, CorruptRuntimeShouldFailMissionWithoutPublishingDefaultStreams)
{
    WriteBytes(File::PathJoin({DATA_PATH, "ccu0.instr.7.slice_0"}), BuildMissionRecord(7, 9));
    WriteBytes(RUNTIME_DB_PATH, std::vector<uint8_t>(512, 0xff));
    EXPECT_FALSE(RunCcuTopology(context_));
    EXPECT_FALSE(File::Exist(CCU_DB_PATH));
}

TEST_F(CCUParserUTest, MissingRequiredHostTaskColumnsShouldFailMission)
{
    WriteBytes(File::PathJoin({DATA_PATH, "ccu0.instr.7.slice_0"}), BuildMissionRecord(7, 9));
    ASSERT_TRUE(DBRunner(RUNTIME_DB_PATH).CreateTable("HostTask", {{"task_id", "INTEGER"}}));
    EXPECT_FALSE(RunCcuTopology(context_));
    EXPECT_FALSE(File::Exist(CCU_DB_PATH));
}

TEST_F(CCUParserUTest, ChannelOnlyCaptureShouldNotQueryCorruptHostRuntime)
{
    WriteBytes(RUNTIME_DB_PATH, std::vector<uint8_t>(512, 0xff));
    WriteBytes(File::PathJoin({DATA_PATH, "ccu0.stat.7.slice_0"}), BuildChannelRecord());
    ASSERT_TRUE(RunCcuTopology(context_));
    EXPECT_TRUE(DBRunner(CCU_DB_PATH).CheckTableExists("OriginChannel"));
}

TEST_F(CCUParserUTest, SqliteIntegerOverflowShouldFailBeforeWritingTables)
{
    const std::string missionSource = "ccu0.instr.6.slice_0";
    const std::string channelSource = "ccu0.stat.7.slice_0";
    WriteBytes(File::PathJoin({DATA_PATH, missionSource}), BuildMissionRecord(7, 9));
    auto channel = BuildChannelRecord();
    PutLittleEndian<uint32_t>(channel, sizeof(uint32_t), std::numeric_limits<uint32_t>::max());
    WriteBytes(File::PathJoin({DATA_PATH, channelSource}), channel);

    EXPECT_FALSE(RunCcuTopology(context_));
    DBRunner runner(CCU_DB_PATH);
    EXPECT_FALSE(runner.CheckTableExists("OriginMission"));
    EXPECT_FALSE(runner.CheckTableExists("OriginChannel"));
    EXPECT_FALSE(File::Exist(File::PathJoin({DATA_PATH, missionSource + ".complete"})));
    EXPECT_FALSE(File::Exist(File::PathJoin({DATA_PATH, channelSource + ".complete"})));
}

TEST_F(CCUParserUTest, ArbitraryLengthSourceIdsShouldRemainIndependent)
{
    const std::string sourceA = "ccu0.instr.184467440737095516160.slice_0";
    const std::string sourceB = "ccu0.instr.184467440737095516161.slice_1";
    WriteBytes(File::PathJoin({DATA_PATH, sourceA}), BuildMissionRecord(7, 9));
    WriteBytes(File::PathJoin({DATA_PATH, sourceB}), BuildMissionRecord(3, 2));
    ASSERT_TRUE(RunCcuTopology(context_));

    DBRunner runner(CCU_DB_PATH);
    std::vector<std::tuple<uint32_t>> rows;
    ASSERT_TRUE(runner.QueryData("SELECT task_id FROM OriginMission", rows));
    EXPECT_EQ(2UL, rows.size());
}

TEST_F(CCUParserUTest, UnifiedDeviceEntryParsesCcuAlongsideOtherRegisteredProcesses)
{
    RegisterCcuTopologyForTest();
    auto other = CCUDefinition<NonCcuWriter>("NonCcuWriter");
    TopoNodeRegistry::Register(std::move(other));
    nonCcuExecutions = 0;
    const std::vector<std::pair<std::string, std::string>> config = {
        {"info.json.0", R"({"platform_version":"15","devices":"0","DeviceInfo":[{"hwts_frequency":"49",
            "aic_frequency":"1850","aiv_frequency":"1850","ai_core_num":25,"aiv_num":25}],
            "CPU":[{"Frequency":"100"}]})"},
        {"sample.json", R"({"ai_core_profiling":"on","ai_core_metrics":"PipeUtilization",
            "ai_core_profiling_events":"0x416","ai_core_profiling_mode":"task-based",
            "aicore_sampling_interval":10,"aiv_profiling":"on","aiv_metrics":"PipeUtilization",
            "aiv_profiling_events":"0x416","aiv_profiling_mode":"task-based","aiv_sampling_interval":10})"},
        {"start_info", R"({"collectionTimeBegin":"100","clockMonotonicRaw":"100"})"},
        {"host_start.log", "clock_monotonic_raw:100\ncntvct:100\ncntvct_diff:0\n"},
        {"dev_start.log", "clock_monotonic_raw:100\ncntvct:100\n"}
    };
    for (const auto& item : config) {
        std::ofstream output(File::PathJoin({DEVICE_PATH, item.first}));
        ASSERT_TRUE(output.is_open());
        output << item.second;
    }
    WriteBytes(File::PathJoin({DATA_PATH, "ccu0.instr.0.slice_0"}), BuildMissionRecord(1, 2));
    WriteBytes(File::PathJoin({DATA_PATH, "ccu0.stat.0.slice_0"}), BuildChannelRecord());

    ASSERT_TRUE(context_.Init(DEVICE_PATH));
    EXPECT_EQ(1UL, DeviceContextEntry(TEST_ROOT.c_str(), ""));
    EXPECT_EQ(1UL, nonCcuExecutions.load());
    DBRunner runner(CCU_DB_PATH);
    std::vector<std::tuple<uint32_t>> mission;
    ASSERT_TRUE(runner.QueryData("SELECT task_id FROM OriginMission", mission));
    EXPECT_FALSE(mission.empty());
    std::vector<std::tuple<uint32_t>> channel;
    ASSERT_TRUE(runner.QueryData("SELECT channel_id FROM OriginChannel", channel));
    EXPECT_EQ(128UL, channel.size());
}

TEST_F(CCUParserUTest, RegisteredTopologySupportsOnlyV61)
{
    RegisterCcuTopologyForTest();
    for (const auto& id : {TOPO_NODE(DEVICE_PROCESSING, "CcuMissionParser"),
                           TOPO_NODE(DEVICE_PROCESSING, "CcuChannelParser"),
                           TOPO_NODE(DEVICE_PERSISTENCE, "CcuPersistence")})
    {
        const auto* definition = TopoNodeRegistry::Find(id);
        ASSERT_NE(definition, nullptr);
        EXPECT_EQ(definition->chipIds, (std::vector<uint32_t>{CHIP_V6_1_0, CHIP_V6_1_1}));
    }
    const auto* persistence = TopoNodeRegistry::Find(TOPO_NODE(DEVICE_PERSISTENCE, "CcuPersistence"));
    ASSERT_NE(persistence, nullptr);
    EXPECT_EQ(persistence->processDependencies, TOPO_DEPS(TOPO_NODE(DEVICE_PROCESSING, "CcuMissionParser"),
                                                          TOPO_NODE(DEVICE_PROCESSING, "CcuChannelParser")));
}

TEST_F(CCUParserUTest, ChannelV62ParserRejectsMalformedSliceNumber)
{
    const std::string badSlice = "ccu0.stat.7.slice_0_bad";
    WriteBytes(File::PathJoin({DATA_PATH, badSlice}), BuildChannelV62Record(1U, 10U, 0U));
    context_.deviceContextInfo.deviceInfo.chipID = CHIP_V6_2_0;
    auto& inventory = DataInventory::GetInstance();
    CCUChannelParser parser;

    EXPECT_EQ(ANALYSIS_ERROR, parser.ProcessEntry(context_));
    EXPECT_EQ(nullptr, inventory.GetPtr<CCUV62::ChannelDataSet>(context_.GetDeviceId()));
    EXPECT_FALSE(File::Exist(File::PathJoin({DATA_PATH, badSlice + ".complete"})));
}

TEST_F(CCUParserUTest, ChannelV62ParserRejectsDuplicateSliceForSameSource)
{
    const std::string sliceA = "ccu0.stat.0.slice_0";
    const std::string sliceB = "ccu0.stat.00.slice_0";
    WriteBytes(File::PathJoin({DATA_PATH, sliceA}), BuildChannelV62Record(1U, 10U, 0U));
    WriteBytes(File::PathJoin({DATA_PATH, sliceB}), BuildChannelV62Record(1U, 20U, 0U));
    context_.deviceContextInfo.deviceInfo.chipID = CHIP_V6_2_0;
    auto& inventory = DataInventory::GetInstance();
    CCUChannelParser parser;

    EXPECT_EQ(ANALYSIS_ERROR, parser.ProcessEntry(context_));
    EXPECT_EQ(nullptr, inventory.GetPtr<CCUV62::ChannelDataSet>(context_.GetDeviceId()));
}

TEST_F(CCUParserUTest, ChannelV62ParserReadsMultiChunkFileAcrossOneMegabyteBoundary)
{
    constexpr size_t recordCount = 2800;
    std::vector<uint8_t> payload;
    payload.reserve(recordCount * 384U);
    for (size_t i = 0; i < recordCount; ++i)
    {
        auto record = BuildChannelV62Record(1U, static_cast<uint32_t>(i + 1U), 0U);
        payload.insert(payload.end(), record.begin(), record.end());
    }
    ASSERT_GT(payload.size(), 1024U * 1024U);
    WriteBytes(File::PathJoin({DATA_PATH, "ccu0.stat.0.slice_0"}), payload);
    context_.deviceContextInfo.deviceInfo.chipID = CHIP_V6_2_0;
    auto& inventory = DataInventory::GetInstance();
    CCUChannelParser parser;

    ASSERT_EQ(ANALYSIS_OK, parser.ProcessEntry(context_));
    const auto dataset = inventory.GetPtr<CCUV62::ChannelDataSet>(context_.GetDeviceId());
    ASSERT_NE(nullptr, dataset);
    ASSERT_EQ(recordCount, dataset->records.size());
    EXPECT_EQ(4ULL, dataset->records.front().syscnt);
    EXPECT_EQ(2731ULL * 4ULL, dataset->records[2730].syscnt);
    EXPECT_EQ(2732ULL * 4ULL, dataset->records[2731].syscnt);
    EXPECT_EQ(recordCount * 4ULL, dataset->records.back().syscnt);
}

}  // namespace Domain
}  // namespace Analysis
