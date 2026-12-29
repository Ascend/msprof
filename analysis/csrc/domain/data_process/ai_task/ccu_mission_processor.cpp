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

#include "analysis/csrc/domain/data_process/ai_task/ccu_mission_processor.h"

#include <algorithm>
#include <iterator>
#include <map>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/entities/hal/include/hal_ccu.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/utils/time_utils.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Application;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Common;

namespace
{
struct CCUChannelInfo
{
    uint64_t timestamp = UINT64_MAX;
    uint64_t avgDelay = 0;
    uint16_t channelId = UINT16_MAX;
};

struct CCUDelayChannel
{
    uint64_t channelDelay = 0;
    uint16_t channelId = UINT16_MAX;
};

struct CCUChannelPrefixInfo
{
    uint64_t timestamp = UINT64_MAX;
    uint64_t maxDelay = 0;
    uint16_t channelId = UINT16_MAX;
};

using CCUChannelIndex = std::unordered_map<uint16_t, std::vector<CCUChannelPrefixInfo>>;

std::string MakeCCUKey(uint64_t streamId, uint64_t taskId, uint64_t instrId)
{
    return std::to_string(streamId) + "_" + std::to_string(taskId) + "_" + std::to_string(instrId);
}

CCUDelayChannel GetMaxDelayChannel(const std::vector<CcuWaitSignalRow> &hostData, uint64_t endSyscnt,
                                   const CCUChannelIndex &channelIndex)
{
    if (channelIndex.empty())
    {
        return {};
    }
    std::unordered_set<uint16_t> hostChannelIds;
    hostChannelIds.reserve(hostData.size());
    CCUDelayChannel maxDelay;
    bool found = false;
    for (const auto &item : hostData)
    {
        if (!hostChannelIds.insert(item.channelId).second)
        {
            continue;
        }
        auto channelIter = channelIndex.find(item.channelId);
        if (channelIter == channelIndex.end())
        {
            continue;
        }
        const auto &channelRecords = channelIter->second;
        auto recordIter = std::lower_bound(channelRecords.begin(), channelRecords.end(), endSyscnt,
                                           [](const CCUChannelPrefixInfo &record, uint64_t endTime)
                                           { return record.timestamp < endTime; });
        if (recordIter == channelRecords.begin())
        {
            continue;
        }
        --recordIter;
        if (recordIter->maxDelay == 0)
        {
            continue;
        }
        if (!found || recordIter->maxDelay > maxDelay.channelDelay ||
            (recordIter->maxDelay == maxDelay.channelDelay && recordIter->channelId < maxDelay.channelId))
        {
            maxDelay.channelId = recordIter->channelId;
            maxDelay.channelDelay = recordIter->maxDelay;
            found = true;
        }
    }
    return maxDelay;
}

CCUChannelIndex BuildChannelIndex(const std::vector<CCUChannelInfo> &channelInfo)
{
    std::unordered_map<uint16_t, std::vector<CCUChannelInfo>> groupedChannelInfo;
    for (const auto &channel : channelInfo)
    {
        groupedChannelInfo[channel.channelId].emplace_back(channel);
    }

    CCUChannelIndex channelIndex;
    channelIndex.reserve(groupedChannelInfo.size());
    for (auto &item : groupedChannelInfo)
    {
        auto &records = item.second;
        std::sort(records.begin(), records.end(), [](const CCUChannelInfo &left, const CCUChannelInfo &right)
                  { return left.timestamp < right.timestamp; });
        auto &prefixRecords = channelIndex[item.first];
        if (!Reserve(prefixRecords, records.size()))
        {
            ERROR("Reserve ccu channel index failed.");
            continue;
        }
        uint64_t maxDelay = 0;
        uint16_t maxDelayChannel = UINT16_MAX;
        for (const auto &record : records)
        {
            if (record.avgDelay > maxDelay)
            {
                maxDelay = record.avgDelay;
                maxDelayChannel = record.channelId;
            }
            CCUChannelPrefixInfo prefixRecord;
            prefixRecord.timestamp = record.timestamp;
            prefixRecord.maxDelay = maxDelay;
            prefixRecord.channelId = maxDelayChannel;
            prefixRecords.emplace_back(prefixRecord);
        }
    }
    return channelIndex;
}

bool ConvertChannelData(const std::vector<CcuChannelRow> &oriData, std::vector<CCUChannelInfo> &channelData)
{
    if (!Reserve(channelData, oriData.size()))
    {
        ERROR("Reserve ccu channel data failed.");
        return false;
    }
    for (const auto &row : oriData)
    {
        CCUChannelInfo oneData;
        oneData.channelId = row.channelId;
        oneData.timestamp = row.timestamp;
        oneData.avgDelay = row.avgBw;
        channelData.push_back(oneData);
    }
    return true;
}

void SetGroupArgs(CCUInstructionArgs &args, const CcuGroupInfoRow &hostData, double durationNs)
{
    args.hasDieId = true;
    args.dieId = hostData.dieId;
    args.hasDataSize = true;
    args.dataSize = hostData.dataSize;
    const double durationUs = durationNs / NS_TO_US;
    if (durationUs > 0)
    {
        args.hasBandwidth = true;
        args.bandwidth = static_cast<double>(hostData.dataSize) / durationUs;
    }
    if (hostData.reduceOpType != "RESERVED")
    {
        args.hasReduceInfo = true;
        args.reduceOpType = hostData.reduceOpType;
        args.inputDataType = hostData.inputDataType;
        args.outputDataType = hostData.outputDataType;
    }
}

void SetWaitArgs(CCUInstructionArgs &args, const std::vector<CcuWaitSignalRow> &hostRows, uint64_t endSyscnt,
                 const CCUChannelIndex &channelIndex)
{
    const auto &hostData = hostRows.front();
    args.hasDieId = true;
    args.dieId = hostData.dieId;
    args.hasMask = true;
    args.mask = hostData.mask;
    auto maxDelay = GetMaxDelayChannel(hostRows, endSyscnt, channelIndex);
    if (maxDelay.channelId != UINT16_MAX && maxDelay.channelDelay != 0)
    {
        args.hasDelayChannel = true;
        args.maxDelayChannel = maxDelay.channelId;
        args.maxChannelDelay = maxDelay.channelDelay;
    }
}

using MissionIndex = std::unordered_map<std::string, const CcuMissionRow *>;

CCUMissionTimelineData MakeMissionEvent(const CcuMissionRow &row, const CCUTimeContext &context)
{
    const bool isWait = row.setckeBitStartTime != 0;
    const auto start = isWait ? row.setckeBitStartTime : row.lpStartTime;
    const auto end = isWait ? row.relEndTime : row.lpEndTime;
    CCUMissionTimelineData event;
    event.deviceId = context.deviceId;
    event.timeType = isWait ? CCU_TIME_TYPE_WAIT : CCU_TIME_TYPE_LOOP_GROUP;
    event.streamId = row.streamId;
    event.taskId = row.taskId;
    event.instructionId = isWait ? row.setckeBitInstrId : row.lpInstrId;
    auto timestamp = GetTimeFromSyscnt(start, context.params);
    event.timestamp = GetLocalTime(timestamp, context.record).Uint64();
    event.duration = end > start ? GetDurTimeFromSyscnt(end - start, context.params).Double() : 0.0;
    return event;
}

using SetCKBRows = std::vector<const OriCCUSetCKBV62Row *>;

bool ResolveSetCKBInterval(const SetCKBRows &records, uint64_t &startSyscnt, const OriCCUSetCKBV62Row *&endRow)
{
    const OriCCUSetCKBV62Row *startRow = nullptr;
    for (const auto *row : records)
    {
        switch (std::get<8>(*row))
        {
            case 1:  // A single timestamp takes precedence over paired timestamps.
                startSyscnt = std::get<5>(*row);
                endRow = row;
                return true;
            case 0:
                startRow = row;
                break;
            case 2:
                endRow = row;
                break;
            default:
                break;
        }
    }
    if (!startRow || !endRow)
    {
        return false;
    }
    startSyscnt = std::get<5>(*startRow);
    return startSyscnt <= std::get<5>(*endRow);
}

using CCUInstructionKey = std::tuple<uint32_t, uint16_t, uint16_t>;
using CCUGroupsByInstruction = std::map<CCUInstructionKey, std::vector<CcuGroupInfoRow>>;
using CCUWaitsByInstruction = std::map<CCUInstructionKey, std::vector<CcuWaitSignalRow>>;
using CCUChannelIndices = std::unordered_map<uint16_t, CCUChannelIndex>;

CCUChannelIndices BuildV62ChannelIndices(const OriCCUChannelV62Data &rows)
{
    std::unordered_map<uint16_t, std::vector<CCUChannelInfo>> samplesByDie;
    for (const auto &row : rows)
    {
        CCUChannelInfo sample;
        sample.channelId = row.channelId;
        sample.timestamp = row.syscnt;
        sample.avgDelay = row.avgDelay;
        samplesByDie[row.dieId].emplace_back(std::move(sample));
    }
    CCUChannelIndices indices;
    for (const auto &item : samplesByDie)
    {
        indices.emplace(item.first, BuildChannelIndex(item.second));
    }
    return indices;
}

void ApplyV62GroupArgs(CCUV62TimelineData &event, const CCUGroupsByInstruction &groups)
{
    const auto it = groups.find({event.taskId, event.instructionId, event.dieId});
    if (it == groups.end())
    {
        return;
    }
    const auto &first = it->second.front();
    const auto metadata =
        std::tie(first.dieId, first.dataSize, first.reduceOpType, first.inputDataType, first.outputDataType);
    if (std::all_of(it->second.begin(), it->second.end(),
                    [&metadata](const CcuGroupInfoRow &row) {
                        return std::tie(row.dieId, row.dataSize, row.reduceOpType, row.inputDataType,
                                        row.outputDataType) == metadata;
                    }))
    {
        SetGroupArgs(event, first, event.duration);
    }
}

void ApplyV62WaitArgs(CCUV62TimelineData &event, const CCUWaitsByInstruction &waits, const CCUChannelIndices &indices)
{
    const auto it = waits.find({event.taskId, event.instructionId, event.dieId});
    if (it == waits.end())
    {
        return;
    }
    const auto &first = it->second.front();
    if (std::any_of(it->second.begin(), it->second.end(), [&first](const CcuWaitSignalRow &row)
                    { return row.dieId != first.dieId || row.mask != first.mask; }))
    {
        return;
    }
    const auto index = indices.find(first.dieId);
    static const CCUChannelIndex emptyIndex;
    SetWaitArgs(event, it->second, event.waitEndSyscnt, index == indices.end() ? emptyIndex : index->second);
}

}  // namespace

struct CCUMissionProcessor::HostData
{
    struct Wait
    {
        std::vector<CcuWaitSignalRow> signals;
        std::vector<uint32_t> ranks;
        std::string rankText;
    };
    bool loaded = false;
    std::unordered_map<std::string, Wait> waits;
    std::unordered_map<std::string, CcuGroupInfoRow> groups;
};

CCUMissionProcessor::CCUMissionProcessor(const std::string &profPath) : CCUDataProcessor(profPath) {}

bool CCUMissionProcessor::LoadMission(const std::string &devicePath, std::vector<CcuMissionRow> &missionData)
{
    DBInfo missionDB(DB_NAME_CCU, TABLE_NAME_CCU_MISSION);
    std::string dbPath = Utils::File::PathJoin({devicePath, SQLITE, missionDB.dbName});
    if (!missionDB.ConstructDBRunner(dbPath))
    {
        ERROR("Construct ccu mission db runner failed.");
        return false;
    }
    const std::string missionSql =
        "SELECT stream_id, task_id, lp_instr_id, lp_start_time, lp_end_time, setckebit_instr_id, "
        "setckebit_start_time, rel_end_time FROM " +
        missionDB.tableName + " ORDER BY rowid;";
    OriCCUMissionData missionRows;
    if (!QueryCcuTable(dbPath, missionDB, missionSql, missionRows, "ccu mission"))
    {
        return false;
    }
    if (!Reserve(missionData, missionRows.size()))
    {
        return false;
    }
    for (const auto &row : missionRows)
    {
        CcuMissionRow sample;
        std::tie(sample.streamId, sample.taskId, sample.lpInstrId, sample.lpStartTime, sample.lpEndTime,
                 sample.setckeBitInstrId, sample.setckeBitStartTime, sample.relEndTime) = row;
        missionData.push_back(sample);
    }
    return true;
}

bool CCUMissionProcessor::LoadHost(HostData &host)
{
    std::vector<CcuWaitSignalRow> signals;
    std::vector<CcuGroupInfoRow> groups;
    if (!LoadHostAddInfo(signals, groups))
    {
        return false;
    }
    for (const auto &signal : signals)
    {
        auto &wait = host.waits[MakeCCUKey(signal.streamId, signal.taskId, signal.instrId)];
        wait.signals.push_back(signal);
        if (signal.remoteRankId != UINT32_MAX)
        {
            wait.ranks.push_back(signal.remoteRankId);
            if (!wait.rankText.empty())
            {
                wait.rankText += ',';
            }
            wait.rankText += std::to_string(signal.remoteRankId);
        }
    }
    for (auto &group : groups)
    {
        host.groups.emplace(MakeCCUKey(group.streamId, group.taskId, group.instrId), std::move(group));
    }
    host.loaded = true;
    return true;
}

bool CCUMissionProcessor::Process()
{
    HostData host;
    std::vector<CCUMissionTimelineData> timeline;
    std::vector<CCUMissionSummaryData> summary;
    bool success = true;
    for (const auto &devicePath : File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX))
    {
        success = ProcessSingleDevice(devicePath, host, timeline, summary) && success;
    }
    return SaveToDataInventory(std::move(timeline), PROCESSOR_NAME_CCU_MISSION) &&
           SaveToDataInventory(std::move(summary), PROCESSOR_NAME_CCU_MISSION) && success;
}

bool CCUMissionProcessor::ProcessSingleDevice(const std::string &devicePath, HostData &host,
                                              std::vector<CCUMissionTimelineData> &timeline,
                                              std::vector<CCUMissionSummaryData> &summary)
{
    CCUTimeContext context;
    if (!ResolveDeviceId(devicePath, context.deviceId))
    {
        return false;
    }
    DeviceRows<CcuMissionRow> mission(context.deviceId);
    if (!mission.Load(devicePath, LoadMission))
    {
        return false;
    }
    const auto &rows = mission.Get();
    if (rows.empty())
    {
        return true;
    }
    if ((!host.loaded && !LoadHost(host)) || !LoadTimeContext(context) || context.params.freq <= 0 ||
        !Reserve(summary, summary.size() + rows.size()))
    {
        return false;
    }
    DeviceRows<CcuChannelRow> channel(context.deviceId);
    std::vector<CCUMissionTimelineData> events;
    if (!channel.Load(devicePath, LoadChannel) ||
        !FormatMissionData(rows, host, channel.Get(), context, events, summary))
    {
        return false;
    }
    FilterDataByStartTime(events, context.record.startTimeNs, PROCESSOR_NAME_CCU_MISSION);
    timeline.insert(timeline.end(), std::make_move_iterator(events.begin()), std::make_move_iterator(events.end()));
    return true;
}

bool CCUMissionProcessor::FormatMissionData(const std::vector<CcuMissionRow> &rows, const HostData &host,
                                            const std::vector<CcuChannelRow> &channels, const CCUTimeContext &context,
                                            std::vector<CCUMissionTimelineData> &events,
                                            std::vector<CCUMissionSummaryData> &summary)
{
    MissionIndex loops;
    MissionIndex waits;
    // CSV keeps every row. Timeline keeps the last loop and the wait with the latest end per instruction.
    for (const auto &row : rows)
    {
        auto timestamp = GetTimeFromSyscnt(row.lpStartTime, context.params);
        summary.push_back({context.deviceId, row.streamId, row.taskId, row.lpInstrId,
                           GetLocalTime(timestamp, context.record).Uint64(),
                           DurationUs(row.lpStartTime, row.lpEndTime, context.params.freq), row.setckeBitInstrId, "",
                           DurationUs(row.setckeBitStartTime, row.relEndTime, context.params.freq)});
        if (row.setckeBitStartTime != 0)
        {
            const auto key = MakeCCUKey(row.streamId, row.taskId, row.setckeBitInstrId);
            const auto signal = host.waits.find(key);
            if (signal != host.waits.end())
            {
                summary.back().notifyRankIds = signal->second.rankText;
            }
            auto &latest = waits[key];
            if (latest == nullptr || row.relEndTime > latest->relEndTime)
            {
                latest = &row;
            }
        }
        else if (row.lpStartTime != 0)
        {
            loops[MakeCCUKey(row.streamId, row.taskId, row.lpInstrId)] = &row;
        }
    }
    if (!Reserve(events, loops.size() + waits.size()))
    {
        return false;
    }
    for (const auto &loop : loops)
    {
        auto event = MakeMissionEvent(*loop.second, context);
        const auto group = host.groups.find(loop.first);
        if (group != host.groups.end())
        {
            SetGroupArgs(event, group->second, event.duration);
        }
        events.emplace_back(std::move(event));
    }
    if (waits.empty())
    {
        return true;
    }
    std::vector<CCUChannelInfo> channelInfo;
    if (!ConvertChannelData(channels, channelInfo))
    {
        return false;
    }
    const auto channelIndex = BuildChannelIndex(channelInfo);
    for (const auto &wait : waits)
    {
        auto event = MakeMissionEvent(*wait.second, context);
        const auto signal = host.waits.find(wait.first);
        if (signal != host.waits.end())
        {
            SetWaitArgs(event, signal->second.signals, wait.second->relEndTime, channelIndex);
            event.notifyRankIds = signal->second.ranks;
        }
        events.emplace_back(std::move(event));
    }
    return true;
}

// -------------------- v6_2 implementation --------------------

CCUMissionV62Processor::CCUMissionV62Processor(const std::string &profPath) : CCUDataProcessor(profPath) {}

bool CCUMissionV62Processor::Process()
{
    auto deviceList = Utils::File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX);
    std::vector<CCUV62TimelineData> result;
    bool flag = true;
    CCUGroupsByInstruction groups;
    CCUWaitsByInstruction waits;
    bool hostLoaded = false;
    for (const auto &devicePath : deviceList)
    {
        OriCCULoopGroupV62Data loopgroupData;
        OriCCUSetCKBV62Data setckbData;
        if (!LoadV62Data(devicePath, loopgroupData, setckbData))
        {
            ERROR("Load v6_2 ccu data failed, device path is %.", devicePath);
            flag = false;
            continue;
        }
        if (loopgroupData.empty() && setckbData.empty())
        {
            continue;
        }
        if (!hostLoaded)
        {
            hostLoaded = true;
            std::vector<CcuGroupInfoRow> groupRows;
            std::vector<CcuWaitSignalRow> waitRows;
            if (!LoadHostAddInfo(waitRows, groupRows))
            {
                flag = false;
            }
            for (auto &row : groupRows)
            {
                groups[{row.taskId, row.instrId, row.dieId}].push_back(std::move(row));
            }
            for (auto &row : waitRows)
            {
                waits[{row.taskId, row.instrId, row.dieId}].push_back(std::move(row));
            }
        }
        CCUTimeContext timeContext;
        if (!ResolveDeviceId(devicePath, timeContext.deviceId) || !LoadTimeContext(timeContext))
        {
            flag = false;
            continue;
        }
        std::vector<CCUV62TimelineData> oneDeviceData;
        FormatLoopGroupV62Timeline(loopgroupData, oneDeviceData, timeContext.deviceId, timeContext.params,
                                   timeContext.record);
        FormatSetCKBV62Timeline(setckbData, oneDeviceData, timeContext.deviceId, timeContext.params,
                                timeContext.record);
        if (!oneDeviceData.empty())
        {
            FilterDataByStartTime(oneDeviceData, timeContext.record.startTimeNs, PROCESSOR_NAME_CCU_MISSION_V62);
            CCUChannelIndices indices;
            if (!setckbData.empty() && !waits.empty())
            {
                DeviceRows<CcuChannelV62Row> channel(timeContext.deviceId);
                if (channel.Load(devicePath, LoadChannelV62Data))
                {
                    indices = BuildV62ChannelIndices(channel.Get());
                }
                else
                {
                    flag = false;
                }
            }
            for (auto &event : oneDeviceData)
            {
                if (event.timeType == CCU_TIME_TYPE_LOOP_GROUP)
                {
                    ApplyV62GroupArgs(event, groups);
                }
                else
                {
                    ApplyV62WaitArgs(event, waits, indices);
                }
            }
            result.insert(result.end(), oneDeviceData.begin(), oneDeviceData.end());
        }
    }
    if (result.empty())
    {
        if (flag)
        {
            WARN("No v6_2 ccu mission timeline data generated.");
        }
        return flag;
    }
    if (!SaveToDataInventory<CCUV62TimelineData>(std::move(result), PROCESSOR_NAME_CCU_MISSION_V62))
    {
        ERROR("Save v6_2 ccu data failed, %.", PROCESSOR_NAME_CCU_MISSION_V62);
        return false;
    }
    return flag;
}

bool CCUMissionV62Processor::LoadV62Data(const std::string &devicePath, OriCCULoopGroupV62Data &loopgroupData,
                                         OriCCUSetCKBV62Data &setckbData)
{
    DBInfo loopgroupDB(DB_NAME_CCU, TABLE_NAME_CCU_LOOPGROUP_V62);
    DBInfo setckbDB(DB_NAME_CCU, TABLE_NAME_CCU_SETCKB_V62);
    std::string dbPath = Utils::File::PathJoin({devicePath, SQLITE, loopgroupDB.dbName});
    if (!loopgroupDB.ConstructDBRunner(dbPath) || !setckbDB.ConstructDBRunner(dbPath))
    {
        ERROR("Construct v6_2 ccu db runner failed.");
        return false;
    }
    auto status = CheckPathAndTable(dbPath, loopgroupDB, false);
    if (status == CHECK_FAILED)
    {
        return false;
    }
    if (status == CHECK_SUCCESS)
    {
        std::string sql =
            "SELECT task_id, loopgroup_instr_id, loopgroup_start_syscnt, "
            "loopgroup_stop_syscnt, die_id FROM " +
            loopgroupDB.tableName + ";";
        if (!loopgroupDB.dbRunner->QueryData(sql, loopgroupData))
        {
            ERROR("Query v6_2 loopgroup data failed, db path is %.", dbPath);
            return false;
        }
    }
    status = CheckPathAndTable(dbPath, setckbDB, false);
    if (status == CHECK_FAILED)
    {
        return false;
    }
    if (status == CHECK_SUCCESS)
    {
        std::string sql =
            "SELECT task_id, setckb_instr_id, loop_id, loop_cnt, setckb_ckbinfo, "
            "setckb_syscnt, udf_profiling_data, udf_flag, syscnt_type, lp_flg, die_id FROM " +
            setckbDB.tableName + ";";
        if (!setckbDB.dbRunner->QueryData(sql, setckbData))
        {
            ERROR("Query v6_2 setckb data failed, db path is %.", dbPath);
            return false;
        }
    }
    return true;
}

void CCUMissionV62Processor::FormatLoopGroupV62Timeline(const OriCCULoopGroupV62Data &loopgroupData,
                                                        std::vector<CCUV62TimelineData> &result, uint16_t deviceId,
                                                        const Utils::SyscntConversionParams &params,
                                                        const Utils::ProfTimeRecord &record)
{
    if (loopgroupData.empty())
    {
        return;
    }
    if (!Reserve(result, result.size() + loopgroupData.size()))
    {
        ERROR("Reserve v6_2 loopgroup timeline data failed.");
        return;
    }
    for (const auto &row : loopgroupData)
    {
        CCUV62TimelineData traceData;
        uint64_t startSyscnt = 0;
        uint64_t stopSyscnt = 0;
        std::tie(traceData.taskId, traceData.instructionId, startSyscnt, stopSyscnt, traceData.dieId) = row;

        traceData.deviceId = deviceId;
        traceData.hasDieId = true;
        traceData.timeType = CCU_TIME_TYPE_LOOP_GROUP;
        HPFloat start = GetTimeFromSyscnt(startSyscnt, params);
        traceData.timestamp = GetLocalTime(start, record).Uint64();
        traceData.duration =
            stopSyscnt > startSyscnt ? GetDurTimeFromSyscnt(stopSyscnt - startSyscnt, params).Double() : 0.0;
        result.push_back(traceData);
    }
}

void CCUMissionV62Processor::FormatSetCKBV62Timeline(const OriCCUSetCKBV62Data &setckbData,
                                                     std::vector<CCUV62TimelineData> &result, uint16_t deviceId,
                                                     const Utils::SyscntConversionParams &params,
                                                     const Utils::ProfTimeRecord &record)
{
    using LoopKey = std::tuple<CCUInstructionKey, uint16_t, uint16_t>;
    std::map<CCUInstructionKey, SetCKBRows> missionGroups;
    std::map<LoopKey, SetCKBRows> loopGroups;
    for (const auto &row : setckbData)
    {
        const CCUInstructionKey key{std::get<0>(row), std::get<1>(row), std::get<10>(row)};
        const auto lpFlg = std::get<9>(row);
        if (lpFlg == 0)
        {
            missionGroups[key].push_back(&row);
        }
        else if (lpFlg == 1)
        {
            loopGroups[{key, std::get<3>(row), std::get<2>(row)}].push_back(&row);
        }
    }

    for (const auto &entry : missionGroups)
    {
        uint64_t startSyscnt = 0;
        const OriCCUSetCKBV62Row *endRow = nullptr;
        if (!ResolveSetCKBInterval(entry.second, startSyscnt, endRow))
        {
            continue;
        }
        const uint64_t endSyscnt = std::get<5>(*endRow);
        CCUV62TimelineData traceData;
        std::tie(traceData.taskId, traceData.instructionId, traceData.dieId) = entry.first;
        traceData.deviceId = deviceId;
        traceData.hasDieId = true;
        traceData.timeType = CCU_TIME_TYPE_SETCKB;
        traceData.setckbCkbinfo = std::get<4>(*endRow);
        traceData.hasUdf = std::get<7>(*endRow) == 1;
        traceData.udfProfilingData = std::get<6>(*endRow);
        traceData.waitEndSyscnt = std::get<8>(*endRow) == 2 ? endSyscnt : 0;
        traceData.lpFlg = 0;
        HPFloat start = GetTimeFromSyscnt(startSyscnt, params);
        traceData.timestamp = GetLocalTime(start, record).Uint64();
        traceData.duration =
            endSyscnt > startSyscnt ? GetDurTimeFromSyscnt(endSyscnt - startSyscnt, params).Double() : 0.0;
        result.push_back(std::move(traceData));
    }

    struct LoopTimeInfo
    {
        uint64_t startSyscnt;
        uint64_t endSyscnt;
        uint16_t loopId;
        bool hasWaitEnd;
    };
    std::map<CCUInstructionKey, std::vector<LoopTimeInfo>> instrLoops;
    for (const auto &entry : loopGroups)
    {
        uint64_t startSyscnt = 0;
        const OriCCUSetCKBV62Row *endRow = nullptr;
        if (!ResolveSetCKBInterval(entry.second, startSyscnt, endRow))
        {
            continue;
        }
        const uint64_t endSyscnt = std::get<5>(*endRow);
        instrLoops[std::get<0>(entry.first)].push_back(
            {startSyscnt, endSyscnt, std::get<2>(entry.first), std::get<8>(*endRow) == 2});
    }

    // Loop groups are ordered by loop count and then loop ID, so the first tie wins.
    for (const auto &entry : instrLoops)
    {
        const auto &loops = entry.second;
        const auto earliest =
            std::min_element(loops.begin(), loops.end(), [](const LoopTimeInfo &a, const LoopTimeInfo &b)
                             { return a.startSyscnt < b.startSyscnt; });
        const auto latest =
            std::max_element(loops.begin(), loops.end(),
                             [](const LoopTimeInfo &a, const LoopTimeInfo &b) { return a.endSyscnt < b.endSyscnt; });
        const auto longest =
            std::max_element(loops.begin(), loops.end(), [](const LoopTimeInfo &a, const LoopTimeInfo &b)
                             { return a.endSyscnt - a.startSyscnt < b.endSyscnt - b.startSyscnt; });

        CCUV62TimelineData traceData;
        std::tie(traceData.taskId, traceData.instructionId, traceData.dieId) = entry.first;
        traceData.deviceId = deviceId;
        traceData.hasDieId = true;
        traceData.timeType = CCU_TIME_TYPE_SETCKB;
        traceData.lpFlg = 1;
        if (std::any_of(loops.begin(), loops.end(), [&latest](const LoopTimeInfo &loop)
                        { return loop.endSyscnt == latest->endSyscnt && loop.hasWaitEnd; }))
        {
            traceData.waitEndSyscnt = latest->endSyscnt;
        }
        traceData.earliestLoopId = earliest->loopId;
        traceData.latestLoopId = latest->loopId;
        traceData.longestLoopId = longest->loopId;
        traceData.longestDuration = GetDurTimeFromSyscnt(longest->endSyscnt - longest->startSyscnt, params).Double();
        HPFloat start = GetTimeFromSyscnt(earliest->startSyscnt, params);
        traceData.timestamp = GetLocalTime(start, record).Uint64();
        traceData.duration = latest->endSyscnt > earliest->startSyscnt
                                 ? GetDurTimeFromSyscnt(latest->endSyscnt - earliest->startSyscnt, params).Double()
                                 : 0.0;
        result.push_back(std::move(traceData));
    }
}
}  // namespace Domain
}  // namespace Analysis
