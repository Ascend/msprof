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

#include "analysis/csrc/application/summary/os_runtime_statistic_assembler.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

#include "analysis/csrc/domain/entities/viewer_data/system/include/host_usage_data.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/utils/file.h"

namespace Analysis
{
namespace Application
{
using namespace Analysis::Utils;
using namespace Analysis::Domain;
namespace
{
struct ApiStatistic
{
    uint64_t pid = 0;
    uint64_t count = 0;
    double sumDurationNs = 0.0;
    double maxDurationNs = 0.0;
    double minDurationNs = 0.0;
};

bool CompareByDuration(const std::pair<std::pair<std::string, uint64_t>, ApiStatistic> &left,
                       const std::pair<std::pair<std::string, uint64_t>, ApiStatistic> &right)
{
    return left.second.sumDurationNs > right.second.sumDurationNs;
}
}  // namespace

OsRuntimeStatisticAssembler::OsRuntimeStatisticAssembler(const std::string &name, const std::string &profPath)
    : SummaryAssembler(name, profPath)
{
    headers_ = {"Device_id", "Process ID", "Thread ID", "Name",    "Time(%)",
                "Time(us)",  "Count",      "Avg(us)",   "Max(us)", "Min(us)"};
}

uint8_t OsRuntimeStatisticAssembler::AssembleData()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    auto apiData = dataInventory.GetPtr<std::vector<OSRuntimeApiData>>(Analysis::Common::HOST_ID);
    if (apiData == nullptr || apiData->empty())
    {
        WARN("OS runtime api data not exist.");
        return DATA_NOT_EXIST;
    }
    std::map<std::pair<std::string, uint64_t>, ApiStatistic> statistic;
    double totalDurationNs = 0.0;
    for (const auto &item : *apiData)
    {
        const double durationNs = static_cast<double>(item.endTime) - static_cast<double>(item.timestamp);
        if (durationNs < 0)
        {
            WARN("Skip invalid os runtime api data: %, end time is earlier than start time.", item.name);
            continue;
        }
        auto &entry = statistic[{item.name, item.tid}];
        entry.pid = item.pid;
        ++entry.count;
        entry.sumDurationNs += durationNs;
        entry.maxDurationNs = entry.count == 1 ? durationNs : std::max(entry.maxDurationNs, durationNs);
        entry.minDurationNs = entry.count == 1 ? durationNs : std::min(entry.minDurationNs, durationNs);
        totalDurationNs += durationNs;
    }
    if (statistic.empty())
    {
        WARN("No valid os runtime api data to export.");
        return DATA_NOT_EXIST;
    }
    std::vector<std::pair<std::pair<std::string, uint64_t>, ApiStatistic>> ordered(statistic.begin(), statistic.end());
    std::stable_sort(ordered.begin(), ordered.end(), CompareByDuration);
    if (!Reserve(res_, ordered.size()))
    {
        return ASSEMBLE_FAILED;
    }
    for (const auto &item : ordered)
    {
        const auto &key = item.first;
        const auto &value = item.second;
        const double averageNs = value.count == 0 ? 0.0 : value.sumDurationNs / static_cast<double>(value.count);
        const double percentage = totalDurationNs == 0 ? 0.0 : value.sumDurationNs / totalDurationNs;
        res_.emplace_back(std::vector<std::string>{
            Analysis::Common::HOST,
            std::to_string(value.pid),
            std::to_string(key.second),
            key.first,
            DoubleToStr(percentage, ACCURACY_SIX),
            DoubleToStr(value.sumDurationNs / Analysis::Common::NS_TO_US),
            std::to_string(value.count),
            DoubleToStr(averageNs / Analysis::Common::NS_TO_US),
            DoubleToStr(value.maxDurationNs / Analysis::Common::NS_TO_US),
            DoubleToStr(value.minDurationNs / Analysis::Common::NS_TO_US),
        });
    }
    WriteToFile(File::PathJoin({profPath_, Analysis::Common::OUTPUT_PATH, OS_RUNTIME_STATISTIC_NAME}), {});
    return ASSEMBLE_SUCCESS;
}
}  // namespace Application
}  // namespace Analysis
