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
#include "analysis/csrc/domain/data_process/system/soc_bandwidth_processor.h"

#include <set>

#include "analysis/csrc/domain/services/environment/context.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Common;

SocBandwidthProcessor::SocBandwidthProcessor(const std::string& profPaths) : DataProcessor(profPaths) {}

OriSocDataFormat SocBandwidthProcessor::LoadData(const DBInfo& socProfilerDB, const std::string& dbPath)
{
    OriSocDataFormat oriData;
    if (socProfilerDB.dbRunner == nullptr)
    {
        ERROR("Create % connection failed.", dbPath);
        return oriData;
    }
    std::string sql{
        "SELECT l2_buffer_bw_level, mata_bw_level, sys_time "
        "FROM " +
        socProfilerDB.tableName};
    if (!socProfilerDB.dbRunner->QueryData(sql, oriData))
    {
        ERROR("Failed to obtain data from the % table.", socProfilerDB.tableName);
    }
    return oriData;
}

std::vector<SocBandwidthData> SocBandwidthProcessor::FormatData(const std::vector<InterSocRow>& oriData,
                                                                const Utils::ProfTimeRecord& timeRecord,
                                                                const uint16_t deviceId)
{
    std::vector<SocBandwidthData> processedData;
    SocBandwidthData data;
    if (!Utils::Reserve(processedData, oriData.size()))
    {
        ERROR("Reserve for SocBandwidthData data failed.");
        return processedData;
    }
    data.deviceId = deviceId;
    for (auto& row : oriData)
    {
        data.l2BufferBwLevel = row.l2BufferBwLevel;
        data.mataBwLevel = row.mataBwLevel;
        HPFloat timestamp{row.sysTime};
        data.timestamp = GetLocalTime(timestamp, timeRecord).Uint64();
        processedData.push_back(data);
    }
    return processedData;
}

bool SocBandwidthProcessor::Process()
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    bool flag = true;
    std::vector<SocBandwidthData> res;
    // 数据中心已有该类型数据时一次性取出全部设备，逐设备只做时间对齐与格式化；
    // 数据中心没有的设备再回退读中间库。
    std::set<uint16_t> inventoryDevices;
    const auto inventoryData = dataInventory.GetAll<std::vector<InterSocRow>>();
    if (inventoryData != nullptr)
    {
        for (const auto& item : *inventoryData)
        {
            if (item.second == nullptr || item.second->empty())
            {
                continue;
            }
            ProfTimeRecord timeRecord;
            if (!Context::GetInstance().GetProfTimeRecordInfo(timeRecord, profPath_, item.first))
            {
                ERROR("Failed to obtain the time in start_info and end_info. Prof path is %, device id is %.",
                      profPath_, item.first);
                flag = false;
                continue;
            }
            auto formatData = FormatData(*item.second, timeRecord, item.first);
            FilterDataByStartTime(formatData, timeRecord.startTimeNs, PROCESSOR_NAME_SOC);
            res.insert(res.end(), formatData.begin(), formatData.end());
            inventoryDevices.insert(item.first);
        }
    }
    auto deviceList = Utils::File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX);
    for (const auto& devicePath : deviceList)
    {
        // 解析不出设备号时按「未由数据中心提供」处理，避免与数据中心里的无效键误匹配。
        const uint16_t inventoryDeviceId = GetDeviceIdByDevicePath(devicePath);
        const bool servedByInventory =
            inventoryDeviceId != Analysis::Common::INVALID_DEVICE_ID && inventoryDevices.count(inventoryDeviceId) > 0;
        flag = ProcessSingleDevice(devicePath, servedByInventory, res) && flag;
    }
    if (!SaveToDataInventory(std::move(res), PROCESSOR_NAME_SOC))
    {
        ERROR("Save data failed, %.", PROCESSOR_NAME_SOC);
        flag = false;
    }
    return flag;
}

bool SocBandwidthProcessor::ProcessSingleDevice(const std::string& devicePath, bool skipDetailData,
                                                std::vector<SocBandwidthData>& res)
{
    uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    if (deviceId == INVALID_DEVICE_ID)
    {
        ERROR("the invalid deviceId cannot to be identified.");
        return false;
    }
    // 该设备的采样已由数据中心提供，直接返回，避免重复取时间记录与读中间库。
    if (skipDetailData)
    {
        return true;
    }
    ProfTimeRecord timeRecord;
    if (!Context::GetInstance().GetProfTimeRecordInfo(timeRecord, profPath_, deviceId))
    {
        ERROR(
            "Failed to obtain the time in start_info and end_info. "
            "Prof path is %, device id is %.",
            profPath_, deviceId);
        return false;
    }
    DBInfo socProfilerDB("soc_profiler.db", "InterSoc");
    std::string dbPath = Utils::File::PathJoin({devicePath, SQLITE, socProfilerDB.dbName});
    if (!socProfilerDB.ConstructDBRunner(dbPath))
    {
        return false;
    }
    auto status = CheckPathAndTable(dbPath, socProfilerDB);
    if (status != CHECK_SUCCESS)
    {
        if (status == CHECK_FAILED)
        {
            return false;
        }
        return true;
    }
    auto dbRows = LoadData(socProfilerDB, dbPath);
    if (dbRows.empty())
    {
        ERROR("Get % data failed in %.", socProfilerDB.tableName, dbPath);
        return false;
    }
    // 回退路径：把中间库行填成业务结构体，deviceId 由当前设备路径解析得到。
    std::vector<InterSocRow> oriData;
    oriData.reserve(dbRows.size());
    for (const auto& row : dbRows)
    {
        InterSocRow sample;
        sample.l2BufferBwLevel = std::get<0>(row);
        sample.mataBwLevel = std::get<1>(row);
        sample.sysTime = std::get<2>(row);
        oriData.push_back(std::move(sample));
    }
    auto formatData = FormatData(oriData, timeRecord, deviceId);
    if (formatData.empty())
    {
        ERROR("Soc data format failed, DBPath is %", dbPath);
        return false;
    }
    FilterDataByStartTime(formatData, timeRecord.startTimeNs, PROCESSOR_NAME_SOC);
    res.insert(res.end(), formatData.begin(), formatData.end());
    return true;
}
}  // namespace Domain
}  // namespace Analysis
