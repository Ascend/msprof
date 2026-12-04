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

#include "analysis/csrc/domain/services/parser/parser_item/dvpp_parser_item.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <string>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_dvpp_data.h"
#include "analysis/csrc/domain/services/parser/parser_item_factory.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
namespace
{
using namespace Analysis::Utils;

const std::string DVPP_HEADER_TAG = "engine_type";
const size_t DVPP_FIELD_COUNT = 11;
const size_t DVPP_FIELD_COUNT_WITH_ID = 12;

std::vector<std::string> SplitWhitespace(const std::string &line)
{
    std::vector<std::string> fields;
    std::istringstream stream(line);
    std::string field;
    while (stream >> field)
    {
        fields.emplace_back(field);
    }
    return fields;
}

bool ParseTimestamp(const std::string &text, double &value)
{
    std::string normalized = text;
    std::replace(normalized.begin(), normalized.end(), ':', '.');
    return StrToDouble(value, normalized) == ANALYSIS_OK;
}

bool ParseLine(const std::string &line, bool hasDvppId, HalDvppData &data)
{
    const auto fields = SplitWhitespace(line);
    if (fields.size() != (hasDvppId ? DVPP_FIELD_COUNT_WITH_ID : DVPP_FIELD_COUNT) || !IsNumber(fields[1]))
    {
        return false;
    }
    if (!ParseTimestamp(fields[0], data.timestamp))
    {
        return false;
    }
    size_t index = 1;
    data.dvppId = hasDvppId ? fields[index++] : "0";
    data.engineType = fields[index++];
    data.engineId = fields[index++];
    if (StrToDouble(data.allTime, fields[index++]) != ANALYSIS_OK ||
        StrToDouble(data.allFrame, fields[index++]) != ANALYSIS_OK)
    {
        return false;
    }
    data.allUtilization = fields[index++];
    if (StrToDouble(data.procTime, fields[index++]) != ANALYSIS_OK ||
        StrToDouble(data.procFrame, fields[index++]) != ANALYSIS_OK)
    {
        return false;
    }
    data.procUtilization = fields[index++];
    return StrToDouble(data.lastTime, fields[index++]) == ANALYSIS_OK &&
           StrToDouble(data.lastFrame, fields[index]) == ANALYSIS_OK;
}
}  // namespace

int DvppParseItem(uint8_t *binaryData, uint32_t binaryDataSize, uint8_t *halData, uint16_t expandStatus)
{
    if (binaryData == nullptr || halData == nullptr || binaryDataSize == 0)
    {
        return ANALYSIS_ERROR;
    }
    const std::string line(reinterpret_cast<const char *>(binaryData), binaryDataSize);
    auto *data = reinterpret_cast<HalDvppData *>(halData);
    return ParseLine(line, expandStatus != 0, *data) ? ANALYSIS_OK : ANALYSIS_ERROR;
}

REGISTER_PARSER_ITEM(DVPP_PARSER, DVPP_ITEM_TYPE, DvppParseItem);
}  // namespace Domain
}  // namespace Analysis
