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

#include "analysis/csrc/domain/services/persistence/device/ascend_task_persistence.h"

#include <memory>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_ai_task.h"
#include "analysis/csrc/domain/entities/hal/include/top_down_task.h"
#include "analysis/csrc/domain/services/association/calculator/hccl/include/hccl_calculator.h"
#include "analysis/csrc/domain/services/persistence/device/persistence_utils.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/resource/chip_id.h"

using namespace Analysis::Common;

namespace Analysis
{
namespace Domain
{
// model_id, index_id, stream_id, task_id, context_id, batch_id, start_time, duration, host_task_type,
// device_task_type, connection_id, write_latency
using ProcessedDataFormat = std::vector<std::tuple<uint64_t, int32_t, uint32_t, uint32_t, uint32_t, uint32_t, double,
                                                   double, std::string, std::string, int64_t, double>>;

ProcessedDataFormat GenerateAscendTaskData(const std::vector<TopDownTask>& ascendTask, bool dynamicFlag)
{
    ProcessedDataFormat processedData;
    for (auto& task : ascendTask)
    {
        if (dynamicFlag && task.isFirst)
        {  // 动态profiling且标识位true的数据不落盘
            continue;
        }
        double start_time = 0.0;
        double duration = 0.0;
        if (IsDoubleEqual(task.startTime, INVALID_TIME))
        {
            start_time = INVALID_TIME;
        }
        else
        {
            start_time = task.startTime;
        }
        if (IsDoubleEqual(task.endTime, INVALID_TIME))
        {
            duration = INVALID_TIME;
        }
        else
        {
            duration = task.endTime - start_time;
        }
        processedData.emplace_back(task.modelId, task.indexId, task.streamId, task.taskId, task.contextId, task.batchId,
                                   start_time, duration, task.hostTaskType, task.deviceTaskType, task.connectionId,
                                   task.writeLatency);
    }
    return processedData;
}

// 落库行 -> 数据中心交接结构体：与落库行同源同量（同序、不过滤、不抽样），
// 供 export 侧 TaskProcessor 免去「写完立即读回中间库」的 IO。
std::vector<AscendTaskRow> ToAscendTaskSamples(const ProcessedDataFormat& rows)
{
    std::vector<AscendTaskRow> samples;
    if (!Utils::Reserve(samples, rows.size()))
    {
        ERROR("Reserve for ascend task sample data failed.");
        return samples;
    }
    for (const auto& row : rows)
    {
        AscendTaskRow sample;
        sample.startTime = std::get<6>(row);
        sample.duration = std::get<7>(row);
        sample.modelId = static_cast<uint32_t>(std::get<0>(row));
        sample.indexId = std::get<1>(row);
        sample.streamId = std::get<2>(row);
        sample.taskId = std::get<3>(row);
        sample.contextId = std::get<4>(row);
        sample.batchId = std::get<5>(row);
        // connection_id 落库列是 INTEGER（写方为 int64），读方按 uint64 读取，
        // 注入侧用同样的宽度转换，保证数据中心取值与读库取值一致。
        sample.connectionId = static_cast<uint64_t>(std::get<10>(row));
        sample.hostTaskType = std::get<8>(row);
        sample.deviceTaskType = std::get<9>(row);
        sample.writeLatency = std::get<11>(row);
        samples.push_back(std::move(sample));
    }
    return samples;
}

uint32_t AscendTaskPersistence::ProcessEntry(const Context& context)
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    const DeviceContext& deviceContext = static_cast<const DeviceContext&>(context);
    auto ascendTask = dataInventory.GetPtr<std::vector<TopDownTask>>(context.GetDeviceId());
    SampleInfo info;
    deviceContext.Getter(info);
    if (!ascendTask)
    {
        ERROR("ascend task data is null.");
        return ANALYSIS_ERROR;
    }
    if (ascendTask->empty())
    {
        WARN("no ascendTask don't persistence");
        return ANALYSIS_OK;
    }
    DBInfo ascendTaskDB("ascend_task.db", "AscendTask");
    MAKE_SHARED0_RETURN_VALUE(ascendTaskDB.database, AscendTaskDB, ANALYSIS_ERROR);
    std::string dbPath = Utils::File::PathJoin({deviceContext.GetDeviceFilePath(), SQLITE, ascendTaskDB.dbName});
    INFO("Start to process %.", dbPath);
    MAKE_SHARED_RETURN_VALUE(ascendTaskDB.dbRunner, DBRunner, ANALYSIS_ERROR, dbPath);
    auto data = GenerateAscendTaskData(*ascendTask, info.dynamic);
    if (data.empty() && info.dynamic)
    {
        WARN("The first task in dynamic is unbelievably, so remove the first data");
        return ANALYSIS_OK;
    }
    auto res = SaveData(data, ascendTaskDB, dbPath);
    if (res)
    {
        INFO("Process % done!", ascendTaskDB.tableName);
        // 落库行为不变；额外把落库结果发布到数据中心，供 export 侧 TaskProcessor 直接取用。
        std::vector<AscendTaskRow> samples = ToAscendTaskSamples(data);
        if (!dataInventory.Inject(std::make_shared<std::vector<AscendTaskRow>>(std::move(samples)),
                                  context.GetDeviceId()))
        {
            ERROR("Inject ascend task data failed, deviceId: %.", context.GetDeviceId());
        }
        return ANALYSIS_OK;
    }
    ERROR("Save % data failed: %", ascendTaskDB.tableName, dbPath);
    return ANALYSIS_ERROR;
}
}  // namespace Domain
}  // namespace Analysis
