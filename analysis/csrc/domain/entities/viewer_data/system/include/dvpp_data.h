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

#ifndef ANALYSIS_DOMAIN_DVPP_DATA_H
#define ANALYSIS_DOMAIN_DVPP_DATA_H

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace Analysis
{
namespace Domain
{
// The dvpp engine types used by the collected data, the index is the engine type id. Keep this list in sync
// with StrConstant.DVPP_ENGINE_TYPE on the python side; timeline, summary and the enum table all read it here.
inline const std::vector<std::string> &GetDvppEngineTypeNames()
{
    static const std::vector<std::string> names = {"VDEC", "JPEGD", "PNGD", "JPEGE", "VPC", "VENC", "SCD"};
    return names;
}

// Resolves an engine type id (as stored in the raw data) to its display name, the id itself when it is unknown.
inline std::string GetDvppEngineTypeName(const std::string &engineTypeId)
{
    const auto &names = GetDvppEngineTypeNames();
    for (size_t index = 0; index < names.size(); ++index)
    {
        if (engineTypeId == std::to_string(index))
        {
            return names[index];
        }
    }
    return engineTypeId;
}

// Resolves an engine type name to its id, INVALID when the name is unknown.
inline uint16_t GetDvppEngineTypeId(const std::string &engineTypeName)
{
    const auto &names = GetDvppEngineTypeNames();
    for (size_t index = 0; index < names.size(); ++index)
    {
        if (engineTypeName == names[index])
        {
            return static_cast<uint16_t>(index);
        }
    }
    return static_cast<uint16_t>(UINT16_MAX);
}

// name to id mapping used by the enum table of the unified db.
inline std::unordered_map<std::string, uint16_t> BuildDvppEngineTypeTable()
{
    std::unordered_map<std::string, uint16_t> table;
    const auto &names = GetDvppEngineTypeNames();
    for (size_t index = 0; index < names.size(); ++index)
    {
        table.emplace(names[index], static_cast<uint16_t>(index));
    }
    return table;
}

// One row of DvppReportData: the accumulated usage of one engine of one device.
struct DvppReportData
{
    std::string dvppId;
    uint32_t deviceId = UINT32_MAX;
    std::string engineType;
    std::string engineId;
    double allTime = 0.0;
    double allFrame = 0.0;
    std::string allUtilization;
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_DVPP_DATA_H
