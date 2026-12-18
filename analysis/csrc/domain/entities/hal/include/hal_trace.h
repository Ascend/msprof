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

#ifndef MSPROF_ANALYSIS_HAL_TRACE_H
#define MSPROF_ANALYSIS_HAL_TRACE_H

#include <cstdint>

namespace Analysis
{
namespace Domain
{
// 本文件是 step 类中间库（step_trace.db / trace.db）落库行与 export 侧读方共用的交接结构体：
// device 侧先在中间库落库（SQL、列序、WHERE、ORDER BY 均不变），再把与落库行同源同量的业务结构体
// 发布到数据中心；export 侧 processor 优先从数据中心取用，缺失时回退读中间库，
// 并把查询到的行按同一列序填成这里定义的结构体，从而两条路径共用同一个 FormatData。
// C++11 下不写默认成员初始化，保持聚合类型，便于花括号聚合构造。

// step_trace.db StepTrace 表：落库列序 index_id, model_id, timestamp, stream_id, task_id, tag_id；
// 读方 SQL 列序为 model_id, index_id, stream_id, task_id, timestamp, tag_id，
// 故字段按读方列序声明，宽度与读方行元组一致（INTEGER 列按整型读取）。
struct StepTraceRow
{
    uint32_t modelId;
    uint32_t indexId;
    uint32_t streamId;
    uint32_t taskId;
    uint64_t timestamp;
    uint32_t tagId;
};

// trace.db all_reduce 表读方 SQL 列序：model_id, index_id, iteration_end, start, end。
// 写方 incomplete 行的 end 落库为 NULL，读方按 sqlite3_column_int64 取值等价 0，故此处用 0 表示 NULL。
struct TraceAllReduceRow
{
    uint32_t modelId;
    uint32_t indexId;
    uint64_t iterEnd;
    uint64_t start;
    uint64_t end;
};

// trace.db get_next 表读方 SQL 列序：model_id, index_id, start_time, end_time。
struct TraceGetNextRow
{
    uint32_t modelId;
    uint32_t indexId;
    uint64_t startTime;
    uint64_t endTime;
};

// trace.db training_trace 表读方 SQL 列序：model_id, iteration_id, FP_start, BP_end, iteration_end,
// iteration_time, fp_bp_time, grad_refresh_bound, data_aug_bound。indexId 即 iteration_id。
struct TraceTrainingRow
{
    uint32_t modelId;
    uint32_t indexId;
    uint64_t fpStart;
    uint64_t bpEnd;
    uint64_t iterEnd;
    uint64_t iterTime;
    uint64_t fpBpTime;
    uint64_t gradRefreshBound;
    uint64_t dataAugBound;
};
}  // namespace Domain
}  // namespace Analysis

#endif  // MSPROF_ANALYSIS_HAL_TRACE_H
