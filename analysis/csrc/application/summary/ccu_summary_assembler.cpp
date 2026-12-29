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

#include "analysis/csrc/application/summary/ccu_summary_assembler.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/ccu_summary_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/ccu_channel_v62_data.h"
#include "analysis/csrc/infrastructure/utils/common_constant.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "analysis/csrc/infrastructure/utils/utils.h"
#include "opensource/json/include/nlohmann/detail/conversions/to_chars.hpp"

namespace Analysis
{
namespace Application
{
using namespace Analysis::Domain;
using namespace Analysis::Utils;

namespace
{
template <typename Row, typename Format>
uint8_t WriteSummary(const std::string &profPath, const std::string &name, const std::vector<std::string> &headers,
                     const std::shared_ptr<const std::vector<Row>> &data, Format format)
{
    if (data == nullptr)
    {
        return DATA_NOT_EXIST;
    }
    if (data->empty())
    {
        ERROR("No % data was generated for summary.", name);
        return ASSEMBLE_FAILED;
    }
    const std::string fileName = File::PathJoin({profPath, Analysis::Common::OUTPUT_PATH, name});
    auto &consumer = DeliverableConsumer::Instance();
    consumer.StartCsv(fileName, headers, {}, "", data->size());
    std::vector<std::vector<std::string>> batch;
    batch.reserve(std::min(CSV_ROW_BATCH, data->size()));
    for (const auto &item : *data)
    {
        batch.emplace_back(format(item));
        if (batch.size() >= CSV_ROW_BATCH)
        {
            consumer.AppendCsv(fileName, batch);
            batch.clear();
        }
    }
    if (!batch.empty())
    {
        consumer.AppendCsv(fileName, batch);
    }
    consumer.FinishCsv(fileName);
    INFO("Prepared % % summary rows for export, profPath is %.", data->size(), name, profPath);
    return ASSEMBLE_SUCCESS;
}

std::string FormatDuration(double value)
{
    // C++11 has no floating-point std::to_chars. Use the same converter as json::dump without building a JSON value.
    char buffer[32];
    const auto end = nlohmann::detail::to_chars(buffer, buffer + sizeof(buffer), value);
    return FormatHighPrecisionForCsv(std::string(buffer, end));
}

std::vector<std::string> FormatMission(const CCUMissionSummaryData &item)
{
    const auto &ranks = item.notifyRankIds.empty() ? Common::NA : item.notifyRankIds;
    // Python 将时长按浮点数原始精度输出，不按时间戳的三位小数截断。
    return {std::to_string(item.deviceId),
            std::to_string(item.streamId),
            std::to_string(item.taskId),
            std::to_string(item.lpInstrId),
            DivideByPowersOfTenWithPrecision(item.timestamp, true),
            FormatDuration(item.durationUs),
            std::to_string(item.notifyInstrId),
            ranks.find(',') == std::string::npos ? ranks : AddQuotation(ranks),
            FormatDuration(item.notifyDurationUs)};
}

std::vector<std::string> FormatChannelV62(const CCUChannelV62SummaryData &item)
{
    return {std::to_string(item.deviceId), std::to_string(item.channelId),
            std::to_string(item.dieId),    DivideByPowersOfTenWithPrecision(item.timestamp, true),
            std::to_string(item.avgDelay), std::to_string(item.maxDelay)};
}
}  // namespace

uint8_t CCUMissionSummaryAssembler::AssembleData()
{
    const auto data = Infra::DataInventory::GetInstance().GetPtr<std::vector<CCUMissionSummaryData>>();
    if (data && std::any_of(data->begin(), data->end(), [](const CCUMissionSummaryData &row)
                            { return !std::isfinite(row.durationUs) || !std::isfinite(row.notifyDurationUs); }))
    {
        ERROR("Cannot export a non-finite CCU mission duration.");
        return ASSEMBLE_FAILED;
    }
    headers_ = {"Device_id",
                "Stream ID",
                "Task Id",
                "Instruction ID",
                "Instruction Start Time(us)",
                "Instruction Duration(us)",
                "Notify Instruction ID",
                "Notify Rank ID",
                "Notify Duration(us)"};
    return WriteSummary(profPath_, CCU_MISSION_SUMMARY_NAME, headers_, data, FormatMission);
}

std::string CCUChannelSummaryAssembler::FormatBandwidth(double value)
{
    return value == 0 ? "0" : FormatFloatForCsv(value);
}

uint8_t CCUChannelSummaryAssembler::AssembleData()
{
    auto &inventory = Infra::DataInventory::GetInstance();
    const auto channels = inventory.GetPtr<std::vector<CCUChannelSummaryData>>();
    if (channels)
    {
        headers_ = {"Device_id",           "Channel Id",          "Timestamp(us)",
                    "Max Bandwidth(MB/s)", "Min Bandwidth(MB/s)", "Avg Bandwidth(MB/s)"};
        const auto format = [](const CCUChannelSummaryData &item)
        {
            return std::vector<std::string>{std::to_string(item.deviceId),
                                            std::to_string(item.channelId),
                                            DivideByPowersOfTenWithPrecision(item.timestamp, true),
                                            FormatBandwidth(item.maxBandwidth),
                                            FormatBandwidth(item.minBandwidth),
                                            FormatBandwidth(item.avgBandwidth)};
        };
        return WriteSummary(profPath_, CCU_CHANNEL_SUMMARY_NAME, headers_, channels, format);
    }
    const auto channelsV62 = inventory.GetPtr<std::vector<CCUChannelV62SummaryData>>();
    headers_ = {"Device_id", "Channel Id", "Die Id", "Timestamp(us)", "Avg Delay", "Max Delay"};
    return WriteSummary(profPath_, CCU_CHANNEL_SUMMARY_NAME, headers_, channelsV62, FormatChannelV62);
}
}  // namespace Application
}  // namespace Analysis
