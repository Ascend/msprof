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

#include "analysis/csrc/domain/services/persistence/device/device_hccl_persistence.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_ai_task.h"
#include "analysis/csrc/domain/entities/hal/include/hal_hccl.h"
#include "analysis/csrc/domain/services/association/calculator/hccl/include/hccl_calculator.h"
#include "analysis/csrc/domain/services/association/calculator/hccl/include/kfc_calculator.h"
#include "analysis/csrc/domain/services/persistence/device/persistence_utils.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/resource/chip_id.h"

using namespace Analysis::Common;

namespace Analysis
{
namespace Domain
{
namespace
{
// HcclType::HCCL 的枚举值。HCCL 表没有 source 列，落库行与数据中心数据都按 HCCL 处理。
constexpr int32_t HCCL_SOURCE_TYPE = 0;

// modelId, indexId, opName, taskType, opType, start, end, relay, retry, dataType, algType, count, groupName,
// connectionId, rankSize, iterId
using HcclOpDataFormat =
    std::vector<std::tuple<uint64_t, int32_t, std::string, std::string, std::string, uint64_t, uint64_t, int32_t,
                           int32_t, std::string, std::string, int32_t, std::string, int64_t, int64_t, uint32_t>>;

// modelId, indexId, hcclName, groupName, planeId, timestamp, duration,
// opId, isMaster, streamId, taskId, contextId, batchId, size, bandwidth,
// localRank, remoteRank, rankSize, transportType, dataType, linkType, rdmaType, notifyId, iterId,
using HcclTaskDataFormat =
    std::vector<std::tuple<uint64_t, int32_t, std::string, std::string, int32_t, double, double, int64_t, uint16_t,
                           uint32_t, uint32_t, uint32_t, uint32_t, double, double, int64_t, int64_t, int64_t,
                           std::string, std::string, std::string, std::string, std::string, uint32_t>>;

// opType, count, totalTime, min, avg, max
using HcclStatisticsFormat = std::vector<std::tuple<std::string, uint32_t, double, double, double, double>>;

// modelId, indexId, hcclName, groupName, planeId, timestamp, duration,
// opId, isMaster, streamId, taskId, contextId, batchId, size, bandwidth,
// localRank, remoteRank, rankSize, transportType, dataType, linkType, rdmaType, notifyId, iterId, source
using KfcTaskDataFormat =
    std::vector<std::tuple<uint64_t, int32_t, std::string, std::string, int32_t, double, double, int64_t, uint16_t,
                           uint32_t, uint32_t, uint32_t, uint32_t, double, double, int64_t, int64_t, int64_t,
                           std::string, std::string, std::string, std::string, std::string, uint32_t, int32_t>>;

// modelId, indexId, opName, start, end, groupName, connectionId, opType, relay, retry, dataType, algType, count,
// rankSize, iterId, source
using KfcOpDataFormat =
    std::vector<std::tuple<uint64_t, int32_t, std::string, double, double, std::string, int64_t, std::string, int32_t,
                           int32_t, std::string, std::string, uint64_t, int64_t, uint32_t, int32_t>>;
}  // namespace

bool SaveHcclOpData(const std::string& devicePath, uint16_t deviceId)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    auto opData = dataInventory.GetPtr<std::vector<DeviceHcclOp>>(deviceId);
    if (opData == nullptr)
    {
        ERROR("hccl op data pointer is nullptr.");
        return false;
    }
    if (opData->empty())
    {
        WARN("Hccl op data is empty.");
        return true;
    }
    DBInfo hcclDB("hccl_single_device.db", "HCCLOpSingleDevice");
    MAKE_SHARED0_RETURN_VALUE(hcclDB.database, HCCLSingleDeviceDB, false);
    std::string dbPath = Utils::File::PathJoin({devicePath, SQLITE, hcclDB.dbName});
    INFO("Start to process %.", dbPath);
    MAKE_SHARED_RETURN_VALUE(hcclDB.dbRunner, DBRunner, false, dbPath);
    HcclOpDataFormat saveData;
    if (!Utils::Reserve(saveData, opData->size()))
    {
        ERROR("Reserve for % data failed.", hcclDB.tableName);
        return false;
    }
    // 与落库行同源：同一份 DeviceHcclOp 既生成落库行，也生成数据中心交接结构体（读方 SQL 列序，零过滤）。
    std::vector<HcclOpRow> samples;
    samples.reserve(opData->size());
    for (const auto& data : *opData)
    {
        saveData.emplace_back(data.modelId, data.indexId, data.opName, data.taskType, data.opType, data.start, data.end,
                              data.relay, data.retry, data.dataType, data.algType, data.count, data.groupName,
                              data.connectionId, data.rankSize, data.iterId);
        HcclOpRow sample;
        sample.connectionId = data.connectionId;
        sample.opName = data.opName;
        sample.relay = data.relay;
        sample.retry = data.retry;
        sample.dataType = data.dataType;
        sample.algType = data.algType;
        sample.count = data.count;
        sample.groupName = data.groupName;
        sample.opType = data.opType;
        sample.modelId = static_cast<uint32_t>(data.modelId);
        sample.rankSize = data.rankSize;
        sample.start = data.start;
        sample.end = data.end;
        sample.iterId = data.iterId;
        sample.source = HCCL_SOURCE_TYPE;
        samples.emplace_back(std::move(sample));
    }
    if (!SaveData(saveData, hcclDB, dbPath))
    {
        return false;
    }
    // 落库行为不变；额外把同源业务数据发布到数据中心，供 export 侧 processor 免去中间库 IO。
    if (!dataInventory.Inject(std::make_shared<std::vector<HcclOpRow>>(std::move(samples)), deviceId))
    {
        ERROR("Inject hccl op single device data failed, deviceId: %.", deviceId);
    }
    return true;
}

bool SaveHcclTaskData(const std::string& devicePath, uint16_t deviceId)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    auto taskData = dataInventory.GetPtr<std::vector<DeviceHcclTask>>(deviceId);
    if (taskData == nullptr)
    {
        ERROR("hccl task data pointer is nullptr.");
        return false;
    }
    if (taskData->empty())
    {
        WARN("Hccl task data is empty.");
        return true;
    }
    DBInfo hcclDB("hccl_single_device.db", "HCCLTaskSingleDevice");
    MAKE_SHARED0_RETURN_VALUE(hcclDB.database, HCCLSingleDeviceDB, false);
    std::string dbPath = Utils::File::PathJoin({devicePath, SQLITE, hcclDB.dbName});
    INFO("Start to process %.", dbPath);
    MAKE_SHARED_RETURN_VALUE(hcclDB.dbRunner, DBRunner, false, dbPath);
    HcclTaskDataFormat saveData;
    if (!Utils::Reserve(saveData, taskData->size()))
    {
        ERROR("Reserve for % data failed.", hcclDB.tableName);
        return false;
    }
    // 与落库行同源：同一份 DeviceHcclTask 既生成落库行，也生成数据中心交接结构体（读方 SQL 列序，零过滤）。
    std::vector<HcclTaskRow> samples;
    samples.reserve(taskData->size());
    for (const auto& data : *taskData)
    {
        saveData.emplace_back(data.modelId, data.indexId, data.hcclName, data.groupName, data.planeId, data.timestamp,
                              data.duration, data.opId, data.isMaster, data.streamId, data.taskId, data.contextId,
                              data.batchId, data.size, data.bandwidth, data.localRank, data.remoteRank, data.rankSize,
                              data.transportType, data.dataType, data.linkType, data.rdmaType, data.notifyId,
                              data.iterId);
        HcclTaskRow sample;
        sample.modelId = static_cast<uint32_t>(data.modelId);
        sample.hcclName = data.hcclName;
        sample.groupName = data.groupName;
        sample.planeId = data.planeId;
        sample.streamId = data.streamId;
        sample.taskId = data.taskId;
        sample.localRank = data.localRank;
        sample.remoteRank = data.remoteRank;
        sample.transportType = data.transportType;
        sample.size = static_cast<uint64_t>(data.size);
        sample.dataType = data.dataType;
        sample.linkType = data.linkType;
        sample.contextId = data.contextId;
        sample.notifyId = data.notifyId;
        sample.batchId = data.batchId;
        sample.rdmaType = data.rdmaType;
        sample.timestamp = data.timestamp;
        sample.duration = data.duration;
        sample.opId = data.opId;
        sample.bandwidth = data.bandwidth;
        sample.isMaster = data.isMaster;
        sample.iterId = data.iterId;
        sample.source = HCCL_SOURCE_TYPE;
        samples.emplace_back(std::move(sample));
    }
    if (!SaveData(saveData, hcclDB, dbPath))
    {
        return false;
    }
    // 落库行为不变；额外把同源业务数据发布到数据中心，供 export 侧 processor 免去中间库 IO。
    if (!dataInventory.Inject(std::make_shared<std::vector<HcclTaskRow>>(std::move(samples)), deviceId))
    {
        ERROR("Inject hccl task single device data failed, deviceId: %.", deviceId);
    }
    return true;
}

bool SaveHcclStatisticsData(const std::string& devicePath, uint16_t deviceId)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    auto statisticsData = dataInventory.GetPtr<std::vector<HcclStatistics>>(deviceId);
    if (statisticsData == nullptr)
    {
        ERROR("hccl statistics data pointer is nullptr.");
        return false;
    }
    if (statisticsData->empty())
    {
        WARN("Hccl statistics data is empty.");
        return true;
    }
    DBInfo hcclDB("hccl_single_device.db", "HcclOpReport");
    MAKE_SHARED0_RETURN_VALUE(hcclDB.database, HCCLSingleDeviceDB, false);
    std::string dbPath = Utils::File::PathJoin({devicePath, SQLITE, hcclDB.dbName});
    INFO("Start to process %.", dbPath);
    MAKE_SHARED_RETURN_VALUE(hcclDB.dbRunner, DBRunner, false, dbPath);
    HcclStatisticsFormat saveData;
    if (!Utils::Reserve(saveData, statisticsData->size()))
    {
        ERROR("Reserve for % data failed.", hcclDB.tableName);
        return false;
    }
    for (auto& data : *statisticsData)
    {
        saveData.emplace_back(data.opType, data.count, data.totalTime, data.min, data.avg, data.max);
    }
    return SaveData(saveData, hcclDB, dbPath);
}

bool SaveKfcTaskData(const std::string& devicePath, uint16_t deviceId)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    auto taskData = dataInventory.GetPtr<std::vector<KfcTaskRecord>>(deviceId);
    if (taskData == nullptr || taskData->empty())
    {
        // kfc 为可选数据：数据缺失/为空时优雅跳过，不影响 hccl 落盘与后续业务
        WARN("No kfc task data, skip saving kfc task data.");
        return true;
    }
    DBInfo hcclDB("hccl_single_device.db", "KfcTask");
    MAKE_SHARED0_RETURN_VALUE(hcclDB.database, HCCLSingleDeviceDB, false);
    std::string dbPath = Utils::File::PathJoin({devicePath, SQLITE, hcclDB.dbName});
    INFO("Start to process %.", dbPath);
    MAKE_SHARED_RETURN_VALUE(hcclDB.dbRunner, DBRunner, false, dbPath);
    KfcTaskDataFormat saveData;
    if (!Utils::Reserve(saveData, taskData->size()))
    {
        ERROR("Reserve for % data failed.", hcclDB.tableName);
        return false;
    }
    for (const auto& data : *taskData)
    {
        saveData.emplace_back(data.modelId, data.indexId, data.hcclName, data.groupName, data.planeId, data.timestamp,
                              data.duration, data.opId, data.isMaster, data.streamId, data.taskId, data.contextId,
                              data.batchId, data.size, data.bandwidth, data.localRank, data.remoteRank, data.rankSize,
                              data.transportType, data.dataType, data.linkType, data.rdmaType, data.notifyId,
                              data.iterId, static_cast<int32_t>(data.source));
    }
    if (!SaveData(saveData, hcclDB, dbPath))
    {
        return false;
    }
    // 落库行为不变；额外把同源业务数据发布到数据中心，供 export 侧 CommunicationInfoProcessor 免去中间库 IO。
    // 样本与落库行同源同量（同序、不过滤、不抽样），字段宽度按读方 SELECT tuple 截断，保证与「读库回读」一致。
    std::vector<KfcTaskRow> samples;
    samples.reserve(taskData->size());
    for (const auto& data : *taskData)
    {
        KfcTaskRow sample;
        sample.modelId = static_cast<uint32_t>(data.modelId);
        sample.hcclName = data.hcclName;
        sample.groupName = data.groupName;
        sample.planeId = data.planeId;
        sample.streamId = data.streamId;
        sample.taskId = data.taskId;
        sample.localRank = data.localRank;
        sample.remoteRank = data.remoteRank;
        sample.transportType = data.transportType;
        // size 落库列是 INTEGER：写库按 int64 存储、读库也是按 int64 读出后转 uint64，
        // 这里走同一条转换路径，保证样本与「读库回读」逐字段一致（-1 等负值不走无符号越界转换）
        sample.size = static_cast<uint64_t>(static_cast<int64_t>(data.size));
        sample.dataType = data.dataType;
        sample.linkType = data.linkType;
        sample.contextId = data.contextId;
        sample.notifyId = data.notifyId;
        sample.batchId = data.batchId;
        sample.rdmaType = data.rdmaType;
        sample.timestamp = data.timestamp;
        sample.duration = data.duration;
        sample.opId = data.opId;
        sample.bandwidth = data.bandwidth;
        sample.isMaster = data.isMaster;
        sample.iterId = data.iterId;
        sample.source = static_cast<int32_t>(data.source);
        samples.emplace_back(std::move(sample));
    }
    if (!samples.empty() &&
        !dataInventory.Inject(std::make_shared<std::vector<KfcTaskRow>>(std::move(samples)), deviceId))
    {
        ERROR("Inject kfc task single device data failed, deviceId: %.", deviceId);
    }
    return true;
}

bool SaveKfcOpData(const std::string& devicePath, uint16_t deviceId)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    auto opData = dataInventory.GetPtr<std::vector<KfcOpRecord>>(deviceId);
    if (opData == nullptr || opData->empty())
    {
        // kfc 为可选数据：数据缺失/为空时优雅跳过，不影响 hccl 落盘与后续业务
        WARN("No kfc op data, skip saving kfc op data.");
        return true;
    }
    DBInfo hcclDB("hccl_single_device.db", "KfcOP");
    MAKE_SHARED0_RETURN_VALUE(hcclDB.database, HCCLSingleDeviceDB, false);
    std::string dbPath = Utils::File::PathJoin({devicePath, SQLITE, hcclDB.dbName});
    INFO("Start to process %.", dbPath);
    MAKE_SHARED_RETURN_VALUE(hcclDB.dbRunner, DBRunner, false, dbPath);
    KfcOpDataFormat saveData;
    if (!Utils::Reserve(saveData, opData->size()))
    {
        ERROR("Reserve for % data failed.", hcclDB.tableName);
        return false;
    }
    for (const auto& data : *opData)
    {
        saveData.emplace_back(data.modelId, data.indexId, data.opName, data.start, data.end, data.groupName,
                              data.connectionId, data.opType, data.relay, data.retry, data.dataType, data.algType,
                              data.count, data.rankSize, data.iterId, static_cast<int32_t>(data.source));
    }
    if (!SaveData(saveData, hcclDB, dbPath))
    {
        return false;
    }
    // 落库行为不变；额外把同源业务数据发布到数据中心，供 export 侧 CommunicationInfoProcessor 免去中间库 IO。
    // 样本与落库行同源同量（同序、不过滤、不抽样），字段宽度按读方 SELECT tuple 截断，保证与「读库回读」一致。
    std::vector<KfcOpRow> samples;
    samples.reserve(opData->size());
    for (const auto& data : *opData)
    {
        KfcOpRow sample;
        sample.connectionId = data.connectionId;
        sample.opName = data.opName;
        sample.relay = data.relay;
        sample.retry = data.retry;
        sample.dataType = data.dataType;
        sample.algType = data.algType;
        sample.count = data.count;
        sample.groupName = data.groupName;
        sample.opType = data.opType;
        sample.modelId = static_cast<uint32_t>(data.modelId);
        sample.rankSize = data.rankSize;
        sample.start = data.start;
        sample.end = data.end;
        sample.iterId = data.iterId;
        sample.source = static_cast<int32_t>(data.source);
        samples.emplace_back(std::move(sample));
    }
    if (!samples.empty() &&
        !dataInventory.Inject(std::make_shared<std::vector<KfcOpRow>>(std::move(samples)), deviceId))
    {
        ERROR("Inject kfc op single device data failed, deviceId: %.", deviceId);
    }
    return true;
}

bool SaveKfcOpReportData(const std::string& devicePath, uint16_t deviceId)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    auto statisticsData = dataInventory.GetPtr<std::vector<KfcOpStatistics>>(deviceId);
    if (statisticsData == nullptr || statisticsData->empty())
    {
        // kfc 为可选数据：数据缺失/为空时优雅跳过，不影响 hccl 落盘与后续业务
        WARN("No kfc op report data, skip saving kfc op report data.");
        return true;
    }
    DBInfo hcclDB("hccl_single_device.db", "KfcOpReport");
    MAKE_SHARED0_RETURN_VALUE(hcclDB.database, HCCLSingleDeviceDB, false);
    std::string dbPath = Utils::File::PathJoin({devicePath, SQLITE, hcclDB.dbName});
    INFO("Start to process %.", dbPath);
    MAKE_SHARED_RETURN_VALUE(hcclDB.dbRunner, DBRunner, false, dbPath);
    HcclStatisticsFormat saveData;
    if (!Utils::Reserve(saveData, statisticsData->size()))
    {
        ERROR("Reserve for % data failed.", hcclDB.tableName);
        return false;
    }
    for (auto& data : *statisticsData)
    {
        saveData.emplace_back(data.opType, data.count, data.totalTime, data.min, data.avg, data.max);
    }
    return SaveData(saveData, hcclDB, dbPath);
}

uint32_t DeviceHcclPersistence::ProcessEntry(const Context& context)
{
    INFO("Start to dump device hccl data.");
    const std::string devicePath = dynamic_cast<const DeviceContext&>(context).GetDeviceFilePath();
    bool flag = true;
    if (!SaveHcclOpData(devicePath, context.GetDeviceId()))
    {
        flag = false;
        ERROR("Save hccl op single device data failed.");
    }
    if (!SaveHcclTaskData(devicePath, context.GetDeviceId()))
    {
        flag = false;
        ERROR("Save hccl task single device data failed.");
    }
    if (!SaveHcclStatisticsData(devicePath, context.GetDeviceId()))
    {
        flag = false;
        ERROR("Save hccl statistics single device data failed.");
    }
    if (!SaveKfcTaskData(devicePath, context.GetDeviceId()))
    {
        flag = false;
        ERROR("Save kfc task single device data failed.");
    }
    if (!SaveKfcOpData(devicePath, context.GetDeviceId()))
    {
        flag = false;
        ERROR("Save kfc op single device data failed.");
    }
    if (!SaveKfcOpReportData(devicePath, context.GetDeviceId()))
    {
        flag = false;
        ERROR("Save kfc op report single device data failed.");
    }
    return (flag) ? ANALYSIS_OK : ANALYSIS_ERROR;
}
}  // namespace Domain
}  // namespace Analysis
