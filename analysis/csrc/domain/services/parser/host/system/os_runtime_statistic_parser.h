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

#ifndef ANALYSIS_PARSER_HOST_SYSTEM_OS_RUNTIME_STATISTIC_PARSER_H
#define ANALYSIS_PARSER_HOST_SYSTEM_OS_RUNTIME_STATISTIC_PARSER_H

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "analysis/csrc/domain/entities/viewer_data/system/include/host_system_profile_data.h"
#include "analysis/csrc/domain/services/parser/host/parser_status.h"
#include "analysis/csrc/domain/services/parser/host/text_base_parser.h"

namespace Analysis
{
namespace Domain
{
namespace Host
{
namespace System
{
// Runtime state of one parse: decoded records plus the per-syscall/pthread offsets carried across slices.
struct HostRuntimeRows
{
    std::vector<std::shared_ptr<HostRuntimeApiRaw>> apiData;
    uint64_t pid = 0;
    // Collection start on the monotonic clock, in ns
    double collectionRawTimeNs = -1.0;
    // syscall and pthread use different units (ms / s), so keep one gap for each
    bool perfGapInited = false;
    double perfGapUs = 0.0;
    bool pthreadGapInited = false;
    double pthreadGapUs = 0.0;
    // Collected duration in seconds; -1 means the end time is unknown
    double collectionDurationSec = -1.0;
};

// Parses host_syscall.data and host_pthreadcall.data, which are perf text records:
// Timestamps are rebased onto the collection start before saving.
class OsRuntimeStatisticParser final : public LineTextParser<HostRuntimeRows>
{
   public:
    explicit OsRuntimeStatisticParser(const std::string &profPath);
    // Decodes the discovered slices in order; every call starts from empty records and offsets.
    template <typename T>
    std::vector<std::shared_ptr<T>> ParseData();

   private:
    ParserStatus ParseLine(const std::string &line, size_t lineNo, HostRuntimeRows &output) override;
    void UpdateGapTime(double startTimeUs, bool isPthread);
    void AppendRecord(const std::string &comm, uint64_t tid, const std::string &apiName, double startTimeNs,
                      double durationNs, double endTimeNs, double transStartNs, double transEndNs);
    void ParseSyscallLine(const std::string &line);
    void ParsePthreadLine(const std::string &line);

   private:
    std::string profPath_;
    HostRuntimeRows *rows_ = nullptr;
};  // class OsRuntimeStatisticParser
}  // namespace System
}  // namespace Host
}  // namespace Domain
}  // namespace Analysis
#endif  // ANALYSIS_PARSER_HOST_SYSTEM_OS_RUNTIME_STATISTIC_PARSER_H
