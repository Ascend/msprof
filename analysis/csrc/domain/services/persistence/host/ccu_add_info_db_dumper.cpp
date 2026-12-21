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

#include "analysis/csrc/domain/services/persistence/host/ccu_add_info_db_dumper.h"

#include <algorithm>
#include <limits>
#include <memory>
#include <tuple>
#include <vector>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/entities/hal/include/hal_ccu.h"
#include "analysis/csrc/domain/services/persistence/ccu_db_writer.h"
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "analysis/csrc/infrastructure/db/include/database.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/dfx/log.h"
#include "analysis/csrc/infrastructure/utils/common_constant.h"
#include "analysis/csrc/infrastructure/utils/file.h"

namespace Analysis
{
namespace Domain
{
using namespace Infra;
using namespace Host::Cann;
using namespace Analysis::Application;

namespace
{

using TaskRows = std::vector<std::tuple<uint32_t, uint32_t, std::string, std::string, uint32_t, uint32_t, uint32_t,
                                        uint32_t, uint32_t, uint32_t, uint32_t>>;
using WaitSignalRows =
    std::vector<std::tuple<uint32_t, std::string, std::string, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                           uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t>>;
using GroupRows = std::vector<
    std::tuple<uint32_t, std::string, std::string, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
               uint32_t, std::string, std::string, std::string, uint64_t, uint32_t, uint32_t>>;

bool ValidateGroupData(const std::vector<CCUGroupInfoRecord>& records)
{
    return std::all_of(records.begin(), records.end(), [](const CCUGroupInfoRecord& record)
                       { return record.dataSize <= static_cast<uint64_t>(std::numeric_limits<int64_t>::max()); });
}

// 把落库的同一批行按读方 SQL 列序发布到数据中心；空则不注入，失败只影响优化效果（读方回退读库）。
void PublishWaitSignalSamples(const std::vector<CCUWaitSignalInfoRecord>& records)
{
    if (records.empty())
    {
        return;
    }
    std::vector<CcuWaitSignalRow> samples;
    samples.reserve(records.size());
    for (const auto& record : records)
    {
        // instr_id/die_id/channel_id 在中间库里是 INTEGER，读方按 uint16 取用，这里做同样的截断。
        samples.push_back({record.streamId, record.taskId, static_cast<uint16_t>(record.instrId),
                           static_cast<uint16_t>(record.dieId), record.mask, static_cast<uint16_t>(record.channelId),
                           record.remoteRankId});
    }
    if (!Infra::DataInventory::GetInstance().Inject(std::make_shared<std::vector<CcuWaitSignalRow>>(std::move(samples)),
                                                    Common::HOST_ID))
    {
        ERROR("Inject CCU wait-signal samples failed, host data");
    }
}

void PublishGroupSamples(const std::vector<CCUGroupInfoRecord>& records)
{
    if (records.empty())
    {
        return;
    }
    std::vector<CcuGroupInfoRow> samples;
    samples.reserve(records.size());
    for (const auto& record : records)
    {
        samples.push_back({record.streamId, record.taskId, static_cast<uint16_t>(record.instrId),
                           static_cast<uint16_t>(record.dieId), record.reduceOpType, record.inputDataType,
                           record.outputDataType, record.dataSize});
    }
    if (!Infra::DataInventory::GetInstance().Inject(std::make_shared<std::vector<CcuGroupInfoRow>>(std::move(samples)),
                                                    Common::HOST_ID))
    {
        ERROR("Inject CCU group samples failed, host data");
    }
}

bool SaveTaskData(const DBRunner& runner, const std::vector<CCUTaskInfoRecord>& records)
{
    if (!runner.CreateTable(TABLE_NAME_CCU_TASK_INFO, CCUInfoDB().GetTableCols(TABLE_NAME_CCU_TASK_INFO)))
    {
        return false;
    }
    if (records.empty())
    {
        WARN("CCU task info has no records; created empty table: %", TABLE_NAME_CCU_TASK_INFO);
    }
    TaskRows rows;
    rows.reserve(records.size());
    for (const auto& record : records)
    {
        rows.emplace_back(record.version, record.workFlowMode, record.itemId, record.groupName, record.rankId,
                          record.rankSize, record.streamId, record.taskId, record.dieId, record.missionId,
                          record.instrId);
    }
    return InsertCcuRowsOnce(runner, TABLE_NAME_CCU_TASK_INFO, rows);
}

bool SaveWaitSignalData(const DBRunner& runner, const std::vector<CCUWaitSignalInfoRecord>& records,
                        bool publishInventory)
{
    if (!runner.CreateTable(TABLE_NAME_CCU_WAIT_SIGNAL, CCUInfoDB().GetTableCols(TABLE_NAME_CCU_WAIT_SIGNAL)))
    {
        return false;
    }
    if (records.empty())
    {
        WARN("CCU wait-signal info has no records; created empty table: %", TABLE_NAME_CCU_WAIT_SIGNAL);
    }
    WaitSignalRows rows;
    rows.reserve(records.size());
    for (const auto& record : records)
    {
        rows.emplace_back(record.version, record.itemId, record.groupName, record.rankId, record.rankSize,
                          record.workFlowMode, record.streamId, record.taskId, record.dieId, record.instrId,
                          record.missionId, record.ckeId, record.mask, record.channelId, record.remoteRankId);
    }
    if (!InsertCcuRowsOnce(runner, TABLE_NAME_CCU_WAIT_SIGNAL, rows))
    {
        return false;
    }
    // 落库行为不变；落库成功后把同一批行发布到数据中心，供 export 侧 processor 直接取用。
    if (publishInventory)
    {
        PublishWaitSignalSamples(records);
    }
    return true;
}

bool SaveGroupData(const DBRunner& runner, const std::vector<CCUGroupInfoRecord>& records, bool publishInventory)
{
    if (!ValidateGroupData(records))
    {
        ERROR("CCU data_size exceeds the SQLite integer range");
        return false;
    }
    if (!runner.CreateTable(TABLE_NAME_CCU_GROUP, CCUInfoDB().GetTableCols(TABLE_NAME_CCU_GROUP)))
    {
        return false;
    }
    if (records.empty())
    {
        WARN("CCU group info has no records; created empty table: %", TABLE_NAME_CCU_GROUP);
    }
    GroupRows rows;
    rows.reserve(records.size());
    for (const auto& record : records)
    {
        rows.emplace_back(record.version, record.itemId, record.groupName, record.rankId, record.rankSize,
                          record.workFlowMode, record.streamId, record.taskId, record.dieId, record.instrId,
                          record.missionId, record.reduceOpType, record.inputDataType, record.outputDataType,
                          record.dataSize, record.channelId, record.remoteRankId);
    }
    if (!InsertCcuRowsOnce(runner, TABLE_NAME_CCU_GROUP, rows))
    {
        return false;
    }
    // 落库行为不变；落库成功后把同一批行发布到数据中心，供 export 侧 processor 直接取用。
    if (publishInventory)
    {
        PublishGroupSamples(records);
    }
    return true;
}
}  // namespace

bool CCUAddInfoDBDumper::DumpData(const CCUInfoData& data) const
{
    if (!data.HasInput())
    {
        return true;
    }
    if (!ValidateGroupData(data.groupRecords))
    {
        ERROR("CCU data_size exceeds the SQLite integer range");
        return false;
    }
    const std::string sqlitePath = Utils::File::PathJoin({hostPath_, Common::SQLITE});
    if (!Utils::File::CreateDir(sqlitePath))
    {
        ERROR("Create CCU add-info sqlite directory failed: %", sqlitePath);
        return false;
    }

    DBRunner runner(Utils::File::PathJoin({sqlitePath, DB_NAME_CCU_ADD_INFO}));
    if (data.taskSourceCompleted && !runner.CheckTableExists(TABLE_NAME_CCU_TASK_INFO))
    {
        ERROR("Completed CCU task source has no persisted table; clear markers and reimport");
        return false;
    }
    if (data.waitSignalSourceCompleted && !runner.CheckTableExists(TABLE_NAME_CCU_WAIT_SIGNAL))
    {
        ERROR("Completed CCU wait-signal source has no persisted table; clear markers and reimport");
        return false;
    }
    if (data.groupSourceCompleted && !runner.CheckTableExists(TABLE_NAME_CCU_GROUP))
    {
        ERROR("Completed CCU group source has no persisted table; clear markers and reimport");
        return false;
    }
    const bool hasTaskSource = data.taskSourceParsed || !data.taskRecords.empty();
    const bool hasWaitSignalSource = data.waitSignalSourceParsed || !data.waitSignalRecords.empty();
    const bool hasGroupSource = data.groupSourceParsed || !data.groupRecords.empty();
    if (hasTaskSource && !SaveTaskData(runner, data.taskRecords))
    {
        ERROR("Persist CCU task info failed");
        return false;
    }
    if (hasWaitSignalSource && !SaveWaitSignalData(runner, data.waitSignalRecords, publishInventory_))
    {
        ERROR("Persist CCU wait-signal info failed");
        return false;
    }
    if (hasGroupSource && !SaveGroupData(runner, data.groupRecords, publishInventory_))
    {
        ERROR("Persist CCU group info failed");
        return false;
    }
    for (const auto& file : data.completedFiles)
    {
        Utils::FileWriter marker(file + ".complete", std::ios::out | std::ios::trunc);
        if (!marker.IsOpen())
        {
            ERROR("Create CCU add-info complete marker failed: %", file);
            return false;
        }
    }
    return true;
}

}  // namespace Domain
}  // namespace Analysis
