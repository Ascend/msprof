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
    bool Process() override;
    bool ProcessSingleDevice(const std::string &devicePath, const std::vector<CcuWaitSignalRow> &waitSignalData,
                             const std::vector<CcuGroupInfoRow> &groupData,
                             std::vector<CCUMissionTimelineData> &result);
    bool LoadMissionAndChannel(const std::string &devicePath, std::vector<CcuMissionRow> &missionData,
                               std::vector<CcuChannelRow> &channelData);
    // 唯一一份格式化实现：数据中心路径与回退读库路径都调用它（入参统一为交接结构体）。
    std::vector<CCUMissionTimelineData> FormatTimelineData(
        const std::vector<CcuMissionRow> &missionData, const std::vector<CcuWaitSignalRow> &waitSignalData,
        const std::vector<CcuGroupInfoRow> &groupData, const std::vector<CcuChannelRow> &channelData, uint16_t deviceId,
        const Utils::SyscntConversionParams &params, const Utils::ProfTimeRecord &record) const;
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
