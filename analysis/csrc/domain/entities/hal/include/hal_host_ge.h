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

#ifndef MSPROF_ANALYSIS_HAL_HOST_GE_H
#define MSPROF_ANALYSIS_HAL_HOST_GE_H

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_host_runtime.h"

namespace Analysis
{
namespace Domain
{
// host 侧 GE / api_event 中间表的交接结构体：由 host 落库方在 INSERT 成功后按「同一批行、零过滤」
// 发布到数据中心（键为 Common::HOST_ID），供 export 侧 processor 免去「写完立即读回中间库」。
// 字段序与读方 SQL 的列序严格一致，字段类型与读方 QueryData 的 tuple 类型一致
// （中间库列为 INTEGER，窄类型与读库后的隐式截断保持一致）。
// C++11 下不加默认成员初始化，保持聚合类型，便于聚合初始化构造。

// api_event.db ApiData 表，读方 SQL：
// SELECT struct_type, id, level, thread_id, item_id, start, end, connection_id, key FROM ApiData
struct HostApiEventRow
{
    std::string structType;
    std::string id;
    std::string level;
    uint32_t threadId;
    std::string itemId;
    uint64_t timestamp;  // 对应列 start
    uint64_t end;
    uint64_t connectionId;
    uint64_t eventId;  // 对应列 key
};

// ge_info.db TaskInfo 表，读方 SQL：
// SELECT hashid, model_id, op_name, stream_id, task_id, block_num, mix_block_num, task_type, op_type,
// op_flag, batch_id, IFNULL(input_formats, 'NULL'), IFNULL(input_data_types, 'NULL'),
// IFNULL(input_shapes, 'NULL'), IFNULL(output_formats, 'NULL'), IFNULL(output_data_types, 'NULL'),
// IFNULL(output_shapes, 'NULL'), device_id, context_id,
// (case when op_state is 'N/A' then 'N/A' when op_state is '1' then 'dynamic'
//       when op_state is '0' then 'static' end),
// IFNULL(grid_dim, 'N/A'), IFNULL(block_dim, 'N/A') FROM TaskInfo
// opState 存放 CASE 表达式的结果；6 个 IFNULL 列在写方只会写入非 NULL 文本，等价于直通。
struct HostGeTaskInfoRow
{
    std::string hashId;
    uint32_t modelId;
    std::string opName;
    uint32_t streamId;
    uint32_t taskId;
    uint32_t blockNum;
    uint32_t mixBlockNum;
    std::string taskType;
    std::string opType;
    std::string opFlag;
    uint32_t batchId;
    std::string inputFormats;
    std::string inputDataTypes;
    std::string inputShapes;
    std::string outputFormats;
    std::string outputDataTypes;
    std::string outputShapes;
    uint16_t deviceId;
    uint32_t contextId;
    std::string opState;
    std::string gridDim;
    std::string blockDim;
};

// ge_model_info.db GeFusionOpInfo 表，读方 SQL：
// SELECT model_id, fusion_name, fusion_op_nums, op_names, memory_input/1024.0, memory_output/1024.0,
// memory_weight/1024.0, memory_workspace/1024.0, memory_total/1024.0 FROM GeFusionOpInfo
// memory* 存放「中间库文本列 / 1024.0」经 SQLite 转文本后的结果（读方按 std::string 取该列），
// 由写方 host 侧落库方用同一个 SQLite 例程生成，保证与读库路径逐字节一致。
struct HostGeFusionOpRow
{
    uint64_t modelId;
    std::string fusionName;
    uint64_t fusionOpNums;
    std::string opNames;
    std::string memoryInput;
    std::string memoryOutput;
    std::string memoryWeight;
    std::string memoryWorkspace;
    std::string memoryTotal;
};

// ge_model_info.db ModelName 表，读方 SQL：SELECT model_id, model_name FROM ModelName
struct HostGeModelNameRow
{
    uint64_t modelId;
    std::string modelName;
};

// CANN trace 三张表的写侧汇聚缓冲。
// CANNTraceDBDumper 是「每棵分析树线程一个实例」并行落库的，同一张表由多个实例各写一部分行，
// 而数据中心要求同一 (类型, 键) 只有单一生产者，否则后写会被静默丢弃。因此各实例落库成功后
// 只把样本追加到本缓冲，等 HostTraceWorker 的全部落库任务结束后统一注入一次。
class HostCannTracePublishBuffer
{
   public:
    void AppendTaskInfo(const std::vector<HostGeTaskInfoRow> &samples)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        taskInfoSamples.insert(taskInfoSamples.end(), samples.begin(), samples.end());
    }

    void AppendRuntimeTask(const std::vector<HostRuntimeTaskRow> &samples)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        runtimeTaskSamples.insert(runtimeTaskSamples.end(), samples.begin(), samples.end());
    }

    void AppendFusionOp(const std::vector<HostGeFusionOpRow> &samples)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        fusionOpSamples.insert(fusionOpSamples.end(), samples.begin(), samples.end());
    }

    std::vector<HostGeTaskInfoRow> taskInfoSamples;
    std::vector<HostRuntimeTaskRow> runtimeTaskSamples;
    std::vector<HostGeFusionOpRow> fusionOpSamples;

   private:
    std::mutex mutex_;
};

using HostCannTracePublishBufferPtr = std::shared_ptr<HostCannTracePublishBuffer>;
}  // namespace Domain
}  // namespace Analysis

#endif  // MSPROF_ANALYSIS_HAL_HOST_GE_H
