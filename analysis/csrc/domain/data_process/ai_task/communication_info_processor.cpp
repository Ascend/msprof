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
#include "communication_info_processor.h"

#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_hccl.h"
#include "analysis/csrc/domain/services/environment/context.h"

namespace Analysis
{
namespace Domain
{
using namespace Environment;
using namespace Analysis::Utils;
using namespace Analysis::Common;
using namespace Analysis::Application;
namespace
{
// groupName 依据hash进行转换，对于无hash的数据，直接取用hash值（即groupName）进行转换
std::string GetGroupNameValue(const std::string& groupName, GeHashMap& hashMap)
{
    if (groupName != NA && Utils::IsNumber(groupName))
    {
        if (hashMap.find(groupName) != hashMap.end())
        {
            return hashMap[groupName];
        }
    }
    return groupName;
}

// 交接结构体（HcclTaskRow / KfcTaskRow）-> 业务结构体的唯一一份映射实现。
// 两种样本类型字段同名（宽度与各自 SELECT 列序一致），用模板共用同一份转换逻辑，
// 保证「数据中心路径」与「中间库回退路径」的转换结果逐字段一致。
template <typename TaskSampleT>
CommunicationTaskData BuildTaskData(const TaskSampleT& oriData, const Utils::ProfTimeRecord& timeRecord,
                                    GeHashMap& hashMap, uint16_t deviceId, HcclType type)
{
    CommunicationTaskData taskData;
    HPFloat timestampFp{oriData.timestamp};
    HPFloat durationFp{oriData.duration};
    taskData.modelId = oriData.modelId;
    taskData.hcclName = oriData.hcclName;
    taskData.planeId = oriData.planeId;
    taskData.streamId = oriData.streamId;
    taskData.taskId = oriData.taskId;
    taskData.srcRank = oriData.localRank;
    taskData.dstRank = oriData.remoteRank;
    taskData.transportType = oriData.transportType;
    taskData.size = oriData.size;
    taskData.dataType = oriData.dataType;
    taskData.linkType = oriData.linkType;
    taskData.contextId = oriData.contextId;
    taskData.notifyId = oriData.notifyId;
    taskData.batchId = oriData.batchId;
    taskData.rdmaType = oriData.rdmaType;
    taskData.timestamp = GetLocalTime(timestampFp, timeRecord).Uint64();
    taskData.duration = durationFp.Uint64();
    taskData.opId = oriData.opId;
    taskData.bandwidth = oriData.bandwidth;
    taskData.isMaster = oriData.isMaster;
    taskData.iterId = oriData.iterId;
    taskData.groupName = GetGroupNameValue(oriData.groupName, hashMap);
    taskData.taskType = taskData.hcclName;
    // source 从数据中来：KfcTask 的 source 列记录该行是 HCCL 还是 MC2，不能一律按默认类型硬标；
    // 仅当数据中 source 缺失(INVALID)时才回退到入参 type
    taskData.source =
        (oriData.source == static_cast<int32_t>(HcclType::INVALID)) ? type : static_cast<HcclType>(oriData.source);
    taskData.deviceId = deviceId;
    return taskData;
}

// 交接结构体（HcclOpRow / KfcOpRow）-> 业务结构体的唯一一份映射实现，语义同 BuildTaskData
template <typename OpSampleT>
CommunicationOpData BuildOpData(const OpSampleT& oriData, const Utils::ProfTimeRecord& timeRecord, GeHashMap& hashMap,
                                uint16_t deviceId, HcclType type)
{
    CommunicationOpData opData;
    HPFloat startFp{oriData.start};
    HPFloat endFp{oriData.end};
    opData.connectionId = oriData.connectionId;
    opData.opName = oriData.opName;
    opData.relay = oriData.relay;
    opData.retry = oriData.retry;
    opData.dataType = oriData.dataType;
    opData.algType = oriData.algType;
    opData.count = oriData.count;
    opData.opType = oriData.opType;
    opData.modelId = oriData.modelId;
    opData.rankSize = oriData.rankSize;
    opData.iterId = oriData.iterId;
    opData.timestamp = Utils::GetLocalTime(startFp, timeRecord).Uint64();
    opData.end = Utils::GetLocalTime(endFp, timeRecord).Uint64();
    opData.groupName = GetGroupNameValue(oriData.groupName, hashMap);
    // source 从数据中来：KfcOP 的 source 列记录该行是 HCCL 还是 MC2，不能一律按默认类型硬标
    opData.source =
        (oriData.source == static_cast<int32_t>(HcclType::INVALID)) ? type : static_cast<HcclType>(oriData.source);
    opData.deviceId = deviceId;
    return opData;
}
}  // namespace

CommunicationInfoProcessor::CommunicationInfoProcessor(const std::string& profPaths) : DataProcessor(profPaths) {}

bool CommunicationInfoProcessor::Process()
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    CommunicationData communicationData;
    auto deviceList = Utils::File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX);
    bool flag = true;
    auto hashMap = dataInventory.GetPtr<GeHashMap>(HOST_ID);
    if (hashMap == nullptr)
    {
        ERROR("Can't get hash data.");
        return false;
    }
    communicationData.hashMap = *hashMap;
    // 数据中心已有该类型数据时一次性取出全部设备（不再按 deviceId 逐个查中间库），
    // 逐设备补时间上下文并格式化；数据中心没有的设备再回退读中间库。
    InventoryHcclData inventory;
    flag = LoadInventoryData(communicationData, inventory) && flag;
    for (const auto& devicePath : deviceList)
    {
        communicationData.deviceId = Utils::GetDeviceIdByDevicePath(devicePath);
        if (!Context::GetInstance().GetProfTimeRecordInfo(communicationData.timeRecord, profPath_,
                                                          communicationData.deviceId))
        {
            ERROR(
                "Failed to obtain the time in start_info and end_info. "
                "Path is %, device id is %.",
                profPath_, communicationData.deviceId);
            flag = false;
            continue;
        }
        flag = ProcessOneDevice(devicePath, communicationData, inventory) && flag;
    }
    // 数据中心有数据但本地无对应设备目录时（正常流程不会出现），仍按数据中心数据导出，避免丢数据
    AppendInventoryOnlyData(communicationData, inventory);
    FillDpuHcclFlowId(communicationData.resTaskData);
    if (!SaveToDataInventory<CommunicationTaskData>(std::move(communicationData.resTaskData),
                                                    TABLE_NAME_COMMUNICATION_TASK_INFO))
    {
        ERROR("Save data failed, %.", TABLE_NAME_COMMUNICATION_TASK_INFO);
        return false;
    }
    if (!SaveToDataInventory<CommunicationOpData>(std::move(communicationData.resOpData), TABLE_NAME_COMMUNICATION_OP))
    {
        ERROR("Save data failed, %.", TABLE_NAME_COMMUNICATION_OP);
        return false;
    }
    return flag;
}

OriTaskDataFormat CommunicationInfoProcessor::LoadTaskData(const DBInfo& taskSingleDevice, bool needSource)
{
    OriTaskDataFormat oriTaskData;
    // needSource=true（KfcTask）时 SELECT 追加 source 列，逐行记录该算子是 HCCL 还是 MC2；
    // HCCL 表无 source 列，不加该列，tuple 末尾 source 元素恒为 0(=HCCL)
    std::string sql{
        "SELECT model_id, hccl_name, group_name, plane_id, stream_id, task_id, local_rank, "
        "remote_rank, transport_type, size, data_type, link_type, context_id, notify_id, batch_id, "
        "rdma_type, timestamp, duration, op_id, bandwidth, is_master, iter_id" +
        std::string(needSource ? ", source" : "") + " FROM " + taskSingleDevice.tableName};
    if (!taskSingleDevice.dbRunner->QueryData(sql, oriTaskData))
    {
        ERROR("Failed to obtain data from the % table.", taskSingleDevice.tableName);
    }
    return oriTaskData;
}

OriOpDataFormat CommunicationInfoProcessor::LoadOpData(const DBInfo& opSingleDevice, bool needSource)
{
    OriOpDataFormat oriOpData;
    // needSource=true（KfcOP）时 SELECT 追加 source 列；HCCL 表无该列，该元素恒为 0(=HCCL)
    std::string sql{
        "SELECT connection_id, op_name, relay, retry, data_type, alg_type, count, group_name, op_type, "
        "model_id, rank_size, start, end, iter_id" +
        std::string(needSource ? ", source" : "") + " FROM " + opSingleDevice.tableName};
    if (!opSingleDevice.dbRunner->QueryData(sql, oriOpData))
    {
        ERROR("Failed to obtain data from the % table.", opSingleDevice.tableName);
    }
    return oriOpData;
}

std::vector<HcclTaskRow> CommunicationInfoProcessor::ToTaskSamples(const OriTaskDataFormat& oriTaskData)
{
    std::vector<HcclTaskRow> samples;
    samples.reserve(oriTaskData.size());
    for (const auto& row : oriTaskData)
    {
        HcclTaskRow sample;
        // 与 SELECT 列序一一对应；HCCL 表 SELECT 不含 source，此处取到 tuple 的默认值 0(=HCCL)
        std::tie(sample.modelId, sample.hcclName, sample.groupName, sample.planeId, sample.streamId, sample.taskId,
                 sample.localRank, sample.remoteRank, sample.transportType, sample.size, sample.dataType,
                 sample.linkType, sample.contextId, sample.notifyId, sample.batchId, sample.rdmaType, sample.timestamp,
                 sample.duration, sample.opId, sample.bandwidth, sample.isMaster, sample.iterId, sample.source) = row;
        samples.emplace_back(std::move(sample));
    }
    return samples;
}

std::vector<HcclOpRow> CommunicationInfoProcessor::ToOpSamples(const OriOpDataFormat& oriOpData)
{
    std::vector<HcclOpRow> samples;
    samples.reserve(oriOpData.size());
    for (const auto& row : oriOpData)
    {
        HcclOpRow sample;
        // 与 SELECT 列序一一对应；HCCL 表 SELECT 不含 source，此处取到 tuple 的默认值 0(=HCCL)
        std::tie(sample.connectionId, sample.opName, sample.relay, sample.retry, sample.dataType, sample.algType,
                 sample.count, sample.groupName, sample.opType, sample.modelId, sample.rankSize, sample.start,
                 sample.end, sample.iterId, sample.source) = row;
        samples.emplace_back(std::move(sample));
    }
    return samples;
}

std::vector<KfcTaskRow> CommunicationInfoProcessor::ToKfcTaskSamples(const OriTaskDataFormat& oriTaskData)
{
    std::vector<KfcTaskRow> samples;
    samples.reserve(oriTaskData.size());
    for (const auto& row : oriTaskData)
    {
        KfcTaskRow sample;
        // 与 KfcTask 的 SELECT 列序一一对应（needSource=true，末尾 source 逐行来自数据）
        std::tie(sample.modelId, sample.hcclName, sample.groupName, sample.planeId, sample.streamId, sample.taskId,
                 sample.localRank, sample.remoteRank, sample.transportType, sample.size, sample.dataType,
                 sample.linkType, sample.contextId, sample.notifyId, sample.batchId, sample.rdmaType, sample.timestamp,
                 sample.duration, sample.opId, sample.bandwidth, sample.isMaster, sample.iterId, sample.source) = row;
        samples.emplace_back(std::move(sample));
    }
    return samples;
}

std::vector<KfcOpRow> CommunicationInfoProcessor::ToKfcOpSamples(const OriOpDataFormat& oriOpData)
{
    std::vector<KfcOpRow> samples;
    samples.reserve(oriOpData.size());
    for (const auto& row : oriOpData)
    {
        KfcOpRow sample;
        // 与 KfcOP 的 SELECT 列序一一对应（needSource=true，末尾 source 逐行来自数据）
        std::tie(sample.connectionId, sample.opName, sample.relay, sample.retry, sample.dataType, sample.algType,
                 sample.count, sample.groupName, sample.opType, sample.modelId, sample.rankSize, sample.start,
                 sample.end, sample.iterId, sample.source) = row;
        samples.emplace_back(std::move(sample));
    }
    return samples;
}

bool CommunicationInfoProcessor::LoadInventoryData(CommunicationData& communicationData, InventoryHcclData& inventory)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    bool flag = true;
    const auto taskInventory = dataInventory.GetAll<std::vector<HcclTaskRow>>();
    if (taskInventory != nullptr)
    {
        for (const auto& item : *taskInventory)
        {
            if (item.second == nullptr || item.second->empty())
            {
                continue;
            }
            communicationData.deviceId = item.first;
            if (!Context::GetInstance().GetProfTimeRecordInfo(communicationData.timeRecord, profPath_, item.first))
            {
                ERROR(
                    "Failed to obtain the time in start_info and end_info. "
                    "Path is %, device id is %.",
                    profPath_, item.first);
                flag = false;
                continue;
            }
            std::vector<CommunicationTaskData> taskData;
            if (!FormatTaskData(*item.second, taskData, communicationData, HcclType::HCCL))
            {
                flag = false;
                continue;
            }
            inventory.taskData.emplace(item.first, std::move(taskData));
        }
    }
    const auto opInventory = dataInventory.GetAll<std::vector<HcclOpRow>>();
    if (opInventory != nullptr)
    {
        for (const auto& item : *opInventory)
        {
            if (item.second == nullptr || item.second->empty())
            {
                continue;
            }
            communicationData.deviceId = item.first;
            if (!Context::GetInstance().GetProfTimeRecordInfo(communicationData.timeRecord, profPath_, item.first))
            {
                ERROR(
                    "Failed to obtain the time in start_info and end_info. "
                    "Path is %, device id is %.",
                    profPath_, item.first);
                flag = false;
                continue;
            }
            std::vector<CommunicationOpData> opData;
            if (!FormatOpData(*item.second, opData, communicationData, HcclType::HCCL))
            {
                flag = false;
                continue;
            }
            inventory.opData.emplace(item.first, std::move(opData));
        }
    }
    // KfcTask / KfcOP：与 HCCL 明细同样「顶部一次 GetAll + 逐设备」，格式化后按 deviceId 暂存。
    // source 由数据本身给出（KfcTask/KfcOP 有 source 列），故 type 传 INVALID 表示不强制默认值。
    const auto kfcTaskInventory = dataInventory.GetAll<std::vector<KfcTaskRow>>();
    if (kfcTaskInventory != nullptr)
    {
        for (const auto& item : *kfcTaskInventory)
        {
            if (item.second == nullptr || item.second->empty())
            {
                continue;
            }
            communicationData.deviceId = item.first;
            if (!Context::GetInstance().GetProfTimeRecordInfo(communicationData.timeRecord, profPath_, item.first))
            {
                ERROR(
                    "Failed to obtain the time in start_info and end_info. "
                    "Path is %, device id is %.",
                    profPath_, item.first);
                flag = false;
                continue;
            }
            std::vector<CommunicationTaskData> kfcTaskData;
            if (!FormatTaskData(*item.second, kfcTaskData, communicationData, HcclType::INVALID))
            {
                flag = false;
                continue;
            }
            inventory.kfcTaskData.emplace(item.first, std::move(kfcTaskData));
        }
    }
    const auto kfcOpInventory = dataInventory.GetAll<std::vector<KfcOpRow>>();
    if (kfcOpInventory != nullptr)
    {
        for (const auto& item : *kfcOpInventory)
        {
            if (item.second == nullptr || item.second->empty())
            {
                continue;
            }
            communicationData.deviceId = item.first;
            if (!Context::GetInstance().GetProfTimeRecordInfo(communicationData.timeRecord, profPath_, item.first))
            {
                ERROR(
                    "Failed to obtain the time in start_info and end_info. "
                    "Path is %, device id is %.",
                    profPath_, item.first);
                flag = false;
                continue;
            }
            std::vector<CommunicationOpData> kfcOpData;
            if (!FormatOpData(*item.second, kfcOpData, communicationData, HcclType::INVALID))
            {
                flag = false;
                continue;
            }
            inventory.kfcOpData.emplace(item.first, std::move(kfcOpData));
        }
    }
    return flag;
}

void CommunicationInfoProcessor::AppendInventoryOnlyData(CommunicationData& communicationData,
                                                         InventoryHcclData& inventory)
{
    for (auto& item : inventory.taskData)
    {
        communicationData.deviceId = item.first;
        if (!Context::GetInstance().GetProfTimeRecordInfo(communicationData.timeRecord, profPath_, item.first))
        {
            ERROR(
                "Failed to obtain the time in start_info and end_info. "
                "Path is %, device id is %.",
                profPath_, item.first);
            continue;
        }
        FilterDataByStartTime(item.second, communicationData.timeRecord.startTimeNs,
                              TABLE_NAME_COMMUNICATION_TASK_INFO);
        communicationData.resTaskData.insert(communicationData.resTaskData.end(),
                                             std::make_move_iterator(item.second.begin()),
                                             std::make_move_iterator(item.second.end()));
    }
    inventory.taskData.clear();
    for (auto& item : inventory.opData)
    {
        communicationData.deviceId = item.first;
        if (!Context::GetInstance().GetProfTimeRecordInfo(communicationData.timeRecord, profPath_, item.first))
        {
            ERROR(
                "Failed to obtain the time in start_info and end_info. "
                "Path is %, device id is %.",
                profPath_, item.first);
            continue;
        }
        FilterDataByStartTime(item.second, communicationData.timeRecord.startTimeNs,
                              TABLE_NAME_COMMUNICATION_TASK_INFO);
        communicationData.resOpData.insert(communicationData.resOpData.end(),
                                           std::make_move_iterator(item.second.begin()),
                                           std::make_move_iterator(item.second.end()));
    }
    inventory.opData.clear();
    // KfcTask / KfcOP：同样把「只在数据中心存在」的设备数据补导出，避免丢数据
    for (auto& item : inventory.kfcTaskData)
    {
        communicationData.deviceId = item.first;
        if (!Context::GetInstance().GetProfTimeRecordInfo(communicationData.timeRecord, profPath_, item.first))
        {
            ERROR(
                "Failed to obtain the time in start_info and end_info. "
                "Path is %, device id is %.",
                profPath_, item.first);
            continue;
        }
        FilterDataByStartTime(item.second, communicationData.timeRecord.startTimeNs,
                              TABLE_NAME_COMMUNICATION_TASK_INFO);
        communicationData.resTaskData.insert(communicationData.resTaskData.end(),
                                             std::make_move_iterator(item.second.begin()),
                                             std::make_move_iterator(item.second.end()));
    }
    inventory.kfcTaskData.clear();
    for (auto& item : inventory.kfcOpData)
    {
        communicationData.deviceId = item.first;
        if (!Context::GetInstance().GetProfTimeRecordInfo(communicationData.timeRecord, profPath_, item.first))
        {
            ERROR(
                "Failed to obtain the time in start_info and end_info. "
                "Path is %, device id is %.",
                profPath_, item.first);
            continue;
        }
        FilterDataByStartTime(item.second, communicationData.timeRecord.startTimeNs,
                              TABLE_NAME_COMMUNICATION_TASK_INFO);
        communicationData.resOpData.insert(communicationData.resOpData.end(),
                                           std::make_move_iterator(item.second.begin()),
                                           std::make_move_iterator(item.second.end()));
    }
    inventory.kfcOpData.clear();
}

bool CommunicationInfoProcessor::FormatTaskData(const std::vector<HcclTaskRow>& taskSamples,
                                                std::vector<CommunicationTaskData>& taskFormatData,
                                                CommunicationData& communicationData, HcclType type)
{
    if (!Utils::Reserve(taskFormatData, taskSamples.size()))
    {
        ERROR("Reserve for communication task data failed.");
        return false;
    }
    for (const auto& sample : taskSamples)
    {
        taskFormatData.push_back(UpdateTaskInfo(sample, communicationData, type));
    }
    return true;
}

bool CommunicationInfoProcessor::FormatOpData(const std::vector<HcclOpRow>& opSamples,
                                              std::vector<CommunicationOpData>& opFormatData,
                                              CommunicationData& communicationData, HcclType type)
{
    if (!Utils::Reserve(opFormatData, opSamples.size()))
    {
        ERROR("Reserve for communication op data failed.");
        return false;
    }
    for (const auto& sample : opSamples)
    {
        opFormatData.push_back(UpdateOpInfo(sample, communicationData, type));
    }
    return true;
}

bool CommunicationInfoProcessor::FormatTaskData(const std::vector<KfcTaskRow>& taskSamples,
                                                std::vector<CommunicationTaskData>& taskFormatData,
                                                CommunicationData& communicationData, HcclType type)
{
    if (!Utils::Reserve(taskFormatData, taskSamples.size()))
    {
        ERROR("Reserve for communication task data failed.");
        return false;
    }
    for (const auto& sample : taskSamples)
    {
        taskFormatData.push_back(UpdateTaskInfo(sample, communicationData, type));
    }
    return true;
}

bool CommunicationInfoProcessor::FormatOpData(const std::vector<KfcOpRow>& opSamples,
                                              std::vector<CommunicationOpData>& opFormatData,
                                              CommunicationData& communicationData, HcclType type)
{
    if (!Utils::Reserve(opFormatData, opSamples.size()))
    {
        ERROR("Reserve for communication op data failed.");
        return false;
    }
    for (const auto& sample : opSamples)
    {
        opFormatData.push_back(UpdateOpInfo(sample, communicationData, type));
    }
    return true;
}

CommunicationTaskData CommunicationInfoProcessor::UpdateTaskInfo(const HcclTaskRow& oriData,
                                                                 CommunicationData& communicationData, HcclType type)
{
    return BuildTaskData(oriData, communicationData.timeRecord, communicationData.hashMap, communicationData.deviceId,
                         type);
}

CommunicationOpData CommunicationInfoProcessor::UpdateOpInfo(const HcclOpRow& oriData,
                                                             CommunicationData& communicationData, HcclType type)
{
    return BuildOpData(oriData, communicationData.timeRecord, communicationData.hashMap, communicationData.deviceId,
                       type);
}

CommunicationTaskData CommunicationInfoProcessor::UpdateTaskInfo(const KfcTaskRow& oriData,
                                                                 CommunicationData& communicationData, HcclType type)
{
    return BuildTaskData(oriData, communicationData.timeRecord, communicationData.hashMap, communicationData.deviceId,
                         type);
}

CommunicationOpData CommunicationInfoProcessor::UpdateOpInfo(const KfcOpRow& oriData,
                                                             CommunicationData& communicationData, HcclType type)
{
    return BuildOpData(oriData, communicationData.timeRecord, communicationData.hashMap, communicationData.deviceId,
                       type);
}

bool CommunicationInfoProcessor::ProcessTaskTable(const std::string& devicePath, const std::string& dbName,
                                                  const std::string& tableName,
                                                  std::vector<CommunicationTaskData>& taskFormatData,
                                                  CommunicationData& communicationData, HcclType type, bool needSource)
{
    DBInfo taskDBInfo(dbName, tableName);
    std::string taskDBPath = Utils::File::PathJoin({devicePath, SQLITE, taskDBInfo.dbName});
    if (!taskDBInfo.ConstructDBRunner(taskDBPath))
    {
        return false;
    }
    auto status = CheckPathAndTable(taskDBPath, taskDBInfo, false);
    if (status != CHECK_SUCCESS)
    {
        // 表缺失/为空视为正常，不影响后续业务；损坏才视为失败
        return status == NOT_EXIST;
    }
    // 回退路径：中间库行先转成与数据中心一致的结构体，两条路径共用同一份映射逻辑
    return FormatTaskData(ToTaskSamples(LoadTaskData(taskDBInfo, needSource)), taskFormatData, communicationData, type);
}

bool CommunicationInfoProcessor::ProcessOpTable(const std::string& devicePath, const std::string& dbName,
                                                const std::string& tableName,
                                                std::vector<CommunicationOpData>& opFormatData,
                                                CommunicationData& communicationData, HcclType type, bool needSource)
{
    DBInfo opDBInfo(dbName, tableName);
    std::string opDBPath = Utils::File::PathJoin({devicePath, SQLITE, opDBInfo.dbName});
    if (!opDBInfo.ConstructDBRunner(opDBPath))
    {
        return false;
    }
    auto status = CheckPathAndTable(opDBPath, opDBInfo, false);
    if (status != CHECK_SUCCESS)
    {
        // 表缺失/为空视为正常，不影响后续业务；损坏才视为失败
        return status == NOT_EXIST;
    }
    // 回退路径：中间库行先转成与数据中心一致的结构体，两条路径共用同一份映射逻辑
    return FormatOpData(ToOpSamples(LoadOpData(opDBInfo, needSource)), opFormatData, communicationData, type);
}

bool CommunicationInfoProcessor::ProcessKfcTaskTable(const std::string& devicePath,
                                                     std::vector<CommunicationTaskData>& taskFormatData,
                                                     CommunicationData& communicationData)
{
    // 回退路径（数据中心无本设备 KfcTask 明细时）：SQL 与行结构保持原样，needSource=true
    // （KfcTask 表有 source 列，逐行记录 HCCL / MC2），type 传 INVALID 表示不强制默认值
    DBInfo taskDBInfo("hccl_single_device.db", "KfcTask");
    std::string taskDBPath = Utils::File::PathJoin({devicePath, SQLITE, taskDBInfo.dbName});
    if (!taskDBInfo.ConstructDBRunner(taskDBPath))
    {
        return false;
    }
    auto status = CheckPathAndTable(taskDBPath, taskDBInfo, false);
    if (status != CHECK_SUCCESS)
    {
        // 表缺失/为空视为正常，不影响后续业务；损坏才视为失败
        return status == NOT_EXIST;
    }
    return FormatTaskData(ToKfcTaskSamples(LoadTaskData(taskDBInfo, true)), taskFormatData, communicationData,
                          HcclType::INVALID);
}

bool CommunicationInfoProcessor::ProcessKfcOpTable(const std::string& devicePath,
                                                   std::vector<CommunicationOpData>& opFormatData,
                                                   CommunicationData& communicationData)
{
    // 回退路径（数据中心无本设备 KfcOP 明细时）：SQL 与行结构保持原样，needSource=true
    DBInfo opDBInfo("hccl_single_device.db", "KfcOP");
    std::string opDBPath = Utils::File::PathJoin({devicePath, SQLITE, opDBInfo.dbName});
    if (!opDBInfo.ConstructDBRunner(opDBPath))
    {
        return false;
    }
    auto status = CheckPathAndTable(opDBPath, opDBInfo, false);
    if (status != CHECK_SUCCESS)
    {
        // 表缺失/为空视为正常，不影响后续业务；损坏才视为失败
        return status == NOT_EXIST;
    }
    return FormatOpData(ToKfcOpSamples(LoadOpData(opDBInfo, true)), opFormatData, communicationData, HcclType::INVALID);
}

bool CommunicationInfoProcessor::ProcessKfcData(const std::string& devicePath,
                                                std::vector<CommunicationTaskData>& taskData,
                                                std::vector<CommunicationOpData>& opData,
                                                CommunicationData& communicationData, bool taskFromInventory,
                                                bool opFromInventory)
{
    // KfcTask / KfcOP 两表独立处理，谁有谁加载；缺表/空表不阻塞另一张表。
    // 已由数据中心提供明细的表不再回退读中间库，避免同一份数据被消费两次。
    if (!taskFromInventory && !ProcessKfcTaskTable(devicePath, taskData, communicationData))
    {
        return false;
    }
    if (!opFromInventory && !ProcessKfcOpTable(devicePath, opData, communicationData))
    {
        return false;
    }
    return true;
}

bool CommunicationInfoProcessor::ProcessHcclData(const std::string& devicePath,
                                                 std::vector<CommunicationTaskData>& taskData,
                                                 std::vector<CommunicationOpData>& opData,
                                                 CommunicationData& communicationData, bool taskFromInventory,
                                                 bool opFromInventory)
{
    // HCCLTaskSingleDevice / HCCLOpSingleDevice 两表独立处理，谁有谁加载；缺表/空表不阻塞另一张表
    // 这两张表无 source 列，needSource=false：SELECT 不含 source，tuple 末尾元素恒为 0(=HCCL)
    // 已由数据中心提供明细的表不再回退读中间库，避免同一份数据被消费两次
    if (!taskFromInventory && !ProcessTaskTable(devicePath, "hccl_single_device.db", "HCCLTaskSingleDevice", taskData,
                                                communicationData, HcclType::HCCL, false))
    {
        return false;
    }
    if (!opFromInventory && !ProcessOpTable(devicePath, "hccl_single_device.db", "HCCLOpSingleDevice", opData,
                                            communicationData, HcclType::HCCL, false))
    {
        return false;
    }
    return true;
}

bool CommunicationInfoProcessor::ProcessOneDevice(const std::string& devicePath, CommunicationData& communicationData,
                                                  InventoryHcclData& inventory)
{
    bool flag = true;
    std::vector<CommunicationTaskData> taskData;
    std::vector<CommunicationOpData> opData;
    // 从数据中心取走本设备已格式化的明细（HCCL 表）；取走后该项不再参与「仅数据中心」兜底导出
    auto taskIt = inventory.taskData.find(communicationData.deviceId);
    const bool taskFromInventory = taskIt != inventory.taskData.end();
    if (taskFromInventory)
    {
        taskData = std::move(taskIt->second);
        inventory.taskData.erase(taskIt);
    }
    auto opIt = inventory.opData.find(communicationData.deviceId);
    const bool opFromInventory = opIt != inventory.opData.end();
    if (opFromInventory)
    {
        opData = std::move(opIt->second);
        inventory.opData.erase(opIt);
    }
    if (!ProcessHcclData(devicePath, taskData, opData, communicationData, taskFromInventory, opFromInventory))
    {
        ERROR("Process hccl data failed, %.", TABLE_NAME_COMMUNICATION_TASK_INFO);
        flag = false;
    }
    // KFC 明细：数据中心已提供本设备数据时直接取用（行序仍排在 HCCL 明细之后），
    // 取走后该项不再参与「仅数据中心」兜底导出；数据中心没有的设备再回退读中间库。
    auto kfcTaskIt = inventory.kfcTaskData.find(communicationData.deviceId);
    const bool kfcTaskFromInventory = kfcTaskIt != inventory.kfcTaskData.end();
    if (kfcTaskFromInventory)
    {
        taskData.insert(taskData.end(), std::make_move_iterator(kfcTaskIt->second.begin()),
                        std::make_move_iterator(kfcTaskIt->second.end()));
        inventory.kfcTaskData.erase(kfcTaskIt);
    }
    auto kfcOpIt = inventory.kfcOpData.find(communicationData.deviceId);
    const bool kfcOpFromInventory = kfcOpIt != inventory.kfcOpData.end();
    if (kfcOpFromInventory)
    {
        opData.insert(opData.end(), std::make_move_iterator(kfcOpIt->second.begin()),
                      std::make_move_iterator(kfcOpIt->second.end()));
        inventory.kfcOpData.erase(kfcOpIt);
    }
    if (!ProcessKfcData(devicePath, taskData, opData, communicationData, kfcTaskFromInventory, kfcOpFromInventory))
    {
        ERROR("Process kfc data failed, %.", TABLE_NAME_COMMUNICATION_TASK_INFO);
        flag = false;
    }
    FilterDataByStartTime(taskData, communicationData.timeRecord.startTimeNs, TABLE_NAME_COMMUNICATION_TASK_INFO);
    communicationData.resTaskData.insert(communicationData.resTaskData.end(), taskData.begin(), taskData.end());

    FilterDataByStartTime(opData, communicationData.timeRecord.startTimeNs, TABLE_NAME_COMMUNICATION_TASK_INFO);
    communicationData.resOpData.insert(communicationData.resOpData.end(), opData.begin(), opData.end());
    return flag;
}

void CommunicationInfoProcessor::FillDpuHcclFlowId(std::vector<CommunicationTaskData>& taskFormatData)
{
    for (auto& task : taskFormatData)
    {
        // 连线结尾端：notify id 在约定区间内即设置，是否连得上由 dpu 侧是否设置起点决定
        if (task.opId < 0 || !ConnectionIdPool::IsDpuNotifyIdInRange(task.notifyId))
        {
            continue;
        }
        task.flowId = ConnectionIdPool::GetConnectionId(ConnectionCategory::DPU_HCCL, static_cast<uint64_t>(task.opId),
                                                        task.iterId, task.notifyId);
    }
}

}  // namespace Domain
}  // namespace Analysis
