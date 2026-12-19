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

#include "analysis/csrc/domain/services/parser/host/system/host_cpu_freq_parser.h"

#include <algorithm>
#include <sstream>
#include <vector>

#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
namespace
{
const std::string HOST_CPU_FREQ_PREFIX = "host_cpu_freq.data.slice_";

bool CompareSliceId(const std::string& lhs, const std::string& rhs)
{
    auto lhsBase = Utils::File::BaseName(lhs);
    auto rhsBase = Utils::File::BaseName(rhs);
    auto lhsPos = lhsBase.find_last_of('_');
    auto rhsPos = rhsBase.find_last_of('_');
    if (lhsPos == std::string::npos || rhsPos == std::string::npos)
    {
        return lhs < rhs;
    }
    uint32_t lhsId = 0;
    uint32_t rhsId = 0;
    if (Utils::StrToU32(lhsId, lhsBase.substr(lhsPos + 1)) != ANALYSIS_OK ||
        Utils::StrToU32(rhsId, rhsBase.substr(rhsPos + 1)) != ANALYSIS_OK)
    {
        return lhs < rhs;
    }
    return lhsId < rhsId;
}

}  // namespace

HostCpuFreqParser::HostCpuFreqParser(const std::string& hostPath)
    : LineTextParser("HostCpuFreqParser", Utils::File::PathJoin({hostPath, "data"}), {HOST_CPU_FREQ_PREFIX},
                     {"done", "complete"},
                     [](std::vector<std::string>& files) { std::sort(files.begin(), files.end(), CompareSliceId); })
{
}

HostCpuFreqRows HostCpuFreqParser::ParseData()
{
    status_ = ParserStatus::ERROR;
    currentTimestamp_ = 0;
    hasTimestamp_ = false;
    HostCpuFreqRows rows;
    status_ = Run(rows);
    if (status_ == ParserStatus::ERROR)
    {
        return {};
    }
    return rows;
}

ParserStatus HostCpuFreqParser::ParseLine(const std::string& line, size_t lineNo, HostCpuFreqRows& output)
{
    std::istringstream ss(line);
    std::string token;
    if (!(ss >> token))
    {
        return ParserStatus::SUCCESS;
    }
    if (token == "time")
    {
        std::string timestampStr;
        if (ss >> timestampStr && Utils::StrToU64(currentTimestamp_, timestampStr) == ANALYSIS_OK)
        {
            hasTimestamp_ = true;
        }
        return ParserStatus::SUCCESS;
    }
    if (!hasTimestamp_)
    {
        return ParserStatus::SUCCESS;
    }
    double freq = 0;
    if (!(ss >> freq))
    {
        return ParserStatus::SUCCESS;
    }
    output.emplace_back(currentTimestamp_, token, freq);
    return ParserStatus::SUCCESS;
}
}  // namespace Domain
}  // namespace Analysis
