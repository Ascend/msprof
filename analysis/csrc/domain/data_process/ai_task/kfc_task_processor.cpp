/*
 * -------------------------------------------------------------------------
 * This file is part of the MindStudio project.
 * Copyright (c) 2025 Huawei Technologies Co.,Ltd.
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

#include "analysis/csrc/domain/data_process/ai_task/kfc_task_processor.h"

#include <set>
#include <utility>
#include <vector>

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Domain::Environment;
using namespace Analysis::Common;

KfcTaskProcessor::KfcTaskProcessor(const std::string& profPath) : DataProcessor(profPath) {}

bool KfcTaskProcessor::Process()
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    std::vector<KfcTurnData> result;
    bool flag = true;
    // 数据中心已有该类型数据时一次性取出全部设备（不再在设备循环里按 deviceId 逐个取），
    // 逐设备只做时间对齐与格式化；数据中心没有的设备再回退读中间库。
    const auto commInventory = dataInventory.GetAll<std::vector<KfcCommTurnRow>>();
    const auto computeInventory = dataInventory.GetAll<std::vector<KfcComputeTurnRow>>();
    std::set<uint16_t> servedCommIds;
    std::set<uint16_t> servedComputeIds;
    std::set<uint16_t> inventoryDeviceIds;
    if (commInventory != nullptr)
    {
        for (const auto& item : *commInventory)
        {
            if (item.second == nullptr || item.second->empty())
            {
                continue;
            }
            servedCommIds.insert(item.first);
            inventoryDeviceIds.insert(item.first);
        }
    }
    if (computeInventory != nullptr)
    {
        for (const auto& item : *computeInventory)
        {
            if (item.second == nullptr || item.second->empty())
            {
                continue;
            }
            servedComputeIds.insert(item.first);
            inventoryDeviceIds.insert(item.first);
        }
    }
    for (const auto deviceId : inventoryDeviceIds)
    {
        SyscntConversionParams params;
        ProfTimeRecord record;
        if (!GetTimeContext(deviceId, params, record))
        {
            flag = false;
            continue;
        }
        // 保持与原实现一致的设备内顺序：先 compute turn，后 comm turn。
        if (computeInventory != nullptr && servedComputeIds.count(deviceId) != 0)
        {
            const auto it = computeInventory->find(deviceId);
            if (it != computeInventory->end() && it->second != nullptr)
            {
                std::vector<KfcTurnData> kfcComputeTurnData = FormatComputeData(*it->second, deviceId, params, record);
                FilterDataByStartTime(kfcComputeTurnData, record.startTimeNs, PROCESSOR_NAME_KFC_TASK);
                result.insert(result.end(), kfcComputeTurnData.begin(), kfcComputeTurnData.end());
            }
        }
        if (commInventory != nullptr && servedCommIds.count(deviceId) != 0)
        {
            const auto it = commInventory->find(deviceId);
            if (it != commInventory->end() && it->second != nullptr)
            {
                // 与 LoadCommData 的 SQL 一致：device_id 取真实设备号（落库的是底层不可用的 rankId）。
                std::vector<KfcCommTurnRow> samples = *it->second;
                for (auto& sample : samples)
                {
                    sample.deviceId = deviceId;
                }
                std::vector<KfcTurnData> kfcCommTurnData = FormatCommData(samples, params, record);
                FilterDataByStartTime(kfcCommTurnData, record.startTimeNs, PROCESSOR_NAME_KFC_TASK);
                result.insert(result.end(), kfcCommTurnData.begin(), kfcCommTurnData.end());
            }
        }
    }
    auto deviceList = Utils::File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX);
    for (const auto& devicePath : deviceList)
    {
        const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
        const bool deviceFlag = ProcessSingleDevice(devicePath, deviceId, servedCommIds.count(deviceId) != 0,
                                                    servedComputeIds.count(deviceId) != 0, result);
        flag = deviceFlag && flag;
    }

    if (!SaveToDataInventory<KfcTurnData>(std::move(result), PROCESSOR_NAME_KFC_TASK))
    {
        ERROR("Save data failed, %.", PROCESSOR_NAME_KFC_TASK);
        flag = false;
    }
    return flag;
}

bool KfcTaskProcessor::GetTimeContext(uint16_t deviceId, SyscntConversionParams& params, ProfTimeRecord& record)
{
    if (!Context::GetInstance().GetSyscntConversionParams(params, deviceId, profPath_))
    {
        ERROR("GetSyscntConversionParams failed, profPath is %.", profPath_);
        return false;
    }
    if (!Context::GetInstance().GetProfTimeRecordInfo(record, profPath_, deviceId))
    {
        ERROR("GetProfTimeRecordInfo failed, profPath is %, device id is %.", profPath_, deviceId);
        return false;
    }
    return true;
}

bool KfcTaskProcessor::ProcessSingleDevice(const std::string& devicePath, uint16_t deviceId, bool skipComm,
                                           bool skipCompute, std::vector<KfcTurnData>& result)
{
    // 两类 turn 表的数据都已由数据中心提供时，无需再读中间库。
    if (skipComm && skipCompute)
    {
        return true;
    }
    DBInfo kfcCommTurnDB("kfc_info.db", "KfcCommTurn");
    DBInfo kfcComputeTurnDB("kfc_info.db", "KfcComputeTurn");
    std::string dbPath = Utils::File::PathJoin({devicePath, SQLITE, kfcComputeTurnDB.dbName});
    if (!kfcCommTurnDB.ConstructDBRunner(dbPath) || !kfcComputeTurnDB.ConstructDBRunner(dbPath))
    {
        return false;
    }
    SyscntConversionParams params;
    ProfTimeRecord record;
    if (!GetTimeContext(deviceId, params, record))
    {
        return false;
    }

    bool deviceFlag = true;
    if (!skipCompute)
    {
        auto computeStatus = CheckPathAndTable(dbPath, kfcComputeTurnDB, false);
        if (computeStatus == CHECK_SUCCESS)
        {
            auto computeData = LoadComputeData(kfcComputeTurnDB, dbPath);
            std::vector<KfcTurnData> kfcComputeTurnData =
                FormatComputeData(ToComputeSamples(computeData), deviceId, params, record);
            FilterDataByStartTime(kfcComputeTurnData, record.startTimeNs, PROCESSOR_NAME_KFC_TASK);
            result.insert(result.end(), kfcComputeTurnData.begin(), kfcComputeTurnData.end());
        }
        else
        {
            deviceFlag = (computeStatus == NOT_EXIST) && deviceFlag;
        }
    }

    if (!skipComm)
    {
        auto commStatus = CheckPathAndTable(dbPath, kfcCommTurnDB, false);
        if (commStatus == CHECK_SUCCESS)
        {
            auto commData = LoadCommData(kfcCommTurnDB, dbPath, deviceId);
            auto commSamples = ToCommSamples(commData, deviceId);
            std::vector<KfcTurnData> kfcCommTurnData = FormatCommData(commSamples, params, record);
            FilterDataByStartTime(kfcCommTurnData, record.startTimeNs, PROCESSOR_NAME_KFC_TASK);
            result.insert(result.end(), kfcCommTurnData.begin(), kfcCommTurnData.end());
        }
        else
        {
            deviceFlag = (commStatus == NOT_EXIST) && deviceFlag;
        }
    }
    return deviceFlag;
}

OriKfcCommData KfcTaskProcessor::LoadCommData(const DBInfo& kfcDB, const std::string& dbPath, uint16_t deviceId)
{
    OriKfcCommData oriData;
    if (kfcDB.dbRunner == nullptr)
    {
        ERROR("Create % connection failed.", dbPath);
        return oriData;
    }
    // 原taskTurn里的deviceId不可用 底层感知不到真实deviceId 上报的是rankId
    std::string sql = "SELECT " + std::to_string(deviceId) +
                      " AS device_id, stream_id, task_id, comm_turn, "
                      "current_turn, server_start_time, wait_msg_start_time, kfc_alg_exe_start_time, "
                      "send_task_start_time, send_sqe_finish_time, rtsq_exe_end_time, server_end_time "
                      "FROM " +
                      kfcDB.tableName;
    if (!kfcDB.dbRunner->QueryData(sql, oriData))
    {
        ERROR("Query KfcCommTurn data failed, db path is %.", dbPath);
        return oriData;
    }
    return oriData;
}

OriKfcComputeData KfcTaskProcessor::LoadComputeData(const DBInfo& kfcDB, const std::string& dbPath)
{
    OriKfcComputeData oriData;
    if (kfcDB.dbRunner == nullptr)
    {
        ERROR("Create % connection failed.", dbPath);
        return oriData;
    }
    std::string sql =
        "SELECT device_id, stream_id, task_id, compute_turn, current_turn, wait_compute_start_time, "
        "compute_start_time, compute_exe_end_time "
        "FROM " +
        kfcDB.tableName;
    if (!kfcDB.dbRunner->QueryData(sql, oriData))
    {
        ERROR("Query api data failed, db path is %.", dbPath);
        return oriData;
    }
    return oriData;
}

std::vector<KfcCommTurnRow> KfcTaskProcessor::ToCommSamples(const OriKfcCommData& oriData, uint16_t deviceId)
{
    std::vector<KfcCommTurnRow> samples;
    if (!Utils::Reserve(samples, oriData.size()))
    {
        ERROR("Reserve for KfcCommTurn data failed.");
        return samples;
    }
    for (const auto& row : oriData)
    {
        KfcCommTurnRow sample{};
        // 与读库 SQL 的列序一致：device_id, stream_id, task_id, comm_turn, current_turn, server_start_time,
        // wait_msg_start_time, kfc_alg_exe_start_time, send_task_start_time, send_sqe_finish_time,
        // rtsq_exe_end_time, server_end_time
        std::tie(sample.deviceId, sample.streamId, sample.taskId, sample.commTurn, sample.currentTurn,
                 sample.serverStartTime, sample.waitMsgStartTime, sample.kfcAlgExeStartTime, sample.sendTaskStartTime,
                 sample.sendSqeFinishTime, sample.rtsqExeEndTime, sample.serverEndTime) = row;
        // SQL 的 device_id 列取的是真实设备号，这里同样用设备路径解析出的 deviceId 补齐
        sample.deviceId = deviceId;
        samples.push_back(sample);
    }
    return samples;
}

std::vector<KfcComputeTurnRow> KfcTaskProcessor::ToComputeSamples(const OriKfcComputeData& oriData)
{
    std::vector<KfcComputeTurnRow> samples;
    if (!Utils::Reserve(samples, oriData.size()))
    {
        ERROR("Reserve for KfcComputeTurn data failed.");
        return samples;
    }
    for (const auto& row : oriData)
    {
        KfcComputeTurnRow sample{};
        // 与读库 SQL 的列序一致：device_id, stream_id, task_id, compute_turn, current_turn,
        // wait_compute_start_time, compute_start_time, compute_exe_end_time
        std::tie(sample.deviceId, sample.streamId, sample.taskId, sample.computeTurn, sample.currentTurn,
                 sample.waitComputeStartTime, sample.computeStartTime, sample.computeExeEndTime) = row;
        samples.push_back(sample);
    }
    return samples;
}

std::vector<KfcTurnData> KfcTaskProcessor::FormatCommData(const std::vector<KfcCommTurnRow>& oriCommData,
                                                          const SyscntConversionParams& params,
                                                          const ProfTimeRecord& record)
{
    std::vector<KfcTurnData> ans;
    HPFloat startTimestamp;
    for (const auto& commData : oriCommData)
    {
        startTimestamp = GetTimeFromSyscnt(commData.serverStartTime, params);
        ans.emplace_back("StartServer " + std::to_string(commData.currentTurn), commData.deviceId, commData.streamId,
                         commData.taskId, GetLocalTime(startTimestamp, record).Uint64(),
                         GetDurTimeFromSyscnt(commData.waitMsgStartTime - commData.serverStartTime, params).Double());
        startTimestamp = GetTimeFromSyscnt(commData.waitMsgStartTime, params);
        ans.emplace_back(
            "TaskWaitRequest " + std::to_string(commData.currentTurn), commData.deviceId, commData.streamId,
            commData.taskId, GetLocalTime(startTimestamp, record).Uint64(),
            GetDurTimeFromSyscnt(commData.kfcAlgExeStartTime - commData.waitMsgStartTime, params).Double());
        startTimestamp = GetTimeFromSyscnt(commData.kfcAlgExeStartTime, params);
        ans.emplace_back(
            "TaskOrchestration " + std::to_string(commData.currentTurn), commData.deviceId, commData.streamId,
            commData.taskId, GetLocalTime(startTimestamp, record).Uint64(),
            GetDurTimeFromSyscnt(commData.sendTaskStartTime - commData.kfcAlgExeStartTime, params).Double());
        startTimestamp = GetTimeFromSyscnt(commData.sendTaskStartTime, params);
        ans.emplace_back(
            "TaskLaunch " + std::to_string(commData.currentTurn), commData.deviceId, commData.streamId, commData.taskId,
            GetLocalTime(startTimestamp, record).Uint64(),
            GetDurTimeFromSyscnt(commData.sendSqeFinishTime - commData.sendTaskStartTime, params).Double());
        startTimestamp = GetTimeFromSyscnt(commData.sendSqeFinishTime, params);
        ans.emplace_back("TaskExecute " + std::to_string(commData.currentTurn), commData.deviceId, commData.streamId,
                         commData.taskId, GetLocalTime(startTimestamp, record).Uint64(),
                         GetDurTimeFromSyscnt(commData.rtsqExeEndTime - commData.sendSqeFinishTime, params).Double());
        startTimestamp = GetTimeFromSyscnt(commData.rtsqExeEndTime, params);
        ans.emplace_back("Finalize " + std::to_string(commData.currentTurn), commData.deviceId, commData.streamId,
                         commData.taskId, GetLocalTime(startTimestamp, record).Uint64(),
                         GetDurTimeFromSyscnt(commData.serverEndTime - commData.rtsqExeEndTime, params).Double());
    }
    return ans;
}

std::vector<KfcTurnData> KfcTaskProcessor::FormatComputeData(const std::vector<KfcComputeTurnRow>& oriComputeData,
                                                             uint16_t deviceId, const SyscntConversionParams& params,
                                                             const ProfTimeRecord& record)
{
    std::vector<KfcTurnData> ans;
    HPFloat startTimestamp;
    for (auto& data : oriComputeData)
    {
        startTimestamp = GetTimeFromSyscnt(data.waitComputeStartTime, params);
        ans.emplace_back("WaitCompute " + std::to_string(data.currentTurn), deviceId, data.streamId, data.taskId,
                         GetLocalTime(startTimestamp, record).Uint64(),
                         GetDurTimeFromSyscnt(data.computeStartTime - data.waitComputeStartTime, params).Double());
        startTimestamp = GetTimeFromSyscnt(data.computeStartTime, params);
        ans.emplace_back("Compute " + std::to_string(data.currentTurn), deviceId, data.streamId, data.taskId,
                         GetLocalTime(startTimestamp, record).Uint64(),
                         GetDurTimeFromSyscnt(data.computeExeEndTime - data.computeStartTime, params).Double());
    }
    return ans;
}
}  // namespace Domain
}  // namespace Analysis
