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
#ifndef ANALYSIS_DOMAIN_SOC_BANDWIDTH_PROCESSOR_H
#define ANALYSIS_DOMAIN_SOC_BANDWIDTH_PROCESSOR_H

#include "analysis/csrc/domain/data_process/data_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_log.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/soc_bandwidth_data.h"

namespace Analysis
{
namespace Domain
{
// l2_buffer_bw_level, mata_bw_level, sys_time
using OriSocDataFormat = std::vector<std::tuple<uint32_t, uint32_t, double>>;

// 该类用于生成SOC_BANDWIDTH_LEVEL表
class SocBandwidthProcessor : public DataProcessor
{
   public:
    SocBandwidthProcessor() = default;
    explicit SocBandwidthProcessor(const std::string& profPaths);

   private:
    bool Process() override;
    bool ProcessSingleDevice(const std::string& devicePath, bool skipDetailData, std::vector<SocBandwidthData>& res);
    OriSocDataFormat LoadData(const DBInfo& socProfilerDB, const std::string& dbPath);
    std::vector<SocBandwidthData> FormatData(const std::vector<InterSocRow>& oriData,
                                             const Utils::ProfTimeRecord& timeRecord, const uint16_t deviceId);
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_SOC_BANDWIDTH_PROCESSOR_H
