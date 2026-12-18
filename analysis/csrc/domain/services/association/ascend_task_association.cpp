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

#include "analysis/csrc/domain/services/association/include/ascend_task_association.h"

#include <algorithm>
#include <map>

#include "analysis/csrc/domain/entities/hal/include/ascend_obj.h"
#include "analysis/csrc/domain/entities/hal/include/device_task.h"
#include "analysis/csrc/domain/entities/hal/include/hal.h"
#include "analysis/csrc/domain/entities/hal/include/top_down_task.h"
#include "analysis/csrc/domain/services/device_context/device_context.h"
#include "analysis/csrc/domain/services/device_context/load_host_data.h"
#include "analysis/csrc/domain/services/parser/aicpu/include/aicpu_parser.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/process/include/process.h"
#include "analysis/csrc/infrastructure/resource/chip_id.h"
#include "analysis/csrc/infrastructure/utils/common_constant.h"
#include "analysis/csrc/infrastructure/utils/time_utils.h"

namespace Analysis
{
namespace Domain
{
using namespace Utils;
using namespace Analysis::Common;
namespace
{
constexpr uint16_t DEFAULT_STREAM_ID = UINT16_MAX;
const uint64_t DEFAULT_MODEL_ID = UINT32_MAX;
const int32_t DEFAULT_INDEX_ID = -1;
const int64_t DEFAULT_CONNECTION_ID = -1;
const std::unordered_map<uint32_t, std::string> deviceTaskAcsqTypeMap{
    {0, "AI_CORE"},          {1, "AI_CPU"},         {2, "AIV_SQE"},           {3, "PLACE_HOLDER_SQE"},
    {4, "EVENT_RECORD_SQE"}, {5, "EVENT_WAIT_SQE"}, {6, "NOTIFY_RECORD_SQE"}, {7, "NOTIFY_WAIT_SQE"},
    {8, "WRITE_VALUE_SQE"},  {9, "VQ6_SQE"},        {10, "TOF_SQE"},          {11, "SDMA_SQE"},
    {12, "VPC_SQE"},         {13, "JPEGE_SQE"},     {14, "JPEGD_SQE"},        {15, "DSA_SQE"},
    {16, "ROCCE_SQE"},       {17, "PCIE_DMA_SQE"},  {18, "HOST_CPU_SQE"},     {19, "CDQM_SQE"},
    {20, "C_CORE_SQE"}};

const std::unordered_map<uint32_t, std::string> deviceTaskAcsqV6TypeMap{
    {0, "AI_CORE"},   {1, "AIV_SQE"},           {2, "FUSION"},          {3, "PLACE_HOLDER_SQE"}, {4, "AICPU_H"},
    {5, "AICPU_D"},   {6, "NOTIFY_RECORD_SQE"}, {7, "NOTIFY_WAIT_SQE"}, {8, "WRITE_VALUE_SQE"},  {9, "UBDMA"},
    {10, "ASYNCDMA"}, {11, "SDMA_SQE"},         {12, "VPC_SQE"},        {13, "JPEGE_SQE"},       {14, "JPEGD_SQE"},
    {15, "CMO_SQE"},  {16, "CCU_SQE"},          {20, "CONDITION_SQE"},  {21, "END_SQE"}};

const std::unordered_map<uint32_t, std::string> deviceTaskFftsPlusTypeMap{{0, "AIC"},
                                                                          {1, "AIV"},
                                                                          {3, "Notify Wait"},
                                                                          {4, "Notify Record"},
                                                                          {5, "Write Value"},
                                                                          {6, "MIX_AIC"},
                                                                          {7, "MIX_AIV"},
                                                                          {8, "SDMA"},
                                                                          {9, "Data Context"},
                                                                          {10, "Invalidate Data Context"},
                                                                          {11, "Writeback Data Context"},
                                                                          {12, "AI_CPU"},
                                                                          {13, "Load Context"},
                                                                          {15, "DSA"}};

}  // namespace

std::string GetDeviceTaskTypeStr(const DeviceTask& task, bool isChipV6)
{
    std::string res = UNKNOWN;
    if (task.logType == HalLogType::ACSQ_LOG)
    {
        const auto& types = isChipV6 ? deviceTaskAcsqV6TypeMap : deviceTaskAcsqTypeMap;
        auto it = types.find(task.taskType);
        if (it != types.end())
        {
            res = it->second;
        }
    }
    else if (task.logType == HalLogType::FFTS_LOG)
    {
        auto it = deviceTaskFftsPlusTypeMap.find(task.taskType);
        if (it != deviceTaskFftsPlusTypeMap.end())
        {
            res = it->second;
        }
    }
    return res;
}

void MergeByHostAndDeviceTask(std::vector<TopDownTask>& res, const HostTask& hostTask,
                              const std::vector<DeviceTask>& deviceTask, SyscntConversionParams& params, bool isChipV6)
{
    uint64_t count = 0;
    for (auto& task : deviceTask)
    {
        auto start = GetTimeFromSyscnt(task.taskStart, params);
        auto end = GetTimeFromSyscnt(task.taskEnd, params);
        double writeLatency = 0;
        if (task.sysEndLogTime > task.taskEnd)
        {
            writeLatency = GetDurTimeFromSyscnt(task.sysEndLogTime - task.taskEnd, params).Double();
        }
        // 有多个deviceTask且是第一个算子，标记记为true
        res.emplace_back((count == 0 && deviceTask.size() > 1), hostTask.taskId, hostTask.batchId, hostTask.streamId,
                         hostTask.contextId, hostTask.requestId, GetDeviceTaskTypeStr(task, isChipV6),
                         hostTask.taskTypeStr, hostTask.modelId, hostTask.connectionId, start.Double(), end.Double(),
                         writeLatency);
        count++;
    }
}

void MergeByOnlyHostTask(std::vector<TopDownTask>& res, const std::vector<HostTask>& hostTask)
{
    for (auto& task : hostTask)
    {
        res.emplace_back(false, task.taskId, task.batchId, task.streamId, task.contextId, task.requestId, UNKNOWN,
                         task.taskTypeStr, task.modelId, task.connectionId, INVALID_TIME, INVALID_TIME);
    }
}

void MergeByOnlyDeviceTask(std::vector<TopDownTask>& res, const std::vector<DeviceTask>& deviceTask, const TaskId& key,
                           SyscntConversionParams& params, bool isChipV6, const DeviceStreamInfo* deviceStreamInfo)
{
    uint32_t streamId = key.streamId;
    // Preserve stream IDs already supplied by the host or the device log.
    if (streamId == DEFAULT_STREAM_ID && deviceStreamInfo != nullptr)
    {
        const auto it = deviceStreamInfo->streamIdMap.find(key.taskId);
        if (it != deviceStreamInfo->streamIdMap.end())
        {
            streamId = it->second;
        }
    }
    for (auto& task : deviceTask)
    {
        auto start = GetTimeFromSyscnt(task.taskStart, params);
        auto end = GetTimeFromSyscnt(task.taskEnd, params);
        double writeLatency = 0;
        if (task.sysEndLogTime > task.taskEnd)
        {
            writeLatency = GetDurTimeFromSyscnt(task.sysEndLogTime - task.taskEnd, params).Double();
        }
        res.emplace_back(false, key.taskId, key.batchId, streamId, key.contextId, DEFAULT_INDEX_ID,
                         GetDeviceTaskTypeStr(task, isChipV6), UNKNOWN, DEFAULT_MODEL_ID, DEFAULT_CONNECTION_ID,
                         start.Double(), end.Double(), writeLatency);
    }
}

std::vector<TopDownTask> GenerateTopDownTask(const std::map<TaskId, std::vector<HostTask>>& hostTasks,
                                             const std::map<TaskId, std::vector<DeviceTask>>& deviceTasks,
                                             SyscntConversionParams& params, bool isChipV6,
                                             const DeviceStreamInfo* deviceStreamInfo)
{
    std::set<TaskId> totalTaskId;
    std::transform(hostTasks.begin(), hostTasks.end(), std::inserter(totalTaskId, totalTaskId.begin()),
                   [](const std::pair<TaskId, std::vector<HostTask>>& p) { return p.first; });
    for (auto& it : deviceTasks)
    {
        totalTaskId.insert(it.first);
    }
    std::vector<TopDownTask> res;
    size_t matchSize = 0;
    for (auto& key : totalTaskId)
    {
        auto hostIt = hostTasks.find(key);
        auto deviceIt = deviceTasks.find(key);
        if (hostIt != hostTasks.end() && deviceIt != deviceTasks.end())
        {
            if (hostIt->second.size() > 1 && deviceIt->second.size() > 1)
            {
                ERROR(
                    "There are % hostTask and % deviceTask, can't match streamId is: %, taskId is: %, ctxId is: %,"
                    "batchId is: %",
                    hostIt->second.size(), deviceIt->second.size(), key.streamId, key.taskId, key.contextId,
                    key.batchId);
                continue;
            }
            if (hostIt->second.size() == 1)
            {
                MergeByHostAndDeviceTask(res, hostIt->second[0], deviceIt->second, params, isChipV6);
                matchSize += deviceIt->second.size();
            }
            else
            {
                ERROR("Duplicate HostTask found, streamId is: %, taskId is: %, ctxId is: %, batchId is: %",
                      key.streamId, key.taskId, key.contextId, key.batchId);
            }
        }
        else if (hostIt == hostTasks.end())
        {
            MergeByOnlyDeviceTask(res, deviceIt->second, key, params, isChipV6, deviceStreamInfo);
        }
        else
        {  // 因为所有的key都是从hostTasks与deviceTasks中取的，所以一定不会有两者都找不到key的情况，该分支为device为空
            MergeByOnlyHostTask(res, hostIt->second);
        }
    }
    INFO("Found % host device matched task, generate % topDownTask", matchSize, res.size());
    return res;
}

std::shared_ptr<const std::map<TaskId, std::vector<DeviceTask>>> FillDeviceTaskStreamId(
    const std::shared_ptr<const HostStreamInfo>& streamIdInfo,
    const std::shared_ptr<const std::map<TaskId, std::vector<DeviceTask>>>& deviceTasks, uint16_t deviceId)
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    if (deviceTasks == nullptr || deviceTasks->empty() || streamIdInfo == nullptr)
    {
        WARN("There is no data in DeviceTask or streamIdInfo is nullptr, fill task stream id failed.");
        return deviceTasks;
    }
    auto ownedDeviceTasks = dataInventory.GetCopy<std::map<TaskId, std::vector<DeviceTask>>>(deviceId);
    if (ownedDeviceTasks == nullptr)
    {
        WARN("DeviceTask copy failed, fill task stream id failed.");
        return deviceTasks;
    }
    // 在副本上重写 streamId；TaskId::streamId 为 mutable，可直接改写 map 的键，无需重建容器
    for (auto& task : *ownedDeviceTasks)
    {
        auto streamIdPair = streamIdInfo->streamIdMap.find(task.first.taskId);
        if (streamIdPair != streamIdInfo->streamIdMap.end())
        {
            task.first.streamId = streamIdPair->second;
        }
    }
    if (!dataInventory.Replace(std::move(ownedDeviceTasks), deviceId))
    {
        WARN("Write back DeviceTask with fixed stream id failed.");
        return deviceTasks;
    }
    return dataInventory.GetPtr<std::map<TaskId, std::vector<DeviceTask>>>(deviceId);
}

uint32_t AscendTaskAssociation::ProcessEntry(const Context& context)
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    const DeviceContext& deviceContext = static_cast<const DeviceContext&>(context);
    auto params = deviceContext.GetSyscntConversionParams();
    auto hostTasks = dataInventory.GetPtr<std::map<TaskId, std::vector<HostTask>>>(context.GetDeviceId());
    auto deviceTasks = dataInventory.GetPtr<std::map<TaskId, std::vector<DeviceTask>>>(context.GetDeviceId());
    if (deviceContext.isChipV6())
    {
        auto streamIdInfo = dataInventory.GetPtr<HostStreamInfo>(context.GetDeviceId());
        deviceTasks = FillDeviceTaskStreamId(streamIdInfo, deviceTasks, context.GetDeviceId());
    }
    std::shared_ptr<std::vector<TopDownTask>> data;
    std::vector<TopDownTask> res;
    if (hostTasks->empty() && deviceTasks->empty())
    {
        WARN("No HostTasks and DeviceTasks, don't need to generate AscendTask!");
        MAKE_SHARED_RETURN_VALUE(data, std::vector<TopDownTask>, ANALYSIS_ERROR, std::move(res));
        dataInventory.Inject(std::move(data), context.GetDeviceId());
        return ANALYSIS_SKIP;
    }
    if (hostTasks->empty() || deviceTasks->empty())
    {
        WARN("There is no HostTask or DeviceTask, can't generate AscendTask!");
        return ANALYSIS_ERROR;
    }
    const auto deviceStreamInfo = dataInventory.GetPtr<DeviceStreamInfo>(context.GetDeviceId());
    res = GenerateTopDownTask(*hostTasks, *deviceTasks, params, deviceContext.isChipV6(), deviceStreamInfo.get());
    MAKE_SHARED_RETURN_VALUE(data, std::vector<TopDownTask>, ANALYSIS_ERROR, std::move(res));
    dataInventory.Inject(std::move(data), context.GetDeviceId());
    return ANALYSIS_OK;
}

}  // namespace Domain
}  // namespace Analysis
