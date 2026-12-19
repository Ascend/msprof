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

#ifndef ANALYSIS_DOMAIN_CCU_CHANNEL_V62_DATA_H
#define ANALYSIS_DOMAIN_CCU_CHANNEL_V62_DATA_H

#include <stdint.h>

namespace Analysis
{
namespace Domain
{
struct CCUChannelV62SummaryData
{
    uint64_t timestamp = 0;  // ns
    uint32_t avgDelay = 0;
    uint32_t maxDelay = 0;
    uint16_t deviceId = UINT16_MAX;
    uint16_t channelId = UINT16_MAX;
    uint16_t dieId = UINT16_MAX;
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_CCU_CHANNEL_V62_DATA_H
