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

#include "analysis/csrc/application/summary/host_network_usage_assembler.h"

#include <algorithm>
#include <cmath>
#include <map>

#include "analysis/csrc/domain/entities/viewer_data/system/include/host_usage_data.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/utils/file.h"

namespace Analysis
{
namespace Application
{
using namespace Analysis::Utils;
using namespace Analysis::Domain;
using namespace Analysis::Domain::Environment;
namespace
{
const double RECOMMEND_PERCENTILE = 0.98;
const double RATIO_FOR_BEST_PERFORMANCE = 0.8;

double RecommendPercentile(const std::vector<double> &sortedData)
{
    if (sortedData.empty())
    {
        return 0.0;
    }
    const double rank = static_cast<double>(sortedData.size() - 1) * RECOMMEND_PERCENTILE;
    const size_t index = static_cast<size_t>(std::ceil(rank));
    return sortedData[std::min(index, sortedData.size() - 1)];
}
}  // namespace

HostNetworkUsageAssembler::HostNetworkUsageAssembler(const std::string &name, const std::string &profPath)
    : SummaryAssembler(name, profPath)
{
    headers_ = {"Device_id", "Netcard Speed(KB/s)", "Peak Used Speed(KB/s)", "Recommend Speed(KB/s)"};
}

double HostNetworkUsageAssembler::GetNetCardTotalSpeed()
{
    // NIC speeds come from the shared context in Mbits/s and are reported in KB/s
    std::map<std::string, double> speeds;
    if (!Context::GetInstance().GetNetCardSpeeds(speeds, Analysis::Common::HOST_ID, profPath_))
    {
        return 0.0;
    }
    double totalMbps = 0.0;
    for (const auto &item : speeds)
    {
        totalMbps += item.second;
    }
    return totalMbps * Analysis::Common::MBPS_TO_BYTES / Analysis::Common::BYTE_SIZE;
}

uint8_t HostNetworkUsageAssembler::AssembleData()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    auto networkData = dataInventory.GetPtr<std::vector<NetWorkUsageData>>(Analysis::Common::HOST_ID);
    if (networkData == nullptr || networkData->empty())
    {
        WARN("Host network usage data not exist.");
        return DATA_NOT_EXIST;
    }
    std::vector<double> speeds;
    if (!Reserve(speeds, networkData->size()))
    {
        return ASSEMBLE_FAILED;
    }
    for (const auto &item : *networkData)
    {
        speeds.emplace_back(item.speed);
    }
    std::sort(speeds.begin(), speeds.end());
    const double peakSpeed = speeds.back();
    std::vector<double> positiveSpeeds;
    for (const auto &speed : speeds)
    {
        if (speed > 0)
        {
            positiveSpeeds.emplace_back(speed);
        }
    }
    const double recommendSpeed = RecommendPercentile(positiveSpeeds) / RATIO_FOR_BEST_PERFORMANCE;
    res_.emplace_back(std::vector<std::string>{"host", DoubleToStr(GetNetCardTotalSpeed()), DoubleToStr(peakSpeed),
                                               DoubleToStr(recommendSpeed)});
    WriteToFile(File::PathJoin({profPath_, Analysis::Common::OUTPUT_PATH, HOST_NETWORK_USAGE_NAME}), {});
    return ASSEMBLE_SUCCESS;
}
}  // namespace Application
}  // namespace Analysis
