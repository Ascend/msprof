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

#include "analysis/csrc/domain/services/parser/host/system/host_network_usage_parser.h"

#include <algorithm>
#include <sstream>

#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/dfx/log.h"
#include "analysis/csrc/infrastructure/utils/common_constant.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
namespace Host
{
namespace System
{
using namespace Analysis::Utils;
using namespace Analysis::Domain::Environment;
namespace
{
const std::string DATA_DIR = "data";
const std::string ZIP_SUFFIX = ".zip";
const std::string TIME_TAG = "time";
// A NIC stat line has at least 12 columns: name, rx bytes, ..., tx bytes, tx packets, tx errors
const size_t NET_STAT_FIELD_NUM = 12;
const size_t TX_BYTES_INDEX = 9;

}  // namespace

HostNetworkUsageParser::HostNetworkUsageParser(const std::string &profPath)
    : FileTextParser("HostNetworkUsageParser", File::PathJoin({profPath, DATA_DIR}), {"host_network.data.slice"},
                     {"done", "complete", ZIP_SUFFIX},
                     [](std::vector<std::string> &files)
                     {
                         std::sort(files.begin(), files.end(),
                                   [](const std::string &lhs, const std::string &rhs)
                                   {
                                       const auto lhsSlice = File::GetSliceNum(lhs);
                                       const auto rhsSlice = File::GetSliceNum(rhs);
                                       if (lhsSlice != rhsSlice)
                                       {
                                           return lhsSlice < rhsSlice;
                                       }
                                       return File::BaseName(lhs) < File::BaseName(rhs);
                                   });
                     }),
      profPath_(profPath)
{
}

ParserStatus HostNetworkUsageParser::ParseFile(const std::string &path, const std::vector<std::string> &lines,
                                               HostNetworkUsageRecords &output)
{
    auto parseLine = [this, &output](const std::string &line) -> ParserStatus
    {
        std::string current = line;
        if (!current.empty() && current.back() == '\r')
        {
            current.pop_back();
        }
        if (current.compare(0, TIME_TAG.size(), TIME_TAG) == 0)
        {
            // New sample: settle the previous interval, then shift the current one to previous
            if (hasLastTimestamp_)
            {
                AppendUsage(currTimestamp_, currData_, lastTimestamp_, lastData_, output);
            }
            lastData_ = currData_;
            lastTimestamp_ = currTimestamp_;
            hasLastTimestamp_ = hasCurrTimestamp_;
            currData_.clear();
            std::istringstream stream(current);
            std::string tag;
            std::string timestamp;
            double value = 0.0;
            // Keep the previous timestamp when this line has no valid value
            if (static_cast<bool>(stream >> tag >> timestamp) && StrToDouble(value, timestamp) == ANALYSIS_OK)
            {
                currTimestamp_ = value / Analysis::Common::NANO_SECOND;
                hasCurrTimestamp_ = true;
            }
            return ParserStatus::SUCCESS;
        }
        UpdateCurrentData(current, currData_);
        return ParserStatus::SUCCESS;
    };
    for (size_t index = 0; index < lines.size(); ++index)
    {
        const auto lineResult = parseLine(lines[index]);
        if (lineResult != ParserStatus::SUCCESS)
        {
            return lineResult;
        }
    }
    return ParserStatus::SUCCESS;
}

template <>
std::vector<std::shared_ptr<HostNetworkUsageRaw>> HostNetworkUsageParser::ParseData()
{
    status_ = ParserStatus::ERROR;
    HostNetworkUsageRecords records;
    LoadInterfaceSpeeds();
    if (Run(records) == ParserStatus::ERROR)
    {
        ERROR("Host network usage parser parse data failed.");
        return {};
    }
    // Each call owns its result set; an empty slice must not hide the records of a later one.
    status_ = records.empty() ? ParserStatus::NOT_EXIST : ParserStatus::SUCCESS;
    INFO("Host network usage parser parsed % records.", records.size());
    return records;
}

void HostNetworkUsageParser::LoadInterfaceSpeeds()
{
    std::map<std::string, double> speeds;
    if (!Context::GetInstance().GetNetCardSpeeds(speeds, Analysis::Common::HOST_ID, File::ParentPath(profPath_)))
    {
        WARN("Host network usage parser got no netcard speed, usage is unavailable.");
        return;
    }
    for (const auto &item : speeds)
    {
        speeds_[item.first] = item.second * Analysis::Common::MBPS_TO_BYTES;
    }
}

void HostNetworkUsageParser::BeginFile(const std::string &path)
{
    // Slices are independent: no delta is computed across two files.
    hasCurrTimestamp_ = false;
    hasLastTimestamp_ = false;
    currTimestamp_ = 0.0;
    lastTimestamp_ = 0.0;
    currData_.clear();
    lastData_.clear();
}

ParserStatus HostNetworkUsageParser::EndFile(const std::string &path, size_t lineCount, HostNetworkUsageRecords &output)
{
    // Flush the sample block that is still pending when the file ends
    if (!currData_.empty())
    {
        AppendUsage(currTimestamp_, currData_, lastTimestamp_, lastData_, output);
        currData_.clear();
    }
    return ParserStatus::SUCCESS;
}

void HostNetworkUsageParser::UpdateCurrentData(const std::string &line, CounterMap &currData)
{
    std::istringstream stream(line);
    std::vector<std::string> fields;
    std::string field;
    while (stream >> field)
    {
        fields.emplace_back(field);
    }
    if (fields.size() < NET_STAT_FIELD_NUM)
    {
        return;
    }
    // Drop the trailing colon so the name matches netCardName in info.json
    std::string intf = fields.front();
    if (intf.size() > 1 && intf.back() == ':')
    {
        intf.pop_back();
    }
    if (speeds_.find(intf) == speeds_.end())
    {
        return;
    }
    InterfaceCounter counter;
    if (StrToU64(counter.rxBytes, fields[1]) != ANALYSIS_OK)
    {
        return;
    }
    if (StrToU64(counter.txBytes, fields[TX_BYTES_INDEX]) != ANALYSIS_OK)
    {
        return;
    }
    // A repeated NIC only refreshes its counters and keeps the first position
    auto *existing = FindCounter(currData, intf);
    if (existing != nullptr)
    {
        *existing = counter;
        return;
    }
    currData.emplace_back(intf, counter);
}

void HostNetworkUsageParser::AppendUsage(double currTimestamp, const CounterMap &currData, double lastTimestamp,
                                         const CounterMap &lastData, HostNetworkUsageRecords &output)
{
    double totalBytes = 0;
    double totalSpeed = 0;
    size_t intfNum = 0;
    for (const auto &item : currData)
    {
        const auto last = FindCounter(lastData, item.first);
        if (last == nullptr)
        {
            continue;
        }
        const auto speedItem = speeds_.find(item.first);
        // A NIC without a usable speed cannot contribute to a usage ratio; python skips it as well, so its
        // bytes must not enter the numerator either.
        if (speedItem == speeds_.end() || speedItem->second <= 0)
        {
            continue;
        }
        const auto rxDelta = static_cast<int64_t>(item.second.rxBytes) - static_cast<int64_t>(last->rxBytes);
        const auto txDelta = static_cast<int64_t>(item.second.txBytes) - static_cast<int64_t>(last->txBytes);
        // A negative delta means the counters were reset, so skip this NIC for the interval
        if (rxDelta < 0 || txDelta < 0)
        {
            continue;
        }
        totalBytes += static_cast<double>(rxDelta + txDelta);
        totalSpeed += speedItem->second;
        ++intfNum;
    }
    if (intfNum == 0 || totalSpeed <= 0)
    {
        return;
    }
    const double duration = currTimestamp - lastTimestamp;
    // python computes this with decimal.Decimal (28 digits) and converts to float once, so divide in
    // long double to keep a single rounding step instead of two chained double divisions.
    const long double totalWidth = static_cast<long double>(intfNum) * static_cast<long double>(duration);
    const double speed = duration == 0 ? 0 : static_cast<double>(static_cast<long double>(totalBytes) / totalWidth);
    const double usage = RoundToDecimalPlaces(
        speed * static_cast<double>(intfNum) * static_cast<double>(Analysis::Common::PERCENTAGE) / totalSpeed,
        ACCURACY_SIX);
    std::shared_ptr<HostNetworkUsageRaw> record;
    MAKE_SHARED0_RETURN_VOID(record, HostNetworkUsageRaw);
    record->startTime = lastTimestamp * Analysis::Common::NANO_SECOND;
    record->endTime = currTimestamp * Analysis::Common::NANO_SECOND;
    record->usage = usage;
    record->speed = speed * static_cast<double>(intfNum) / Analysis::Common::BYTE_SIZE;
    output.emplace_back(record);
}

template <typename Map>
auto HostNetworkUsageParser::FindCounter(Map &counters, const std::string &intf) -> decltype(&counters.front().second)
{
    for (auto &item : counters)
    {
        if (item.first == intf)
        {
            return &item.second;
        }
    }
    return nullptr;
}
}  // namespace System
}  // namespace Host
}  // namespace Domain
}  // namespace Analysis
