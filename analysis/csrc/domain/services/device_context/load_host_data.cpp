/*
 * -------------------------------------------------------------------------
 * This file is part of the MindStudio project.
 * Copyright (c) 2025 Huawei Technologies Co.,Ltd.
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

#include "analysis/csrc/domain/services/device_context/load_host_data.h"

#include <string>

#include "analysis/csrc/domain/entities/hal/include/device_task.h"
#include "analysis/csrc/domain/entities/hal/include/hal_host_hash.h"
#include "analysis/csrc/domain/entities/hccl/include/hccl_task.h"
#include "analysis/csrc/domain/entities/hccl/include/kfc_task.h"
#include "analysis/csrc/domain/services/device_context/device_context.h"
#include "analysis/csrc/domain/services/modeling/include/log_modeling.h"
#include "analysis/csrc/infrastructure/db/include/database.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/resource/chip_id.h"

using namespace Analysis;
using namespace Analysis::Infra;
using namespace Utils;
using namespace Analysis::Common;

namespace Analysis
{
namespace Domain
{

const std::string HOST_TASK_TABLE = "HostTask";
const std::string TASK_INFO_TABLE = "TaskInfo";
const std::string HCCL_OP_TABLE = "HCCLOP";
const std::string HCCL_TASK_TABLE = "HCCLTask";
const std::string GE_HASH_INFO_TABLE = "GeHashInfo";
const std::string AICPU_KERNEL = "AicpuKernel";
const std::string MC2_COMM_INFO_TABLE = "Mc2CommInfo";

// 与 DeviceContext::isChipV6() 保持一致；装载 host 数据时只有 chipId，没有 DeviceContext。
inline bool IsChipV6(uint32_t chipId)
{
    return chipId == CHIP_V6_1_0 || chipId == CHIP_V6_1_1 || chipId == CHIP_V6_2_0;
}
using OriDataFormat = std::vector<std::tuple<uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t>>;
using RuntimeOriDataFormat = std::vector<std::tuple<uint32_t, int32_t, uint32_t, uint32_t, std::string, uint64_t,
                                                    std::string, std::string, int64_t, uint16_t>>;
using HcclTaskOriDataFormat =
    std::vector<std::tuple<uint64_t, int32_t, std::string, std::string, int32_t, uint64_t, int64_t, uint32_t, uint32_t,
                           uint32_t, uint32_t, uint16_t, uint16_t, int64_t, int64_t, uint32_t, std::string, double,
                           std::string, std::string, std::string, std::string, int64_t>>;
using GeHashFormat = std::vector<std::tuple<std::string, std::string>>;
using HcclOpOriDataFormat =
    std::vector<std::tuple<uint16_t, uint64_t, int32_t, uint32_t, std::string, std::string, std::string, int64_t,
                           int32_t, int32_t, std::string, std::string, uint64_t, std::string, std::string>>;
using AicpuOpNameDataFormat = std::vector<std::tuple<uint32_t, uint32_t, uint32_t, uint32_t, std::string>>;
using Mc2CommInfoDataFormat = std::vector<std::tuple<std::string, int64_t, uint32_t, std::string>>;
using TaskOpOriDataFormat = std::vector<std::tuple<std::string, uint32_t, uint32_t>>;
bool CheckPathAndTableExists(const std::string& path, DBRunner& dbRunner, const std::string& tableName)
{
    if (!File::Exist(path))
    {
        WARN("There is no %", path);
        return false;
    }
    if (!dbRunner.CheckTableExists(tableName))
    {
        WARN("There is no %", tableName);
        return false;
    }
    return true;
}

uint32_t ReadHostGEInfo(const HostDataTarget& target)
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    GEInfoDB geInfoDb;
    auto hostPath = target.devicePath;
    std::string hostDbDirectory = Utils::File::PathJoin({hostPath, "..", HOST, SQLITE, geInfoDb.GetDBName()});
    DBRunner hostGeInfoDBRunner(hostDbDirectory);
    if (!CheckPathAndTableExists(hostDbDirectory, hostGeInfoDBRunner, TASK_INFO_TABLE))
    {
        return ANALYSIS_OK;
    }
    std::string sql{
        "SELECT stream_id, batch_id, task_id, context_id, block_num, "
        "mix_block_num FROM TaskInfo where device_id = " +
        std::to_string(target.sqlDeviceId)};
    OriDataFormat result;
    bool rc = hostGeInfoDBRunner.QueryData(sql, result);
    if (!rc)
    {
        ERROR("Failed to obtain data from the % table.", geInfoDb.GetDBName());
        return ANALYSIS_ERROR;
    }
    int noExistCNt = 0;
    auto deviceTaskMap = dataInventory.GetCopy<std::map<TaskId, std::vector<DeviceTask>>>(target.inventoryKey);
    if (deviceTaskMap == nullptr)
    {
        return ANALYSIS_ERROR;
    }
    bool isChipV6 = IsChipV6(target.chipId);
    // map 按设备隔离；当前 parser 的 key.deviceId 默认为 0，此处取 map 内的值而非实际设备号
    const uint16_t mapDeviceId = deviceTaskMap->empty() ? 0 : deviceTaskMap->begin()->first.deviceId;
    for (auto row : result)
    {
        uint32_t stream_id, batch_id, task_id, context_id, blockNum, mixBlockNum;
        std::tie(stream_id, batch_id, task_id, context_id, blockNum, mixBlockNum) = row;
        bool found = false;
        if (isChipV6)
        {
            // chipV6 只按 taskId 匹配。TaskId 的比较键为
            // (deviceId, taskId, streamId, contextId, batchId)，相同 taskId 的节点在 map 中连续，
            // 因此用下界定位首个节点后顺序遍历即可，复杂度 O(logN + 命中数)。
            // 原实现对每行 TaskInfo 完整遍历 deviceTaskMap，为 O(行数 * map大小)，大数据量下是耗时热点。
            auto it = deviceTaskMap->lower_bound(TaskId{0, 0, task_id, 0, mapDeviceId});
            for (; it != deviceTaskMap->end() && it->first.taskId == task_id; ++it)
            {
                for (auto& deviceTask : it->second)
                {
                    deviceTask.blockNum = (uint16_t)blockNum;
                    deviceTask.mixBlockNum = (uint16_t)mixBlockNum;
                }
                found = true;
            }
        }
        else
        {
            TaskId id = {stream_id, batch_id, task_id, context_id};
            auto item = deviceTaskMap->find(id);
            if (item != deviceTaskMap->end())
            {
                for (auto& deviceTask : item->second)
                {
                    deviceTask.blockNum = (uint16_t)blockNum;
                    deviceTask.mixBlockNum = (uint16_t)mixBlockNum;
                }
                found = true;
            }
        }
        if (!found)
        {
            noExistCNt++;
        }
    }
    INFO("Read host GE info % not in table.", noExistCNt);
    if (!dataInventory.Replace(std::move(deviceTaskMap), target.inventoryKey))
    {
        ERROR("Write back deviceTaskMap failed.");
        return ANALYSIS_ERROR;
    }
    return ANALYSIS_OK;
}

bool LoadHostData::ReadHostRuntimeFromDB(std::string& profPath, TaskId2HostTask& hostRuntime,
                                         const std::vector<std::string>& deviceIds)
{
    RuntimeDB runtimeDb;
    std::string hostDbDirectory = File::PathJoin({profPath, HOST, SQLITE, runtimeDb.GetDBName()});
    DBRunner hostRuntimeDBRunner(hostDbDirectory);

    if (!CheckPathAndTableExists(hostDbDirectory, hostRuntimeDBRunner, HOST_TASK_TABLE))
    {
        return true;  // 如果路径和表不存在，返回true表示没有错误，但hostRuntime为空
    }

    std::string sql{
        "SELECT stream_id, request_id, batch_id, task_id, context_ids, "
        "model_id, task_type, kernel_name, connection_id, device_id FROM HostTask"};
    if (!deviceIds.empty())
    {
        sql += " WHERE device_id IN (" + Join(deviceIds, ",") + ")";
    }
    RuntimeOriDataFormat result(0);
    bool rc = hostRuntimeDBRunner.QueryData(sql, result);
    if (!rc)
    {
        ERROR("Failed to obtain data from the % table.", runtimeDb.GetDBName());
        return false;
    }

    for (const auto& row : result)
    {
        uint32_t context_id_u32;
        std::string task_type, kernel_name, context_id;
        HostTask hostTask;
        std::tie(hostTask.streamId, hostTask.requestId, hostTask.batchId, hostTask.taskId, context_id, hostTask.modelId,
                 hostTask.taskTypeStr, hostTask.kernelNameStr, hostTask.connectionId, hostTask.deviceId) = row;
        StrToU32(context_id_u32, context_id);
        TaskId id = {hostTask.streamId, hostTask.batchId, hostTask.taskId, context_id_u32};
        hostTask.contextId = context_id_u32;
        hostRuntime[id].push_back(hostTask);
    }
    return true;
}

bool ReadTaskOpName(DBRunner& runner, bool hostNames, uint16_t deviceId, TaskOpMap& names)
{
    std::string sql{"SELECT op_name, task_id, stream_id FROM " + TASK_INFO_TABLE};
    if (hostNames)
    {
        sql += " WHERE device_id = " + std::to_string(deviceId);
    }
    sql += " ORDER BY rowid";
    TaskOpOriDataFormat ops;
    if (!runner.QueryData(sql, ops))
    {
        ERROR("Failed to obtain data from the % table.", TASK_INFO_TABLE);
        return false;
    }
    for (const auto& op : ops)
    {
        std::string opName;
        uint32_t taskId = 0;
        uint32_t streamId = 0;
        std::tie(opName, taskId, streamId) = op;
        names[{taskId, streamId}] = opName;
    }
    return true;
}

bool LoadHostData::ReadTaskOpMapFromDB(const std::string& profPath, const std::string& devicePath, uint16_t deviceId,
                                       TaskOpMap& names)
{
    GEInfoDB geInfoDb;
    // 设备级 ge_info.db 优先，缺失时回退到 host 级 ge_info.db。
    std::string dbPath = File::PathJoin({devicePath, SQLITE, geInfoDb.GetDBName()});
    DBRunner deviceRunner(dbPath);
    if (CheckPathAndTableExists(dbPath, deviceRunner, TASK_INFO_TABLE))
    {
        return ReadTaskOpName(deviceRunner, false, deviceId, names);
    }
    dbPath = File::PathJoin({profPath, HOST, SQLITE, geInfoDb.GetDBName()});
    DBRunner hostRunner(dbPath);
    if (!CheckPathAndTableExists(dbPath, hostRunner, TASK_INFO_TABLE))
    {
        return true;  // 无 ge_info.db/TaskInfo，不视为错误
    }
    return ReadTaskOpName(hostRunner, true, deviceId, names);
}

uint32_t ReadHostRuntime(const HostDataTarget& target)
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    TaskId2HostTask hostRuntime;
    std::string profPath = File::PathJoin({target.devicePath, ".."});
    if (!LoadHostData::ReadHostRuntimeFromDB(profPath, hostRuntime, {std::to_string(target.sqlDeviceId)}))
    {
        return ANALYSIS_ERROR;
    }
    std::shared_ptr<HostStreamInfo> streamIdInfo;
    MAKE_SHARED_RETURN_VALUE(streamIdInfo, HostStreamInfo, ANALYSIS_ERROR);
    if (IsChipV6(target.chipId))
    {
        for (auto& task : hostRuntime)
        {
            streamIdInfo->streamIdMap.emplace(task.first.taskId, task.first.streamId);
        }
    }
    dataInventory.Inject(std::move(streamIdInfo), target.inventoryKey);
    std::shared_ptr<TaskId2HostTask> data;
    MAKE_SHARED_RETURN_VALUE(data, TaskId2HostTask, ANALYSIS_ERROR, std::move(hostRuntime));
    dataInventory.Inject(std::move(data), target.inventoryKey);
    return ANALYSIS_OK;
}

uint32_t ReadHcclOp(const HostDataTarget& target)
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    HCCLDB hcclDb;
    auto hostPath = target.devicePath;
    std::string hostDbDirectory = Utils::File::PathJoin({hostPath, "..", HOST, SQLITE, hcclDb.GetDBName()});
    DBRunner hostHcclDBRunner(hostDbDirectory);
    std::string sql{
        "SELECT device_id, model_id, index_id, thread_id, op_name, task_type, op_type, "
        "connection_id, relay, retry, data_type, alg_type, count, group_name, kfc_connection_ids from HCCLOP "
        "where device_id = "};
    sql += std::to_string(target.sqlDeviceId);
    std::vector<HcclOp> ans;
    std::shared_ptr<std::vector<HcclOp>> data;
    if (!CheckPathAndTableExists(hostDbDirectory, hostHcclDBRunner, HCCL_OP_TABLE))
    {
        MAKE_SHARED_RETURN_VALUE(data, std::vector<HcclOp>, ANALYSIS_ERROR, std::move(ans));
        dataInventory.Inject(std::move(data), target.inventoryKey);
        return ANALYSIS_OK;
    }
    HcclOpOriDataFormat result(0);
    bool rc = hostHcclDBRunner.QueryData(sql, result);
    if (!rc)
    {
        ERROR("Failed to obtain data from the % table.", hcclDb.GetDBName());
        return ANALYSIS_ERROR;
    }
    for (auto row : result)
    {
        uint16_t deviceId;
        uint64_t modelId, count;
        int32_t indexId, relay, retry;
        uint32_t threadId;
        std::string opName, taskType, opType, dataType, algType, groupName, kfcConnectionIds;
        int64_t connectionId;
        std::tie(deviceId, modelId, indexId, threadId, opName, taskType, opType, connectionId, relay, retry, dataType,
                 algType, count, groupName, kfcConnectionIds) = row;
        HcclOp hcclOp{modelId, connectionId, count,  indexId,  threadId, relay,     retry,           deviceId,
                      opName,  taskType,     opType, dataType, algType,  groupName, kfcConnectionIds};
        ans.emplace_back(std::move(hcclOp));
    }
    MAKE_SHARED_RETURN_VALUE(data, std::vector<HcclOp>, ANALYSIS_ERROR, std::move(ans));
    dataInventory.Inject(std::move(data), target.inventoryKey);
    return ANALYSIS_OK;
}

uint32_t ReadHcclTask(const HostDataTarget& target)
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    HCCLDB hcclDb;
    auto hostPath = target.devicePath;
    std::string hostDbDirectory = Utils::File::PathJoin({hostPath, "..", HOST, SQLITE, hcclDb.GetDBName()});
    DBRunner hostHcclDBRunner(hostDbDirectory);
    std::string sql{
        "SELECT model_id, index_id, name, group_name, plane_id, timestamp, op_id, stream_id, task_id, "
        "context_id, batch_id, device_id, is_master, local_rank, remote_rank, thread_id, transport_type, "
        "size, data_type, link_type, notify_id, rdma_type, rank_size from HCCLTask where device_id = "};
    sql += std::to_string(target.sqlDeviceId);
    std::vector<HcclTask> ans;
    std::shared_ptr<std::vector<HcclTask>> data;
    if (!CheckPathAndTableExists(hostDbDirectory, hostHcclDBRunner, HCCL_TASK_TABLE))
    {
        MAKE_SHARED_RETURN_VALUE(data, std::vector<HcclTask>, ANALYSIS_ERROR, std::move(ans));
        dataInventory.Inject(std::move(data), target.inventoryKey);
        return ANALYSIS_OK;
    }
    HcclTaskOriDataFormat result(0);
    bool rc = hostHcclDBRunner.QueryData(sql, result);
    if (!rc)
    {
        ERROR("Failed to obtain data from the % table.", hcclDb.GetDBName());
        return ANALYSIS_ERROR;
    }
    for (const auto& row : result)
    {
        uint64_t modelId, timestamp;
        int32_t indexId, planeId;
        std::string name, groupName, transportType, dataType, linkType, rdmaType, notifyId;
        double size;
        uint32_t streamId, contextId, threadId, taskId, batchId;
        int64_t localRank, remoteRank, rankSize;
        uint16_t deviceId, isMaster;
        int64_t opId;
        std::tie(modelId, indexId, name, groupName, planeId, timestamp, opId, streamId, taskId, contextId, batchId,
                 deviceId, isMaster, localRank, remoteRank, threadId, transportType, size, dataType, linkType, notifyId,
                 rdmaType, rankSize) = row;
        HcclTask hcclTask{modelId, timestamp, localRank,     remoteRank, rankSize, opId,     size,     indexId,
                          planeId, streamId,  taskId,        contextId,  batchId,  threadId, deviceId, isMaster,
                          name,    groupName, transportType, dataType,   linkType, notifyId, rdmaType};
        ans.emplace_back(std::move(hcclTask));
    }
    MAKE_SHARED_RETURN_VALUE(data, std::vector<HcclTask>, ANALYSIS_ERROR, std::move(ans));
    dataInventory.Inject(std::move(data), target.inventoryKey);
    return ANALYSIS_OK;
}

uint32_t ReadHash(const HostDataTarget& target)
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    // 写方（HostC 落库节点 HashDBDumper）已把落库行发布到数据中心：优先用样本聚合，
    // 免去「写完立即读回中间库」；与 hash_init_processor 同构，两个入口谁先跑都只读样本。
    const auto hashSamples = dataInventory.GetPtr<std::vector<HostGeHashRow>>(Common::HOST_ID);
    if (hashSamples != nullptr)
    {
        GeHashMap hashMap;
        // 与读库路径语义完全一致：按落库行序逐行赋值，同一 key 后出现者覆盖先出现者。
        for (const auto& sample : *hashSamples)
        {
            hashMap[sample.hashKey] = sample.hashValue;
        }
        std::shared_ptr<GeHashMap> sampleRes;
        MAKE_SHARED_RETURN_VALUE(sampleRes, GeHashMap, ANALYSIS_ERROR, std::move(hashMap));
        dataInventory.InjectIfAbsent(std::move(sampleRes), Common::HOST_ID);
        return ANALYSIS_OK;
    }
    // 全局 GeHashMap 已由另一入口注册时不再重复读 ge_hash.db。
    if (dataInventory.GetPtr<GeHashMap>(Common::HOST_ID) != nullptr)
    {
        return ANALYSIS_OK;
    }
    HashDB hashDb;
    auto hostPath = target.devicePath;
    std::string hostDbDirectory = Utils::File::PathJoin({hostPath, "..", HOST, SQLITE, hashDb.GetDBName()});
    DBRunner hostHashDBRunner(hostDbDirectory);
    std::string sql{"SELECT hash_key, hash_value FROM " + GE_HASH_INFO_TABLE};
    GeHashMap hashMap;
    std::shared_ptr<GeHashMap> res;
    if (!CheckPathAndTableExists(hostDbDirectory, hostHashDBRunner, GE_HASH_INFO_TABLE))
    {
        MAKE_SHARED_RETURN_VALUE(res, GeHashMap, ANALYSIS_ERROR, std::move(hashMap));
        // 全局数据统一用 HOST_ID；首写生效，避免与 hash_init_processor 重复注册同一类型
        dataInventory.InjectIfAbsent(std::move(res), Common::HOST_ID);
        return ANALYSIS_OK;
    }
    GeHashFormat hashData;
    if (!hostHashDBRunner.QueryData(sql, hashData))
    {
        ERROR("Failed to obtain data from the % table.", hashDb.GetDBName());
        return ANALYSIS_ERROR;
    }
    for (auto& item : hashData)
    {
        hashMap[std::get<0>(item)] = std::get<1>(item);
    }
    MAKE_SHARED_RETURN_VALUE(res, GeHashMap, ANALYSIS_ERROR, std::move(hashMap));
    dataInventory.InjectIfAbsent(std::move(res), Common::HOST_ID);
    return ANALYSIS_OK;
}

uint32_t ReadAicpuKernelOps(const HostDataTarget& target)
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    GEInfoDB geInfoDb;
    auto hostPath = target.devicePath;
    std::string hostDbDirectory = Utils::File::PathJoin({hostPath, "..", HOST, SQLITE, geInfoDb.GetDBName()});
    DBRunner hostGeInfoDBRunner(hostDbDirectory);
    AicpuOpNameMap opNameByTask;
    std::shared_ptr<AicpuOpNameMap> data;
    if (!CheckPathAndTableExists(hostDbDirectory, hostGeInfoDBRunner, TASK_INFO_TABLE))
    {
        MAKE_SHARED_RETURN_VALUE(data, AicpuOpNameMap, ANALYSIS_ERROR, std::move(opNameByTask));
        dataInventory.Inject(std::move(data), target.inventoryKey);
        return ANALYSIS_OK;
    }
    std::string sql{"SELECT stream_id, batch_id, task_id, context_id, op_name FROM TaskInfo WHERE device_id = " +
                    std::to_string(target.sqlDeviceId) + " AND op_name LIKE '%" + AICPU_KERNEL + "%'"};
    AicpuOpNameDataFormat result(0);
    if (!hostGeInfoDBRunner.QueryData(sql, result))
    {
        ERROR("Failed to obtain data from the % table.", geInfoDb.GetDBName());
        return ANALYSIS_ERROR;
    }
    for (const auto& row : result)
    {
        uint32_t streamId, batchId, taskId, contextId;
        std::string opName;
        std::tie(streamId, batchId, taskId, contextId, opName) = row;
        opNameByTask.emplace(TaskId(streamId, batchId, taskId, contextId), opName);
    }
    MAKE_SHARED_RETURN_VALUE(data, AicpuOpNameMap, ANALYSIS_ERROR, std::move(opNameByTask));
    dataInventory.Inject(std::move(data), target.inventoryKey);
    return ANALYSIS_OK;
}

uint32_t ReadMc2CommInfo(const HostDataTarget& target)
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    Mc2CommInfoDB mc2CommInfoDb;
    auto hostPath = target.devicePath;
    std::string hostDbDirectory = Utils::File::PathJoin({hostPath, "..", HOST, SQLITE, mc2CommInfoDb.GetDBName()});
    DBRunner mc2CommInfoDBRunner(hostDbDirectory);
    std::vector<Mc2CommInfo> commInfo;
    std::shared_ptr<std::vector<Mc2CommInfo>> data;
    if (!CheckPathAndTableExists(hostDbDirectory, mc2CommInfoDBRunner, MC2_COMM_INFO_TABLE))
    {
        MAKE_SHARED_RETURN_VALUE(data, std::vector<Mc2CommInfo>, ANALYSIS_ERROR, std::move(commInfo));
        dataInventory.InjectIfAbsent(std::move(data), Common::HOST_ID);
        return ANALYSIS_OK;
    }
    std::string sql{"SELECT group_name, rank_size, aicpu_kfc_stream_id, comm_stream_ids FROM Mc2CommInfo"};
    Mc2CommInfoDataFormat result(0);
    if (!mc2CommInfoDBRunner.QueryData(sql, result))
    {
        ERROR("Failed to obtain data from the % table.", mc2CommInfoDb.GetDBName());
        return ANALYSIS_ERROR;
    }
    for (const auto& row : result)
    {
        Mc2CommInfo info;
        std::string commStreamIds;
        std::tie(info.groupName, info.rankSize, info.aicpuKfcStreamId, commStreamIds) = row;
        for (const auto& streamId : Split(commStreamIds, ","))
        {
            if (streamId.empty())
            {
                continue;
            }
            uint32_t id = 0;
            if (StrToU32(id, streamId) != ANALYSIS_OK)
            {
                WARN("comm_stream_ids contains invalid number: %", streamId);
                continue;
            }
            info.commStreamIds.emplace_back(id);
        }
        commInfo.emplace_back(std::move(info));
    }
    MAKE_SHARED_RETURN_VALUE(data, std::vector<Mc2CommInfo>, ANALYSIS_ERROR, std::move(commInfo));
    dataInventory.InjectIfAbsent(std::move(data), Common::HOST_ID);
    return ANALYSIS_OK;
}

uint32_t LoadHostData::ProcessEntry(const Infra::Context& context)
{
    const auto& deviceContext = dynamic_cast<const DeviceContext&>(context);
    DeviceInfo deviceInfo{};
    deviceContext.Getter(deviceInfo);
    HostDataTarget target;
    target.devicePath = deviceContext.GetDeviceFilePath();
    target.chipId = deviceContext.GetChipID();
    target.sqlDeviceId = deviceInfo.deviceId;
    target.inventoryKey = deviceContext.GetDeviceId();
    if (gate_ == nullptr)
    {
        // 单设备入口（旧接口/单测）：直接按传入的 context 装载。
        return LoadDeviceHostData(target) | LoadGlobalHostData(target);
    }
    // 拓扑里本节点每个设备都会实例化一次，但 host 全局表整个 profile 只有一份，由首个执行到的
    // 实例装载一次并共享结果；设备级数据仍由各设备节点读取本设备的行，避免提前修改其它设备数据。
    std::call_once(gate_->flag, [this, target]()
                   { gate_->status.store(static_cast<int>(LoadGlobalHostData(target)), std::memory_order_release); });
    const int globalStatus = gate_->status.load(std::memory_order_acquire);
    if (globalStatus != ANALYSIS_OK)
    {
        ERROR("Load host global data failed, deviceId: %, path is %.", target.sqlDeviceId, target.devicePath);
        return static_cast<uint32_t>(globalStatus);
    }
    return LoadDeviceHostData(target);
}

uint32_t LoadHostData::LoadDeviceHostData(const HostDataTarget& target) const
{
    return ReadHostRuntime(target) | ReadHostGEInfo(target) | ReadHcclTask(target) | ReadHcclOp(target) |
           ReadAicpuKernelOps(target);
}

uint32_t LoadHostData::LoadGlobalHostData(const HostDataTarget& target) const
{
    return ReadHash(target) | ReadMc2CommInfo(target);
}

}  // namespace Domain
}  // namespace Analysis
