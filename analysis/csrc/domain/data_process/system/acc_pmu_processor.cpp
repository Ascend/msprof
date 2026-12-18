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

#include "analysis/csrc/domain/data_process/system/acc_pmu_processor.h"

#include <set>

#include "analysis/csrc/domain/entities/hal/include/hal_pmu.h"
#include "analysis/csrc/domain/services/environment/context.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Common;
AccPmuProcessor::AccPmuProcessor(const std::string &profPath) : DataProcessor(profPath) {}

bool AccPmuProcessor::Process()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    bool flag = true;
    std::vector<AccPmuData> res;
    // 数据中心已有该类型数据时一次性取出全部设备（不再按 deviceId 逐个查中间库），
    // 逐设备只做时间对齐与格式化；数据中心没有的设备再回退读中间库。
    std::set<uint16_t> inventoryDevices;
    const auto inventoryData = dataInventory.GetAll<std::vector<AccPmuRow>>();
    if (inventoryData != nullptr)
    {
        for (const auto &item : *inventoryData)
        {
            if (item.second == nullptr || item.second->empty())
            {
                continue;
            }
            Utils::LocaltimeContext localtimeContext;
            localtimeContext.deviceId = item.first;
            if (!Context::GetInstance().GetProfTimeRecordInfo(localtimeContext.timeRecord, profPath_, item.first))
            {
                ERROR("Failed to get time record info data. Path is %, device id is %", profPath_, item.first);
                flag = false;
                continue;
            }
            auto processedData = FormatData(*item.second, localtimeContext.timeRecord, localtimeContext.deviceId);
            FilterDataByStartTime(processedData, localtimeContext.timeRecord.startTimeNs, PROCESSOR_NAME_ACC_PMU);
            res.insert(res.end(), processedData.begin(), processedData.end());
            inventoryDevices.insert(item.first);
        }
    }
    auto deviceList = Utils::File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX);
    for (const auto &devicePath : deviceList)
    {
        // 解析不出设备号时按「未由数据中心提供」处理，避免与数据中心里的无效键误匹配。
        const uint16_t inventoryDeviceId = GetDeviceIdByDevicePath(devicePath);
        const bool servedByInventory =
            inventoryDeviceId != Analysis::Common::INVALID_DEVICE_ID && inventoryDevices.count(inventoryDeviceId) > 0;
        flag = ProcessOneDevice(devicePath, servedByInventory, res) && flag;
    }
    if (!SaveToDataInventory<AccPmuData>(std::move(res), PROCESSOR_NAME_ACC_PMU))
    {
        ERROR("Save data failed, %.", PROCESSOR_NAME_ACC_PMU);
        flag = false;
    }
    return flag;
}

bool AccPmuProcessor::ProcessOneDevice(const std::string &devicePath, bool skipDetailData, std::vector<AccPmuData> &res)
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
    Utils::ProfTimeRecord timeRecord;
    if (!Context::GetInstance().GetProfTimeRecordInfo(timeRecord, profPath_, deviceId))
    {
        ERROR("Failed to get time record info data. Path is %, device id is %", profPath_, deviceId);
        return false;
    }
    DBInfo accPmuDB("acc_pmu.db", "AccPmu");
    std::string dbPath = Utils::File::PathJoin({devicePath, SQLITE, accPmuDB.dbName});
    if (!accPmuDB.ConstructDBRunner(dbPath))
    {
        return false;
    }
    auto status = CheckPathAndTable(dbPath, accPmuDB);
    if (status != CHECK_SUCCESS)
    {
        return status != CHECK_FAILED;
    }
    auto dbRows = LoadData(accPmuDB, dbPath);
    if (dbRows.empty())
    {
        ERROR("Get acc_pmu original data failed in %.", dbPath);
        return false;
    }
    // 回退路径：把中间库行填成业务结构体，deviceId 由当前设备路径解析得到。
    std::vector<AccPmuRow> oriData;
    oriData.reserve(dbRows.size());
    for (const auto &row : dbRows)
    {
        AccPmuRow sample;
        sample.accId = std::get<0>(row);
        sample.readBandwidth = std::get<1>(row);
        sample.writeBandwidth = std::get<2>(row);
        sample.readOst = std::get<3>(row);
        sample.writeOst = std::get<4>(row);
        sample.timestamp = std::get<5>(row);
        oriData.push_back(std::move(sample));
    }
    auto processedData = FormatData(oriData, timeRecord, deviceId);
    if (processedData.empty())
    {
        ERROR("format acc_pmu data failed, dbPath is %.", dbPath);
        return false;
    }
    FilterDataByStartTime(processedData, timeRecord.startTimeNs, PROCESSOR_NAME_ACC_PMU);
    res.insert(res.end(), processedData.begin(), processedData.end());
    return true;
}

OriAccPmuData AccPmuProcessor::LoadData(const DBInfo &accPmuDB, const std::string &dbPath)
{
    OriAccPmuData oriData;
    if (accPmuDB.dbRunner == nullptr)
    {
        ERROR("Create % connection failed.", dbPath);
        return oriData;
    }
    std::string sql{
        "SELECT acc_id, read_bandwidth, write_bandwidth, read_ost, write_ost, timestamp "
        "FROM " +
        accPmuDB.tableName + " ORDER BY timestamp ASC, acc_id ASC"};
    if (!accPmuDB.dbRunner->QueryData(sql, oriData))
    {
        ERROR("Failed to obtain data from the % table.", accPmuDB.tableName);
    }
    return oriData;
}

std::vector<AccPmuData> AccPmuProcessor::FormatData(const std::vector<AccPmuRow> &oriData,
                                                    const Utils::ProfTimeRecord &timeRecord, const uint16_t deviceId)
{
    std::vector<AccPmuData> processedData;
    if (!Utils::Reserve(processedData, oriData.size()))
    {
        ERROR("Reserve for AccPmu data failed.");
        return processedData;
    }
    AccPmuData data;
    data.deviceId = deviceId;
    for (const auto &row : oriData)
    {
        data.readBwLevel = row.readBandwidth;
        data.writeBwLevel = row.writeBandwidth;
        data.readOstLevel = row.readOst;
        data.writeOstLevel = row.writeOst;
        HPFloat time{row.timestamp};
        data.accId = static_cast<uint16_t>(row.accId);
        data.timestamp = GetLocalTime(time, timeRecord).Uint64();
        processedData.push_back(data);
    }
    return processedData;
}
}  // namespace Domain
}  // namespace Analysis
