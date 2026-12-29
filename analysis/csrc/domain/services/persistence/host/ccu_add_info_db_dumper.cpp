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

bool PublishWaitSignalSamples(const std::vector<CCUWaitSignalInfoRecord>& records)
{
    std::vector<CcuWaitSignalRow> samples;
    samples.reserve(records.size());
    for (const auto& record : records)
    {
        // instr_id/die_id/channel_id 在中间库里是 INTEGER，读方按 uint16 取用，这里做同样的截断。
        samples.push_back({record.streamId, record.taskId, static_cast<uint16_t>(record.instrId),
                           static_cast<uint16_t>(record.dieId), record.mask, static_cast<uint16_t>(record.channelId),
                           record.remoteRankId});
    }
    return DataInventory::GetInstance().Inject(std::make_shared<std::vector<CcuWaitSignalRow>>(std::move(samples)),
                                               Common::HOST_ID);
}

bool PublishGroupSamples(const std::vector<CCUGroupInfoRecord>& records)
{
    std::vector<CcuGroupInfoRow> samples;
    samples.reserve(records.size());
    for (const auto& record : records)
    {
        samples.push_back({record.streamId, record.taskId, static_cast<uint16_t>(record.instrId),
                           static_cast<uint16_t>(record.dieId), record.reduceOpType, record.inputDataType,
                           record.outputDataType, record.dataSize});
    }
    return DataInventory::GetInstance().Inject(std::make_shared<std::vector<CcuGroupInfoRow>>(std::move(samples)),
                                               Common::HOST_ID);
}

bool SaveTaskData(CcuDbWriter& writer, const std::vector<CCUTaskInfoRecord>& records)
{
    TaskRows rows;
    rows.reserve(records.size());
    for (const auto& record : records)
    {
        rows.emplace_back(record.version, record.workFlowMode, record.itemId, record.groupName, record.rankId,
                          record.rankSize, record.streamId, record.taskId, record.dieId, record.missionId,
                          record.instrId);
    }
    return writer.Save(TABLE_NAME_CCU_TASK_INFO, CCUInfoDB().GetTableCols(TABLE_NAME_CCU_TASK_INFO), rows);
}

bool SaveWaitSignalData(CcuDbWriter& writer, const std::vector<CCUWaitSignalInfoRecord>& records)
{
    WaitSignalRows rows;
    rows.reserve(records.size());
    for (const auto& record : records)
    {
        rows.emplace_back(record.version, record.itemId, record.groupName, record.rankId, record.rankSize,
                          record.workFlowMode, record.streamId, record.taskId, record.dieId, record.instrId,
                          record.missionId, record.ckeId, record.mask, record.channelId, record.remoteRankId);
    }
    return writer.Save(TABLE_NAME_CCU_WAIT_SIGNAL, CCUInfoDB().GetTableCols(TABLE_NAME_CCU_WAIT_SIGNAL), rows);
}

bool SaveGroupData(CcuDbWriter& writer, const std::vector<CCUGroupInfoRecord>& records)
{
    GroupRows rows;
    rows.reserve(records.size());
    for (const auto& record : records)
    {
        rows.emplace_back(record.version, record.itemId, record.groupName, record.rankId, record.rankSize,
                          record.workFlowMode, record.streamId, record.taskId, record.dieId, record.instrId,
                          record.missionId, record.reduceOpType, record.inputDataType, record.outputDataType,
                          record.dataSize, record.channelId, record.remoteRankId);
    }
    return writer.Save(TABLE_NAME_CCU_GROUP, CCUInfoDB().GetTableCols(TABLE_NAME_CCU_GROUP), rows);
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

    const bool hasTask = data.taskSourceParsed || !data.taskRecords.empty();
    const bool hasWait = data.waitSignalSourceParsed || !data.waitSignalRecords.empty();
    const bool hasGroup = data.groupSourceParsed || !data.groupRecords.empty();
    CcuDbWriter writer(Utils::File::PathJoin({sqlitePath, DB_NAME_CCU_ADD_INFO}));
    const bool saved = (!hasTask || SaveTaskData(writer, data.taskRecords)) &&
                       (!hasWait || SaveWaitSignalData(writer, data.waitSignalRecords)) &&
                       (!hasGroup || SaveGroupData(writer, data.groupRecords));
    if (!saved)
    {
        ERROR("Persist CCU add-info failed");
        return false;
    }
    return (!hasWait || PublishWaitSignalSamples(data.waitSignalRecords)) &&
           (!hasGroup || PublishGroupSamples(data.groupRecords));
}

}  // namespace Domain
}  // namespace Analysis
