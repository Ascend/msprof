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

#include "analysis/csrc/domain/services/parser/host/cann/ccu_add_info_parser.h"

#include <cstddef>
#include <limits>
#include <map>
#include <string>
#include <vector>

#include "analysis/csrc/domain/services/parser/host/cann/addition_info_parser.h"
#include "analysis/csrc/domain/services/persistence/host/number_mapping.h"
#include "analysis/csrc/infrastructure/dfx/log.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
namespace Host
{
namespace Cann
{
namespace
{
constexpr std::size_t CHANNEL_COUNT = 16;
using FilteredCounts = std::map<std::pair<uint32_t, uint32_t>, std::size_t>;

struct CcuSource
{
    const char* name;
    AdditionalInfoFormat format;
    std::size_t minLen;
};

// Only the fields before the trailing reserved bytes are required in a reported payload.
constexpr CcuSource TASK = {"ccu_task_info", AdditionalInfoFormat::CCU_TASK_INFO_TYPE,
                            offsetof(MsprofCcuTaskInfo, reserved2)};
constexpr CcuSource WAIT_SIGNAL = {"ccu_wait_signal_info", AdditionalInfoFormat::CCU_WAIT_SIGNAL_INFO_TYPE,
                                   offsetof(MsprofCcuWaitSignalInfo, reserved4)};
constexpr CcuSource GROUP = {"ccu_group_info", AdditionalInfoFormat::CCU_GROUP_INFO_TYPE,
                             offsetof(MsprofCcuGroupInfo, reserved3)};

class CcuSourceParser final : public AdditionInfoParser
{
   public:
    CcuSourceParser(const std::string& file, const CcuSource& source)
        : AdditionInfoParser(file, source.name), minLen_(source.minLen)
    {
        parserType_ = source.format;
        Init({});  // The caller already selected and validated a single slice.
    }

   private:
    bool IsDataValid(const MsprofAdditionalInfo& info) const override
    {
        return info.dataLen >= minLen_ && info.dataLen <= MSPROF_ADDITIONAL_INFO_DATA_LENGTH;
    }

    const std::size_t minLen_;
};

bool GetSourceFiles(const std::string& path, const CcuSource& source, std::vector<std::string>& files)
{
    const std::string prefix = std::string(".additional.") + source.name + ".slice_";
    const auto paths =
        Utils::File::GetOriginData(path, {"unaging" + prefix, "aging" + prefix}, {".done", ".complete", ".zip"});
    for (const auto& file : paths)
    {
        const auto name = Utils::File::BaseName(file);
        const auto number = name.substr(name.find(prefix) + prefix.size());
        if (!Utils::IsNumber(number))
        {
            continue;
        }
        // The common aging/slice sorter uses uint32_t keys. Reject overflow before narrowing.
        uint64_t slice = 0;
        if (Utils::StrToU64(slice, number) != ANALYSIS_OK || slice > std::numeric_limits<uint32_t>::max())
        {
            ERROR("Invalid CCU add-info slice number: %", name);
            return false;
        }
        files.push_back(file);
    }
    Utils::File::SortFilesByAgingAndSliceNum(files);
    return true;
}

template <typename Decoder>
bool ParseRecords(const std::string& path, const CcuSource& source, bool& sourceParsed, Decoder decode)
{
    std::vector<std::string> files;
    if (!GetSourceFiles(path, source, files))
    {
        return false;
    }
    for (const auto& file : files)
    {
        CcuSourceParser parser(file, source);
        const auto records = parser.ParseData<ParserAdditionalInfo>();
        if (parser.GetStatus() != ParserStatus::SUCCESS)
        {
            ERROR("Failed to parse CCU add-info file: %", file);
            return false;
        }
        for (const auto& record : records)
        {
            decode(record->ccuInfo);
        }
    }
    sourceParsed = !files.empty();
    return true;
}

void DecodeTask(const ParserCcuInfo& info, std::vector<CCUTaskInfoRecord>& records)
{
    records.push_back({info.version, info.workFlowMode, std::to_string(info.itemId), std::to_string(info.groupName),
                       info.rankId, info.rankSize, info.streamId, info.taskId, info.dieId, info.missionId,
                       info.instrId});
}

void DecodeWaitSignal(const ParserCcuInfo& info, std::vector<CCUWaitSignalInfoRecord>& records,
                      FilteredCounts& filteredByStreamTask)
{
    bool hasValidChannel = false;
    for (std::size_t index = 0; index < CHANNEL_COUNT; ++index)
    {
        if (info.channelIds[index] == std::numeric_limits<uint16_t>::max() ||
            info.remoteRankIds[index] == std::numeric_limits<uint32_t>::max())
        {
            continue;
        }
        hasValidChannel = true;
        records.push_back({info.version, std::to_string(info.itemId), std::to_string(info.groupName), info.rankId,
                           info.rankSize, info.workFlowMode, info.streamId, info.taskId, info.dieId, info.instrId,
                           info.missionId, info.ckeId, info.mask, info.channelIds[index], info.remoteRankIds[index]});
    }
    if (!hasValidChannel)
    {
        ++filteredByStreamTask[std::make_pair(info.streamId, info.taskId)];
    }
}

void DecodeGroup(const ParserCcuInfo& info, std::vector<CCUGroupInfoRecord>& records,
                 FilteredCounts& filteredByStreamTask)
{
    using MappingType = NumberMapping::MappingType;
    bool hasValidChannel = false;
    for (std::size_t index = 0; index < CHANNEL_COUNT; ++index)
    {
        if (info.channelIds[index] == std::numeric_limits<uint16_t>::max() ||
            info.remoteRankIds[index] == std::numeric_limits<uint32_t>::max())
        {
            continue;
        }
        hasValidChannel = true;
        records.push_back({info.version, std::to_string(info.itemId), std::to_string(info.groupName), info.rankId,
                           info.rankSize, info.workFlowMode, info.streamId, info.taskId, info.dieId, info.instrId,
                           info.missionId, NumberMapping::Get(MappingType::HCCL_OP_TYPE, info.reduceOpType),
                           NumberMapping::Get(MappingType::HCCL_DATA_TYPE, info.inputDataType),
                           NumberMapping::Get(MappingType::HCCL_DATA_TYPE, info.outputDataType), info.dataSize,
                           info.channelIds[index], info.remoteRankIds[index]});
    }
    if (!hasValidChannel)
    {
        ++filteredByStreamTask[std::make_pair(info.streamId, info.taskId)];
    }
}

void LogFilteredRecords(const std::string& infoName, const FilteredCounts& filteredByStreamTask)
{
    std::size_t totalCount = 0;
    for (const auto& item : filteredByStreamTask)
    {
        totalCount += item.second;
    }
    if (totalCount == 0)
    {
        return;
    }
    WARN("Filtered % CCU % data due to missing channel id or remote rank id", totalCount, infoName);
    for (const auto& item : filteredByStreamTask)
    {
        DEBUG("Filtered % CCU % data due to missing channel id or remote rank id. stream id: %, task id: %",
              item.second, infoName, item.first.first, item.first.second);
    }
}

}  // namespace

bool CCUAddInfoParser::Parse(CCUInfoData& data)
{
    CCUInfoData parsed;
    FilteredCounts waitCounts;
    FilteredCounts groupCounts;
    const auto task = [&](const ParserCcuInfo& info) { DecodeTask(info, parsed.taskRecords); };
    const auto wait = [&](const ParserCcuInfo& info) { DecodeWaitSignal(info, parsed.waitSignalRecords, waitCounts); };
    const auto group = [&](const ParserCcuInfo& info) { DecodeGroup(info, parsed.groupRecords, groupCounts); };
    if (!ParseRecords(path_, TASK, parsed.taskSourceParsed, task) ||
        !ParseRecords(path_, WAIT_SIGNAL, parsed.waitSignalSourceParsed, wait) ||
        !ParseRecords(path_, GROUP, parsed.groupSourceParsed, group))
    {
        data = CCUInfoData{};
        status_ = ParserStatus::ERROR;
        return false;
    }
    LogFilteredRecords("wait signal info", waitCounts);
    LogFilteredRecords("group info", groupCounts);
    status_ = parsed.HasInput() ? ParserStatus::SUCCESS : ParserStatus::NOT_EXIST;
    data = std::move(parsed);
    return true;
}

}  // namespace Cann
}  // namespace Host
}  // namespace Domain
}  // namespace Analysis
