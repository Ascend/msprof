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
#include "analysis/csrc/domain/data_process/ai_task/task_processor.h"

#include <set>
#include <utility>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_ai_task.h"
#include "analysis/csrc/domain/services/environment/context.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Common;

namespace
{
// LoadData 的读库 SQL 带 "WHERE a.device_task_type != 'UNKNOWN'" 条件；数据中心存的是全量落库行，
// 这里补同样的过滤，保证「读数据中心」与「回退读中间库」两条路径的输出一致。
std::vector<AscendTaskRow> RemoveUnknownDeviceTaskType(const std::vector<AscendTaskRow> &samples)
{
    std::vector<AscendTaskRow> filtered;
    if (!Utils::Reserve(filtered, samples.size()))
    {
        ERROR("Reserve for AscendTask data failed.");
        return filtered;
    }
    for (const auto &sample : samples)
    {
        if (sample.deviceTaskType == UNKNOWN)
        {
            continue;
        }
        filtered.push_back(sample);
    }
    return filtered;
}
}  // namespace

TaskProcessor::TaskProcessor(const std::string &profPath) : DataProcessor(profPath) {}

bool TaskProcessor::Process()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    bool flag = true;
    std::vector<AscendTaskData> allProcessedData;
    // 数据中心已有该类型数据时一次性取出全部设备（不再按 deviceId 逐个查中间库），
    // 逐设备只做时间对齐与格式化；数据中心没有的设备再回退读中间库。
    std::set<uint16_t> inventoryDevices;
    const auto inventoryData = dataInventory.GetAll<std::vector<AscendTaskRow>>();
    if (inventoryData != nullptr)
    {
        for (const auto &item : *inventoryData)
        {
            if (item.second == nullptr || item.second->empty())
            {
                continue;
            }
            ProfTimeRecord record;
            if (!Context::GetInstance().GetProfTimeRecordInfo(record, profPath_, item.first))
            {
                ERROR("GetProfTimeRecordInfo failed, profPath is %.", profPath_);
                flag = false;
                continue;
            }
            inventoryDevices.insert(item.first);
            auto samples = RemoveUnknownDeviceTaskType(*item.second);
            if (samples.empty())
            {
                continue;
            }
            auto formatData = FormatData(samples, record, item.first);
            FilterDataByStartTime<AscendTaskData>(
                formatData, record.startTimeNs, PROCESSOR_NAME_TASK,
                [](const AscendTaskData &data, uint64_t startTimeNs)
                { return static_cast<double>(data.timestamp) + data.duration < static_cast<double>(startTimeNs); });
            allProcessedData.insert(allProcessedData.end(), formatData.begin(), formatData.end());
        }
    }
    auto deviceList = Utils::File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX);
    for (const auto &devicePath : deviceList)
    {
        // 解析不出设备号时按「未由数据中心提供」处理，避免与数据中心里的无效键误匹配。
        const uint16_t inventoryDeviceId = GetDeviceIdByDevicePath(devicePath);
        const bool servedByInventory =
            inventoryDeviceId != Analysis::Common::INVALID_DEVICE_ID && inventoryDevices.count(inventoryDeviceId) > 0;
        flag = ProcessSingleDevice(devicePath, servedByInventory, allProcessedData) && flag;
    }
    if (!SaveToDataInventory<AscendTaskData>(std::move(allProcessedData), PROCESSOR_NAME_TASK))
    {
        ERROR("Save data failed, %.", PROCESSOR_NAME_TASK);
        flag = false;
    }
    return flag;
}

bool TaskProcessor::ProcessSingleDevice(const std::string &devicePath, bool skipDetailData,
                                        std::vector<AscendTaskData> &allProcessedData)
{
    // 明细数据若已由数据中心提供（skipDetailData），这里不再读中间库，避免重复消费同一份数据。
    if (skipDetailData)
    {
        return true;
    }
    ProfTimeRecord record;
    DBInfo ascendTaskDB("ascend_task.db", "AscendTask");
    std::string dbPath = Utils::File::PathJoin({devicePath, SQLITE, ascendTaskDB.dbName});
    if (!ascendTaskDB.ConstructDBRunner(dbPath))
    {
        return false;
    }
    auto status = CheckPathAndTable(dbPath, ascendTaskDB);
    if (status != CHECK_SUCCESS)
    {
        if (status == CHECK_FAILED)
        {
            return false;
        }
        return true;
    }
    uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    if (deviceId == INVALID_DEVICE_ID)
    {
        ERROR("the invalid deviceId cannot to be identified.");
        return false;
    }
    if (!Context::GetInstance().GetProfTimeRecordInfo(record, profPath_, deviceId))
    {
        ERROR("GetProfTimeRecordInfo failed, profPath is %.", profPath_);
        return false;
    }
    auto oriData = LoadData(ascendTaskDB, dbPath);
    if (oriData.empty())
    {
        WARN("AscendTask original data is empty. DBPath is %", dbPath);
        return true;
    }
    auto formatData = FormatData(ToSamples(oriData), record, deviceId);
    if (formatData.empty())
    {
        ERROR("AscendTask format data failed. DBPath is %", dbPath);
        return false;
    }
    FilterDataByStartTime<AscendTaskData>(
        formatData, record.startTimeNs, PROCESSOR_NAME_TASK, [](const AscendTaskData &data, uint64_t startTimeNs)
        { return static_cast<double>(data.timestamp) + data.duration < static_cast<double>(startTimeNs); });
    allProcessedData.insert(allProcessedData.end(), formatData.begin(), formatData.end());
    return true;
}

OriAscendTaskData TaskProcessor::LoadData(const DBInfo &ascendTaskDB, const std::string &dbPath)
{
    OriAscendTaskData oriData;
    if (ascendTaskDB.dbRunner == nullptr)
    {
        ERROR("Create % connection failed.", dbPath);
        return oriData;
    }
    auto columns = ascendTaskDB.dbRunner->GetTableColumns(ascendTaskDB.tableName);
    const bool hasWriteLatency = std::any_of(columns.begin(), columns.end(), [](const Infra::TableColumn &column)
                                             { return column.name == "write_latency"; });
    const std::string writeLatency = hasWriteLatency ? "a.write_latency" : "0";
    std::string sql{
        "SELECT a.start_time, a.duration, a.model_id, a.index_id, a.stream_id, a.task_id, a.context_id,"
        "a.batch_id, a.connection_id, a.host_task_type, a.device_task_type, " +
        writeLatency + " FROM " + ascendTaskDB.tableName + " a WHERE a.device_task_type != 'UNKNOWN'"};
    if (!ascendTaskDB.dbRunner->QueryData(sql, oriData))
    {
        ERROR("Failed to obtain data from the % table.", ascendTaskDB.tableName);
    }
    return oriData;
}

std::vector<AscendTaskRow> TaskProcessor::ToSamples(const OriAscendTaskData &oriData)
{
    std::vector<AscendTaskRow> samples;
    if (!Utils::Reserve(samples, oriData.size()))
    {
        ERROR("Reserve for AscendTask sample data failed.");
        return samples;
    }
    for (const auto &row : oriData)
    {
        AscendTaskRow sample;
        // 与读库 SQL 的列序一致：start_time, duration, model_id, index_id, stream_id, task_id, context_id,
        // batch_id, connection_id, host_task_type, device_task_type, write_latency
        std::tie(sample.startTime, sample.duration, sample.modelId, sample.indexId, sample.streamId, sample.taskId,
                 sample.contextId, sample.batchId, sample.connectionId, sample.hostTaskType, sample.deviceTaskType,
                 sample.writeLatency) = row;
        samples.push_back(std::move(sample));
    }
    return samples;
}

std::vector<AscendTaskData> TaskProcessor::FormatData(const std::vector<AscendTaskRow> &samples,
                                                      const ProfTimeRecord &timeRecord, const uint16_t deviceId)
{
    std::vector<AscendTaskData> processedData;
    if (!Utils::Reserve(processedData, samples.size()))
    {
        ERROR("Reserve for AscendTask data failed.");
        return processedData;
    }
    AscendTaskData data;
    data.deviceId = deviceId;
    uint16_t platformVersion = Context::GetInstance().GetPlatformVersion(deviceId, profPath_);
    for (const auto &sample : samples)
    {
        data.duration = sample.duration;
        data.modelId = sample.modelId;
        data.indexId = sample.indexId;
        data.streamId = sample.streamId;
        data.taskId = sample.taskId;
        data.contextId = sample.contextId;
        data.batchId = sample.batchId;
        data.connectionId = sample.connectionId;
        data.hostType = sample.hostTaskType;
        data.deviceType = sample.deviceTaskType;
        data.writeLatency = sample.writeLatency;
        HPFloat start{sample.startTime};
        HPFloat end = start + HPFloat(data.duration);
        data.timestamp = GetLocalTime(start, timeRecord).Uint64();
        data.end = GetLocalTime(end, timeRecord).Uint64();
        data.taskType = GetTaskType(data.hostType, data.deviceType, platformVersion);
        processedData.push_back(data);
    }
    return processedData;
}

std::string TaskProcessor::GetTaskType(const std::string &hostType, const std::string &deviceType,
                                       uint16_t platformVersion)
{
    std::string taskType;
    const auto *sqeType = &HW_SQE_TYPE_TABLE;
    if (Context::IsChipV6(platformVersion))
    {
        sqeType = &CHIP_V6_SQE_TYPE_TABLE;
    }
    else if (Context::IsStarsChip(platformVersion))
    {
        sqeType = &STARS_SQE_TYPE_TABLE;
    }
    if (hostType != "FFTS_PLUS" && hostType != "UNKNOWN")
    {
        taskType = hostType;
    }
    else if (hostType == "FFTS_PLUS")
    {
        taskType = deviceType;
    }
    else
    {
        if (!Utils::IsNumber(deviceType))
        {
            taskType = deviceType;
        }
        else
        {
            const auto it = sqeType->find(deviceType);
            taskType =
                platformVersion != static_cast<int>(Chip::CHIP_V2_1_0) && it != sqeType->end() ? it->second : "Other";
        }
    }
    return taskType;
}
}  // namespace Domain
}  // namespace Analysis
