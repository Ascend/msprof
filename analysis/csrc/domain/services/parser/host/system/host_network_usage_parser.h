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

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "analysis/csrc/domain/entities/viewer_data/system/include/host_system_profile_data.h"
#include "analysis/csrc/domain/services/parser/host/base_parser.h"

namespace Analysis
{
namespace Domain
{
namespace Host
{
namespace System
{
// Parses host_network.data: a "time <ns>" line starts a sample and the lines below it hold the
// cumulative rx/tx counters of each NIC. Usage and throughput come from the delta of two samples.
class HostNetworkUsageParser final : public BaseParser<HostNetworkUsageParser>
{
   public:
    explicit HostNetworkUsageParser(const std::string &profPath);
    template <typename T>
    std::vector<std::shared_ptr<T>> GetData();

   private:
    struct InterfaceCounter
    {
        uint64_t rxBytes = 0;
        uint64_t txBytes = 0;
    };
    // NIC order follows the line order and usage takes the last iterated NIC as denominator,
    // so keep the entries ordered here (std::map would reorder them by name).
    using CounterMap = std::vector<std::pair<std::string, InterfaceCounter>>;

    int ProduceData() override;
    void ParseCurrentFile();
    void LoadInterfaceSpeeds();
    void UpdateCurrentData(const std::string &line, CounterMap &currData);
    void AppendUsage(double currTimestamp, const CounterMap &currData, double lastTimestamp,
                     const CounterMap &lastData);
    // Returns the counter of a NIC, or nullptr when it is absent. The constness of the map decides
    // the constness of the result, so one definition serves both the read and the write path.
    template <typename Map>
    static auto FindCounter(Map &counters, const std::string &intf) -> decltype(&counters.front().second);

   private:
    std::string profPath_;
    std::vector<std::string> files_;
    std::vector<std::shared_ptr<HostNetworkUsageRaw>> usageData_;
    // netCardName -> NIC speed in Byte/s
    std::map<std::string, double> speeds_;
    std::vector<std::string> filePrefix_ = {"host_network.data.slice"};
};  // class HostNetworkUsageParser
}  // namespace System
}  // namespace Host
}  // namespace Domain
}  // namespace Analysis
#endif  // ANALYSIS_PARSER_HOST_SYSTEM_HOST_NETWORK_USAGE_PARSER_H
