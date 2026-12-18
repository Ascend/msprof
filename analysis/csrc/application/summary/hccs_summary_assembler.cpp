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

#include "analysis/csrc/application/summary/hccs_summary_assembler.h"

#include <algorithm>
#include <limits>
#include <string>
#include <vector>

#include "analysis/csrc/domain/entities/viewer_data/system/include/hccs_data.h"
#include "analysis/csrc/infrastructure/utils/file.h"

namespace Analysis
{
namespace Application
{
namespace
{
struct ThroughputStatistics
{
    double min = std::numeric_limits<double>::max();
    double max = std::numeric_limits<double>::lowest();
    double sum = 0;

    void Add(double value)
    {
        min = std::min(min, value);
        max = std::max(max, value);
        sum += value;
    }
};
}  // namespace

HccsSummaryAssembler::HccsSummaryAssembler(const std::string &name, const std::string &profPath)
    : SummaryAssembler(name, profPath)
{
    headers_ = {"Device_id", "Mode", "Max", "Min", "Average"};
}

uint8_t HccsSummaryAssembler::AssembleData()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    const auto data = dataInventory.GetPtr<std::vector<Domain::HccsData>>();
    if (data == nullptr || data->empty())
    {
        return DATA_NOT_EXIST;
    }
    res_.clear();
    // Each device directory contributes one contiguous group of samples.
    auto first = data->cbegin();
    while (first != data->cend())
    {
        const auto deviceId = std::to_string(first->deviceId);
        const auto id = first->deviceId;
        ThroughputStatistics tx;
        ThroughputStatistics rx;
        size_t count = 0;
        do
        {
            tx.Add(first->txThroughput);
            rx.Add(first->rxThroughput);
            ++count;
            ++first;
        } while (first != data->cend() && first->deviceId == id);
        const auto append = [this, &deviceId, count](const char *mode, const ThroughputStatistics &stats)
        {
            res_.push_back({deviceId, mode, FormatFloatForCsv(Utils::RoundToDecimalPlaces(stats.max)),
                            FormatFloatForCsv(Utils::RoundToDecimalPlaces(stats.min)),
                            FormatFloatForCsv(Utils::RoundToDecimalPlaces(stats.sum / count))});
        };
        append("Tx (MB/s)", tx);
        append("Rx (MB/s)", rx);
    }
    WriteToFile(Utils::File::PathJoin({profPath_, Common::OUTPUT_PATH, HCCS_SUMMARY_NAME}), {});
    return ASSEMBLE_SUCCESS;
}
}  // namespace Application
}  // namespace Analysis
