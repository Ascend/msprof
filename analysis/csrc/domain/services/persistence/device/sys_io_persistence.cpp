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

#include "analysis/csrc/domain/services/persistence/device/sys_io_persistence.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_sys_io.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/sys_io_data.h"
#include "analysis/csrc/domain/services/device_context/device_context.h"
#include "analysis/csrc/domain/services/persistence/device/persistence_utils.h"
#include "analysis/csrc/infrastructure/db/include/database.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/utils/common_constant.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

using namespace Analysis::Common;

namespace Analysis
{
namespace Domain
{
namespace
{
using OriginalRow = std::tuple<uint32_t, int32_t, uint64_t, uint32_t, double, double, uint64_t, uint64_t, uint64_t,
                               uint64_t, double, double, uint64_t, uint64_t, uint64_t, uint64_t, uint32_t>;
using ReportRow =
    std::tuple<uint32_t, double, double, double, double, double, double, double, double, double, double, uint32_t>;
using ReceiveRow =
    std::tuple<uint32_t, uint64_t, double, double, double, double, double, double, double, double, uint32_t>;
const double SYS_IO_BITS_PER_BYTE = 8.0;

struct SampleCounters
{
    uint64_t packets;
    uint64_t bytes;
    uint64_t errors;
    uint64_t dropped;
};

SampleCounters Rx(const HalSysIoData &row) { return {row.rxPackets, row.rxBytes, row.rxErrors, row.rxDropped}; }

SampleCounters Tx(const HalSysIoData &row) { return {row.txPackets, row.txBytes, row.txErrors, row.txDropped}; }

double Ratio(long double numerator, long double denominator, double missing = 0.0)
{
    return denominator > 0 ? static_cast<double>(numerator / denominator) : missing;
}

uint64_t CapacityBytesPerSecond(uint32_t bandwidth) { return bandwidth * COMM_BYTES_PER_MB; }

struct DirectionTotals
{
    uint64_t durationNs = 0;
    long double packets = 0;
    long double errors = 0;
    long double dropped = 0;
    long double bytes = 0;
    long double capacityBytes = 0;

    void Add(const SampleCounters &first, const SampleCounters &last, uint64_t elapsed, uint64_t capacity)
    {
        if (first.packets > last.packets || first.bytes > last.bytes || first.errors > last.errors ||
            first.dropped > last.dropped)
        {
            return;
        }
        durationNs += elapsed;
        packets += last.packets - first.packets;
        errors += last.errors - first.errors;
        dropped += last.dropped - first.dropped;
        if (capacity != 0)
        {
            bytes += last.bytes - first.bytes;
            capacityBytes += static_cast<long double>(capacity) * elapsed / NANO_SECOND;
        }
    }
};

struct DirectionMetrics
{
    double efficiency;
    double packetRate;
    double errorRate;
    double droppedRate;
};

DirectionMetrics Metrics(const DirectionTotals &totals)
{
    const long double seconds = static_cast<long double>(totals.durationNs) / NANO_SECOND;
    return {Ratio(PERCENTAGE * totals.bytes * SYS_IO_BITS_PER_BYTE, totals.capacityBytes, SYS_IO_UNAVAILABLE_METRIC),
            Ratio(totals.packets, seconds, SYS_IO_UNAVAILABLE_METRIC),
            Ratio(PERCENTAGE * totals.errors, totals.packets, SYS_IO_UNAVAILABLE_METRIC),
            Ratio(PERCENTAGE * totals.dropped, totals.packets, SYS_IO_UNAVAILABLE_METRIC)};
}

DirectionMetrics SnapshotMetrics(const SampleCounters &counters, double packetRate, double byteRate, uint64_t capacity)
{
    return {
        Ratio(PERCENTAGE * static_cast<long double>(byteRate) * SYS_IO_BITS_PER_BYTE, capacity,
              SYS_IO_UNAVAILABLE_METRIC),
        packetRate,
        Ratio(PERCENTAGE * static_cast<long double>(counters.errors), counters.packets, SYS_IO_UNAVAILABLE_METRIC),
        Ratio(PERCENTAGE * static_cast<long double>(counters.dropped), counters.packets, SYS_IO_UNAVAILABLE_METRIC)};
}

void BuildReports(const std::vector<HalSysIoData> &samples, std::vector<SysIoReportRow> &reports)
{
    std::vector<const HalSysIoData *> sorted;
    sorted.reserve(samples.size());
    for (const auto &sample : samples)
    {
        sorted.push_back(&sample);
    }
    std::stable_sort(sorted.begin(), sorted.end(), [](const HalSysIoData *lhs, const HalSysIoData *rhs)
                     { return std::tie(lhs->funcId, lhs->timestamp) < std::tie(rhs->funcId, rhs->timestamp); });

    for (size_t begin = 0; begin < sorted.size();)
    {
        DirectionTotals rx;
        DirectionTotals tx;
        size_t end = begin + 1;
        for (; end < sorted.size() && sorted[end]->funcId == sorted[begin]->funcId; ++end)
        {
            const auto &previous = *sorted[end - 1];
            const auto &current = *sorted[end];
            const uint64_t elapsed = current.timestamp - previous.timestamp;
            if (elapsed != 0)
            {
                const uint64_t capacity = CapacityBytesPerSecond(current.bandwidth);
                rx.Add(Rx(previous), Rx(current), elapsed, capacity);
                tx.Add(Tx(previous), Tx(current), elapsed, capacity);
            }
        }

        const auto &last = *sorted[end - 1];
        const uint64_t capacity = CapacityBytesPerSecond(last.bandwidth);
        const bool singleSample = end == begin + 1;
        const auto rxMetrics =
            singleSample ? SnapshotMetrics(Rx(last), last.rxPacket, last.rxByte, capacity) : Metrics(rx);
        const auto txMetrics =
            singleSample ? SnapshotMetrics(Tx(last), last.txPacket, last.txByte, capacity) : Metrics(tx);
        SysIoReportRow report;
        report.duration = static_cast<double>(last.timestamp - sorted[begin]->timestamp);
        report.bandwidth = last.bandwidth;
        report.funcId = last.funcId;
        report.rxBandwidthEfficiency = rxMetrics.efficiency;
        report.rxPacketRate = rxMetrics.packetRate;
        report.rxErrorRate = rxMetrics.errorRate;
        report.rxDroppedRate = rxMetrics.droppedRate;
        report.txBandwidthEfficiency = txMetrics.efficiency;
        report.txPacketRate = txMetrics.packetRate;
        report.txErrorRate = txMetrics.errorRate;
        report.txDroppedRate = txMetrics.droppedRate;
        reports.emplace_back(report);
        begin = end;
    }
}

void BuildReceives(const std::vector<HalSysIoData> &samples, std::vector<SysIoReceiveSendRow> &receives)
{
    for (const auto &sample : samples)
    {
        if (sample.bandwidth == 0)
        {
            continue;
        }
        const auto capacity = CapacityBytesPerSecond(sample.bandwidth);
        SysIoReceiveSendRow row;
        row.timestamp = sample.timestamp;
        row.funcId = sample.funcId;
        row.rxBandwidthEfficiency = Ratio(sample.rxByte * SYS_IO_BITS_PER_BYTE, capacity);
        row.rxPacketRate = sample.rxPacket;
        row.rxErrorRate = Ratio(sample.rxErrors, sample.rxPackets);
        row.rxDroppedRate = Ratio(sample.rxDropped, sample.rxPackets);
        row.txBandwidthEfficiency = Ratio(sample.txByte * SYS_IO_BITS_PER_BYTE, capacity);
        row.txPacketRate = sample.txPacket;
        row.txErrorRate = Ratio(sample.txErrors, sample.txPackets);
        row.txDroppedRate = Ratio(sample.txDropped, sample.txPackets);
        receives.emplace_back(row);
    }
}

bool SaveNicOrRoceData(const std::string &dbPath, const std::string &originalTable, const std::string &reportTable,
                       const std::vector<OriginalRow> &originalRows, const std::vector<ReportRow> &reportRows)
{
    if (originalRows.empty() && !Utils::File::Exist(dbPath))
    {
        return true;
    }
    std::shared_ptr<Infra::DBRunner> runner;
    MAKE_SHARED_RETURN_VALUE(runner, Infra::DBRunner, false, dbPath);
    if (originalRows.empty())
    {
        return true;
    }
    const bool isNic = originalTable == "NicOriginalData";
    DBInfo originalInfo(isNic ? "nic.db" : "roce.db", originalTable);
    if (isNic)
    {
        MAKE_SHARED0_RETURN_VALUE(originalInfo.database, Infra::NicDB, false);
    }
    else
    {
        MAKE_SHARED0_RETURN_VALUE(originalInfo.database, Infra::RoceDB, false);
    }
    originalInfo.dbRunner = runner;
    std::string savePath = dbPath;
    if (!SaveData(originalRows, originalInfo, savePath))
    {
        ERROR("Insert % failed.", originalTable);
        return false;
    }
    if (!reportRows.empty())
    {
        DBInfo reportInfo(originalInfo.dbName, reportTable);
        reportInfo.database = originalInfo.database;
        reportInfo.dbRunner = runner;
        if (!SaveData(reportRows, reportInfo, savePath))
        {
            ERROR("Insert % failed.", reportTable);
            return false;
        }
    }
    return true;
}

bool SaveReceiveSendData(const std::string &dbPath, const std::string &table, const std::vector<ReceiveRow> &rows)
{
    if (rows.empty() && !Utils::File::Exist(dbPath))
    {
        return true;
    }
    std::shared_ptr<Infra::DBRunner> runner;
    MAKE_SHARED_RETURN_VALUE(runner, Infra::DBRunner, false, dbPath);
    if (rows.empty())
    {
        return true;
    }
    const bool isNic = table == "NicReceiveSend";
    DBInfo info(isNic ? "nicreceivesend_table.db" : "rocereceivesend_table.db", table);
    if (isNic)
    {
        MAKE_SHARED0_RETURN_VALUE(info.database, Infra::NicReceiveSendDB, false);
    }
    else
    {
        MAKE_SHARED0_RETURN_VALUE(info.database, Infra::RoceReceiveSendDB, false);
    }
    info.dbRunner = runner;
    std::string savePath = dbPath;
    if (!SaveData(rows, info, savePath))
    {
        ERROR("Save % failed: %.", table, dbPath);
        return false;
    }
    return true;
}

bool PersistRows(const std::string &devicePath, const std::vector<HalSysIoData> &samples, bool isRoce,
                 uint32_t deviceId, SysIoPersistenceData &handoff)
{
    auto &originals = isRoce ? handoff.roceOriginal : handoff.nicOriginal;
    auto &reports = isRoce ? handoff.roceReport : handoff.nicReport;
    auto &receives = isRoce ? handoff.roceReceive : handoff.nicReceive;
    originals = samples;
    BuildReports(originals, reports);
    BuildReceives(originals, receives);

    std::vector<OriginalRow> originalRows;
    originalRows.reserve(originals.size());
    for (const auto &row : originals)
    {
        originalRows.emplace_back(deviceId, 0, row.timestamp, row.bandwidth, row.rxPacket, row.rxByte, row.rxPackets,
                                  row.rxBytes, row.rxErrors, row.rxDropped, row.txPacket, row.txByte, row.txPackets,
                                  row.txBytes, row.txErrors, row.txDropped, row.funcId);
    }
    std::vector<ReportRow> reportRows;
    reportRows.reserve(reports.size());
    for (const auto &row : reports)
    {
        reportRows.emplace_back(deviceId, row.duration, row.bandwidth, row.rxBandwidthEfficiency,
                                row.txBandwidthEfficiency, row.rxPacketRate, row.rxErrorRate, row.rxDroppedRate,
                                row.txPacketRate, row.txErrorRate, row.txDroppedRate, row.funcId);
    }
    std::vector<ReceiveRow> receiveRows;
    receiveRows.reserve(receives.size());
    for (const auto &row : receives)
    {
        receiveRows.emplace_back(deviceId, row.timestamp, row.rxBandwidthEfficiency, row.rxPacketRate, row.rxErrorRate,
                                 row.rxDroppedRate, row.txBandwidthEfficiency, row.txPacketRate, row.txErrorRate,
                                 row.txDroppedRate, row.funcId);
    }

    const auto dbPath = Utils::File::PathJoin({devicePath, SQLITE, isRoce ? "roce.db" : "nic.db"});
    const auto receiveDbPath =
        Utils::File::PathJoin({devicePath, SQLITE, isRoce ? "rocereceivesend_table.db" : "nicreceivesend_table.db"});
    return SaveNicOrRoceData(dbPath, isRoce ? "RoceOriginalData" : "NicOriginalData",
                             isRoce ? "RoceReportData" : "NicReportData", originalRows, reportRows) &&
           SaveReceiveSendData(receiveDbPath, isRoce ? "RoceReceiveSend" : "NicReceiveSend", receiveRows);
}
}  // namespace

uint32_t SysIoPersistence::ProcessEntry(const Infra::Context &context)
{
    const auto *deviceContext = dynamic_cast<const DeviceContext *>(&context);
    if (deviceContext == nullptr)
    {
        ERROR("SysIO persistence requires DeviceContext.");
        return ANALYSIS_ERROR;
    }
    Infra::DataInventory &dataInventory = Infra::DataInventory::GetInstance();
    auto nicData = dataInventory.GetPtr<HalNicData>(context.GetDeviceId());
    auto roceData = dataInventory.GetPtr<HalRoceData>(context.GetDeviceId());
    if (!nicData && !roceData)
    {
        return ANALYSIS_OK;
    }
    std::shared_ptr<SysIoPersistenceData> handoff;
    MAKE_SHARED0_RETURN_VALUE(handoff, SysIoPersistenceData, ANALYSIS_ERROR);
    handoff->nicProcessed = nicData != nullptr;
    handoff->roceProcessed = roceData != nullptr;
    const auto &path = deviceContext->GetDeviceFilePath();
    const auto deviceId = context.GetDeviceId();
    if ((nicData && !PersistRows(path, nicData->rows, false, deviceId, *handoff)) ||
        (roceData && !PersistRows(path, roceData->rows, true, deviceId, *handoff)))
    {
        return ANALYSIS_ERROR;
    }
    if (!dataInventory.Inject(std::move(handoff), deviceId))
    {
        ERROR("Inject SysIO persistence data failed.");
        return ANALYSIS_ERROR;
    }
    return ANALYSIS_OK;
}
}  // namespace Domain
}  // namespace Analysis
