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
#include "analysis/csrc/domain/data_process/system/hbm_processor.h"

#include <tuple>

#include "analysis/csrc/domain/entities/hal/include/hal_hbm.h"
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
// HbmData stores IDs as uint8_t; the query must apply this filter before conversion.
const std::string HBM_ID_FILTER = "hbmid BETWEEN 0 AND " + std::to_string(UINT8_MAX);
}  // namespace

HBMProcessor::HBMProcessor(const std::string &profPath) : DataProcessor(profPath) {}

bool HBMProcessor::Process()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    bool flag = true;
    std::vector<HbmData> allProcessedData;
    // 数据中心已有该类型数据时一次性取出全部设备（不再按 deviceId 逐个查中间库），
    // 逐设备只做时间对齐与格式化；数据中心没有的设备再回退读中间库。
    const auto inventoryData = dataInventory.GetAll<std::vector<HbmBandwidthRow>>();
    if (inventoryData != nullptr)
    {
        for (const auto &item : *inventoryData)
        {
            if (item.second == nullptr || item.second->empty())
            {
                continue;
            }
            LocaltimeContext localtimeContext;
            localtimeContext.deviceId = item.first;
            if (!Context::GetInstance().GetProfTimeRecordInfo(localtimeContext.timeRecord, profPath_, item.first))
            {
                ERROR("Failed to obtain the time in start_info and end_info, profPath is %, device id is %.", profPath_,
                      item.first);
                flag = false;
                continue;
            }
            auto processedData = FormatData(ToOriData(*item.second), localtimeContext);
            FilterDataByStartTime(processedData, localtimeContext.timeRecord.startTimeNs, PROCESSOR_NAME_HBM);
            allProcessedData.insert(allProcessedData.end(), processedData.begin(), processedData.end());
        }
    }
    auto deviceList = File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX);
    for (const auto &devicePath : deviceList)
    {
        // 明细以数据中心命中的样本为准；未命中设备在 ProcessSingleDevice 内回退中间库。
        const std::vector<HbmBandwidthRow> *inventorySamples = nullptr;
        if (inventoryData != nullptr)
        {
            const auto slice = inventoryData->find(GetDeviceIdByDevicePath(devicePath));
            if (slice != inventoryData->end() && slice->second != nullptr && !slice->second->empty())
            {
                inventorySamples = slice->second.get();
            }
        }
        flag = ProcessSingleDevice(devicePath, inventorySamples, allProcessedData) && flag;
    }
    if (!SaveToDataInventory<HbmData>(std::move(allProcessedData), PROCESSOR_NAME_HBM))
    {
        flag = false;
        ERROR("Save memory on chip Data To DataInventory failed, profPath is %.", profPath_);
    }
    return flag;
}

bool HBMProcessor::ProcessSingleDevice(const std::string &devicePath,
                                       const std::vector<HbmBandwidthRow> *inventorySamples,
                                       std::vector<HbmData> &allProcessedData)
{
    LocaltimeContext localtimeContext;
    localtimeContext.deviceId = GetDeviceIdByDevicePath(devicePath);
    if (localtimeContext.deviceId == INVALID_DEVICE_ID)
    {
        ERROR("the invalid deviceId cannot to be identified, profPath is %.", profPath_);
        return false;
    }
    if (!Context::GetInstance().GetProfTimeRecordInfo(localtimeContext.timeRecord, profPath_,
                                                      localtimeContext.deviceId))
    {
        ERROR(
            "Failed to obtain the time in start_info and end_info, "
            "profPath is %, device id is %.",
            profPath_, localtimeContext.deviceId);
        return false;
    }
    DBInfo hbmDB("hbm.db", "HBMbwData");
    // 数据中心命中：明细已在 Process() 中处理，不再回读中间库。
    if (inventorySamples != nullptr)
    {
        return true;
    }
    std::string dbPath = File::PathJoin({devicePath, SQLITE, hbmDB.dbName});
    if (!hbmDB.ConstructDBRunner(dbPath) || hbmDB.dbRunner == nullptr)
    {
        ERROR("Create % connection failed.", dbPath);
        return false;
    }
    // 并不是所有场景都有memory on chip数据
    auto status = CheckPathAndTable(dbPath, hbmDB);
    if (status != CHECK_SUCCESS)
    {
        if (status == CHECK_FAILED)
        {
            return false;
        }
        return true;
    }
    auto processedData = ProcessData(hbmDB, localtimeContext);
    if (processedData.empty())
    {
        ERROR("Format memory on chip data error, dbPath is %.", dbPath);
        return false;
    }
    FilterDataByStartTime(processedData, localtimeContext.timeRecord.startTimeNs, PROCESSOR_NAME_HBM);
    allProcessedData.insert(allProcessedData.end(), processedData.begin(), processedData.end());
    return true;
}

std::vector<HbmData> HBMProcessor::ProcessData(const DBInfo &hbmDB, LocaltimeContext &localtimeContext)
{
    OriHbmData oriData = LoadData(hbmDB);
    if (oriData.empty())
    {
        ERROR("Get % data failed, profPath is %, device is %", hbmDB.tableName, profPath_, localtimeContext.deviceId);
        return {};
    }
    return FormatData(oriData, localtimeContext);
}

OriHbmData HBMProcessor::LoadData(const DBInfo &hbmDB)
{
    OriHbmData oriData;
    const std::string sql =
        "SELECT timestamp, bandwidth, hbmid, event_type FROM " + hbmDB.tableName + " WHERE " + HBM_ID_FILTER;
    if (!hbmDB.dbRunner->QueryData(sql, oriData) || oriData.empty())
    {
        ERROR("Failed to obtain data from the % table.", hbmDB.tableName);
    }
    return oriData;
}

OriHbmData HBMProcessor::ToOriData(const std::vector<HbmBandwidthRow> &bandwidthData)
{
    OriHbmData result;
    result.reserve(bandwidthData.size());
    for (const auto &sample : bandwidthData)
    {
        // hbmId 越界（交付结构 HbmData.hbmId 为 uint8）的样本丢弃，避免收窄截断。
        if (sample.hbmId > static_cast<uint32_t>(UINT8_MAX))
        {
            continue;
        }
        // 列序与 OriHbmData 元组定义一致：timestamp, bandwidth, hbmid, event_type
        result.emplace_back(sample.timestamp, sample.bandwidth, sample.hbmId, sample.eventType);
    }
    return result;
}

std::vector<HbmData> HBMProcessor::FormatData(const OriHbmData &oriData, const LocaltimeContext &localtimeContext)
{
    std::vector<HbmData> formatData;
    if (!Reserve(formatData, oriData.size()))
    {
        ERROR("Reserve for memory on chip data failed, profPath is %, deviceId is %.", profPath_,
              localtimeContext.deviceId);
        return formatData;
    }
    HbmData tempData;
    tempData.deviceId = localtimeContext.deviceId;
    double oriTimestamp;
    for (const auto &row : oriData)
    {
        std::tie(oriTimestamp, tempData.bandWidth, tempData.hbmId, tempData.eventType) = row;
        tempData.timestamp = HPFloat(oriTimestamp).Uint64();
        formatData.push_back(tempData);
    }
    return formatData;
}
}  // namespace Domain
}  // namespace Analysis
