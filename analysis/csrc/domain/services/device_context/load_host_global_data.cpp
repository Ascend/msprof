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

#include "analysis/csrc/domain/services/device_context/load_host_global_data.h"

#include <memory>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "analysis/csrc/domain/entities/hccl/include/kfc_task.h"
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "analysis/csrc/infrastructure/db/include/database.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/utils/common_constant.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

using namespace Analysis;
using namespace Analysis::Infra;
using namespace Analysis::Utils;
using namespace Analysis::Common;

namespace Analysis
{
namespace Domain
{
namespace
{
using GeHashFormat = std::vector<std::tuple<std::string, std::string>>;
using LogicStreamFormat = std::vector<std::tuple<uint32_t, uint32_t>>;
using Mc2CommInfoDataFormat = std::vector<std::tuple<std::string, int64_t, uint32_t, std::string>>;

const std::string GE_HASH_DB_NAME = "ge_hash.db";
const std::string GE_HASH_TABLE_NAME = "GeHashInfo";
const std::string LOGIC_STREAM_DB_NAME = "ge_logic_stream_info.db";
const std::string LOGIC_STREAM_TABLE_NAME = "GeLogicStreamInfo";
const std::string MC2_COMM_INFO_DB_NAME = "mc2_comm_info.db";
const std::string MC2_COMM_INFO_TABLE_NAME = "Mc2CommInfo";

bool HasTable(const std::string& dbPath, DBRunner& runner, const std::string& tableName)
{
    if (!File::Exist(dbPath))
    {
        WARN("There is no %", dbPath);
        return false;
    }
    if (!runner.CheckTableExists(tableName))
    {
        WARN("There is no %", tableName);
        return false;
    }
    return true;
}
}  // namespace

uint32_t LoadHostGlobalData::ProcessEntry(const Infra::Context& context)
{
    (void)context;
    // 单设备入口（DeviceContextEntry）按设备并发跑多张设备图，HOST 节点会被每张图各调度一次；
    // 因此各 Ensure* 都做 ensure-once：已注册直接成功，Inject 冲突但已有数据也算成功。
    uint32_t result = EnsureGeHashMap();
    result = EnsureStreamMap() | result;
    result = EnsureMc2CommInfo() | result;
    return result;
}

uint32_t LoadHostGlobalData::EnsureGeHashMap()
{
    DataInventory& inventory = DataInventory::GetInstance();
    if (inventory.GetPtr<GeHashMap>(Common::HOST_ID) != nullptr)
    {
        return ANALYSIS_OK;
    }
    GeHashMap hashMap;
    const std::string dbPath = File::PathJoin({profPath_, HOST, SQLITE, GE_HASH_DB_NAME});
    DBRunner dbRunner(dbPath);
    if (HasTable(dbPath, dbRunner, GE_HASH_TABLE_NAME))
    {
        GeHashFormat hashData;
        const std::string sql{"SELECT hash_key, hash_value FROM " + GE_HASH_TABLE_NAME};
        if (!dbRunner.QueryData(sql, hashData))
        {
            ERROR("Failed to obtain data from the % table.", GE_HASH_DB_NAME);
            return ANALYSIS_ERROR;
        }
        for (const auto& item : hashData)
        {
            std::string hashKey;
            std::string hashValue;
            std::tie(hashKey, hashValue) = item;
            hashMap[hashKey] = hashValue;
        }
    }
    std::shared_ptr<GeHashMap> res;
    MAKE_SHARED_RETURN_VALUE(res, GeHashMap, ANALYSIS_ERROR, std::move(hashMap));
    if (!inventory.Inject(std::move(res), Common::HOST_ID))
    {
        if (inventory.GetPtr<GeHashMap>(Common::HOST_ID) != nullptr)
        {
            return ANALYSIS_OK;
        }
        ERROR("Inject GeHashMap failed, host data");
        return ANALYSIS_ERROR;
    }
    return ANALYSIS_OK;
}

uint32_t LoadHostGlobalData::EnsureStreamMap()
{
    DataInventory& inventory = DataInventory::GetInstance();
    if (inventory.GetPtr<StreamMap>(Common::HOST_ID) != nullptr)
    {
        return ANALYSIS_OK;
    }
    StreamMap streamMap;
    const std::string dbPath = File::PathJoin({profPath_, HOST, SQLITE, LOGIC_STREAM_DB_NAME});
    DBRunner dbRunner(dbPath);
    if (HasTable(dbPath, dbRunner, LOGIC_STREAM_TABLE_NAME))
    {
        LogicStreamFormat logicStream;
        const std::string sql = "SELECT physic_stream, logic_stream FROM " + LOGIC_STREAM_TABLE_NAME;
        if (!dbRunner.QueryData(sql, logicStream))
        {
            ERROR("Query logic stream data failed, db path is %", dbPath);
            return ANALYSIS_ERROR;
        }
        size_t duplicates = 0;
        for (const auto& item : logicStream)
        {
            uint32_t physicStream = 0;
            uint32_t logicStreamId = 0;
            std::tie(physicStream, logicStreamId) = item;
            if (streamMap.find(physicStream) == streamMap.end())
            {
                streamMap[physicStream] = logicStreamId;
            }
            else
            {
                ++duplicates;
            }
        }
        if (duplicates != 0)
        {
            // 逐行打 WARN 会刷屏；改为循环结束后汇总一条。
            WARN("logic_stream duplicate rows ignored: %, first occurrence wins.", duplicates);
        }
    }
    std::shared_ptr<StreamMap> res;
    MAKE_SHARED_RETURN_VALUE(res, StreamMap, ANALYSIS_ERROR, std::move(streamMap));
    if (!inventory.Inject(std::move(res), Common::HOST_ID))
    {
        if (inventory.GetPtr<StreamMap>(Common::HOST_ID) != nullptr)
        {
            return ANALYSIS_OK;
        }
        ERROR("Inject StreamMap failed, host data");
        return ANALYSIS_ERROR;
    }
    return ANALYSIS_OK;
}

uint32_t LoadHostGlobalData::EnsureMc2CommInfo()
{
    DataInventory& inventory = DataInventory::GetInstance();
    if (inventory.GetPtr<std::vector<Mc2CommInfo>>(Common::HOST_ID) != nullptr)
    {
        return ANALYSIS_OK;
    }
    std::vector<Mc2CommInfo> commInfo;
    const std::string dbPath = File::PathJoin({profPath_, HOST, SQLITE, MC2_COMM_INFO_DB_NAME});
    DBRunner dbRunner(dbPath);
    if (HasTable(dbPath, dbRunner, MC2_COMM_INFO_TABLE_NAME))
    {
        const std::string sql{"SELECT group_name, rank_size, aicpu_kfc_stream_id, comm_stream_ids FROM " +
                              MC2_COMM_INFO_TABLE_NAME};
        Mc2CommInfoDataFormat result(0);
        if (!dbRunner.QueryData(sql, result))
        {
            ERROR("Failed to obtain data from the % table.", MC2_COMM_INFO_DB_NAME);
            return ANALYSIS_ERROR;
        }
        for (const auto& row : result)
        {
            Mc2CommInfo info;
            std::string commStreamIds;
            std::tie(info.groupName, info.rankSize, info.aicpuKfcStreamId, commStreamIds) = row;
            info.commStreamIds = ParseCommStreamIds(commStreamIds);
            commInfo.emplace_back(std::move(info));
        }
    }
    std::shared_ptr<std::vector<Mc2CommInfo>> data;
    MAKE_SHARED_RETURN_VALUE(data, std::vector<Mc2CommInfo>, ANALYSIS_ERROR, std::move(commInfo));
    if (!inventory.Inject(std::move(data), Common::HOST_ID))
    {
        if (inventory.GetPtr<std::vector<Mc2CommInfo>>(Common::HOST_ID) != nullptr)
        {
            return ANALYSIS_OK;
        }
        ERROR("Inject Mc2CommInfo failed, host data");
        return ANALYSIS_ERROR;
    }
    return ANALYSIS_OK;
}

}  // namespace Domain
}  // namespace Analysis
