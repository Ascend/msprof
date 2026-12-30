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

#include "analysis/csrc/domain/services/parser/parser_item/sys_io_parser_item.h"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <string>

#include "analysis/csrc/domain/entities/hal/include/hal_sys_io.h"
#include "analysis/csrc/domain/services/parser/parser_item_factory.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
namespace
{
template <typename T>
bool ReadUnsigned(std::istream &stream, T &value)
{
    std::string field;
    if (!(stream >> field) || field.empty() || field.front() == '-')
    {
        return false;
    }
    uint64_t parsed = 0;
    if (Utils::StrToU64(parsed, field) != ANALYSIS_OK)
    {
        return false;
    }
    value = static_cast<T>(parsed);
    return true;
}

bool ReadRate(std::istream &stream, double &value)
{
    std::string field;
    return (stream >> field) && Utils::StrToDouble(value, field) == ANALYSIS_OK && std::isfinite(value) && value >= 0.0;
}

bool ParseLine(const std::string &line, HalSysIoData &data)
{
    std::istringstream stream(line);
    std::string timestamp;
    if (!(stream >> timestamp))
    {
        return false;
    }
    timestamp.erase(std::remove(timestamp.begin(), timestamp.end(), ':'), timestamp.end());

    if (Utils::StrToU64(data.timestamp, timestamp) != ANALYSIS_OK || !ReadUnsigned(stream, data.bandwidth) ||
        !ReadRate(stream, data.rxPacket) || !ReadRate(stream, data.rxByte) || !ReadUnsigned(stream, data.rxPackets) ||
        !ReadUnsigned(stream, data.rxBytes) || !ReadUnsigned(stream, data.rxErrors) ||
        !ReadUnsigned(stream, data.rxDropped) || !ReadRate(stream, data.txPacket) || !ReadRate(stream, data.txByte) ||
        !ReadUnsigned(stream, data.txPackets) || !ReadUnsigned(stream, data.txBytes) ||
        !ReadUnsigned(stream, data.txErrors) || !ReadUnsigned(stream, data.txDropped))
    {
        return false;
    }

    // Old records can omit the port. An optional type ID follows the port in newer records.
    std::string field;
    if (stream >> field && Utils::StrToU16(data.funcId, field) != ANALYSIS_OK)
    {
        return false;
    }
    stream >> field;
    return !(stream >> field) && stream.eof();
}
}  // namespace

int SysIoParseItem(uint8_t *binaryData, uint32_t binaryDataSize, uint8_t *halData, uint16_t)
{
    if (binaryData == nullptr || halData == nullptr)
    {
        return ANALYSIS_ERROR;
    }
    const std::string line(Utils::ReinterpretConvert<const char *>(binaryData), binaryDataSize);
    HalSysIoData data;
    if (!ParseLine(line, data))
    {
        return ANALYSIS_ERROR;
    }
    *Utils::ReinterpretConvert<HalSysIoData *>(halData) = data;
    return ANALYSIS_OK;
}

REGISTER_PARSER_ITEM(SYS_IO_PARSER, SYS_IO_ITEM_TYPE, SysIoParseItem);
}  // namespace Domain
}  // namespace Analysis
