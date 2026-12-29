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

#include "analysis/csrc/domain/services/persistence/device/ccu_persistence.h"

#include <algorithm>
#include <limits>
#include <memory>
#include <string>
#include <tuple>
#include <utility>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/entities/hal/include/hal_ccu.h"
#include "analysis/csrc/domain/services/device_context/device_context.h"
#include "analysis/csrc/domain/services/parser/ccu/include/ccu_parser.h"
#include "analysis/csrc/domain/services/persistence/ccu_db_writer.h"
#include "analysis/csrc/infrastructure/db/include/database.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/process/include/process.h"
#include "analysis/csrc/infrastructure/resource/chip_id.h"
#include "analysis/csrc/infrastructure/utils/common_constant.h"
#include "analysis/csrc/infrastructure/utils/file.h"

namespace Analysis
{
namespace Domain
{
using namespace Infra;
using namespace Utils;
using namespace Analysis::Application;

namespace
{
using MissionRows =
    std::vector<std::tuple<uint32_t, uint32_t, uint32_t, uint64_t, uint64_t, uint32_t, uint64_t, uint32_t, uint64_t>>;
using ChannelRows = std::vector<std::tuple<uint32_t, uint64_t, uint32_t, uint32_t, uint32_t>>;
using ChannelV62Rows = std::vector<std::tuple<uint32_t, std::string, uint32_t, uint32_t, uint32_t>>;

bool FitsSqliteInteger(uint64_t value) { return value <= static_cast<uint64_t>(std::numeric_limits<int64_t>::max()); }

bool ValidateMissionData(const CCUV61::MissionDataSet& data)
{
    return std::all_of(data.records.begin(), data.records.end(),
                       [](const CCUV61::MissionRecord& record)
                       {
                           return FitsSqliteInteger(record.lpStartTime) && FitsSqliteInteger(record.lpEndTime) &&
                                  FitsSqliteInteger(record.setckeBitStartTime) && FitsSqliteInteger(record.relEndTime);
                       });
}

bool ValidateChannelData(const CCUV61::ChannelDataSet& data)
{
    return std::all_of(data.records.begin(), data.records.end(),
                       [](const CCUV61::ChannelRecord& record) { return FitsSqliteInteger(record.timestamp); });
}

bool PublishMissionSamples(uint16_t deviceId, const CCUV61::MissionDataSet& data)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    std::vector<CcuMissionRow> samples;
    samples.reserve(data.records.size());
    for (const auto& record : data.records)
    {
        samples.push_back({record.streamId, record.taskId, record.lpInstrId, record.lpStartTime, record.lpEndTime,
                           record.setckeBitInstrId, record.setckeBitStartTime, record.relEndTime});
    }
    return dataInventory.Inject(std::make_shared<std::vector<CcuMissionRow>>(std::move(samples)), deviceId);
}

// 复现读方 SQL 的 WHERE timestamp <> 0；列序与 SELECT channel_id, timestamp, max_bw, min_bw, avg_bw 一致。
bool PublishChannelSamples(uint16_t deviceId, const CCUV61::ChannelDataSet& data)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    std::vector<CcuChannelRow> samples;
    samples.reserve(data.records.size());
    for (const auto& record : data.records)
    {
        if (record.timestamp == 0)
        {
            continue;
        }
        // channel_id 在中间库里是 INTEGER，读方按 uint16 取用，这里做同样的截断。
        samples.push_back(
            {static_cast<uint16_t>(record.channelId), record.timestamp, record.maxBw, record.minBw, record.avgBw});
    }
    return dataInventory.Inject(std::make_shared<std::vector<CcuChannelRow>>(std::move(samples)), deviceId);
}

// 复现读方 SQL 的 WHERE timestamp <> '0'；列序与 SELECT channel_id, timestamp, avg_delay, max_delay, die_id 一致。
bool PublishChannelV62Samples(uint16_t deviceId, const CCUV62::ChannelDataSet& data)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    std::vector<CcuChannelV62Row> samples;
    samples.reserve(data.records.size());
    for (const auto& record : data.records)
    {
        if (record.syscnt == 0)
        {
            continue;
        }
        samples.push_back(
            {record.channelId, static_cast<uint16_t>(record.dieId), record.avgDelay, record.maxDelay, record.syscnt});
    }
    return dataInventory.Inject(std::make_shared<std::vector<CcuChannelV62Row>>(std::move(samples)), deviceId);
}

bool SaveMissionData(CcuDbWriter& writer, const CCUV61::MissionDataSet& data)
{
    MissionRows rows;
    rows.reserve(data.records.size());
    for (const auto& record : data.records)
    {
        rows.emplace_back(record.streamId, record.taskId, record.lpInstrId, record.lpStartTime, record.lpEndTime,
                          record.setckeBitInstrId, record.setckeBitStartTime, record.relId, record.relEndTime);
    }
    return writer.Save(TABLE_NAME_CCU_MISSION, CCUDB().GetTableCols(TABLE_NAME_CCU_MISSION), rows);
}

bool SaveChannelData(CcuDbWriter& writer, const CCUV61::ChannelDataSet& data)
{
    ChannelRows rows;
    rows.reserve(data.records.size());
    for (const auto& record : data.records)
    {
        rows.emplace_back(record.channelId, record.timestamp, record.maxBw, record.minBw, record.avgBw);
    }
    return writer.Save(TABLE_NAME_CCU_CHANNEL, CCUDB().GetTableCols(TABLE_NAME_CCU_CHANNEL), rows);
}

bool SaveChannelV62Data(CcuDbWriter& writer, const CCUV62::ChannelDataSet& data)
{
    ChannelV62Rows rows;
    rows.reserve(data.records.size());
    for (const auto& record : data.records)
    {
        // The restored syscnt exceeds the SQLite integer range, keep the same TEXT contract as the Python parser.
        rows.emplace_back(record.channelId, std::to_string(record.syscnt), record.maxDelay, record.avgDelay,
                          record.dieId);
    }
    return writer.Save(TABLE_NAME_CCU_CHANNEL_V62, CCUDB().GetTableCols(TABLE_NAME_CCU_CHANNEL_V62), rows);
}

}  // namespace

uint32_t CCUPersistence::ProcessEntry(const Infra::Context& context)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    const auto& deviceContext = static_cast<const DeviceContext&>(context);
    const std::string sqlitePath = File::PathJoin({deviceContext.GetDeviceFilePath(), Common::SQLITE});
    if (!File::CreateDir(sqlitePath))
    {
        ERROR("Create CCU sqlite directory failed: %", sqlitePath);
        return ANALYSIS_ERROR;
    }
    const std::string dbPath = File::PathJoin({sqlitePath, DB_NAME_CCU});
    // 数据中心键使用 context 的设备键，与读方 GetDeviceIdByDevicePath 解析出的 deviceId 同源。
    const uint16_t deviceId = context.GetDeviceId();
    if (context.GetChipID() == CHIP_V6_2_0)
    {
        const auto channelV62Data = dataInventory.GetPtr<CCUV62::ChannelDataSet>(deviceId);
        if (channelV62Data == nullptr)
        {
            ERROR("CCU v6.2 channel parser output is missing");
            return ANALYSIS_ERROR;
        }
        if (!channelV62Data->hasSource && channelV62Data->records.empty())
        {
            return ANALYSIS_OK;
        }
        CcuDbWriter writer(dbPath);
        if (!SaveChannelV62Data(writer, *channelV62Data))
        {
            return ANALYSIS_ERROR;
        }
        return PublishChannelV62Samples(deviceId, *channelV62Data) ? ANALYSIS_OK : ANALYSIS_ERROR;
    }

    const auto missionData = dataInventory.GetPtr<CCUV61::MissionDataSet>(deviceId);
    const auto channelData = dataInventory.GetPtr<CCUV61::ChannelDataSet>(deviceId);
    if (missionData == nullptr || channelData == nullptr)
    {
        ERROR("CCU parser output is missing");
        return ANALYSIS_ERROR;
    }
    if (!ValidateMissionData(*missionData))
    {
        ERROR("CCU mission timestamp exceeds the SQLite integer range");
        return ANALYSIS_ERROR;
    }
    if (!ValidateChannelData(*channelData))
    {
        ERROR("CCU channel timestamp exceeds the SQLite integer range");
        return ANALYSIS_ERROR;
    }
    const bool hasMission = missionData->hasSource || !missionData->records.empty();
    const bool hasChannel = channelData->hasSource || !channelData->records.empty();
    if (!hasMission && !hasChannel)
    {
        return ANALYSIS_OK;
    }
    CcuDbWriter writer(dbPath);
    const bool saved = (!hasMission || SaveMissionData(writer, *missionData)) &&
                       (!hasChannel || SaveChannelData(writer, *channelData));
    if (!saved)
    {
        ERROR("Persist CCU mission and channel data failed");
        return ANALYSIS_ERROR;
    }
    if ((hasMission && !PublishMissionSamples(deviceId, *missionData)) ||
        (hasChannel && !PublishChannelSamples(deviceId, *channelData)))
    {
        return ANALYSIS_ERROR;
    }
    return ANALYSIS_OK;
}

}  // namespace Domain
}  // namespace Analysis
