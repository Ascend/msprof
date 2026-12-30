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

#include "analysis/csrc/domain/data_process/ai_task/fusion_task_processor.h"

#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Common;

FusionTaskProcessor::FusionTaskProcessor(const std::string &profPath) : DataProcessor(profPath) {}

bool FusionTaskProcessor::Process()
{
    auto deviceList = Utils::File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX);
    if (deviceList.empty())
    {
        return false;
    }
    bool flag = true;
    std::vector<FusionTaskTimelineData> result;
    for (const auto &devicePath : deviceList)
    {
        uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
        ProfTimeRecord record;
        if (!Context::GetInstance().GetProfTimeRecordInfo(record, profPath_, deviceId))
        {
            ERROR("GetProfTimeRecordInfo failed, profPath is %, device id is %.", profPath_, deviceId);
            flag = false;
            continue;
        }
        OriFusionTaskFormat oriData = LoadDataFromInventory(deviceId);
        if (oriData.empty())
        {
            auto status = LoadData(devicePath, oriData);
            if (status == CHECK_FAILED)
            {
                flag = false;
                continue;
            }
            if (status != CHECK_SUCCESS)
            {
                continue;
            }
        }
        auto oneDeviceData = FormatData(oriData, deviceId, record);
        result.insert(result.end(), oneDeviceData.begin(), oneDeviceData.end());
    }
    if (!SaveToDataInventory<FusionTaskTimelineData>(std::move(result), PROCESSOR_NAME_FUSION_TASK))
    {
        ERROR("Save data failed, %.", PROCESSOR_NAME_FUSION_TASK);
        return false;
    }
    return flag;
}

OriFusionTaskFormat FusionTaskProcessor::LoadDataFromInventory(uint16_t deviceId)
{
    OriFusionTaskFormat result;
    const auto inventoryData = DataInventory::GetInstance().GetPtr<std::vector<FusionTaskPersistedData>>(deviceId);
    if (inventoryData == nullptr)
    {
        return result;
    }
    result.reserve(inventoryData->size());
    for (const auto &row : *inventoryData)
    {
        result.emplace_back(row.streamId, row.taskId, row.accId, row.taskType, row.startTime, row.endTime, row.taskTime,
                            row.fusionTaskType, row.missionId, row.ccuDieId);
    }
    return result;
}

uint8_t FusionTaskProcessor::LoadData(const std::string &devicePath, OriFusionTaskFormat &oriData)
{
    DBInfo dbInfo("fusion_task.db", "FusionTask");
    std::string dbPath = Utils::File::PathJoin({devicePath, SQLITE, dbInfo.dbName});
    if (!dbInfo.ConstructDBRunner(dbPath))
    {
        ERROR("Construct fusion task db runner failed.");
        return CHECK_FAILED;
    }
    auto status = CheckPathAndTable(dbPath, dbInfo, false);
    if (status != CHECK_SUCCESS)
    {
        return status;
    }
    std::string sql =
        "SELECT stream_id, task_id, acc_id, task_type, start_time, end_time, "
        "task_time, fusion_task_type, mission_id, ccu_die_id FROM " +
        dbInfo.tableName + ";";
    if (!dbInfo.dbRunner->QueryData(sql, oriData))
    {
        ERROR("Query fusion task data failed, db path is %.", dbPath);
        return CHECK_FAILED;
    }
    return CHECK_SUCCESS;
}

std::vector<FusionTaskTimelineData> FusionTaskProcessor::FormatData(const OriFusionTaskFormat &oriData,
                                                                    uint16_t deviceId,
                                                                    const ProfTimeRecord &record) const
{
    std::vector<FusionTaskTimelineData> result;
    if (oriData.empty())
    {
        return result;
    }
    // DB stores absolute nanosecond timestamps (converted by Python time_from_syscnt).
    // Only GetLocalTime is needed — do NOT apply GetTimeFromSyscnt again (double conversion).
    if (!Reserve(result, oriData.size()))
    {
        ERROR("Reserve fusion task formatted data failed.");
        return result;
    }
    for (const auto &row : oriData)
    {
        FusionTaskTimelineData oneData;
        std::tie(oneData.streamId, oneData.taskId, oneData.accId, oneData.taskType, oneData.startTime, oneData.endTime,
                 oneData.duration, oneData.fusionTaskType, oneData.missionId, oneData.ccuDieId) = row;
        oneData.deviceId = deviceId;
        oneData.isCcu = (oneData.fusionTaskType == "CCU");
        oneData.hasCcuDie = oneData.isCcu && (oneData.ccuDieId != UINT32_MAX);
        HPFloat absStart(static_cast<double>(oneData.startTime));
        HPFloat absEnd(static_cast<double>(oneData.endTime));
        oneData.startTime = GetLocalTime(absStart, record).Uint64();
        oneData.endTime = GetLocalTime(absEnd, record).Uint64();
        result.push_back(oneData);
    }
    return result;
}
}  // namespace Domain
}  // namespace Analysis
