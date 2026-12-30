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

#include "analysis/csrc/domain/services/persistence/device/fusion_task_persistence.h"

#include <algorithm>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/entities/hal/include/hal_log.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/fusion_task_data.h"
#include "analysis/csrc/domain/services/device_context/device_context.h"
#include "analysis/csrc/domain/services/persistence/device/persistence_utils.h"
#include "analysis/csrc/infrastructure/db/include/database.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/resource/chip_id.h"
#include "analysis/csrc/infrastructure/utils/common_constant.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "analysis/csrc/infrastructure/utils/time_utils.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

using namespace Analysis::Common;
using namespace Analysis::Application;

namespace Analysis
{
namespace Domain
{
namespace
{
const std::string FUSION_TASK_DB_NAME = "fusion_task.db";
const std::string FUSION_TASK_TABLE = "FusionTask";

using FusionTaskDbRow =
    std::tuple<uint32_t, uint32_t, uint32_t, std::string, double, double, double, std::string, uint32_t, uint32_t>;

std::string GetSqeTypeName(uint32_t chipId, uint16_t sqeType)
{
    const auto *sqeTypeTable = &HW_SQE_TYPE_TABLE;
    if (chipId == CHIP_V6_1_0 || chipId == CHIP_V6_1_1 || chipId == CHIP_V6_2_0)
    {
        sqeTypeTable = &CHIP_V6_SQE_TYPE_TABLE;
    }
    else if (chipId == CHIP_V1_1_1 || chipId == CHIP_V1_1_2 || chipId == CHIP_V1_1_3 || chipId == CHIP_V4_1_0)
    {
        sqeTypeTable = &STARS_SQE_TYPE_TABLE;
    }
    const auto it = sqeTypeTable->find(std::to_string(sqeType));
    return it == sqeTypeTable->end() ? UNKNOWN : it->second;
}

std::pair<const char *, uint32_t> GetFusionType(uint8_t value)
{
    const auto it = FUSION_TASK_TYPE_TABLE.find(value);
    return it == FUSION_TASK_TYPE_TABLE.end() ? std::pair<const char *, uint32_t>{"UNKNOWN", UINT32_MAX} : it->second;
}

bool SaveFusionTasks(const std::string &dbPath, const std::vector<FusionTaskPersistedData> &rows)
{
    std::shared_ptr<Infra::DBRunner> dbRunner;
    MAKE_SHARED_RETURN_VALUE(dbRunner, Infra::DBRunner, false, dbPath);
    std::vector<FusionTaskDbRow> dbRows;
    if (!Utils::Reserve(dbRows, rows.size()))
    {
        ERROR("Reserve for fusion task db rows failed.");
        return false;
    }
    for (const auto &row : rows)
    {
        dbRows.emplace_back(row.streamId, row.taskId, row.accId, row.taskType, row.startTime, row.endTime, row.taskTime,
                            row.fusionTaskType, row.missionId, row.ccuDieId);
    }
    DBInfo dbInfo(FUSION_TASK_DB_NAME, FUSION_TASK_TABLE);
    MAKE_SHARED0_RETURN_VALUE(dbInfo.database, Infra::FusionTaskDB, false);
    dbInfo.dbRunner = dbRunner;
    std::string savePath = dbPath;
    if (!SaveData(dbRows, dbInfo, savePath))
    {
        ERROR("Insert fusion task data failed.");
        return false;
    }
    return true;
}
}  // namespace

uint32_t FusionTaskPersistence::ProcessEntry(const Infra::Context &context)
{
    Infra::DataInventory &dataInventory = Infra::DataInventory::GetInstance();
    auto logData = dataInventory.GetPtr<std::vector<HalLogData>>(context.GetDeviceId());
    if (logData == nullptr || logData->empty())
    {
        INFO("There is no fusion task log, don't need to persistence.");
        return ANALYSIS_OK;
    }

    const auto *deviceContext = dynamic_cast<const DeviceContext *>(&context);
    if (deviceContext == nullptr)
    {
        ERROR("Fusion task persistence requires DeviceContext.");
        return ANALYSIS_ERROR;
    }
    DeviceInfo deviceInfo;
    deviceContext->Getter(deviceInfo);
    const auto params = deviceContext->GetSyscntConversionParams();

    std::vector<const HalLogData *> fusionLogs;
    for (const auto &log : *logData)
    {
        if (log.type == FUSION_TASK)
        {
            fusionLogs.push_back(&log);
        }
    }
    if (fusionLogs.empty())
    {
        INFO("There is no fusion task data, don't need to persistence.");
        return ANALYSIS_OK;
    }
    std::stable_sort(fusionLogs.begin(), fusionLogs.end(),
                     [](const HalLogData *lhs, const HalLogData *rhs)
                     {
                         return std::tie(lhs->hd.timestamp, lhs->fusionTask.isEndTimestamp) <
                                std::tie(rhs->hd.timestamp, rhs->fusionTask.isEndTimestamp);
                     });

    std::map<uint32_t, std::deque<const HalLogData *>> starts;
    std::vector<FusionTaskPersistedData> rows;
    for (const auto *log : fusionLogs)
    {
        const auto taskId = log->hd.taskId.taskId;
        if (!log->fusionTask.isEndTimestamp)
        {
            starts[taskId].push_back(log);
            continue;
        }
        auto it = starts.find(taskId);
        if (it == starts.end())
        {
            continue;
        }
        const auto *start = it->second.front();
        it->second.pop_front();
        if (it->second.empty())
        {
            starts.erase(it);
        }
        const auto &task = start->fusionTask;
        const auto fusionType = GetFusionType(task.fusionTaskType);
        FusionTaskPersistedData row;
        row.taskId = taskId;
        row.accId = task.accId;
        row.taskType = GetSqeTypeName(deviceInfo.chipID, task.taskType);
        row.startTime = Utils::GetTimeFromSyscnt(start->hd.timestamp, params).Double();
        row.endTime = Utils::GetTimeFromSyscnt(log->hd.timestamp, params).Double();
        row.taskTime = Utils::GetDurTimeFromSyscnt(log->hd.timestamp - start->hd.timestamp, params).Double();
        row.fusionTaskType = fusionType.first;
        row.missionId = task.missionId;
        row.ccuDieId = fusionType.second;
        rows.emplace_back(std::move(row));
    }
    if (rows.empty())
    {
        INFO("There is no matched fusion task data, don't need to persistence.");
        return ANALYSIS_OK;
    }
    std::stable_sort(rows.begin(), rows.end(),
                     [](const FusionTaskPersistedData &lhs, const FusionTaskPersistedData &rhs)
                     { return std::tie(lhs.startTime, lhs.taskId) < std::tie(rhs.startTime, rhs.taskId); });

    const std::string dbPath = Utils::File::PathJoin({deviceContext->GetDeviceFilePath(), SQLITE, FUSION_TASK_DB_NAME});
    if (!SaveFusionTasks(dbPath, rows))
    {
        ERROR("Persist fusion task data failed: %", dbPath);
        return ANALYSIS_ERROR;
    }
    std::shared_ptr<std::vector<FusionTaskPersistedData>> handoff;
    MAKE_SHARED_RETURN_VALUE(handoff, std::vector<FusionTaskPersistedData>, ANALYSIS_ERROR, std::move(rows));
    if (!dataInventory.Inject(std::move(handoff), context.GetDeviceId()))
    {
        ERROR("Inject fusion task data failed.");
        return ANALYSIS_ERROR;
    }
    INFO("Process fusion task data done: %", dbPath);
    return ANALYSIS_OK;
}
}  // namespace Domain
}  // namespace Analysis
