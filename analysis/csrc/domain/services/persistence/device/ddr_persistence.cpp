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

#include "analysis/csrc/domain/services/persistence/device/ddr_persistence.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_ddr.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/ddr_data.h"
#include "analysis/csrc/domain/services/device_context/device_context.h"
#include "analysis/csrc/domain/services/persistence/device/persistence_utils.h"
#include "analysis/csrc/infrastructure/db/include/database.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/resource/chip_id.h"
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
const std::string DDR_DB_NAME = "ddr.db";
const std::string DDR_ORIGINAL_DATA = "DDROriginalData";
const std::string DDR_METRIC_DATA = "DDRMetricData";
const std::string FLUX_READ = "flux_read";
const std::string FLUX_WRITE = "flux_write";
const std::string FLUX_ID_READ = "fluxid_read";
const std::string FLUX_ID_WRITE = "fluxid_write";
const uint32_t DDR_EVENT_COUNT = 8;

using OriginalRow = std::tuple<uint32_t, int32_t, double, uint64_t, std::string, std::string>;
using MetricRow = std::tuple<uint32_t, int32_t, double, double, double, double, double>;
using MetricRowWithoutFluxId = std::tuple<uint32_t, int32_t, double, double, double, std::nullptr_t, std::nullptr_t>;

struct MetricCounts
{
    uint64_t read = 0;
    uint64_t write = 0;
    uint64_t idRead = 0;
    uint64_t idWrite = 0;
};

uint32_t GetDdrBitWidth(uint32_t chipId)
{
    if (chipId == CHIP_V2_1_0 || chipId == CHIP_V3_1_0 || chipId == CHIP_V3_2_0 || chipId == CHIP_V3_3_0)
    {
        return 256;
    }
    return 128;
}

double CalculateBandwidth(uint64_t count, uint64_t deltaNs, uint32_t bitWidth)
{
    if (deltaNs == 0)
    {
        return 0.0;
    }
    const double delta = static_cast<double>(deltaNs);
    const double bytes = static_cast<double>(count) * static_cast<double>(bitWidth) /
                         (delta * static_cast<double>(BYTE_SIZE) * static_cast<double>(BYTE_SIZE) *
                          static_cast<double>(DDR_EVENT_COUNT));
    return bytes * static_cast<double>(NANO_SECOND);
}

std::string GetDdrUnit(uint32_t ddrcId) { return "hisi_ddrc" + std::to_string(ddrcId) + "_0"; }

std::string GetDdrEvent(bool hasFluxId, bool write)
{
    if (hasFluxId)
    {
        return write ? FLUX_ID_WRITE : FLUX_ID_READ;
    }
    return write ? FLUX_WRITE : FLUX_READ;
}

bool SaveDdrData(const std::string &dbPath, const std::vector<OriginalRow> &originalRows,
                 const std::vector<MetricRow> &metricRows,
                 const std::vector<MetricRowWithoutFluxId> &metricRowsWithoutFluxId)
{
    std::shared_ptr<Infra::DDRDB> database;
    MAKE_SHARED0_RETURN_VALUE(database, Infra::DDRDB, false);
    std::shared_ptr<Infra::DBRunner> dbRunner;
    MAKE_SHARED_RETURN_VALUE(dbRunner, Infra::DBRunner, false, dbPath);
    DBInfo originalInfo(DDR_DB_NAME, DDR_ORIGINAL_DATA);
    originalInfo.database = database;
    originalInfo.dbRunner = dbRunner;
    std::string savePath = dbPath;
    if (!SaveData(originalRows, originalInfo, savePath))
    {
        ERROR("Insert DDROriginalData failed.");
        return false;
    }
    DBInfo metricInfo(DDR_DB_NAME, DDR_METRIC_DATA);
    metricInfo.database = database;
    metricInfo.dbRunner = dbRunner;
    if (!metricRows.empty() && !metricRowsWithoutFluxId.empty())
    {
        ERROR("Both DDR metric row types are present.");
        return false;
    }
    if (!metricRows.empty() && !SaveData(metricRows, metricInfo, savePath))
    {
        ERROR("Insert DDRMetricData failed.");
        return false;
    }
    if (!metricRowsWithoutFluxId.empty() && !SaveData(metricRowsWithoutFluxId, metricInfo, savePath))
    {
        ERROR("Insert DDRMetricData without flux id failed.");
        return false;
    }
    return true;
}
}  // namespace

uint32_t DdrPersistence::ProcessEntry(const Infra::Context &context)
{
    Infra::DataInventory &dataInventory = Infra::DataInventory::GetInstance();
    auto records = dataInventory.GetPtr<std::vector<HalDdrData>>(context.GetDeviceId());
    if (records == nullptr)
    {
        ERROR("DDR data is null.");
        return ANALYSIS_ERROR;
    }
    if (records->empty())
    {
        INFO("There is no DDR data, don't need to persistence.");
        return ANALYSIS_OK;
    }

    const auto *deviceContext = dynamic_cast<const DeviceContext *>(&context);
    if (deviceContext == nullptr)
    {
        ERROR("DDR persistence requires DeviceContext.");
        return ANALYSIS_ERROR;
    }
    DeviceInfo deviceInfo;
    DeviceStartLog deviceStart;
    SampleInfo sampleInfo;
    deviceContext->Getter(deviceInfo);
    deviceContext->Getter(deviceStart);
    deviceContext->Getter(sampleInfo);

    const uint32_t deviceId = context.GetDeviceId();
    const uint64_t startTime = deviceStart.clockMonotonicRaw;
    const uint32_t bitWidth = GetDdrBitWidth(deviceInfo.chipID);
    const std::string dbPath = Utils::File::PathJoin({deviceContext->GetDeviceFilePath(), SQLITE, DDR_DB_NAME});

    std::vector<OriginalRow> originalRows;
    if (!Utils::Reserve(originalRows, records->size()))
    {
        ERROR("Reserve for DDR original data failed.");
        return ANALYSIS_ERROR;
    }
    std::map<uint64_t, MetricCounts> grouped;
    for (const auto &record : *records)
    {
        if (record.timestamp > (std::numeric_limits<uint64_t>::max() - startTime) / NS_TO_US)
        {
            ERROR("DDR timestamp overflows nanoseconds.");
            return ANALYSIS_ERROR;
        }
        const uint64_t timestamp = startTime + static_cast<uint64_t>(record.timestamp) * NS_TO_US;
        const bool hasFluxId = record.fluxId != UINT32_MAX;
        const bool write = record.event != 0;
        const std::string event = GetDdrEvent(hasFluxId, write);
        originalRows.emplace_back(deviceId, 0, static_cast<double>(timestamp), static_cast<uint64_t>(record.count),
                                  GetDdrUnit(record.ddrcId), event);
        auto &counts = grouped[timestamp];
        if (hasFluxId)
        {
            (write ? counts.idWrite : counts.idRead) += record.count;
        }
        else
        {
            (write ? counts.write : counts.read) += record.count;
        }
    }

    std::vector<MetricRow> metricRows;
    std::vector<MetricRowWithoutFluxId> metricRowsWithoutFluxId;
    std::vector<DDRMetricRow> handoffRows;
    const bool reserveMetricRows = sampleInfo.ddrMaster ? Utils::Reserve(metricRows, grouped.size())
                                                        : Utils::Reserve(metricRowsWithoutFluxId, grouped.size());
    if (!reserveMetricRows || !Utils::Reserve(handoffRows, grouped.size()))
    {
        ERROR("Reserve for DDR metric data failed.");
        return ANALYSIS_ERROR;
    }
    uint64_t previousTimestamp = startTime;
    for (const auto &item : grouped)
    {
        const uint64_t timestamp = item.first;
        const uint64_t delta = timestamp >= previousTimestamp ? timestamp - previousTimestamp : 0;
        const auto &counts = item.second;
        const double read = CalculateBandwidth(counts.read, delta, bitWidth);
        const double write = CalculateBandwidth(counts.write, delta, bitWidth);
        if (sampleInfo.ddrMaster)
        {
            metricRows.emplace_back(deviceId, 0, static_cast<double>(timestamp), read, write,
                                    CalculateBandwidth(counts.idRead, delta, bitWidth),
                                    CalculateBandwidth(counts.idWrite, delta, bitWidth));
        }
        else
        {
            metricRowsWithoutFluxId.emplace_back(deviceId, 0, static_cast<double>(timestamp), read, write, nullptr,
                                                 nullptr);
        }
        handoffRows.emplace_back(DDRMetricRow{timestamp, read, write});
        previousTimestamp = timestamp;
    }
    if (!SaveDdrData(dbPath, originalRows, metricRows, metricRowsWithoutFluxId))
    {
        ERROR("Persist DDR data failed: %", dbPath);
        return ANALYSIS_ERROR;
    }
    std::shared_ptr<std::vector<DDRMetricRow>> handoff;
    MAKE_SHARED_RETURN_VALUE(handoff, std::vector<DDRMetricRow>, ANALYSIS_ERROR, std::move(handoffRows));
    if (!dataInventory.Inject(std::move(handoff), context.GetDeviceId()))
    {
        ERROR("Inject DDR metric rows failed.");
        return ANALYSIS_ERROR;
    }
    INFO("Process DDR data done: %", dbPath);
    return ANALYSIS_OK;
}
}  // namespace Domain
}  // namespace Analysis
