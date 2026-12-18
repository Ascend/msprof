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
#include "analysis/csrc/domain/data_process/system/block_detail_processor.h"

#include <set>

#include "analysis/csrc/domain/services/environment/context.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Domain::Environment;
using namespace Analysis::Common;

BlockDetailProcessor::BlockDetailProcessor(const std::string& profPath) : DataProcessor(profPath) {}

bool BlockDetailProcessor::Process()
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    bool flag = true;
    std::vector<BlockDetailData> blockDetailRes;
    // 数据中心已有该类型数据时一次性取出全部设备（不再按 deviceId 逐个查中间库），
    // 逐设备只做时间对齐与格式化；数据中心没有的设备再回退读中间库。
    std::set<uint16_t> servedIds;
    const auto inventoryData = dataInventory.GetAll<std::vector<V6BlockPmuRow>>();
    if (inventoryData != nullptr)
    {
        for (const auto& item : *inventoryData)
        {
            if (item.second == nullptr || item.second->empty())
            {
                continue;
            }
            LocaltimeContext localtimeContext;
            localtimeContext.deviceId = item.first;
            if (!Context::GetInstance().GetProfTimeRecordInfo(localtimeContext.timeRecord, profPath_, item.first))
            {
                ERROR(
                    "Failed to obtain the time in start_info and end_info, "
                    "profPath is %, device id is %.",
                    profPath_, item.first);
                flag = false;
                continue;
            }
            auto processedData = FormatData(*item.second, localtimeContext);
            if (processedData.empty())
            {
                ERROR("Format block detail data error, device id is %.", item.first);
                flag = false;
                continue;
            }
            blockDetailRes.insert(blockDetailRes.end(), processedData.begin(), processedData.end());
            servedIds.insert(item.first);
        }
    }
    auto deviceList = File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX);
    for (const auto& devicePath : deviceList)
    {
        const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
        if (deviceId == INVALID_DEVICE_ID)
        {
            ERROR("the invalid deviceId cannot to be identified, profPath is %.", profPath_);
            return false;
        }
        // 该设备的 V6BlockPmu 行已由数据中心提供，这里不再重复读库，避免同一份数据被消费两次。
        if (servedIds.count(deviceId) > 0)
        {
            continue;
        }
        LocaltimeContext localtimeContext;
        localtimeContext.deviceId = deviceId;
        if (!Context::GetInstance().GetProfTimeRecordInfo(localtimeContext.timeRecord, profPath_, deviceId))
        {
            ERROR(
                "Failed to obtain the time in start_info and end_info, "
                "profPath is %, device id is %.",
                profPath_, deviceId);
            return false;
        }
        std::vector<V6BlockPmuRow> samples;
        uint8_t status = ProcessData(devicePath, samples);
        if (status == CHECK_FAILED)
        {
            ERROR("Get original data failed.");
            flag = false;
            continue;
        }
        else if (status == NOT_EXIST || samples.empty())
        {
            continue;
        }
        auto processedData = FormatData(samples, localtimeContext);
        if (processedData.empty())
        {
            ERROR("Format block detail data error.");
            return false;
        }
        blockDetailRes.insert(blockDetailRes.end(), processedData.begin(), processedData.end());
    }
    if (!SaveToDataInventory<BlockDetailData>(std::move(blockDetailRes), PROCESSOR_NAME_BLOCK_DETAIL))
    {
        flag = false;
        ERROR("Save data failed, %.", PROCESSOR_NAME_BLOCK_DETAIL);
    }
    return flag;
}

uint8_t BlockDetailProcessor::ProcessData(const std::string& devicePath, std::vector<V6BlockPmuRow>& samples)
{
    DBInfo dbInfo("metric_summary.db", "V6BlockPmu");
    std::string dbPath = File::PathJoin({devicePath, SQLITE, dbInfo.dbName});
    if (!dbInfo.ConstructDBRunner(dbPath))
    {
        return false;
    }
    auto status = CheckPathAndTable(dbPath, dbInfo, false);
    if (status == CHECK_SUCCESS)
    {
        auto oriData = LoadData(dbPath, dbInfo);
        if (oriData.empty())
        {
            WARN("Original data is empty. DBPath is %.", dbPath);
        }
        samples = ToBlockPmuSamples(GetDeviceIdByDevicePath(devicePath), oriData);
    }
    return status;
}

OriBlockDetailDataFormat BlockDetailProcessor::LoadData(const std::string& dbPath, DBInfo& blockDetailDB)
{
    INFO("BlockDetailProcessor GetData, dir is %.", dbPath);
    OriBlockDetailDataFormat oriData;
    if (blockDetailDB.dbRunner == nullptr)
    {
        ERROR("Create % connection failed.", dbPath);
        return oriData;
    }
    auto columns = blockDetailDB.dbRunner->GetTableColumns(blockDetailDB.tableName);
    const bool hasFakeEndTime = std::any_of(columns.begin(), columns.end(), [](const Infra::TableColumn& column)
                                            { return column.name == "fake_end_time"; });
    const std::string fakeEndTime = hasFakeEndTime ? "fake_end_time" : "0";
    std::string sql = "SELECT stream_id, task_id, subtask_id, batch_id, start_time, duration, core_type, core_id, " +
                      fakeEndTime + " FROM " + blockDetailDB.tableName;
    if (!blockDetailDB.dbRunner->QueryData(sql, oriData))
    {
        ERROR("Query block detail data failed, db path is %.", dbPath);
        return oriData;
    }
    return oriData;
}

std::vector<V6BlockPmuRow> BlockDetailProcessor::ToBlockPmuSamples(uint16_t deviceId,
                                                                   const OriBlockDetailDataFormat& oriData)
{
    std::vector<V6BlockPmuRow> samples;
    samples.reserve(oriData.size());
    for (const auto& row : oriData)
    {
        // 与 LoadData 的列序保持一致：stream_id, task_id, subtask_id, batch_id, start_time, duration,
        // core_type, core_id, fake_end_time
        V6BlockPmuRow sample;
        sample.deviceId = deviceId;
        std::tie(sample.streamId, sample.taskId, sample.subtaskId, sample.batchId, sample.startTime, sample.duration,
                 sample.coreType, sample.coreId, sample.fakeEndTime) = row;
        samples.push_back(sample);
    }
    return samples;
}

std::vector<BlockDetailData> BlockDetailProcessor::FormatData(const std::vector<V6BlockPmuRow>& samples,
                                                              const LocaltimeContext& localtimeContext)
{
    std::vector<BlockDetailData> formatData;
    if (!Reserve(formatData, samples.size()))
    {
        ERROR("Reserve for block detail data failed, profPath is %, deviceId is %.", profPath_,
              localtimeContext.deviceId);
        return formatData;
    }
    BlockDetailData tempData;
    tempData.deviceId = localtimeContext.deviceId;
    double oriTimestamp;
    uint64_t oriFakeEndTime;
    for (const auto& sample : samples)
    {
        oriTimestamp = static_cast<double>(sample.startTime);
        oriFakeEndTime = sample.fakeEndTime;
        tempData.streamId = sample.streamId;
        tempData.taskId = sample.taskId;
        tempData.subtaskId = sample.subtaskId;
        tempData.batchId = sample.batchId;
        tempData.duration = sample.duration;
        tempData.coreType = sample.coreType;
        tempData.coreId = sample.coreId;
        HPFloat timestamp{oriTimestamp};
        HPFloat fakeEndTime{oriFakeEndTime};
        tempData.timestamp = GetLocalTime(timestamp, localtimeContext.timeRecord).Uint64();
        tempData.fakeEndTime =
            oriFakeEndTime == 0 ? 0 : GetLocalTime(fakeEndTime, localtimeContext.timeRecord).Uint64();
        formatData.push_back(tempData);
    }
    return formatData;
}
}  // namespace Domain
}  // namespace Analysis
