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

#include "analysis/csrc/application/summary/msprof_tx_summary_assembler.h"

#include <algorithm>
#include <unordered_map>
#include <vector>

#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/ascend_task_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/msprof_tx_host_data.h"
#include "analysis/csrc/infrastructure/utils/file.h"

namespace Analysis
{
namespace Application
{
namespace
{
using Domain::MsprofTxDeviceData;
using Domain::MsprofTxHostData;
using DeviceIndex = std::unordered_map<uint64_t, std::vector<const MsprofTxDeviceData *>>;

DeviceIndex IndexDevices(const std::vector<MsprofTxDeviceData> &devices)
{
    DeviceIndex index;
    for (const auto &device : devices)
    {
        index[device.connectionId].push_back(&device);
    }
    // Python merges device directories in name order, keeping each directory's original record order.
    for (auto &entry : index)
    {
        auto &matches = entry.second;
        if (matches.size() > 1)
        {
            std::stable_sort(matches.begin(), matches.end(),
                             [](const MsprofTxDeviceData *lhs, const MsprofTxDeviceData *rhs)
                             { return std::to_string(lhs->deviceId) < std::to_string(rhs->deviceId); });
        }
    }
    return index;
}

std::string FormatText(const std::string &text)
{
    if (text.find_first_of(",\"\r\n") == std::string::npos)
    {
        return text;
    }
    std::string escaped;
    for (char ch : text)
    {
        if (ch == '"')
        {
            escaped += '"';
        }
        escaped += ch;
    }
    return Utils::AddQuotation(escaped);
}

std::vector<std::string> MakeRow(const MsprofTxHostData &host, const MsprofTxDeviceData *device)
{
    const bool extended = host.connectionId != DEFAULT_CONNECTION_ID_MSTX;
    const auto event = std::find_if(MSTX_EVENT_TYPE_TABLE.begin(), MSTX_EVENT_TYPE_TABLE.end(),
                                    [&host](const std::pair<const std::string, uint16_t> &item)
                                    { return item.second == host.eventType; });
    return {device ? std::to_string(device->deviceId) : Common::HOST,
            std::to_string(host.pid),
            std::to_string(host.tid),
            extended ? Common::NA : std::to_string(host.category),
            event == MSTX_EVENT_TYPE_TABLE.end() ? "" : event->first,
            extended ? Common::NA : std::to_string(host.payloadType),
            extended ? Common::NA : std::to_string(host.payloadValue),
            Utils::DivideByPowersOfTenWithPrecision(host.timestamp, true),
            Utils::DivideByPowersOfTenWithPrecision(host.end, true),
            extended ? Common::NA : std::to_string(host.messageType),
            FormatText(host.message),
            extended ? FormatText(host.domain) : Common::NA,
            device ? Utils::DivideByPowersOfTenWithPrecision(device->timestamp, true) : Common::NA,
            device ? Utils::DivideByPowersOfTenWithPrecision(
                         device->timestamp + static_cast<uint64_t>(device->duration), true)
                   : Common::NA};
}
}  // namespace

MsprofTxSummaryAssembler::MsprofTxSummaryAssembler(const std::string &name, const std::string &profPath)
    : SummaryAssembler(name, profPath)
{
    headers_ = {"Device_id",
                "pid",
                "tid",
                "category",
                "event_type",
                "payload_type",
                "payload_value",
                "Start_time(us)",
                "End_time(us)",
                "message_type",
                "message",
                "domain",
                "Device Start_time(us)",
                "Device End_time(us)"};
}

uint8_t MsprofTxSummaryAssembler::AssembleData()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    const auto hosts = dataInventory.GetPtr<std::vector<MsprofTxHostData>>(Analysis::Common::HOST_ID);
    if (!hosts || hosts->empty())
    {
        return DATA_NOT_EXIST;
    }
    const auto devices = dataInventory.GetPtr<std::vector<MsprofTxDeviceData>>();
    const auto index = devices ? IndexDevices(*devices) : DeviceIndex{};
    // Timeline also consumes the host vector. Order only the references used by this report.
    std::vector<const MsprofTxHostData *> ordered;
    ordered.reserve(hosts->size());
    for (const auto &host : *hosts)
    {
        ordered.push_back(&host);
    }
    std::stable_sort(ordered.begin(), ordered.end(), [](const MsprofTxHostData *lhs, const MsprofTxHostData *rhs)
                     { return lhs->timestamp < rhs->timestamp; });

    const auto fileName = Utils::File::PathJoin({profPath_, Common::OUTPUT_PATH, MSPROF_TX_SUMMARY_NAME});
    auto &consumer = DeliverableConsumer::Instance();
    consumer.StartCsv(fileName, headers_, {}, "", hosts->size());
    std::vector<std::vector<std::string>> batch;
    batch.reserve(std::min(CSV_ROW_BATCH, hosts->size()));
    auto append = [&](const MsprofTxHostData &host, const MsprofTxDeviceData *device)
    {
        batch.push_back(MakeRow(host, device));
        if (batch.size() >= CSV_ROW_BATCH)
        {
            consumer.AppendCsv(fileName, batch);
            batch.clear();
        }
    };
    for (const auto *host : ordered)
    {
        const auto it = index.find(host->connectionId);
        if (host->connectionId == DEFAULT_CONNECTION_ID_MSTX || it == index.end())
        {
            append(*host, nullptr);
            continue;
        }
        for (const auto *device : it->second)
        {
            append(*host, device);
        }
    }
    consumer.AppendCsv(fileName, batch);
    consumer.FinishCsv(fileName);
    return ASSEMBLE_SUCCESS;
}
}  // namespace Application
}  // namespace Analysis
