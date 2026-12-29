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

#ifndef ANALYSIS_DOMAIN_CCU_SUMMARY_DATA_H
#define ANALYSIS_DOMAIN_CCU_SUMMARY_DATA_H

#include <cstdint>
#include <string>

namespace Analysis
{
namespace Domain
{
struct CCUMissionSummaryData
{
    uint16_t deviceId;
    uint32_t streamId;
    uint32_t taskId;
    uint16_t lpInstrId;
    uint64_t timestamp;
    double durationUs;
    uint16_t notifyInstrId;
    std::string notifyRankIds;
    double notifyDurationUs;
};

struct CCUChannelSummaryData
{
    uint16_t deviceId;
    uint16_t channelId;
    uint64_t timestamp;
    double maxBandwidth;
    double minBandwidth;
    double avgBandwidth;
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_CCU_SUMMARY_DATA_H
