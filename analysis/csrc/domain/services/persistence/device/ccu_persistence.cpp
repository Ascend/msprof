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
#include <ios>
#include <memory>
#include <string>
#include <tuple>
#include <utility>

#include "analysis/csrc/domain/entities/hal/include/hal_ccu.h"
#include "analysis/csrc/domain/services/device_context/device_context.h"
#include "analysis/csrc/domain/services/parser/ccu_parser.h"
#include "analysis/csrc/domain/services/persistence/ccu_db_writer.h"
#include "analysis/csrc/infrastructure/db/include/database.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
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

namespace
{
const std::string CCU_DB_NAME = "ccu.db";
const std::string MISSION_TABLE = "OriginMission";
const std::string CHANNEL_TABLE = "OriginChannel";
// 与读方 SQL 的 CASE 派生值保持一致（ccu_mission_processor.cpp LoadMissionAndChannel）。
const std::string CCU_TIME_TYPE_WAIT = "Wait";
const std::string CCU_TIME_TYPE_LOOP_GROUP = "LoopGroup";

using MissionRows =
    std::vector<std::tuple<uint32_t, uint32_t, uint32_t, uint64_t, uint64_t, uint32_t, uint64_t, uint32_t, uint64_t>>;
using ChannelRows = std::vector<std::tuple<uint32_t, uint64_t, uint32_t, uint32_t, uint32_t>>;

bool FitsSqliteInteger(uint64_t value) { return value <= static_cast<uint64_t>(std::numeric_limits<int64_t>::max()); }

bool ValidateMissionData(const CcuMissionDataSet& data)
{
    return std::all_of(data.records.begin(), data.records.end(),
                       [](const CcuMissionRecord& record)
                       {
                           return FitsSqliteInteger(record.lpStartTime) && FitsSqliteInteger(record.lpEndTime) &&
                                  FitsSqliteInteger(record.setckeBitStartTime) && FitsSqliteInteger(record.relEndTime);
                       });
}

bool ValidateChannelData(const CcuChannelDataSet& data)
{
    return std::all_of(data.records.begin(), data.records.end(),
                       [](const CcuChannelRecord& record) { return FitsSqliteInteger(record.timestamp); });
}

bool MarkFilesComplete(const std::string& dataPath, const std::vector<std::string>& files)
{
    for (const auto& file : files)
    {
        FileWriter marker(File::PathJoin({dataPath, file + ".complete"}), std::ios::out | std::ios::trunc);
        if (!marker.IsOpen())
        {
            ERROR("Create CCU complete marker failed: %", file);
            return false;
        }
    }
    return true;
}

// 把落库的同一批行按读方 SQL 的 WHERE/CASE 语义转换后发布到数据中心；空则不注入。
// 发布失败只影响优化效果（读方会回退读库），不影响本次落库结果。
void PublishMissionSamples(uint16_t deviceId, const CcuMissionDataSet& data)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    std::vector<CcuMissionRow> samples;
    samples.reserve(data.records.size());
    for (const auto& record : data.records)
    {
        // 复现读方 SQL 的 WHERE setckebit_start_time <> 0 OR lp_start_time <> 0
        if (record.setckeBitStartTime == 0 && record.lpStartTime == 0)
        {
            continue;
        }
        const bool isWait = record.setckeBitStartTime != 0;
        samples.push_back({record.streamId, record.taskId, record.lpInstrId, record.setckeBitInstrId, record.relId,
                           isWait ? record.setckeBitStartTime : record.lpStartTime,
                           isWait ? record.relEndTime : record.lpEndTime,
                           isWait ? CCU_TIME_TYPE_WAIT : CCU_TIME_TYPE_LOOP_GROUP});
    }
    if (samples.empty())
    {
        return;
    }
    if (!dataInventory.Inject(std::make_shared<std::vector<CcuMissionRow>>(std::move(samples)), deviceId))
    {
        ERROR("Inject CCU mission samples failed, deviceId: %.", deviceId);
    }
}

// 复现读方 SQL 的 WHERE timestamp <> 0；列序与 SELECT channel_id, timestamp, max_bw, min_bw, avg_bw 一致。
void PublishChannelSamples(uint16_t deviceId, const CcuChannelDataSet& data)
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
    if (samples.empty())
    {
        return;
    }
    if (!dataInventory.Inject(std::make_shared<std::vector<CcuChannelRow>>(std::move(samples)), deviceId))
    {
        ERROR("Inject CCU channel samples failed, deviceId: %.", deviceId);
    }
}

bool SaveMissionData(DBRunner& runner, const std::string& dataPath, const CcuMissionDataSet& data, uint16_t deviceId)
{
    if (data.completedFiles.empty() && data.records.empty())
    {
        return true;
    }
    if (!runner.CreateTable(MISSION_TABLE, CcuDB().GetTableCols(MISSION_TABLE)))
    {
        ERROR("Create CCU mission table failed");
        return false;
    }
    MissionRows rows;
    rows.reserve(data.records.size());
    for (const auto& record : data.records)
    {
        rows.emplace_back(record.streamId, record.taskId, record.lpInstrId, record.lpStartTime, record.lpEndTime,
                          record.setckeBitInstrId, record.setckeBitStartTime, record.relId, record.relEndTime);
    }
    if (!InsertCcuRowsOnce(runner, MISSION_TABLE, rows))
    {
        ERROR("Persist CCU mission data failed");
        return false;
    }
    // 落库行为不变；落库成功后把同一批行发布到数据中心，供 export 侧 processor 直接取用。
    PublishMissionSamples(deviceId, data);
    return MarkFilesComplete(dataPath, data.completedFiles);
}

bool SaveChannelData(DBRunner& runner, const std::string& dataPath, const CcuChannelDataSet& data, uint16_t deviceId)
{
    if (data.completedFiles.empty() && data.records.empty())
    {
        return true;
    }
    if (!runner.CreateTable(CHANNEL_TABLE, CcuDB().GetTableCols(CHANNEL_TABLE)))
    {
        ERROR("Create CCU channel table failed");
        return false;
    }
    ChannelRows rows;
    rows.reserve(data.records.size());
    for (const auto& record : data.records)
    {
        rows.emplace_back(record.channelId, record.timestamp, record.maxBw, record.minBw, record.avgBw);
    }
    if (!InsertCcuRowsOnce(runner, CHANNEL_TABLE, rows))
    {
        ERROR("Persist CCU channel data failed");
        return false;
    }
    // 落库行为不变；落库成功后把同一批行发布到数据中心，供 export 侧 processor 直接取用。
    PublishChannelSamples(deviceId, data);
    return MarkFilesComplete(dataPath, data.completedFiles);
}

}  // namespace

uint32_t CcuPersistence::ProcessEntry(const Infra::Context& context)
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    const auto missionData = dataInventory.GetPtr<CcuMissionDataSet>(context.GetDeviceId());
    const auto channelData = dataInventory.GetPtr<CcuChannelDataSet>(context.GetDeviceId());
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

    const auto& deviceContext = static_cast<const DeviceContext&>(context);
    const std::string sqlitePath = File::PathJoin({deviceContext.GetDeviceFilePath(), Common::SQLITE});
    if (!File::CreateDir(sqlitePath))
    {
        ERROR("Create CCU sqlite directory failed: %", sqlitePath);
        return ANALYSIS_ERROR;
    }
    const std::string dataPath = File::PathJoin({deviceContext.GetDeviceFilePath(), "data"});
    DBRunner runner(File::PathJoin({sqlitePath, CCU_DB_NAME}));
    if (missionData->hasCompletedFiles && !runner.CheckTableExists(MISSION_TABLE))
    {
        ERROR("Completed CCU mission source has no persisted table; clear markers and reimport");
        return ANALYSIS_ERROR;
    }
    if (channelData->hasCompletedFiles && !runner.CheckTableExists(CHANNEL_TABLE))
    {
        ERROR("Completed CCU channel source has no persisted table; clear markers and reimport");
        return ANALYSIS_ERROR;
    }

    // 数据中心键使用 context 的设备键，与读方 GetDeviceIdByDevicePath 解析出的 deviceId 同源。
    const uint16_t deviceId = context.GetDeviceId();
    return SaveMissionData(runner, dataPath, *missionData, deviceId) &&
                   SaveChannelData(runner, dataPath, *channelData, deviceId)
               ? ANALYSIS_OK
               : ANALYSIS_ERROR;
}

}  // namespace Domain
}  // namespace Analysis
