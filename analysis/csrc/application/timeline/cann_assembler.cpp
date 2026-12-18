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

#include "analysis/csrc/application/timeline/cann_assembler.h"

#include <algorithm>
#include <unordered_set>

#include "analysis/csrc/application/timeline/connection_id_pool.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/api_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/ascend_task_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/mstx_resource_name_data.h"
#include "analysis/csrc/domain/services/environment/context.h"

namespace Analysis
{
namespace Application
{
using namespace Analysis::Domain::Environment;
using namespace Analysis::Application;
using namespace Analysis::Infra;

using namespace Analysis::Utils;
using namespace Analysis::Common;
namespace
{
const std::string CANN_ASSEMBLER = "CANN";
const std::string CANN_LABEL = "CPU";
const std::string PROCESS_API = "Api";
const std::unordered_map<uint16_t, std::string> LEVEL_MAP{{MSPROF_REPORT_ACL_LEVEL, "AscendCL"},
                                                          {MSPROF_REPORT_RUNTIME_LEVEL, "Runtime"},
                                                          {MSPROF_REPORT_MODEL_LEVEL, "Model"},
                                                          {MSPROF_REPORT_NODE_LEVEL, "Node"},
                                                          {MSPROF_REPORT_HCCL_NODE_LEVEL, "Communication"}};
}  // namespace

CannAssembler::CannAssembler() : JsonAssembler(PROCESS_API, {{MSPROF_JSON_FILE, FileCategory::MSPROF}}) {}

void GenerateMetaData(const std::vector<ApiData> &apiData, uint32_t pid, uint32_t hostPid,
                      const MstxResourceNameData *resourceNames, JsonEventSink &res)
{
    std::set<uint32_t> tidSet;
    std::transform(apiData.begin(), apiData.end(), std::inserter(tidSet, tidSet.end()),
                   [](const ApiData &data) { return data.threadId; });
    std::shared_ptr<MetaDataNameEvent> processName;
    MAKE_SHARED_RETURN_VOID(processName, MetaDataNameEvent, pid, DEFAULT_TID, META_DATA_PROCESS_NAME, CANN_ASSEMBLER);
    std::shared_ptr<MetaDataLabelEvent> processLabel;
    MAKE_SHARED_RETURN_VOID(processLabel, MetaDataLabelEvent, pid, DEFAULT_TID, META_DATA_PROCESS_LABEL, CANN_LABEL);
    std::shared_ptr<MetaDataIndexEvent> processIndex;
    MAKE_SHARED_RETURN_VOID(processIndex, MetaDataIndexEvent, pid, DEFAULT_TID, META_DATA_PROCESS_INDEX,
                            LAYER_CANN_SORT);
    res.push_back(processName);
    res.push_back(processLabel);
    res.push_back(processIndex);
    for (const auto &id : tidSet)
    {
        int tid = static_cast<int>(id);
        const auto *name = resourceNames ? resourceNames->FindThreadName(hostPid, id) : nullptr;
        const auto label = name ? *name : "Thread " + std::to_string(tid);
        std::shared_ptr<MetaDataNameEvent> threadName;
        MAKE_SHARED_RETURN_VOID(threadName, MetaDataNameEvent, pid, tid, META_DATA_THREAD_NAME, label);
        res.push_back(threadName);
        std::shared_ptr<MetaDataIndexEvent> threadIndex;
        MAKE_SHARED_RETURN_VOID(threadIndex, MetaDataIndexEvent, pid, tid, META_DATA_THREAD_INDEX, tid);
        res.push_back(threadIndex);
    }
}

std::string GetLevel(uint16_t level)
{
    for (const auto &node : API_LEVEL_TABLE)
    {
        if (node.second == level)
        {
            return node.first;
        }
    }
    return "";
}

std::string GetTraceName(uint16_t level, const std::string &name)
{
    auto it = LEVEL_MAP.find(level);
    if (it != LEVEL_MAP.end())
    {
        return it->second + "@" + name;
    }
    return PROCESS_API + "@" + name;
}

std::unordered_set<uint64_t> GetMemcpyAsyncConnectionIds()
{
    DataInventory &dataInventory = DataInventory::GetInstance();
    std::unordered_set<uint64_t> connectionIds;
    auto taskData = dataInventory.GetPtr<std::vector<AscendTaskData>>();
    if (taskData == nullptr)
    {
        WARN("Can't get task data from dataInventory");
        return connectionIds;
    }
    for (const auto &task : *taskData)
    {
        if (task.hostType == MEMCPY_ASYNC)
        {
            connectionIds.emplace(task.connectionId);
        }
    }
    return connectionIds;
}

void GenerateApiTrace(const std::vector<ApiData> &apiData, JsonEventSink &res, uint32_t pid)
{
    std::string levelStr;
    std::string traceName;
    double dur;
    for (const auto &data : apiData)
    {
        levelStr = GetLevel(data.level);
        traceName = GetTraceName(data.level, data.apiName);
        dur = static_cast<double>(data.end - data.timestamp) / Analysis::Common::NS_TO_US;
        std::shared_ptr<ApiTraceEvent> event;
        MAKE_SHARED_RETURN_VOID(event, ApiTraceEvent, pid, data.threadId, dur,
                                DivideByPowersOfTenWithPrecision(data.timestamp), traceName, data.threadId,
                                data.connectionId, data.structType, levelStr, data.id, data.itemId, data.event_id);
        res.push_back(event);
    }
}

void GenerateConnectionTrace(const std::vector<ApiData> &apiData, uint32_t pid, JsonEventSink &res,
                             std::unordered_set<uint64_t> memcpyAsyncConnectionIds)
{
    std::string connId;
    std::string name;
    for (const auto &data : apiData)
    {
        // acl层整图下发接口单独归为 GRAPH 类连线，其余仍用默认类别
        FlowCategory category = data.id == ACLMDL_RI_EXECUTE_ASYNC ? FlowCategory::GRAPH : FlowCategory::DEFAULT;
        // 无有效 connection id 时不连线，避免与其他无 id 数据串线（与 device 侧判定保持一致）
        bool isGraphApi = category == FlowCategory::GRAPH && data.connectionId != UINT64_MAX;
        if (isGraphApi || MSPROF_REPORT_NODE_LEVEL == data.level || RECORD_EVENT == data.id || WAIT_EVENT == data.id ||
            memcpyAsyncConnectionIds.find(data.connectionId) != memcpyAsyncConnectionIds.end())
        {
            const std::string &flowName = GetFlowCategoryName(category);
            connId = ConnectionIdPool::GetConnectionId(data.connectionId, ConnectionCategory::GENERAL);
            name = flowName + connId;
            std::shared_ptr<FlowEvent> start;
            MAKE_SHARED_RETURN_VOID(start, FlowEvent, pid, data.threadId,
                                    DivideByPowersOfTenWithPrecision(data.timestamp), flowName, connId, name,
                                    FLOW_START);
            res.push_back(start);
        }
    }
}

uint8_t CannAssembler::AssembleData(const std::string &profPath)
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    auto apiData = dataInventory.GetPtr<std::vector<ApiData>>(Analysis::Common::HOST_ID);
    if (apiData == nullptr)
    {
        WARN("Can't get apiData from dataInventory");
        return DATA_NOT_EXIST;
    }
    auto pid = Context::GetInstance().GetPidFromInfoJson(HOST_ID, profPath);
    auto formatPid = JsonAssembler::GetFormatPid(pid, LAYER_CANN_SORT);
    const auto names = dataInventory.GetPtr<MstxResourceNameData>();
    GenerateMetaData(*apiData, formatPid, pid, names.get(), events_);
    GenerateApiTrace(*apiData, events_, formatPid);
    auto memcpyAsyncConnectionIds = GetMemcpyAsyncConnectionIds();
    GenerateConnectionTrace(*apiData, formatPid, events_, memcpyAsyncConnectionIds);
    if (events_.empty())
    {
        ERROR("Can't Generate any CANN process data");
        return ASSEMBLE_FAILED;
    }
    return ASSEMBLE_SUCCESS;
}
}  // namespace Application
}  // namespace Analysis
