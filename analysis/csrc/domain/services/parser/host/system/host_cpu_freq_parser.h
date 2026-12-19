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

#ifndef ANALYSIS_DOMAIN_HOST_CPU_FREQ_PARSER_H
#define ANALYSIS_DOMAIN_HOST_CPU_FREQ_PARSER_H

#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

#include "analysis/csrc/domain/services/parser/host/parser_status.h"
#include "analysis/csrc/domain/services/parser/host/text_base_parser.h"

namespace Analysis
{
namespace Domain
{
using HostCpuFreqRows = std::vector<std::tuple<uint64_t, std::string, double>>;

// Decodes the host_cpu_freq.data.slice_* text files; the caller owns the parsed rows and their persistence.
class HostCpuFreqParser final : public LineTextParser<HostCpuFreqRows>
{
   public:
    explicit HostCpuFreqParser(const std::string& hostPath);
    HostCpuFreqRows ParseData();

   protected:
    ParserStatus ParseLine(const std::string& line, size_t lineNo, HostCpuFreqRows& output) override;

   private:
    // Timestamp of the current slice, carried over to the next slice when it has no "time" line
    uint64_t currentTimestamp_ = 0;
    bool hasTimestamp_ = false;
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_HOST_CPU_FREQ_PARSER_H
