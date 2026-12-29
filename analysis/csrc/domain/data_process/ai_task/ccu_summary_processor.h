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

#ifndef ANALYSIS_DOMAIN_CCU_SUMMARY_PROCESSOR_H
#define ANALYSIS_DOMAIN_CCU_SUMMARY_PROCESSOR_H

#include <string>
#include <vector>

#include "analysis/csrc/domain/data_process/ai_task/ccu_data_processor.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/ccu_summary_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/ccu_channel_v62_data.h"

namespace Analysis
{
namespace Domain
{
class CCUChannelSummaryProcessor : public CCUDataProcessor
{
   public:
    explicit CCUChannelSummaryProcessor(const std::string &profPath);

   private:
    bool Process() override;
    bool ProcessSingleDevice(const std::string &devicePath, std::vector<CCUChannelSummaryData> &channels,
                             std::vector<CCUChannelV62SummaryData> &channelsV62);
    bool ProcessV62Device(CCUTimeContext &context, const OriCCUChannelV62Data &channelData,
                          std::vector<CCUChannelV62SummaryData> &allData);
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_CCU_SUMMARY_PROCESSOR_H
