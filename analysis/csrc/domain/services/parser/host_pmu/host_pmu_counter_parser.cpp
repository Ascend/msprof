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
#include "analysis/csrc/domain/services/parser/host_pmu/include/host_pmu_counter_parser.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <memory>
#include <sstream>
#include <unordered_map>
#include <utility>
#include <vector>

#include "analysis/csrc/domain/services/parser/host/chunk_generator.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
namespace
{
using Utils::Trim;

// File layout: <prof>/host/data/pmu/host_pmu_<pid|all>.data, plus a .timing sidecar holding one line
// per valid reading: "<timestamp>,<eventIndex>,<rawValue>,<timeEnabled>,<timeRunning>".
const char *const PMU_FILE_PREFIX = "host_pmu_";
// Only .data files carry samples; the timing sidecar and the collector's plain-text status file do not.
const char *const PMU_DATA_SUFFIX = ".data";
const char *const PMU_TIMING_SUFFIX = ".timing";
const char *const PMU_HOST_SUB_DIR = "host/data/pmu";
const char *const PMU_FLAT_SUB_DIR = "data/pmu";

// Info line: "#msprof_pmu_v1 #pid=<pid> cpu=<cpu> intervalNs=<ns> anchorMonoNs=<ns> anchorEpochNs=<ns>".
const char *const PMU_HEADER_PREFIX = "#msprof_pmu_v1";
const char *const PMU_PID_TAG = "#pid=";
const char *const PMU_CPU_TAG = " cpu=";
const char *const PMU_INTERVAL_TAG = " intervalNs=";
const char *const PMU_ANCHOR_MONO_TAG = " anchorMonoNs=";
const char *const PMU_ANCHOR_EPOCH_TAG = " anchorEpochNs=";

// A read that found the fd gone, or a counter the kernel reset because too many events shared one
// hardware counter, is written as nan. It has to survive as "unknown", not become 0.
const char *const PMU_VALUE_MISSING = "nan";

std::string UnitOf(const std::string &name, PmuCounterSource source)
{
    if (source == PmuCounterSource::SOFTWARE)
    {
        return (name == "task-clock" || name == "cpu-clock") ? UNIT_NS : UNIT_COUNT;
    }
    if (source == PmuCounterSource::GENERIC || source == PmuCounterSource::SYSFS)
    {
        return UNIT_COUNT;
    }
    return UNIT_UNKNOWN;
}
std::vector<std::string> CollectDataFiles(const std::string &dirPath)
{
    std::vector<std::string> files =
        Utils::File::GetOriginData(dirPath, std::vector<std::string>{PMU_FILE_PREFIX}, std::vector<std::string>());
    files.erase(std::remove_if(files.begin(), files.end(),
                               [](const std::string &file) { return !Utils::EndsWith(file, PMU_DATA_SUFFIX); }),
                files.end());
    std::sort(files.begin(), files.end());
    return files;
}
}  // namespace

void HostPmuCounterParser::Init()
{
    std::string dirPath = Utils::File::PathJoin({path_, PMU_HOST_SUB_DIR});
    bool dirFound = Utils::File::CheckDir(dirPath, false);
    if (!dirFound)
    {
        dirPath = Utils::File::PathJoin({path_, PMU_FLAT_SUB_DIR});
        dirFound = Utils::File::CheckDir(dirPath, false);
    }
    if (dirFound)
    {
        dataFiles_ = CollectDataFiles(dirPath);
    }
    if (dataFiles_.empty())
    {
        MAKE_SHARED_RETURN_VOID(chunkProducer_, ChunkGenerator, 0, std::string(), std::vector<std::string>(),
                                ChunkMode::TEXT);
        return;
    }
    MAKE_SHARED_RETURN_VOID(chunkProducer_, ChunkGenerator, 0, dataFiles_.front(), std::vector<std::string>(),
                            ChunkMode::TEXT);
}

bool HostPmuCounterParser::ParseHeaderLine(const std::string &path, const std::string &line, std::string &errorMsg)
{
    if (Trim(line) != PMU_HEADER_PREFIX)
    {
        errorMsg = path + ": unsupported header '" + Trim(line) + "'";
        return false;
    }
    return true;
}

bool HostPmuCounterParser::ParseInfoLine(const std::string &path, const std::string &line, PmuCounterBundle &bundle,
                                         std::string &errorMsg)
{
    const std::string info = Trim(line);
    const size_t pidPos = info.find(PMU_PID_TAG);
    const size_t cpuPos = info.find(PMU_CPU_TAG);
    const size_t intervalPos = info.find(PMU_INTERVAL_TAG);
    if (pidPos == std::string::npos || cpuPos == std::string::npos || intervalPos == std::string::npos)
    {
        errorMsg = path + ": malformed info line '" + info + "'";
        return false;
    }
    // -1 is a legal value ("all processes" / "any cpu"), so a failed parse is reported instead of being
    // returned as the sentinel: a malformed info line must be rejected, not read as "collect everything".
    if (Utils::StrToInt32(bundle.pid, info.substr(pidPos + std::strlen(PMU_PID_TAG),
                                                  cpuPos - pidPos - std::strlen(PMU_PID_TAG))) != ANALYSIS_OK ||
        Utils::StrToInt32(bundle.cpu, info.substr(cpuPos + std::strlen(PMU_CPU_TAG),
                                                  intervalPos - cpuPos - std::strlen(PMU_CPU_TAG))) != ANALYSIS_OK)
    {
        errorMsg = path + ": malformed pid/cpu in info line '" + info + "'";
        return false;
    }
    // The interval field ends either at the anchor pair or at end of line for older collectors.
    const size_t anchorMonoPos = info.find(PMU_ANCHOR_MONO_TAG);
    const size_t intervalEnd = (anchorMonoPos == std::string::npos) ? info.size() : anchorMonoPos;
    if (Utils::StrToU64(bundle.intervalNs, info.substr(intervalPos + std::strlen(PMU_INTERVAL_TAG),
                                                       intervalEnd - intervalPos - std::strlen(PMU_INTERVAL_TAG))) !=
        ANALYSIS_OK)
    {
        errorMsg = path + ": malformed interval in info line '" + info + "'";
        return false;
    }
    if (anchorMonoPos != std::string::npos)
    {
        const size_t anchorEpochPos = info.find(PMU_ANCHOR_EPOCH_TAG);
        if (anchorEpochPos == std::string::npos)
        {
            errorMsg = path + ": missing epoch anchor in info line '" + info + "'";
            return false;
        }
        if (Utils::StrToU64(bundle.anchorMonoNs, info.substr(anchorMonoPos + std::strlen(PMU_ANCHOR_MONO_TAG),
                                                             anchorEpochPos - anchorMonoPos -
                                                                 std::strlen(PMU_ANCHOR_MONO_TAG))) != ANALYSIS_OK ||
            Utils::StrToU64(bundle.anchorEpochNs, info.substr(anchorEpochPos + std::strlen(PMU_ANCHOR_EPOCH_TAG))) !=
                ANALYSIS_OK)
        {
            errorMsg = path + ": malformed clock anchor in info line '" + info + "'";
            return false;
        }
    }
    return true;
}

bool HostPmuCounterParser::ParseColumnLine(const std::string &path, const std::string &line, PmuCounterBundle &bundle,
                                           std::string &errorMsg)
{
    const std::vector<std::string> columns = Utils::Split(Trim(line), ",");
    // Column 0 is the timestamp, the rest are counters.
    if (columns.size() < 2)
    {
        errorMsg = path + ": column header has no counters";
        return false;
    }
    bundle.counters.clear();
    for (size_t i = 1; i < columns.size(); ++i)
    {
        const std::string column = Trim(columns[i]);
        PmuCounterDef def;
        // The collector writes "<name>/<source>". Older collectors wrote a bare name, so a missing
        // slash yields source=unknown rather than being treated as an error.
        const size_t slash = column.rfind('/');
        if (slash == std::string::npos)
        {
            def.name = column;
            def.source = PmuCounterSource::UNKNOWN;
        }
        else
        {
            def.name = column.substr(0, slash);
            const std::string source = column.substr(slash + 1);
            if (source == "sysfs")
            {
                def.source = PmuCounterSource::SYSFS;
            }
            else if (source == "generic")
            {
                def.source = PmuCounterSource::GENERIC;
            }
            else if (source == "raw")
            {
                def.source = PmuCounterSource::RAW;
            }
            else if (source == "software")
            {
                // A kernel counter (page-faults, ...), never interchangeable with a PMU event: mixing
                // the two in one ratio produces a meaningless number.
                def.source = PmuCounterSource::SOFTWARE;
            }
            else
            {
                def.source = PmuCounterSource::UNKNOWN;
            }
        }
        def.unit = UnitOf(def.name, def.source);
        bundle.counters.push_back(def);
    }
    return true;
}

bool HostPmuCounterParser::ParseDataLine(const std::string &path, size_t lineNo, const std::string &line,
                                         PmuCounterBundle &bundle, std::string &errorMsg)
{
    const std::string row = Trim(line);
    if (row.empty())
    {
        return true;
    }
    const size_t columnCount = bundle.counters.size() + 1;
    const std::vector<std::string> fields = Utils::Split(row, ",");
    if (fields.size() != columnCount)
    {
        // Reject the whole file, not the row: a short row means this reader and the writer
        // disagree about the format.
        std::ostringstream oss;
        oss << path << ":" << lineNo << ": expected " << columnCount << " columns, got " << fields.size();
        errorMsg = oss.str();
        return false;
    }
    PmuCounterSample sample;
    if (Utils::StrToU64(sample.timestampNs, Trim(fields[0])) != ANALYSIS_OK)
    {
        std::ostringstream oss;
        oss << path << ":" << lineNo << ": bad timestamp '" << fields[0] << "'";
        errorMsg = oss.str();
        return false;
    }
    sample.values.reserve(fields.size() - 1);
    for (size_t i = 1; i < fields.size(); ++i)
    {
        const std::string value = Trim(fields[i]);
        if (value == PMU_VALUE_MISSING)
        {
            sample.values.push_back(std::numeric_limits<double>::quiet_NaN());
            continue;
        }
        double parsed = 0.0;
        if (Utils::StrToDouble(parsed, value) != ANALYSIS_OK)
        {
            std::ostringstream oss;
            oss << path << ":" << lineNo << ": bad value '" << value << "'";
            errorMsg = oss.str();
            return false;
        }
        sample.values.push_back(parsed);
    }
    bundle.samples.push_back(std::move(sample));
    return true;
}

bool HostPmuCounterParser::ParseLine(const std::string &path, size_t lineNo, const std::string &line,
                                     PmuCounterBundle &bundle, std::string &errorMsg)
{
    // An empty file arrives as a single blank line. Report it as empty rather than as a version
    // mismatch, so "no data" stays distinguishable from "wrong format".
    if (lineNo == 1 && Trim(line).empty())
    {
        errorMsg = path + ": empty file";
        return false;
    }
    // Line 1 is the version header, line 2 the info line, line 3 the column header, the rest are rows.
    switch (lineNo)
    {
        case 1:
            return ParseHeaderLine(path, line, errorMsg);
        case 2:
            return ParseInfoLine(path, line, bundle, errorMsg);
        case 3:
            return ParseColumnLine(path, line, bundle, errorMsg);
        default:
            return ParseDataLine(path, lineNo, line, bundle, errorMsg);
    }
}

bool HostPmuCounterParser::FinishFile(const std::string &path, size_t lineNo, PmuCounterBundle &bundle,
                                      std::string &errorMsg)
{
    // A file that stopped before its column header is truncated rather than empty: report which line is
    // missing so a reader/writer mismatch stays visible instead of yielding a bundle with no counters.
    if (lineNo < 2)
    {
        errorMsg = path + ": missing info line";
        return false;
    }
    if (lineNo < 3)
    {
        errorMsg = path + ": missing column header";
        return false;
    }
    // Timing sidecar; absent in datasets from older collectors, which then keep only the values.
    const std::string timingPath = path + PMU_TIMING_SUFFIX;
    std::vector<std::string> timingLines;
    bool hasTiming = false;
    if (Utils::File::Exist(timingPath))
    {
        Utils::FileReader timingReader(timingPath);
        hasTiming = timingReader.IsOpen() && timingReader.ReadText(timingLines) == ANALYSIS_OK;
    }
    if (hasTiming)
    {
        // The sidecar and the data rows are both written in timestamp order, but keying by timestamp
        // keeps this correct for any order and turns the merge from O(timing lines x samples) into
        // O(timing lines): with 4 counters over 10 minutes the quadratic form runs 1.4e8 comparisons.
        std::unordered_map<uint64_t, size_t> sampleByTimestamp;
        sampleByTimestamp.reserve(bundle.samples.size());
        for (size_t i = 0; i < bundle.samples.size(); ++i)
        {
            sampleByTimestamp.emplace(bundle.samples[i].timestampNs, i);
        }
        for (const auto &timingLine : timingLines)
        {
            const std::vector<std::string> fields = Utils::Split(Trim(timingLine), ",");
            if (fields.size() != 5)
            {
                continue;
            }
            uint64_t rawTimestamp = 0;
            uint64_t index = 0;
            uint64_t rawValue = 0;
            uint64_t timeEnabled = 0;
            uint64_t timeRunning = 0;
            if (Utils::StrToU64(rawTimestamp, Trim(fields[0])) != ANALYSIS_OK ||
                Utils::StrToU64(index, Trim(fields[1])) != ANALYSIS_OK ||
                Utils::StrToU64(rawValue, Trim(fields[2])) != ANALYSIS_OK ||
                Utils::StrToU64(timeEnabled, Trim(fields[3])) != ANALYSIS_OK ||
                Utils::StrToU64(timeRunning, Trim(fields[4])) != ANALYSIS_OK)
            {
                continue;
            }
            const auto hit = sampleByTimestamp.find(rawTimestamp);
            if (hit == sampleByTimestamp.end())
            {
                continue;
            }
            auto &sample = bundle.samples[hit->second];
            sample.rawValues.resize(sample.values.size(), 0);
            sample.timeEnabled.resize(sample.values.size(), 0);
            sample.timeRunning.resize(sample.values.size(), 0);
            if (index < sample.values.size())
            {
                sample.rawValues[index] = rawValue;
                sample.timeEnabled[index] = timeEnabled;
                sample.timeRunning[index] = timeRunning;
            }
        }
    }
    return true;
}

int HostPmuCounterParser::ProduceData()
{
    if (dataFiles_.empty())
    {
        return ANALYSIS_OK;
    }
    if (!Utils::Reserve(bundles_, dataFiles_.size()))
    {
        ERROR("%: Reserve data failed", parserName_);
        return ANALYSIS_ERROR;
    }
    for (size_t i = 0; i < dataFiles_.size(); ++i)
    {
        // 第一个文件复用基类已构建并读取完成的 producer，其余文件各建一个实例。
        if (i == 0)
        {
            ParseFile(dataFiles_[i], *chunkProducer_);
            continue;
        }
        ChunkGenerator producer(0, dataFiles_[i], {}, ChunkMode::TEXT);
        if (producer.ReadChunk() != ANALYSIS_OK)
        {
            ERROR("%: read file % failed", parserName_, dataFiles_[i]);
            continue;
        }
        ParseFile(dataFiles_[i], producer);
    }
    return ANALYSIS_OK;
}

void HostPmuCounterParser::ParseFile(const std::string &file, ChunkGenerator &producer)
{
    auto bundle = std::make_shared<PmuCounterBundle>();
    size_t lineNo = 0;
    while (!producer.Empty())
    {
        std::unique_ptr<char[]> chunk(producer.Pop());
        if (chunk == nullptr)
        {
            ERROR("%: Pop chunk failed.", parserName_);
            return;
        }
        ++lineNo;
        if (!ParseLine(file, lineNo, std::string(chunk.get()), *bundle, errorMsg_))
        {
            // 整个文件丢弃：reader 与 writer 对格式的理解已经不一致，同文件剩余行不可信。
            ERROR("%: %, file skipped.", parserName_, errorMsg_);
            return;
        }
    }
    if (FinishFile(file, lineNo, *bundle, errorMsg_))
    {
        bundles_.emplace_back(std::move(bundle));
    }
    else
    {
        ERROR("%: %, file skipped.", parserName_, errorMsg_);
    }
}

template <>
std::vector<std::shared_ptr<PmuCounterBundle>> HostPmuCounterParser::GetData()
{
    return bundles_;
}
}  // namespace Domain
}  // namespace Analysis
