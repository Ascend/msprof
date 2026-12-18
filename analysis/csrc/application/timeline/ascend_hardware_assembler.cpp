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

#include "analysis/csrc/application/timeline/ascend_hardware_assembler.h"

#include <algorithm>
#include <array>

#include "analysis/csrc/application//credential/id_pool.h"
#include "analysis/csrc/application/timeline/connection_id_pool.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/api_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/memcpy_info_data.h"
#include "analysis/csrc/infrastructure/utils/hp_float.h"

namespace Analysis
{
namespace Application
{
using namespace Analysis::Application;
using namespace Analysis::Utils;
using namespace Analysis::Domain;
using namespace Analysis::Common;
namespace
{
using MEMCPY_INFO_FORMAT = std::map<TaskId, MemcpyInfoData>;
const std::vector<std::string> MEMCPY_OPERATIONS{"host to host",      "host to device",   "device to host",
                                                 "device to device",  "managed memory",   "addr device to device",
                                                 "host to device ex", "device to host ex"};
}  // namespace

MEMCPY_INFO_FORMAT GenerateMemcpyInfoDataMap(const std::shared_ptr<const std::vector<MemcpyInfoData>> &res)
{
    MEMCPY_INFO_FORMAT memcpyInfoDataMap;
    if (res != nullptr)
    {
        for (const auto &item : *res)
        {
            memcpyInfoDataMap[item.taskId] = std::move(item);
        }
    }
    return memcpyInfoDataMap;
}

AscendHardwareAssembler::AscendHardwareAssembler()
    : StreamTitlesAssembler(PROCESS_TASK, {{MSPROF_JSON_FILE, FileCategory::MSPROF}})
{
}

void TaskTraceEvent::ProcessArgs(JsonWriter &ostream)
{
    ostream["Model Id"] << modelId_;
    ostream["Task Type"] << taskType_;
    ostream["Physic Stream Id"] << streamId_;
    ostream["Task Id"] << taskId_;
    ostream["Batch Id"] << batchId_;
    ostream["Subtask Id"] << contextId_;
    ostream["connection_id"] << connectionId_;
    ostream["Write Latency(ns)"] << writeLatency_;
    const std::pair<std::string, uint64_t> stages[] = {{"AIC", aicPreprocessingStage_},
                                                       {"AIV", aivPreprocessingStage_}};
    for (const auto &stage : stages)
    {
        if (stage.second == 0)
        {
            continue;
        }
        HPFloat durationNs{dur_ * NS_TO_US};
        HPFloat preprocessingStage{stage.second};
        if (preprocessingStage <= durationNs)
        {
            ostream[(stage.first + " Preprocessing Stage(ns)").c_str()] << stage.second;
            ostream[(stage.first + " ComputeExecution Stage(ns)").c_str()]
                << (durationNs - preprocessingStage).Uint64();
        }
    }
}

void MemcpyAsyncEvent::ProcessArgs(JsonWriter &ostream)
{
    TaskTraceEvent::ProcessArgs(ostream);
    if (showFlag_)
    {
        ostream["size(B)"] << dataSize_;
        ostream["bandwidth(GB/s)"] << bandwidth_;
        ostream["operation"] << memcpyDirection_;
    }
}

void SimtTaskEvent::ProcessArgs(JsonWriter &ostream)
{
    TaskTraceEvent::ProcessArgs(ostream);
    ostream["Grid Dim"] << gridDim_;
    ostream["Block Dim"] << blockDim_;
}

void KfcTurnTraceEvent::ProcessArgs(JsonWriter &ostream)
{
    ostream["Physic Stream Id"] << streamId_;
    ostream["Task Id"] << taskId_;
}

void AscendHardwareAssembler::InitData(const std::vector<AscendTaskData> &taskData)
{
    DataInventory &dataInventory = DataInventory::GetInstance();
    logicStream_ = dataInventory.GetPtr<std::unordered_map<uint32_t, uint32_t>>(Analysis::Common::HOST_ID);
    auto taskInfo = dataInventory.GetPtr<std::vector<TaskInfoData>>();
    if (taskInfo != nullptr)
    {
        for (const auto &node : *taskInfo)
        {
            const TaskId &taskId = TaskId{node.streamId, node.batchId, node.taskId, node.contextId, node.deviceId};
            opName_.emplace(taskId, node.opName);
            taskType_.emplace(taskId, node.taskType);
            simtInfoMap_.emplace(taskId, std::make_pair(node.gridDim, node.blockDim));
        }
    }
    auto apiData = dataInventory.GetPtr<std::vector<ApiData>>(Analysis::Common::HOST_ID);
    if (apiData != nullptr)
    {
        for (const auto &node : *apiData)
        {
            if (RECORD_EVENT == node.id || WAIT_EVENT == node.id)
            {
                aclEvent_.emplace(node.connectionId);
            }
        }
    }
    for (const auto &data : taskData)
    {
        if (data.contextId != UINT32_MAX)
        {
            ffts_.emplace(TaskId{data.streamId, data.batchId, data.taskId, UINT32_MAX, data.deviceId});
        }
        if (data.hostType == MEMCPY_ASYNC)
        {
            memcpyAsyncDeviceTasks_.push_back(data);
        }
    }
}

std::string AscendHardwareAssembler::GetOpName(const AscendTaskData &data)
{
    TaskId id{data.streamId, data.batchId, data.taskId, data.contextId, data.deviceId};
    auto it = opName_.find(id);
    if (it != opName_.end())
    {
        return it->second;
    }
    if (data.hostType == TASK_TYPE_FFTS_PLUS || data.hostType == UNKNOWN)
    {
        return data.deviceType;
    }
    return data.hostType;
}

std::string AscendHardwareAssembler::GetTaskType(const AscendTaskData &data)
{
    TaskId id{data.streamId, data.batchId, data.taskId, data.contextId, data.deviceId};
    auto it = taskType_.find(id);
    if (it != taskType_.end() && it->second != NA)
    {
        return it->second;
    }
    return data.taskType;
}

uint32_t AscendHardwareAssembler::GetPhysicStreamId(const uint32_t streamId)
{
    if (logicStream_ == nullptr)
    {
        return streamId;
    }
    auto it = logicStream_->find(streamId);
    if (it != logicStream_->end())
    {
        return it->second;
    }
    return streamId;
}

namespace
{
using BlockDetailsMap = std::unordered_map<TaskId, std::array<std::vector<const BlockDetailData *>, 2>, IDHasher>;

BlockDetailsMap BuildBlockDetailsMap(const std::vector<BlockDetailData> &blockDetailsData)
{
    BlockDetailsMap result;
    for (const auto &data : blockDetailsData)
    {
        if (data.coreType >= 2)
        {
            continue;
        }
        TaskId key{data.streamId, data.batchId, data.taskId, data.subtaskId, data.deviceId};
        result[key][data.coreType].push_back(&data);
    }
    for (auto &entry : result)
    {
        for (auto &blocks : entry.second)
        {
            std::stable_sort(blocks.begin(), blocks.end(), [](const BlockDetailData *left, const BlockDetailData *right)
                             { return left->timestamp < right->timestamp; });
        }
    }
    return result;
}

uint64_t GetPreprocessingStage(const BlockDetailsMap &blocks, const AscendTaskData &task, size_t coreType)
{
    TaskId key{task.streamId, task.batchId, task.taskId, task.contextId, task.deviceId};
    const auto it = blocks.find(key);
    if (it == blocks.end())
    {
        return 0;
    }
    // A task identity may be reused by later executions. Select within this execution only.
    const auto &candidates = it->second[coreType];
    const auto block =
        std::lower_bound(candidates.begin(), candidates.end(), task.timestamp,
                         [](const BlockDetailData *data, uint64_t timestamp) { return data->timestamp < timestamp; });
    if (block == candidates.end() || static_cast<double>((*block)->timestamp - task.timestamp) > task.duration)
    {
        return 0;
    }
    const auto fakeEnd = (*block)->fakeEndTime;
    if (fakeEnd <= task.timestamp || static_cast<double>(fakeEnd - task.timestamp) > task.duration)
    {
        return 0;
    }
    return fakeEnd - task.timestamp;
}
}  // namespace

void AscendHardwareAssembler::GenerateTaskTrace(const std::vector<AscendTaskData> &taskData,
                                                const std::vector<BlockDetailData> &blockDetailsData,
                                                const std::string &profPath, const LayerInfo &layer,
                                                std::unordered_map<uint16_t, uint32_t> &pidMap)
{
    uint32_t formatPid;
    std::string traceName;
    std::string taskTypeName;
    TaskId id;
    auto blockDetailsMap = BuildBlockDetailsMap(blockDetailsData);
    for (const auto &data : taskData)
    {
        if (data.hostType == MEMCPY_ASYNC)
        {
            continue;  // MEMCPY_ASYNC类型的task有新增args,需要单独处理
        }
        id = {data.streamId, data.batchId, data.taskId, data.contextId, data.deviceId};
        if (ffts_.find(id) != ffts_.end())
        {  // 当前task存在ffts+任务，只呈现ffts+任务即可
            continue;
        }
        traceName = GetOpName(data);
        taskTypeName = GetTaskType(data);
        // MODEL_EXECUTE 的 host api 是 aclmdlRIExecuteAsync，单独归为 GRAPH 类连线
        FlowCategory category = taskTypeName == MODEL_EXECUTE_TASK_TYPE ? FlowCategory::GRAPH : FlowCategory::DEFAULT;
        formatPid = GetDevicePid(pidMap, data.deviceId, profPath, layer.sortIndex);
        uint32_t tid = GetPhysicStreamId(data.streamId);
        RecordStreamLane({formatPid, tid}, {data.deviceId, data.streamId});
        const uint64_t aicPreprocessingStage = GetPreprocessingStage(blockDetailsMap, data, 0);
        const uint64_t aivPreprocessingStage = GetPreprocessingStage(blockDetailsMap, data, 1);
        if (data.taskType == Analysis::Common::KERNEL_SIMT_TASK_TYPE)
        {
            std::string gridDim = NA;
            std::string blockDim = NA;
            auto it = simtInfoMap_.find(id);
            if (it != simtInfoMap_.end())
            {
                gridDim = it->second.first;
                blockDim = it->second.second;
            }
            std::shared_ptr<SimtTaskEvent> event;
            MAKE_SHARED_RETURN_VOID(
                event, SimtTaskEvent, formatPid, tid, static_cast<double>(data.duration) / Analysis::Common::NS_TO_US,
                DivideByPowersOfTenWithPrecision(data.timestamp), traceName, data.modelId, data.streamId, data.taskId,
                data.batchId, data.contextId, data.connectionId, taskTypeName, gridDim, blockDim, data.writeLatency,
                aicPreprocessingStage, aivPreprocessingStage);
            events_.push_back(event);
        }
        else
        {
            std::shared_ptr<TaskTraceEvent> event;
            MAKE_SHARED_RETURN_VOID(event, TaskTraceEvent, formatPid, tid,
                                    static_cast<double>(data.duration) / Analysis::Common::NS_TO_US,
                                    DivideByPowersOfTenWithPrecision(data.timestamp), traceName, data.modelId,
                                    data.streamId, data.taskId, data.batchId, data.contextId, data.connectionId,
                                    taskTypeName, data.writeLatency, aicPreprocessingStage, aivPreprocessingStage);
            events_.push_back(event);
        }
        GenerateTaskConnectionTrace(data, formatPid, id, category);
    }
}

void AscendHardwareAssembler::GenerateKfcTrace(const std::vector<KfcTurnData> &kfcData, const std::string &profPath,
                                               const LayerInfo &layer, std::unordered_map<uint16_t, uint32_t> &pidMap)
{
    uint32_t formatPid;
    for (const auto &datum : kfcData)
    {
        std::string traceName = datum.opName;
        formatPid = GetDevicePid(pidMap, datum.deviceId, profPath, layer.sortIndex);
        uint32_t formatTid = GetPhysicStreamId(datum.streamId);
        // 存储pid，tid组合的最小集
        RecordStreamLane({formatPid, formatTid}, {datum.deviceId, datum.streamId});
        std::shared_ptr<KfcTurnTraceEvent> event;
        MAKE_SHARED_RETURN_VOID(event, KfcTurnTraceEvent, formatPid, formatTid,
                                static_cast<double>(datum.duration) / Analysis::Common::NS_TO_US,
                                DivideByPowersOfTenWithPrecision(datum.timestamp), traceName, datum.streamId,
                                datum.taskId);
        events_.push_back(event);
    }
}

void AscendHardwareAssembler::GenerateMemcpyAsyncTrace(const std::string &profPath, const LayerInfo &layer,
                                                       std::unordered_map<uint16_t, uint32_t> &pidMap)
{
    DataInventory &dataInventory = DataInventory::GetInstance();
    uint32_t formatPid;
    std::string traceName;
    uint64_t dataSize;
    double bandwidth;
    std::string memcpyDirection;
    bool showFlag = true;
    auto memcpyInfo = dataInventory.GetPtr<std::vector<MemcpyInfoData>>();
    if (memcpyInfo == nullptr)
    {
        showFlag = false;
    }
    MEMCPY_INFO_FORMAT memcpyInfoDataMap = GenerateMemcpyInfoDataMap(memcpyInfo);
    for (const auto &data : memcpyAsyncDeviceTasks_)
    {
        dataSize = 0;
        memcpyDirection = OTHER_DIRECTION;
        bandwidth = 0.0;
        formatPid = GetDevicePid(pidMap, data.deviceId, profPath, layer.sortIndex);
        uint32_t tid = GetPhysicStreamId(data.streamId);
        // 存储pid，tid组合的最小集
        RecordStreamLane({formatPid, tid}, {data.deviceId, data.streamId});
        std::shared_ptr<MemcpyAsyncEvent> event;
        // 计算拷贝数据量和带宽
        if (showFlag)
        {
            TaskId taskId(data.streamId, data.batchId, data.taskId, data.contextId, data.deviceId);
            auto it = memcpyInfoDataMap.find(taskId);
            if (it != memcpyInfoDataMap.end())
            {
                dataSize = it->second.dataSize;
                memcpyDirection = it->second.memcpyOperation > VALID_MEMCPY_OPERATION
                                      ? OTHER_DIRECTION
                                      : MEMCPY_OPERATIONS[it->second.memcpyOperation];
            }
            else
            {
                ERROR("MEMCPY_ASYNC task lost memcpyInfo, connectionId is %", data.connectionId);
            }
            if (!IsDoubleEqual(data.duration, 0.0) && data.duration > 0)
            {
                // GB/s, 字节按1024换算： (B / ns) / 1024^3 * 10^9
                bandwidth = static_cast<double>(dataSize) / data.duration;
                bandwidth = bandwidth / Common::BYTES_PER_GB * NANO_SECOND;
            }
        }
        MAKE_SHARED_RETURN_VOID(event, MemcpyAsyncEvent, formatPid, tid,
                                static_cast<double>(data.duration) / Analysis::Common::NS_TO_US,
                                DivideByPowersOfTenWithPrecision(data.timestamp), data.hostType, data.modelId,
                                data.streamId, data.taskId, data.batchId, data.contextId, data.connectionId,
                                data.deviceType, dataSize, bandwidth, memcpyDirection, showFlag, data.writeLatency);
        events_.push_back(event);
        GenerateMemcpyAsyncConnectionTrace(data, formatPid);
    }
}

void AscendHardwareAssembler::GenerateTaskConnectionTrace(const AscendTaskData &data, uint32_t formatPid, TaskId &id,
                                                          FlowCategory category)
{
    // 连线类别决定 flow 的 cat 与 name 前缀；是否连线仍由下方条件判定
    const std::string &flowName = GetFlowCategoryName(category);
    // device侧独立任务可能没有 connection id，此时不能连线，否则会与其他无 id 数据串线
    bool isGraphTask = category == FlowCategory::GRAPH && data.connectionId != UINT64_MAX;
    std::string connId;
    std::string name;
    uint32_t tid;
    if (isGraphTask || opName_.find(id) != opName_.end() || aclEvent_.find(data.connectionId) != aclEvent_.end())
    {
        connId = ConnectionIdPool::GetConnectionId(data.connectionId, ConnectionCategory::GENERAL);
        name = flowName + connId;
        tid = GetPhysicStreamId(data.streamId);
        std::shared_ptr<FlowEvent> end;
        MAKE_SHARED_RETURN_VOID(end, FlowEvent, formatPid, tid, DivideByPowersOfTenWithPrecision(data.timestamp),
                                flowName, connId, name, FLOW_END, FLOW_BP);
        events_.push_back(end);
    }
}

void AscendHardwareAssembler::GenerateMemcpyAsyncConnectionTrace(const AscendTaskData &data, uint32_t formatPid)
{
    const std::string &flowName = GetFlowCategoryName(FlowCategory::DEFAULT);
    std::string connId = ConnectionIdPool::GetConnectionId(data.connectionId, ConnectionCategory::GENERAL);
    std::string name = flowName + connId;
    uint32_t tid = GetPhysicStreamId(data.streamId);
    std::shared_ptr<FlowEvent> end;
    MAKE_SHARED_RETURN_VOID(end, FlowEvent, formatPid, tid, DivideByPowersOfTenWithPrecision(data.timestamp), flowName,
                            connId, name, FLOW_END, FLOW_BP);
    events_.push_back(end);
}

uint8_t AscendHardwareAssembler::AssembleData(const std::string &profPath)
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    auto taskData = dataInventory.GetPtr<std::vector<AscendTaskData>>();
    auto kfcTurnData = dataInventory.GetPtr<std::vector<KfcTurnData>>();
    auto blockDetailData = dataInventory.GetPtr<std::vector<BlockDetailData>>();
    if (taskData == nullptr && kfcTurnData == nullptr)
    {
        WARN("Can't get task data from dataInventory");
        return DATA_NOT_EXIST;
    }
    ClearStreamLanes();
    std::unordered_map<uint16_t, uint32_t> devicePid;
    auto layer = GetLayerInfo(PROCESS_TASK);
    if (taskData != nullptr)
    {
        InitData(*taskData);
        const std::vector<BlockDetailData> emptyBlockDetails;
        GenerateTaskTrace(*taskData, blockDetailData == nullptr ? emptyBlockDetails : *blockDetailData, profPath, layer,
                          devicePid);
        if (!memcpyAsyncDeviceTasks_.empty())
        {
            GenerateMemcpyAsyncTrace(profPath, layer, devicePid);
        }
    }
    if (kfcTurnData != nullptr)
    {
        GenerateKfcTrace(*kfcTurnData, profPath, layer, devicePid);
    }
    GenerateHWMetaData(devicePid, layer, events_);
    if (!WriteStreamTitles())
    {
        return ASSEMBLE_FAILED;
    }
    if (events_.empty())
    {
        ERROR("Can't Generate any Ascend process data");
        return ASSEMBLE_FAILED;
    }
    return ASSEMBLE_SUCCESS;
}
}  // namespace Application
}  // namespace Analysis
