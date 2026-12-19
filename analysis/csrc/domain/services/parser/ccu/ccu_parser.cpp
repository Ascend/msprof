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

#include "analysis/csrc/domain/services/parser/ccu/include/ccu_parser.h"

#include <algorithm>
#include <array>
#include <limits>
#include <map>
#include <regex>
#include <set>
#include <tuple>
#include <unordered_map>
#include <utility>

#include "analysis/csrc/domain/services/device_context/device_context.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/process/include/process.h"
#include "analysis/csrc/infrastructure/resource/chip_id.h"
#include "analysis/csrc/infrastructure/utils/binary_utils.h"
#include "analysis/csrc/infrastructure/utils/common_constant.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
using namespace Infra;
using namespace Utils;

namespace
{
constexpr uint32_t DEFAULT_STREAM_ID = 65535;
constexpr size_t READ_BUFFER_SIZE = 1024 * 1024;
}  // namespace

namespace CCUV61
{
constexpr size_t MISSION_RECORD_SIZE = 64;
constexpr size_t CHANNEL_RECORD_SIZE = 2816;
constexpr uint32_t CHANNEL_COUNT = 128;
constexpr uint64_t RELATIVE_TIME_SCALE = 4;
}  // namespace CCUV61

namespace CCUV62
{
constexpr size_t CHANNEL_RECORD_SIZE = 384;
constexpr uint32_t CHANNEL_COUNT = 32;
constexpr uint32_t WORD_COUNT = 96;
constexpr uint32_t CHANNEL_IDS_PER_WORD = 3U;
constexpr uint32_t CHANNEL_ID_BITS = 10U;
constexpr uint32_t CHANNEL_ID_MASK = (1U << CHANNEL_ID_BITS) - 1U;
constexpr uint32_t CHANNEL_VID_INDEX = 11;
constexpr uint32_t SYSCNT_LOW_INDEX = 12;
constexpr uint32_t SYSCNT_HIGH_INDEX = 13;
constexpr uint32_t SYSCNT_HIGH_SHIFT = 32U;
constexpr uint32_t METRIC_START_INDEX = 14;
constexpr uint32_t METRIC_WORDS_PER_CHANNEL = 2U;
constexpr uint32_t CHANNEL_VID_BIT_MASK = 1U;
constexpr uint64_t SYSCNT_RESTORE_SCALE = 4;

static_assert(CHANNEL_ID_MASK <= std::numeric_limits<uint16_t>::max(), "Channel id mask must fit uint16_t");
static_assert((CHANNEL_COUNT + CHANNEL_IDS_PER_WORD - 1U) / CHANNEL_IDS_PER_WORD <= CHANNEL_VID_INDEX,
              "Packed channel ids exceed header words");
static_assert(METRIC_START_INDEX + CHANNEL_COUNT * METRIC_WORDS_PER_CHANNEL <= WORD_COUNT,
              "Channel metrics exceed record word count");
}  // namespace CCUV62

namespace
{
enum class CCUDataKind
{
    MISSION,
    CHANNEL
};

struct SourceKey
{
    uint32_t dieId = 0;
    std::string sourceId;

    bool operator<(const SourceKey& other) const
    {
        return std::tie(dieId, sourceId) < std::tie(other.dieId, other.sourceId);
    }
};

struct CCUSourceFile
{
    std::string name;
    std::string path;
    SourceKey source;
    uint64_t size = 0;
    uint32_t sliceOrder = 0;
    bool shouldProcess = false;
};

struct CCUSourceState
{
    uint64_t totalSize = 0;
    uint64_t leadingOffset = 0;
    bool hasPending = false;
    bool hasCompleted = false;
    std::vector<uint8_t> tail;
};

std::string NormalizeNumber(const std::string& value)
{
    const auto first = value.find_first_not_of('0');
    return first == std::string::npos ? "0" : value.substr(first);
}

const std::regex& GetFilePattern(CCUDataKind dataKind)
{
    // Keep these prefixes aligned with the existing Python CCU file patterns.
    static const std::regex missionPattern(R"(^ccu([01])\.instr\.([0-9]+)\.slice_([0-9]+))");
    static const std::regex channelPattern(R"(^ccu([01])\.stat\.([0-9]+)\.slice_([0-9]+))");
    return dataKind == CCUDataKind::MISSION ? missionPattern : channelPattern;
}

bool DiscoverFiles(const std::string& dataPath, CCUDataKind dataKind, std::vector<CCUSourceFile>& files)
{
    if (!File::CheckDir(dataPath))
    {
        ERROR("Invalid CCU data directory: %", dataPath);
        return false;
    }
    const std::vector<std::string> prefixes = dataKind == CCUDataKind::MISSION
                                                  ? std::vector<std::string>{"ccu0.instr.", "ccu1.instr."}
                                                  : std::vector<std::string>{"ccu0.stat.", "ccu1.stat."};
    const auto paths = File::GetOriginData(dataPath, prefixes, {".complete", ".done", ".zip"});
    const auto& pattern = GetFilePattern(dataKind);
    std::map<SourceKey, std::set<uint32_t>> seenSlices;
    for (const auto& path : paths)
    {
        const auto name = File::BaseName(path);
        std::smatch match;
        if (!std::regex_search(name, match, pattern))
        {
            continue;
        }
        CCUSourceFile file;
        file.name = name;
        file.path = path;
        file.source.dieId = static_cast<uint32_t>(match[1].str().front() - '0');
        file.source.sourceId = NormalizeNumber(match[2].str());
        const auto suffix = Split(name, "_").back();
        if (StrToU32(file.sliceOrder, suffix) != ANALYSIS_OK)
        {
            ERROR("Failed to parse CCU slice number: %", name);
            return false;
        }
        if (!seenSlices[file.source].insert(file.sliceOrder).second)
        {
            ERROR("Duplicate CCU slice number % for die %, source %: %", file.sliceOrder, file.source.dieId,
                  file.source.sourceId, name);
            return false;
        }
        if (!FileReader::Check(path))
        {
            ERROR("Invalid CCU source file: %", name);
            return false;
        }
        file.size = File::Size(path);
        file.shouldProcess = !File::Exist(path + ".complete");
        files.emplace_back(std::move(file));
    }
    std::sort(files.begin(), files.end(),
              [](const CCUSourceFile& left, const CCUSourceFile& right) {
                  return std::tie(left.sliceOrder, left.source, left.name) <
                         std::tie(right.sliceOrder, right.source, right.name);
              });
    INFO("Found % CCU device files", files.size());
    return true;
}

bool InitSourceStates(const std::vector<CCUSourceFile>& files, size_t recordSize,
                      std::map<SourceKey, CCUSourceState>& states)
{
    for (const auto& file : files)
    {
        auto& state = states[file.source];
        if (state.totalSize > std::numeric_limits<uint64_t>::max() - file.size)
        {
            ERROR("CCU source size overflow: %", file.name);
            return false;
        }
        state.totalSize += file.size;
        state.hasPending |= file.shouldProcess;
        state.hasCompleted |= !file.shouldProcess;
    }
    for (auto& item : states)
    {
        if (item.second.hasPending && item.second.hasCompleted)
        {
            ERROR("Partially completed CCU source; clear parsed output and reimport the full capture");
            return false;
        }
        item.second.leadingOffset = item.second.totalSize % recordSize;
        item.second.tail.reserve(recordSize - 1);
    }
    return true;
}

template <typename DecodeFunc>
bool DecodeFile(const CCUSourceFile& file, size_t recordSize, CCUSourceState& state, std::vector<uint8_t>& readBuffer,
                DecodeFunc decode)
{
    if (recordSize == 0 || readBuffer.size() < (recordSize - 1) + READ_BUFFER_SIZE)
    {
        ERROR("Invalid CCU record size or read buffer for file: %", file.name);
        return false;
    }
    if (File::Size(file.path) != file.size)
    {
        ERROR("CCU file size changed while parsing: %", file.name);
        return false;
    }
    FileReader reader(file.path, std::ios::in | std::ios::binary);
    if (!reader.IsOpen())
    {
        ERROR("Open CCU source file failed: %", file.name);
        return false;
    }

    uint64_t fileOffset = 0;
    if (state.leadingOffset != 0)
    {
        fileOffset = std::min(state.leadingOffset, file.size);
        state.leadingOffset -= fileOffset;
        if (!reader.Seek(fileOffset))
        {
            ERROR("Seek CCU source file failed: %", file.name);
            return false;
        }
    }

    uint64_t remaining = file.size - fileOffset;
    while (remaining > 0)
    {
        const size_t tailSize = state.tail.size();
        if (tailSize >= recordSize)
        {
            ERROR("Invalid CCU tail state size % for file: %", tailSize, file.name);
            return false;
        }
        if (tailSize > 0)
        {
            std::copy(state.tail.begin(), state.tail.end(), readBuffer.begin());
        }
        const size_t readSize = static_cast<size_t>(std::min<uint64_t>(remaining, READ_BUFFER_SIZE));
        size_t bytesRead = 0;
        if (!reader.ReadBytes(readBuffer.data() + tailSize, readSize, bytesRead) || bytesRead != readSize)
        {
            ERROR("Read CCU source file failed or size changed: %", file.name);
            return false;
        }
        remaining -= readSize;

        const size_t totalBytes = tailSize + readSize;
        const size_t completeSize = totalBytes / recordSize * recordSize;
        for (size_t offset = 0; offset < completeSize; offset += recordSize)
        {
            if (!decode(readBuffer.data() + offset, recordSize, file.source.dieId))
            {
                ERROR("Decode CCU record failed in file: %", file.name);
                return false;
            }
        }
        state.tail.assign(readBuffer.begin() + completeSize, readBuffer.begin() + totalBytes);
    }
    return File::Size(file.path) == file.size;
}

template <typename DecodeFunc>
bool ParseSourceFiles(const std::string& devicePath, CCUDataKind dataKind, size_t recordSize, DecodeFunc decode,
                      std::vector<std::string>& completedFiles, bool& hasCompletedFiles)
{
    if (recordSize == 0)
    {
        ERROR("Invalid CCU record size: 0");
        return false;
    }
    const std::string dataPath = File::PathJoin({devicePath, "data"});
    std::vector<CCUSourceFile> files;
    if (!DiscoverFiles(dataPath, dataKind, files))
    {
        return false;
    }
    std::map<SourceKey, CCUSourceState> states;
    hasCompletedFiles =
        std::any_of(files.begin(), files.end(), [](const CCUSourceFile& file) { return !file.shouldProcess; });
    if (!InitSourceStates(files, recordSize, states))
    {
        return false;
    }

    std::vector<uint8_t> readBuffer((recordSize - 1) + READ_BUFFER_SIZE);
    for (const auto& file : files)
    {
        if (!file.shouldProcess)
        {
            continue;
        }
        if (file.size == 0)
        {
            ERROR("CCU source file is empty: %", file.name);
            return false;
        }
        if (!DecodeFile(file, recordSize, states[file.source], readBuffer, decode))
        {
            return false;
        }
        completedFiles.emplace_back(file.name);
    }
    for (const auto& item : states)
    {
        if (!item.second.tail.empty())
        {
            ERROR("CCU source has % trailing bytes after parsing, die: %, source: %", item.second.tail.size(),
                  item.first.dieId, item.first.sourceId);
            return false;
        }
    }
    return true;
}

bool ResolveMissionStreamIds(const DeviceContext& context, std::vector<CCUV61::MissionRecord>& records)
{
    for (auto& record : records)
    {
        record.streamId = DEFAULT_STREAM_ID;
    }
    if (records.empty())
    {
        return true;
    }

    DeviceInfo deviceInfo{};
    context.Getter(deviceInfo);
    const std::string profPath = File::PathJoin({context.GetDeviceFilePath(), ".."});
    const std::string runtimePath = File::PathJoin({profPath, Common::HOST, Common::SQLITE, "runtime.db"});
    if (!File::Exist(runtimePath))
    {
        WARN("Host runtime database does not exist; CCU mission stream id uses %", DEFAULT_STREAM_ID);
        return true;
    }

    DBRunner runner(runtimePath);
    std::vector<std::tuple<uint64_t>> tableCount;
    const std::string tableQuery = "SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND name='HostTask'";
    if (!runner.QueryData(tableQuery, tableCount) || tableCount.size() != 1)
    {
        ERROR("Query HostTask table metadata failed");
        return false;
    }
    if (std::get<0>(tableCount[0]) == 0)
    {
        WARN("HostTask table does not exist; CCU mission stream id uses %", DEFAULT_STREAM_ID);
        return true;
    }
    const std::string sql =
        "SELECT task_id, stream_id FROM HostTask WHERE device_id=" + std::to_string(deviceInfo.deviceId) +
        " ORDER BY timestamp";
    std::vector<std::tuple<uint32_t, uint32_t>> hostRows;
    if (!runner.QueryData(sql, hostRows))
    {
        ERROR("Query HostTask failed");
        return false;
    }

    std::unordered_map<uint32_t, uint32_t> streamByTask;
    streamByTask.reserve(hostRows.size());
    for (const auto& row : hostRows)
    {
        const uint32_t taskId = std::get<0>(row);
        if (!streamByTask.emplace(taskId, std::get<1>(row)).second)
        {
            ERROR("Duplicate task_id found while resolving CCU stream id: %", taskId);
        }
    }
    for (auto& record : records)
    {
        const auto stream = streamByTask.find(record.taskId);
        if (stream != streamByTask.end())
        {
            record.streamId = stream->second;
        }
    }
    return true;
}

template <typename DataSet>
uint32_t InjectCcuDataSet(DataSet&& parsedData, uint16_t deviceId, const char* dataName)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    std::shared_ptr<DataSet> result;
    MAKE_SHARED0_RETURN_VALUE(result, DataSet, ANALYSIS_ERROR);
    *result = std::move(parsedData);
    const size_t rows = result->records.size();
    const size_t files = result->completedFiles.size();
    if (!dataInventory.Inject(std::move(result), deviceId))
    {
        ERROR("Inject CCU % data failed", dataName);
        return ANALYSIS_ERROR;
    }
    INFO("Parsed % CCU % rows from % files", rows, dataName, files);
    return ANALYSIS_OK;
}

}  // namespace

bool CCUMissionParser::DecodeV6_1(const uint8_t* data, size_t size, std::vector<CCUV61::MissionRecord>& records)
{
    if (data == nullptr || size != CCUV61::MISSION_RECORD_SIZE)
    {
        return false;
    }

    const size_t initialSize = records.size();
    std::array<uint16_t, 16> relativeTimes{};
    for (size_t i = 0; i < relativeTimes.size(); ++i)
    {
        relativeTimes[i] = ReadLittleEndian<uint16_t>(data + i * sizeof(uint16_t));
    }
    const uint64_t setckeBitStartTime = ReadLittleEndian<uint64_t>(data + 32);
    const uint16_t setckeBitInstrId = ReadLittleEndian<uint16_t>(data + 40);
    const uint64_t lpEndTime = ReadLittleEndian<uint64_t>(data + 42);
    const uint64_t lpStartTime = ReadLittleEndian<uint64_t>(data + 50);
    const uint16_t lpInstrId = ReadLittleEndian<uint16_t>(data + 58);
    const uint16_t rawStreamId = ReadLittleEndian<uint16_t>(data + 60);
    const uint16_t rawTaskId = ReadLittleEndian<uint16_t>(data + 62);
    const uint32_t taskId = (static_cast<uint32_t>(rawTaskId) << 16) | rawStreamId;

    if (setckeBitStartTime == 0)
    {
        records.push_back(
            {rawStreamId, taskId, lpInstrId, lpStartTime, lpEndTime, setckeBitInstrId, setckeBitStartTime, 0, 0});
        return true;
    }
    for (size_t i = 0; i < relativeTimes.size(); ++i)
    {
        const uint64_t relativeTime = static_cast<uint64_t>(relativeTimes[i]) * CCUV61::RELATIVE_TIME_SCALE;
        if (setckeBitStartTime > std::numeric_limits<uint64_t>::max() - relativeTime)
        {
            ERROR("CCU mission relative end time overflow");
            records.resize(initialSize);
            return false;
        }
        const uint64_t relEndTime = setckeBitStartTime + relativeTime;
        records.push_back({rawStreamId, taskId, lpInstrId, lpStartTime, lpEndTime, setckeBitInstrId, setckeBitStartTime,
                           static_cast<uint32_t>(relativeTimes.size() - 1 - i), relEndTime});
    }
    return true;
}

uint32_t CCUMissionParser::ProcessEntry(const Infra::Context& context)
{
    if (context.GetChipID() != CHIP_V6_1_0 && context.GetChipID() != CHIP_V6_1_1)
    {
        ERROR("Unsupported chip id for CCU v6.1 mission parser: %", context.GetChipID());
        return ANALYSIS_ERROR;
    }
    const auto& deviceContext = static_cast<const DeviceContext&>(context);
    CCUV61::MissionDataSet parsedData;
    const auto decoder = [&parsedData](const uint8_t* data, size_t size, uint32_t)
    { return CCUMissionParser::DecodeV6_1(data, size, parsedData.records); };
    if (!ParseSourceFiles(deviceContext.GetDeviceFilePath(), CCUDataKind::MISSION, CCUV61::MISSION_RECORD_SIZE, decoder,
                          parsedData.completedFiles, parsedData.hasCompletedFiles))
    {
        return ANALYSIS_ERROR;
    }
    if (!ResolveMissionStreamIds(deviceContext, parsedData.records))
    {
        return ANALYSIS_ERROR;
    }
    return InjectCcuDataSet(std::move(parsedData), context.GetDeviceId(), "mission");
}

bool CCUChannelParser::DecodeV6_1(const uint8_t* data, size_t size, std::vector<CCUV61::ChannelRecord>& records)
{
    if (data == nullptr || size != CCUV61::CHANNEL_RECORD_SIZE)
    {
        return false;
    }

    const size_t initialSize = records.size();
    size_t wordOffset = 0;
    for (uint32_t channelId = 0; channelId < CCUV61::CHANNEL_COUNT; ++channelId)
    {
        const bool specialChannel = channelId == 120 || channelId == 124;
        const size_t dataOffset = wordOffset + (specialChannel ? 6 : 0);
        const uint64_t timestamp =
            (static_cast<uint64_t>(ReadLittleEndian<uint32_t>(data + (dataOffset + 1) * 4)) << 32) |
            ReadLittleEndian<uint32_t>(data + dataOffset * 4);
        const uint32_t avgBw = ReadLittleEndian<uint32_t>(data + (dataOffset + 2) * 4);
        const uint32_t minBw = ReadLittleEndian<uint32_t>(data + (dataOffset + 3) * 4);
        const uint32_t maxBw = ReadLittleEndian<uint32_t>(data + (dataOffset + 4) * 4);
        records.push_back({channelId, timestamp, maxBw, minBw, avgBw});

        if (channelId < 120)
        {
            wordOffset += channelId % 12 == 11 ? 9 : 5;
        }
        else
        {
            static const std::array<size_t, 8> tailIntervals = {{11, 5, 5, 11, 11, 5, 5, 11}};
            wordOffset += tailIntervals[channelId - 120];
        }
    }
    return records.size() - initialSize == CCUV61::CHANNEL_COUNT;
}

bool CCUChannelParser::DecodeV6_2(const uint8_t* data, size_t size, uint32_t dieId,
                                  std::vector<CCUV62::ChannelRecord>& records)
{
    if (data == nullptr || size != CCUV62::CHANNEL_RECORD_SIZE)
    {
        return false;
    }

    std::array<uint32_t, CCUV62::WORD_COUNT> words{};
    for (size_t i = 0; i < words.size(); ++i)
    {
        words[i] = ReadLittleEndian<uint32_t>(data + i * sizeof(uint32_t));
    }

    // Three ten-bit channel ids are packed into each word, in channel order.
    std::array<uint16_t, CCUV62::CHANNEL_COUNT> channelIds{};
    for (uint32_t index = 0; index < CCUV62::CHANNEL_COUNT; ++index)
    {
        const uint32_t wordIdx = index / CCUV62::CHANNEL_IDS_PER_WORD;
        const uint32_t bitOffset = (index % CCUV62::CHANNEL_IDS_PER_WORD) * CCUV62::CHANNEL_ID_BITS;
        channelIds[index] = static_cast<uint16_t>((words[wordIdx] >> bitOffset) & CCUV62::CHANNEL_ID_MASK);
    }

    const uint64_t rawSyscnt = (static_cast<uint64_t>(words[CCUV62::SYSCNT_HIGH_INDEX]) << CCUV62::SYSCNT_HIGH_SHIFT) |
                               words[CCUV62::SYSCNT_LOW_INDEX];
    if (rawSyscnt > std::numeric_limits<uint64_t>::max() / CCUV62::SYSCNT_RESTORE_SCALE)
    {
        ERROR("CCU v6.2 channel syscnt overflow");
        return false;
    }
    const uint64_t syscnt = rawSyscnt * CCUV62::SYSCNT_RESTORE_SCALE;
    const uint32_t channelVid = words[CCUV62::CHANNEL_VID_INDEX];

    for (uint32_t index = 0; index < CCUV62::CHANNEL_COUNT; ++index)
    {
        if (((channelVid >> index) & CCUV62::CHANNEL_VID_BIT_MASK) == 0)
        {
            continue;
        }
        const size_t metricOffset =
            CCUV62::METRIC_START_INDEX + static_cast<size_t>(index) * CCUV62::METRIC_WORDS_PER_CHANNEL;
        if (metricOffset + 1U >= words.size())
        {
            ERROR("CCU v6.2 channel metric offset out of range: %", metricOffset);
            return false;
        }
        records.push_back({channelIds[index], syscnt, words[metricOffset + 1U], words[metricOffset], dieId});
    }
    return true;
}

uint32_t CCUChannelParser::ProcessEntry(const Infra::Context& context)
{
    const uint32_t chipId = context.GetChipID();
    const auto& deviceContext = static_cast<const DeviceContext&>(context);
    if (chipId == CHIP_V6_2_0)
    {
        CCUV62::ChannelDataSet parsedData;
        const auto decoder = [&parsedData](const uint8_t* data, size_t size, uint32_t dieId)
        { return CCUChannelParser::DecodeV6_2(data, size, dieId, parsedData.records); };
        if (!ParseSourceFiles(deviceContext.GetDeviceFilePath(), CCUDataKind::CHANNEL, CCUV62::CHANNEL_RECORD_SIZE,
                              decoder, parsedData.completedFiles, parsedData.hasCompletedFiles))
        {
            return ANALYSIS_ERROR;
        }
        return InjectCcuDataSet(std::move(parsedData), context.GetDeviceId(), "v6.2 channel");
    }
    if (chipId != CHIP_V6_1_0 && chipId != CHIP_V6_1_1)
    {
        ERROR("Unsupported chip id for CCU channel parser: %", chipId);
        return ANALYSIS_ERROR;
    }
    CCUV61::ChannelDataSet parsedData;
    const auto decoder = [&parsedData](const uint8_t* data, size_t size, uint32_t)
    { return CCUChannelParser::DecodeV6_1(data, size, parsedData.records); };
    if (!ParseSourceFiles(deviceContext.GetDeviceFilePath(), CCUDataKind::CHANNEL, CCUV61::CHANNEL_RECORD_SIZE, decoder,
                          parsedData.completedFiles, parsedData.hasCompletedFiles))
    {
        return ANALYSIS_ERROR;
    }
    return InjectCcuDataSet(std::move(parsedData), context.GetDeviceId(), "channel");
}

}  // namespace Domain
}  // namespace Analysis
