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

#ifndef ANALYSIS_DOMAIN_CCU_MISSION_PROCESSOR_H
#define ANALYSIS_DOMAIN_CCU_MISSION_PROCESSOR_H

#include <cstdint>
#include <string>
#include <vector>

#include "analysis/csrc/domain/data_process/ai_task/ccu_data_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_ccu.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/ccu_mission_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/ccu_summary_data.h"
#include "analysis/csrc/infrastructure/utils/time_utils.h"

namespace Analysis
{
namespace Domain
{
class CCUMissionProcessor : public CCUDataProcessor
{
   public:
    CCUMissionProcessor() = default;
    explicit CCUMissionProcessor(const std::string &profPath);

   private:
    struct HostData;
    bool Process() override;
    bool LoadHost(HostData &host);
    static bool LoadMission(const std::string &devicePath, std::vector<CcuMissionRow> &missionData);
    bool ProcessSingleDevice(const std::string &devicePath, HostData &host,
                             std::vector<CCUMissionTimelineData> &timeline,
                             std::vector<CCUMissionSummaryData> &summary);
    bool FormatMissionData(const std::vector<CcuMissionRow> &rows, const HostData &host,
                           const std::vector<CcuChannelRow> &channels, const CCUTimeContext &context,
                           std::vector<CCUMissionTimelineData> &events, std::vector<CCUMissionSummaryData> &summary);
};

class CCUMissionV62Processor : public CCUDataProcessor
{
   public:
    explicit CCUMissionV62Processor(const std::string &profPath);

   private:
    bool Process() override;
    bool LoadV62Data(const std::string &devicePath, OriCCULoopGroupV62Data &loopgroupData,
                     OriCCUSetCKBV62Data &setckbData);
    void FormatLoopGroupV62Timeline(const OriCCULoopGroupV62Data &loopgroupData,
                                    std::vector<CCUV62TimelineData> &result, uint16_t deviceId,
                                    const Utils::SyscntConversionParams &params, const Utils::ProfTimeRecord &record);
    void FormatSetCKBV62Timeline(const OriCCUSetCKBV62Data &setckbData, std::vector<CCUV62TimelineData> &result,
                                 uint16_t deviceId, const Utils::SyscntConversionParams &params,
                                 const Utils::ProfTimeRecord &record);
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_CCU_MISSION_PROCESSOR_H
