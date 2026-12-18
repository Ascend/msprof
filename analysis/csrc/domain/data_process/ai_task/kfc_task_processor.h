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

#ifndef ANALYSIS_DOMAIN_KFC_TASK_PROCESSOR_H
#define ANALYSIS_DOMAIN_KFC_TASK_PROCESSOR_H

#include "analysis/csrc/domain/data_process/data_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_ai_task.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/kfc_turn_data.h"
#include "analysis/csrc/domain/services/environment/context.h"

namespace Analysis
{
namespace Domain
{
// 中间库行（kfc_info.db KfcCommTurn）："device_id", "stream_id", "task_id", "comm_turn", "current_turn",
// "server_start_time", "wait_msg_start_time", "kfc_alg_exe_start_time", "send_task_start_time",
// "send_sqe_finish_time", "rtsq_exe_end_time", "server_end_time"
using OriKfcCommData = std::vector<std::tuple<uint16_t, uint32_t, uint32_t, uint16_t, uint16_t, uint64_t, uint64_t,
                                              uint64_t, uint64_t, uint64_t, uint64_t, uint64_t>>;
// 中间库行（kfc_info.db KfcComputeTurn）："device_id", "stream_id", "task_id", "compute_turn", "current_turn",
// "wait_compute_start_time", "compute_start_time", "compute_exe_end_time"
using OriKfcComputeData =
    std::vector<std::tuple<uint16_t, uint32_t, uint32_t, uint16_t, uint16_t, uint64_t, uint64_t, uint64_t>>;

using namespace Analysis::Utils;

class KfcTaskProcessor : public DataProcessor
{
   public:
    KfcTaskProcessor() = default;
    explicit KfcTaskProcessor(const std::string &profPath);

   private:
    bool Process() override;
    // skipComm / skipCompute：该表数据已由数据中心提供，只需回退另一张表
    bool ProcessSingleDevice(const std::string &devicePath, uint16_t deviceId, bool skipComm, bool skipCompute,
                             std::vector<KfcTurnData> &result);
    bool GetTimeContext(uint16_t deviceId, SyscntConversionParams &params, ProfTimeRecord &record);
    OriKfcCommData LoadCommData(const DBInfo &kfcDB, const std::string &dbPath, uint16_t deviceId);
    OriKfcComputeData LoadComputeData(const DBInfo &kfcDB, const std::string &dbPath);
    // 中间库行 -> 数据中心交接结构体：回退读库路径负责转换，与数据中心注入的数据共用同一份格式化逻辑
    static std::vector<KfcCommTurnRow> ToCommSamples(const OriKfcCommData &oriData, uint16_t deviceId);
    static std::vector<KfcComputeTurnRow> ToComputeSamples(const OriKfcComputeData &oriData);
    std::vector<KfcTurnData> FormatCommData(const std::vector<KfcCommTurnRow> &oriCommData,
                                            const SyscntConversionParams &params, const ProfTimeRecord &record);
    std::vector<KfcTurnData> FormatComputeData(const std::vector<KfcComputeTurnRow> &oriComputeData, uint16_t deviceId,
                                               const SyscntConversionParams &params, const ProfTimeRecord &record);
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_KFC_TASK_PROCESSOR_H
