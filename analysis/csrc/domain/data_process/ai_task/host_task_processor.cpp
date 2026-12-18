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

#include "host_task_processor.h"

#include "analysis/csrc/domain/services/device_context/load_host_data.h"

namespace Analysis
{
namespace Domain
{

HostTaskProcessor::HostTaskProcessor(const std::string& profPath) : DataProcessor(profPath) {}

bool HostTaskProcessor::Process()
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    // host 侧整表只有一份（键 HOST_ID）：指针非空即表示数据中心有该类型数据（即便为空），不再回退读库。
    const auto hostRows = dataInventory.GetHostPtr<std::vector<HostRuntimeTaskRow>>();
    if (hostRows != nullptr)
    {
        return ProcessFromInventory(*hostRows);
    }
    return ProcessFromSqlite();
}

bool HostTaskProcessor::ProcessFromInventory(const std::vector<HostRuntimeTaskRow>& rows)
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    TaskId2HostTask hostRuntime;
    FormatData(rows, hostRuntime);
    return FormatAndSave(hostRuntime);
}

bool HostTaskProcessor::ProcessFromSqlite()
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    TaskId2HostTask hostRuntime;
    LoadHostData::ReadHostRuntimeFromDB(this->profPath_, hostRuntime, {});
    return FormatAndSave(hostRuntime);
}

bool HostTaskProcessor::FormatAndSave(TaskId2HostTask& hostRuntime)
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    std::vector<HostTask> result;
    Flatten(hostRuntime, result);
    if (!SaveToDataInventory<HostTask>(std::move(result), PROCESSOR_HOST_TASK, Analysis::Common::HOST_ID))
    {
        ERROR("Save data failed, %.", PROCESSOR_HOST_TASK);
        return false;
    }
    return true;
}

void HostTaskProcessor::FormatData(const std::vector<HostRuntimeTaskRow>& samples, TaskId2HostTask& hostRuntime)
{
    // 复现 LoadHostData::ReadHostRuntimeFromDB 的行到业务对象转换：
    // context_ids 为文本列，读库路径按文本取回后用 StrToU32 转换，这里保持一致；
    // 聚合键为 (streamId, batchId, taskId, contextId)。
    for (const auto& sample : samples)
    {
        uint32_t contextId = 0;
        HostTask hostTask;
        hostTask.streamId = sample.streamId;
        hostTask.requestId = sample.requestId;
        hostTask.batchId = sample.batchId;
        hostTask.taskId = sample.taskId;
        Utils::StrToU32(contextId, sample.contextIds);
        hostTask.modelId = sample.modelId;
        hostTask.taskTypeStr = sample.taskType;
        hostTask.kernelNameStr = sample.kernelName;
        hostTask.connectionId = sample.connectionId;
        hostTask.deviceId = sample.deviceId;
        TaskId id = {hostTask.streamId, hostTask.batchId, hostTask.taskId, contextId};
        hostTask.contextId = contextId;
        hostRuntime[id].push_back(hostTask);
    }
}

void HostTaskProcessor::Flatten(const TaskId2HostTask& hostRuntime, std::vector<HostTask>& result)
{
    size_t totalTasks = 0;
    for (const auto& it : hostRuntime)
    {
        totalTasks += it.second.size();
    }
    result.reserve(totalTasks);
    for (const auto& pair : hostRuntime)
    {
        const std::vector<HostTask>& tasks = pair.second;
        result.insert(result.end(), tasks.begin(), tasks.end());
    }
}

}  // namespace Domain
}  // namespace Analysis
