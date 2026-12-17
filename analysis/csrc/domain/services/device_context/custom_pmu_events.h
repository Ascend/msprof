/*
 * -------------------------------------------------------------------------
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
 * -------------------------------------------------------------------------
 */

#ifndef ANALYSIS_DOMAIN_SERVICES_DEVICE_CONTEXT_CUSTOM_PMU_EVENTS_H
#define ANALYSIS_DOMAIN_SERVICES_DEVICE_CONTEXT_CUSTOM_PMU_EVENTS_H

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_pmu.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/resource/chip_id.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
struct CustomPmuEvent
{
    uint32_t eventId{0};
    std::string headerName;
};

inline size_t GetMaxCustomPmuEventCount(ChipId chipId)
{
    switch (chipId)
    {
        case CHIP_V6_1_0:
        case CHIP_V6_1_1:
        case CHIP_V6_2_0:
            return static_cast<size_t>(V6_PMU_LENGTH);
        default:
            return static_cast<size_t>(DEFAULT_PMU_LENGTH);
    }
}

namespace CustomPmuDetail
{
constexpr size_t HEX_PREFIX_LEN = 2;
constexpr size_t MAX_UINT32_HEX_DIGITS = 8;

inline std::string ToLowerAscii(const std::string& input)
{
    std::string lower = input;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return lower;
}

inline bool ParseCustomPmuToken(const std::string& rawToken, CustomPmuEvent& event)
{
    const std::string token = Utils::Trim(rawToken);
    if (token.size() <= HEX_PREFIX_LEN || token[0] != '0' || token[1] != 'x')
    {
        return false;
    }
    const std::string hexDigits = token.substr(HEX_PREFIX_LEN);
    if (hexDigits.empty() || hexDigits.size() > MAX_UINT32_HEX_DIGITS ||
        Utils::HexStrToU32(event.eventId, hexDigits) != ANALYSIS_OK)
    {
        return false;
    }
    event.headerName = "r" + hexDigits;
    return true;
}
}  // namespace CustomPmuDetail

// 解析自定义 PMU 事件列表（如 "0x49,0x4a" -> [{0x49, "r49"}, {0x4a, "r4a"}]），仅接受小写 0x 前缀并拒绝重复列名。
inline bool ParseCustomPmuEvents(const std::string& eventsStr, std::vector<CustomPmuEvent>& events)
{
    events.clear();
    if (eventsStr.empty())
    {
        return false;
    }
    std::unordered_set<std::string> seenLowerHeaders;
    const std::vector<std::string> tokens = Utils::Split(eventsStr, ",");
    events.reserve(tokens.size());
    for (const auto& token : tokens)
    {
        CustomPmuEvent item;
        if (!CustomPmuDetail::ParseCustomPmuToken(token, item) ||
            !seenLowerHeaders.insert(CustomPmuDetail::ToLowerAscii(item.headerName)).second)
        {
            events.clear();
            return false;
        }
        events.push_back(std::move(item));
    }
    return !events.empty();
}
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_SERVICES_DEVICE_CONTEXT_CUSTOM_PMU_EVENTS_H
