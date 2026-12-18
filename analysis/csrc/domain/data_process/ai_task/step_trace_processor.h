/* -------------------------------------------------------------------------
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
 * -------------------------------------------------------------------------*/

#ifndef ANALYSIS_DOMAIN_STEP_TRACE_PROCESSOR_H
#define ANALYSIS_DOMAIN_STEP_TRACE_PROCESSOR_H

#include <cstdint>
#include <tuple>
#include <vector>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/data_process/data_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_trace.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/step_trace_data.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/utils/common_constant.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Utils;
using namespace Analysis::Domain::Environment;

// 中间库行类型（列序与改造前 SQL 一致），仅用于中间库回退路径的「行 -> 交接结构体」转换。
// training_trace: model_id, iteration_id, FP_start, BP_end, iteration_end, iteration_time, fp_bp_time,
//                 grad_refresh_bound, data_aug_bound
using OriTrace =
    std::vector<std::tuple<uint32_t, uint32_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t>>;
// get_next: model_id, index_id, start_time, end_time
using OriGetNext = std::vector<std::tuple<uint32_t, uint32_t, uint64_t, uint64_t>>;
// all_reduce: model_id, index_id, iteration_end, start, end
using OriAllReduce = std::vector<std::tuple<uint32_t, uint32_t, uint64_t, uint64_t, uint64_t>>;

class StepTraceProcessor : public DataProcessor
{
   public:
    StepTraceProcessor() = default;
    explicit StepTraceProcessor(const std::string &profPath);

   private:
    bool Process() override;
    bool SaveStepTraceData(std::vector<TrainTraceData> &trace, std::vector<GetNextData> &next,
                           std::vector<AllReduceData> &reduce);
    // 单设备的时间记录与 syscnt 换算参数：数据中心路径与中间库回退路径共用
    bool PrepareDeviceParams(uint16_t deviceId, LocaltimeContext &allParams, SyscntConversionParams &params);
    // 中间库回退路径：读 trace.db 表 -> 行填成交接结构体 -> 共用 FormatData -> 过滤开始时间 -> 追加结果
    bool ProcessTrainingTraceTable(const std::string &devPath, LocaltimeContext &allParams,
                                   const SyscntConversionParams &params, std::vector<TrainTraceData> &res);
    bool ProcessGetNextTable(const std::string &devPath, LocaltimeContext &allParams,
                             const SyscntConversionParams &params, std::vector<GetNextData> &res);
    bool ProcessAllReduceTable(const std::string &devPath, LocaltimeContext &allParams,
                               const SyscntConversionParams &params, std::vector<AllReduceData> &res);
    // 数据中心路径与中间库回退路径共用同一份 FormatData，入参为交接结构体
    std::vector<TrainTraceData> FormatData(const std::vector<TraceTrainingRow> &samples,
                                           const LocaltimeContext &allParams, const SyscntConversionParams &params,
                                           bool &errFlag);
    std::vector<GetNextData> FormatData(const std::vector<TraceGetNextRow> &samples, const LocaltimeContext &allParams,
                                        const SyscntConversionParams &params, bool &errFlag);
    std::vector<AllReduceData> FormatData(const std::vector<TraceAllReduceRow> &samples,
                                          const LocaltimeContext &allParams, const SyscntConversionParams &params,
                                          bool &errFlag);
};
}  // namespace Domain
}  // namespace Analysis
#endif  // ANALYSIS_DOMAIN_STEP_TRACE_PROCESSOR_H
