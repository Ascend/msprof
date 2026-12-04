/* -------------------------------------------------------------------------
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This file is part of the MindStudio project.
 *
 * MindStudio is licensed under Mulan PSL v2.
 * You can use this software according to the terms and conditions of the Mulan PSL v2.
 * You may obtain a copy of Mulan PSL v2 at:
 *
 *    http://license.coscl.org.cn/MulanPSL2
 *
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
 * EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
 * MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
 * See the Mulan PSL v2 for more details.
 * -------------------------------------------------------------------------*/

#ifndef ANALYSIS_DOMAIN_HAL_DVPP_DATA_H
#define ANALYSIS_DOMAIN_HAL_DVPP_DATA_H

#include <cstdint>
#include <string>

namespace Analysis
{
namespace Domain
{

enum DvppParserItemType : uint32_t
{
    DVPP_ITEM_TYPE = 0
};

// One DVPP sample as stored in DvppOriginalData. Numeric columns are parsed here because the
// report aggregation takes max-min over them.
struct HalDvppData
{
    uint32_t replayId = 0;
    uint32_t deviceId = 0;
    double timestamp = 0.0;
    std::string dvppId;
    std::string engineType;
    std::string engineId;
    double allTime = 0.0;
    double allFrame = 0.0;
    std::string allUtilization;
    double procTime = 0.0;
    double procFrame = 0.0;
    std::string procUtilization;
    double lastTime = 0.0;
    double lastFrame = 0.0;
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_HAL_DVPP_DATA_H
