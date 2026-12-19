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

#ifndef ANALYSIS_PARSER_HOST_SYSTEM_HOST_NETWORK_USAGE_PARSER_H
#define ANALYSIS_PARSER_HOST_SYSTEM_HOST_NETWORK_USAGE_PARSER_H

#include <cstddef>
#include <cstdint>
#include <map>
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
using HostNetworkUsageRecords = std::vector<std::shared_ptr<HostNetworkUsageRaw>>;

// Parses host_network.data: a "time <ns>" line starts a sample and the lines below it hold the
// cumulative rx/tx counters of each NIC. Usage and throughput come from the delta of two samples.
class HostNetworkUsageParser final : public FileTextParser<HostNetworkUsageRecords>
{
   public:
    explicit HostNetworkUsageParser(const std::string &profPath);
    template <typename T>
    std::vector<std::shared_ptr<T>> ParseData();

   protected:
    void BeginFile(const std::string &path) override;
    ParserStatus ParseFile(const std::string &path, const std::vector<std::string> &lines,
                           HostNetworkUsageRecords &output) override;
    ParserStatus EndFile(const std::string &path, size_t lineCount, HostNetworkUsageRecords &output) override;

   private:
    struct InterfaceCounter
    {
        uint64_t rxBytes = 0;
        uint64_t txBytes = 0;
    };
    using CounterMap = std::vector<std::pair<std::string, InterfaceCounter>>;

    void LoadInterfaceSpeeds();
    void UpdateCurrentData(const std::string &line, CounterMap &currData);
    void AppendUsage(double currTimestamp, const CounterMap &currData, double lastTimestamp, const CounterMap &lastData,
                     HostNetworkUsageRecords &output);
    // Returns the counter of a NIC, or nullptr when it is absent. The constness of the map decides
    // the constness of the result, so one definition serves both the read and the write path.
    template <typename Map>
    static auto FindCounter(Map &counters, const std::string &intf) -> decltype(&counters.front().second);

   private:
    std::string profPath_;
    // netCardName -> NIC speed in Byte/s
    std::map<std::string, double> speeds_;
    // Current sample and the previous one; sample times stay in seconds for the delta math
    bool hasCurrTimestamp_ = false;
    bool hasLastTimestamp_ = false;
    double currTimestamp_ = 0.0;
    double lastTimestamp_ = 0.0;
    CounterMap currData_;
    CounterMap lastData_;
};  // class HostNetworkUsageParser

template <>
std::vector<std::shared_ptr<HostNetworkUsageRaw>> HostNetworkUsageParser::ParseData();
}  // namespace System
}  // namespace Host
}  // namespace Domain
}  // namespace Analysis
#endif  // ANALYSIS_PARSER_HOST_SYSTEM_HOST_NETWORK_USAGE_PARSER_H
