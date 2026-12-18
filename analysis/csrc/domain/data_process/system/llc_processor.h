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
#ifndef ANALYSIS_DOMAIN_LLC_PROCESSOR_H
#define ANALYSIS_DOMAIN_LLC_PROCESSOR_H

#include <memory>

#include "analysis/csrc/domain/data_process/data_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_llc_pcie.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/llc_data.h"
#include "analysis/csrc/infrastructure/utils/time_utils.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Utils;

// l3tid, timestamp, hitrate, throughput：中间库行的列序，仅用于 DB 回退路径
using OriLLcData = std::vector<std::tuple<uint32_t, double, double, double>>;
// 该类用于定义处理llc.db中LLCMetrics表
class LLcProcessor : public DataProcessor
{
   public:
    LLcProcessor() = default;
    explicit LLcProcessor(const std::string &profPath);

   private:
    bool Process() override;
    // 数据中心路径：直接消费交接行（整表一次取出，逐设备格式化）。
    bool ProcessFromInventory(uint16_t deviceId, const std::vector<LlcMetricData> &samples,
                              std::vector<LLcData> &allProcessedData, std::vector<LLcSummaryData> &allSummaryData);
    // 读库路径：独立实现，后续数据中心全覆盖后可直接删除本方法。
    bool ProcessFromSqlite(const std::string &devicePath, std::vector<LLcData> &allProcessedData,
                           std::vector<LLcSummaryData> &allSummaryData);
    std::vector<LLcSummaryData> ProcessSummaryData(uint16_t deviceId, const std::vector<LlcMetricData> &metricData,
                                                   const std::string &mode);
    std::vector<LlcMetricData> LoadData(const DBInfo &llcDB, uint16_t deviceId);
    std::vector<LLcData> FormatData(const std::vector<LlcMetricData> &metricData,
                                    const LocaltimeContext &localtimeContext, const std::string &mode);
    // 按 deviceId 取 LLC profiling 模式；模式非法时返回 false
    bool GetProfilingMode(uint16_t deviceId, std::string &mode);
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_LLC_PROCESSOR_H
