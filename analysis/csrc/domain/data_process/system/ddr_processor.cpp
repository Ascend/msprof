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
#include "analysis/csrc/domain/data_process/system/ddr_processor.h"

#include <algorithm>

#include "analysis/csrc/domain/services/environment/context.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Common;
DDRProcessor::DDRProcessor(const std::string& profPaths) : DataProcessor(profPaths) {}

uint8_t DDRProcessor::LoadData(const std::string& devicePath, OriDataFormat& oriData)
{
    DBInfo ddrDB("ddr.db", "DDRMetricData");
    std::string dbPath = File::PathJoin({devicePath, SQLITE, ddrDB.dbName});
    if (!ddrDB.ConstructDBRunner(dbPath))
    {
        return CHECK_FAILED;
    }
    auto status = CheckPathAndTable(dbPath, ddrDB);
    if (status != CHECK_SUCCESS)
    {
        return status;
    }
    std::string sql{"SELECT device_id, timestamp, flux_read, flux_write FROM " + ddrDB.tableName};
    if (!ddrDB.dbRunner->QueryData(sql, oriData))
    {
        ERROR("Failed to obtain data from the % table.", ddrDB.tableName);
        return CHECK_FAILED;
    }
    return CHECK_SUCCESS;
}

OriDataFormat DDRProcessor::LoadDataFromInventory(uint16_t deviceId)
{
    OriDataFormat result;
    const auto inventoryRows = DataInventory::GetInstance().GetPtr<std::vector<DDRMetricRow>>(deviceId);
    if (inventoryRows == nullptr)
    {
        return result;
    }
    result.reserve(inventoryRows->size());
    for (const auto& row : *inventoryRows)
    {
        result.emplace_back(deviceId, static_cast<double>(row.timestamp), row.fluxRead, row.fluxWrite);
    }
    return result;
}

std::vector<DDRData> DDRProcessor::FormatData(const OriDataFormat& oriData, const LocaltimeContext& localtimeContext)
{
    std::vector<DDRData> processedData;
    DDRData data;
    if (!Reserve(processedData, oriData.size()))
    {
        ERROR("Reserve for DDR data failed.");
        return processedData;
    }
    uint32_t deviceId;  // 这里使用uint32是因为db_runner的QueryData方法不支持存储精度低于uint32的数据
    double oriTimestamp;
    double fluxRead;
    double fluxWrite;
    for (auto& row : oriData)
    {
        std::tie(deviceId, oriTimestamp, fluxRead, fluxWrite) = row;
        HPFloat timestamp =
            GetTimeBySamplingTimestamp(oriTimestamp, localtimeContext.hostMonotonic, localtimeContext.deviceMonotonic);
        data.deviceId = static_cast<uint16_t>(deviceId);
        data.timestamp = GetLocalTime(timestamp, localtimeContext.timeRecord).Uint64();
        data.fluxRead = fluxRead * BYTE_SIZE * BYTE_SIZE;
        data.fluxWrite = fluxWrite * BYTE_SIZE * BYTE_SIZE;
        processedData.push_back(data);
    }
    return processedData;
}

bool DDRProcessor::ProcessOneDevice(const std::string& devicePath, std::vector<DDRData>& res)
{
    LocaltimeContext localtimeContext;
    uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    if (deviceId == INVALID_DEVICE_ID)
    {
        ERROR("The invalid deviceId cannot to be identified.");
        return false;
    }
    if (!Context::GetInstance().GetProfTimeRecordInfo(localtimeContext.timeRecord, profPath_, deviceId))
    {
        ERROR("Failed to obtain the time in start_info and end_info. Path is %, device id is %.", profPath_, deviceId);
        return false;
    }
    if (!Context::GetInstance().GetClockMonotonicRaw(localtimeContext.hostMonotonic, true, deviceId, profPath_) ||
        !Context::GetInstance().GetClockMonotonicRaw(localtimeContext.deviceMonotonic, false, deviceId, profPath_))
    {
        ERROR("Device MonotonicRaw is invalid in path: %., device id is %", profPath_, deviceId);
        return false;
    }
    OriDataFormat oriData = LoadDataFromInventory(deviceId);
    if (oriData.empty())
    {
        auto status = LoadData(devicePath, oriData);
        if (status == CHECK_FAILED)
        {
            return false;
        }
        if (status != CHECK_SUCCESS)
        {
            return true;
        }
        if (oriData.empty())
        {
            ERROR("Get DDR data failed in %.", devicePath);
            return false;
        }
    }
    auto formatData = FormatData(oriData, localtimeContext);
    if (formatData.empty())
    {
        ERROR("DDR Data format data failed. Path is %.", devicePath);
        return false;
    }
    FilterDataByStartTime(formatData, localtimeContext.timeRecord.startTimeNs, PROCESSOR_NAME_DDR);
    res.insert(res.end(), formatData.begin(), formatData.end());
    return true;
}

bool DDRProcessor::Process()
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    bool flag = true;
    std::vector<DDRData> res;
    auto deviceList = File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX);
    std::sort(deviceList.begin(), deviceList.end());
    for (const auto& devicePath : deviceList)
    {
        flag = ProcessOneDevice(devicePath, res) && flag;
    }
    if (!SaveToDataInventory<DDRData>(std::move(res), PROCESSOR_NAME_DDR))
    {
        flag = false;
        ERROR("Save data failed, %.", PROCESSOR_NAME_DDR);
    }
    return flag;
}
}  // namespace Domain
}  // namespace Analysis
