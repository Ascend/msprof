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

#include "analysis/csrc/domain/data_process/ai_task/ccu_data_processor.h"

#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/utils/common_constant.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Application;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Common;

bool CCUDataProcessor::ResolveDeviceId(const std::string &devicePath, uint16_t &deviceId)
{
    deviceId = GetDeviceIdByDevicePath(devicePath);
    if (deviceId == INVALID_DEVICE_ID)
    {
        ERROR("The invalid deviceId cannot be identified, device path is %.", devicePath);
        return false;
    }
    return true;
}

bool CCUDataProcessor::LoadTimeContext(CCUTimeContext &timeContext)
{
    if (!Context::GetInstance().GetSyscntConversionParams(timeContext.params, timeContext.deviceId, profPath_))
    {
        ERROR("GetSyscntConversionParams failed, profPath is %, device id is %.", profPath_, timeContext.deviceId);
        return false;
    }
    if (!Context::GetInstance().GetProfTimeRecordInfo(timeContext.record, profPath_, timeContext.deviceId))
    {
        ERROR("GetProfTimeRecordInfo failed, profPath is %, device id is %.", profPath_, timeContext.deviceId);
        return false;
    }
    return true;
}

bool CCUDataProcessor::LoadChannelV62Data(const std::string &devicePath, OriCCUChannelV62Data &channelData)
{
    using RawChannelV62Rows = std::vector<std::tuple<uint16_t, std::string, uint64_t, uint64_t, uint16_t>>;
    DBInfo channelDB(DB_NAME_CCU, TABLE_NAME_CCU_CHANNEL_V62);
    std::string dbPath = Utils::File::PathJoin({devicePath, SQLITE, channelDB.dbName});
    if (!channelDB.ConstructDBRunner(dbPath))
    {
        ERROR("Construct ccu v6.2 channel db runner failed, db path is %.", dbPath);
        return false;
    }
    RawChannelV62Rows rows;
    const std::string sql = "SELECT channel_id, timestamp, avg_delay, max_delay, die_id FROM " + channelDB.tableName +
                            " WHERE timestamp <> '0';";
    if (!QueryCcuTable(dbPath, channelDB, sql, rows, "v6.2 ccu channel"))
    {
        return false;
    }
    if (!Reserve(channelData, channelData.size() + rows.size()))
    {
        return false;
    }
    for (const auto &row : rows)
    {
        CCUChannelV62Sample sample;
        uint64_t avgDelay = 0;
        uint64_t maxDelay = 0;
        std::string syscnt;
        std::tie(sample.channelId, syscnt, avgDelay, maxDelay, sample.dieId) = row;
        if (avgDelay > UINT32_MAX)
        {
            ERROR("v6.2 ccu channel avg delay exceeds the uint32 range, db path is %.", dbPath);
            return false;
        }
        if (maxDelay > UINT32_MAX)
        {
            ERROR("v6.2 ccu channel max delay exceeds the uint32 range, db path is %.", dbPath);
            return false;
        }
        if (StrToU64(sample.syscnt, syscnt) != ANALYSIS_OK)
        {
            ERROR("Invalid v6.2 ccu channel timestamp in %, db path is %.", channelDB.tableName, dbPath);
            return false;
        }
        sample.avgDelay = static_cast<uint32_t>(avgDelay);
        sample.maxDelay = static_cast<uint32_t>(maxDelay);
        channelData.emplace_back(sample);
    }
    return true;
}

double CCUDataProcessor::DurationUs(uint64_t start, uint64_t end, double freq)
{
    // 与 InfoConfReader.duration_from_syscnt 保持相同的换算顺序，避免 CSV 末位差异。
    const double delta = end >= start ? static_cast<double>(end - start) : -static_cast<double>(start - end);
    return delta / (freq * FREQ_TO_MHz) * MICRO_SECOND;
}

bool CCUDataProcessor::LoadChannel(const std::string &devicePath, std::vector<CcuChannelRow> &channelData)
{
    DBInfo channelDB(DB_NAME_CCU, TABLE_NAME_CCU_CHANNEL);
    std::string dbPath = Utils::File::PathJoin({devicePath, SQLITE, channelDB.dbName});
    if (!channelDB.ConstructDBRunner(dbPath))
    {
        ERROR("Construct ccu channel db runner failed.");
        return false;
    }
    std::string channelSql =
        "SELECT channel_id, timestamp, max_bw, min_bw, avg_bw FROM " + channelDB.tableName + " WHERE timestamp <> 0;";
    OriCCUChannelData channelRows;
    if (!QueryCcuTable(dbPath, channelDB, channelSql, channelRows, "ccu channel"))
    {
        return false;
    }
    if (!Reserve(channelData, channelRows.size()))
    {
        return false;
    }
    for (const auto &row : channelRows)
    {
        CcuChannelRow sample;
        std::tie(sample.channelId, sample.timestamp, sample.maxBw, sample.minBw, sample.avgBw) = row;
        channelData.push_back(sample);
    }
    return true;
}

bool CCUDataProcessor::LoadHostAddInfo(std::vector<CcuWaitSignalRow> &waitSignalData,
                                       std::vector<CcuGroupInfoRow> &groupData)
{
    DataInventory &dataInventory = DataInventory::GetInstance();
    // host 侧附加信息整个 profile 只有一份，数据中心键为 Common::HOST_ID；优先取数据中心。
    const auto waitSignalInventory = dataInventory.GetPtr<std::vector<CcuWaitSignalRow>>(Common::HOST_ID);
    const auto groupInventory = dataInventory.GetPtr<std::vector<CcuGroupInfoRow>>(Common::HOST_ID);
    if (waitSignalInventory != nullptr)
    {
        waitSignalData = *waitSignalInventory;
    }
    if (groupInventory != nullptr)
    {
        groupData = *groupInventory;
    }
    if (waitSignalInventory != nullptr && groupInventory != nullptr)
    {
        return true;
    }
    // 数据中心缺失的表按原有 DB 路径补齐。
    DBInfo waitSignalDB(DB_NAME_CCU_ADD_INFO, TABLE_NAME_CCU_WAIT_SIGNAL);
    DBInfo groupDB(DB_NAME_CCU_ADD_INFO, TABLE_NAME_CCU_GROUP);
    std::string dbPath = Utils::File::PathJoin({profPath_, HOST, SQLITE, DB_NAME_CCU_ADD_INFO});
    if (!waitSignalDB.ConstructDBRunner(dbPath) || !groupDB.ConstructDBRunner(dbPath))
    {
        ERROR("Construct ccu add info db runner failed.");
        return false;
    }
    if (waitSignalInventory == nullptr)
    {
        const std::string waitSql =
            "SELECT stream_id, task_id, instr_id, die_id, mask, channel_id, COALESCE(remote_rank_id, " +
            std::to_string(UINT32_MAX) + ") FROM " + waitSignalDB.tableName + " ORDER BY rowid;";
        OriCCUWaitSignalData waitSignalRows;
        if (!QueryCcuTable(dbPath, waitSignalDB, waitSql, waitSignalRows, "ccu wait signal"))
        {
            return false;
        }
        waitSignalData.clear();
        if (!Reserve(waitSignalData, waitSignalRows.size()))
        {
            ERROR("Reserve ccu wait signal samples failed, db path is %.", dbPath);
            return false;
        }
        for (const auto &row : waitSignalRows)
        {
            CcuWaitSignalRow sample;
            std::tie(sample.streamId, sample.taskId, sample.instrId, sample.dieId, sample.mask, sample.channelId,
                     sample.remoteRankId) = row;
            waitSignalData.push_back(sample);
        }
    }
    if (groupInventory == nullptr)
    {
        std::string groupSql =
            "SELECT stream_id, task_id, instr_id, die_id, CAST(reduce_op_type AS TEXT), "
            "CAST(input_data_type AS TEXT), CAST(output_data_type AS TEXT), data_size "
            "FROM " +
            groupDB.tableName + ";";
        OriCCUGroupData groupRows;
        if (!QueryCcuTable(dbPath, groupDB, groupSql, groupRows, "ccu group"))
        {
            return false;
        }
        groupData.clear();
        if (!Reserve(groupData, groupRows.size()))
        {
            ERROR("Reserve ccu group samples failed, db path is %.", dbPath);
            return false;
        }
        for (const auto &row : groupRows)
        {
            CcuGroupInfoRow sample;
            std::tie(sample.streamId, sample.taskId, sample.instrId, sample.dieId, sample.reduceOpType,
                     sample.inputDataType, sample.outputDataType, sample.dataSize) = row;
            groupData.push_back(sample);
        }
    }
    return true;
}
}  // namespace Domain
}  // namespace Analysis
