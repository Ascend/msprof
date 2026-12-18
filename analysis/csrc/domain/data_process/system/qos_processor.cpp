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
#include "analysis/csrc/domain/data_process/system/qos_processor.h"

#include <map>
#include <set>

#include "analysis/csrc/domain/services/environment/context.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Common;

QosProcessor::QosProcessor(const std::string &profPath) : DataProcessor(profPath) {}

bool QosProcessor::Process()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    bool flag = true;
    std::vector<QosData> allProcessedData;
    const bool isChipV6 =
        Context::GetInstance().IsChipV6(Context::GetInstance().GetPlatformVersion(DEFAULT_DEVICE_ID, profPath_));
    std::shared_ptr<const std::map<uint16_t, std::shared_ptr<const std::vector<HalQosBwData>>>> v4Inventory;
    std::shared_ptr<const std::map<uint16_t, std::shared_ptr<const std::vector<QosProfileBwData>>>> v6Inventory;
    if (isChipV6)
    {
        v6Inventory = dataInventory.GetAll<std::vector<QosProfileBwData>>();
    }
    else
    {
        v4Inventory = dataInventory.GetAll<std::vector<HalQosBwData>>();
    }
    auto deviceList = File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX);
    // 数据中心优先：一次取出全部设备的 QoS 数据，逐设备只做时间对齐与格式化；
    // 未被数据中心覆盖的设备再走读库路径。
    std::set<uint16_t> servedIds;
    if (v4Inventory != nullptr)
    {
        for (const auto &item : *v4Inventory)
        {
            if (item.second == nullptr)
            {
                continue;
            }
            servedIds.insert(item.first);
            flag = ProcessFromInventory(item.first, *item.second, allProcessedData) && flag;
        }
    }
    else if (v6Inventory != nullptr)
    {
        for (const auto &item : *v6Inventory)
        {
            if (item.second == nullptr)
            {
                continue;
            }
            servedIds.insert(item.first);
            std::vector<HalQosBwData> converted;
            converted.reserve(item.second->size());
            for (const auto &profile : *item.second)
            {
                HalQosBwData bw;
                bw.timestamp = profile.timestamp;
                bw.dieId = profile.dieId;
                bw.metrics = profile.metrics;
                converted.emplace_back(bw);
            }
            flag = ProcessFromInventory(item.first, converted, allProcessedData) && flag;
        }
    }
    for (const auto &devicePath : deviceList)
    {
        // 解析不出设备号时按「未由数据中心提供」处理，避免与数据中心里的无效键误匹配。
        const uint16_t inventoryDeviceId = GetDeviceIdByDevicePath(devicePath);
        if (inventoryDeviceId != Analysis::Common::INVALID_DEVICE_ID && servedIds.count(inventoryDeviceId) > 0)
        {
            continue;
        }
        flag = ProcessFromSqlite(devicePath, allProcessedData) && flag;
    }
    if (!SaveToDataInventory<QosData>(std::move(allProcessedData), PROCESSOR_NAME_QOS))
    {
        flag = false;
        ERROR("Save qos Data To DataInventory failed, profPath is %.", profPath_);
    }
    return flag;
}

bool QosProcessor::ProcessFromInventory(uint16_t deviceId, const std::vector<HalQosBwData> &samples,
                                        std::vector<QosData> &allProcessedData)
{
    if (samples.empty())
    {
        WARN("No QoS inventory samples to format, device id is %.", deviceId);
        return true;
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
    auto processedData = FormatData(samples, localtimeContext);
    if (processedData.empty())
    {
        ERROR("Format qos data error, device id is %.", deviceId);
        return false;
    }
    FilterDataByStartTime(processedData, localtimeContext.timeRecord.startTimeNs, PROCESSOR_NAME_QOS);
    allProcessedData.insert(allProcessedData.end(), processedData.begin(), processedData.end());
    return true;
}

bool QosProcessor::ProcessFromSqlite(const std::string &devicePath, std::vector<QosData> &allProcessedData)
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
    DBInfo qosDB("qos.db", "QosBwData");
    std::string dbPath = File::PathJoin({devicePath, SQLITE, qosDB.dbName});
    if (!qosDB.ConstructDBRunner(dbPath) || qosDB.dbRunner == nullptr)
    {
        ERROR("Create % connection failed.", dbPath);
        return false;
    }
    // 并不是所有场景都有Qos数据
    auto status = CheckPathAndTable(dbPath, qosDB);
    if (status != CHECK_SUCCESS)
    {
        if (status == CHECK_FAILED)
        {
            return false;
        }
        return true;
    }
    std::vector<HalQosBwData> bwData = LoadData(qosDB);
    if (bwData.empty())
    {
        ERROR("Get % data failed, profPath is %, device is %", qosDB.tableName, profPath_, localtimeContext.deviceId);
        return false;
    }
    auto processedData = FormatData(bwData, localtimeContext);
    if (processedData.empty())
    {
        ERROR("Format qos data error, dbPath is %.", dbPath);
        return false;
    }
    FilterDataByStartTime(processedData, localtimeContext.timeRecord.startTimeNs, PROCESSOR_NAME_QOS);
    allProcessedData.insert(allProcessedData.end(), processedData.begin(), processedData.end());
    return true;
}

std::vector<HalQosBwData> QosProcessor::LoadData(const DBInfo &qosDB)
{
    // A2/A3场景无dieId 新场景中仅后8个内容有效
    OriQosData oriData;
    std::string sql{"SELECT timestamp, -1, bw1, bw2, bw3, bw4, bw5, bw6, bw7, bw8, bw9, bw10 FROM " + qosDB.tableName};
    const bool isChipV6 =
        Context::GetInstance().IsChipV6(Context::GetInstance().GetPlatformVersion(DEFAULT_DEVICE_ID, profPath_));
    if (isChipV6)
    {
        sql = "SELECT timestamp, die_id, bw3, bw4, bw5, bw6, bw7, bw8, bw9, bw10, 0, 0 FROM " + qosDB.tableName;
    }

    if (!qosDB.dbRunner->QueryData(sql, oriData) || oriData.empty())
    {
        ERROR("Failed to obtain data from the % table.", qosDB.tableName);
        return {};
    }
    std::vector<HalQosBwData> bwData;
    if (!Reserve(bwData, oriData.size()))
    {
        return {};
    }
    for (const auto &row : oriData)
    {
        HalQosBwData item;
        item.timestamp = std::get<0>(row);
        item.dieId = std::get<1>(row);
        if (isChipV6)
        {
            // V6 的查询只取 bw3~bw10，按原始语义落在 metrics[2..9]；metrics[0..1] 在 V6 下不消费。
            item.metrics[2] = std::get<2>(row);
            item.metrics[3] = std::get<3>(row);
            item.metrics[4] = std::get<4>(row);
            item.metrics[5] = std::get<5>(row);
            item.metrics[6] = std::get<6>(row);
            item.metrics[7] = std::get<7>(row);
            item.metrics[8] = std::get<8>(row);
            item.metrics[9] = std::get<9>(row);
        }
        else
        {
            item.metrics[0] = std::get<2>(row);
            item.metrics[1] = std::get<3>(row);
            item.metrics[2] = std::get<4>(row);
            item.metrics[3] = std::get<5>(row);
            item.metrics[4] = std::get<6>(row);
            item.metrics[5] = std::get<7>(row);
            item.metrics[6] = std::get<8>(row);
            item.metrics[7] = std::get<9>(row);
            item.metrics[8] = std::get<10>(row);
            item.metrics[9] = std::get<11>(row);
        }
        bwData.emplace_back(item);
    }
    return bwData;
}

std::vector<QosData> QosProcessor::FormatData(const std::vector<HalQosBwData> &bwData,
                                              const LocaltimeContext &localtimeContext)
{
    std::vector<QosData> formatData;
    if (!Reserve(formatData, bwData.size()))
    {
        ERROR("Reserve for qos data failed, profPath is %, deviceId is %.", profPath_, localtimeContext.deviceId);
        return formatData;
    }
    const bool isChipV6 =
        Context::GetInstance().IsChipV6(Context::GetInstance().GetPlatformVersion(DEFAULT_DEVICE_ID, profPath_));
    QosData tempData;
    tempData.deviceId = localtimeContext.deviceId;
    for (const auto &item : bwData)
    {
        // 与中间库两条查询的列映射保持一致：V6 只有 bw3~bw10 有效（映射到 bw1~bw8），bw9/bw10 置零。
        if (isChipV6)
        {
            tempData.dieId = item.dieId;
            tempData.bw1 = item.metrics[2];
            tempData.bw2 = item.metrics[3];
            tempData.bw3 = item.metrics[4];
            tempData.bw4 = item.metrics[5];
            tempData.bw5 = item.metrics[6];
            tempData.bw6 = item.metrics[7];
            tempData.bw7 = item.metrics[8];
            tempData.bw8 = item.metrics[9];
            tempData.bw9 = 0;
            tempData.bw10 = 0;
        }
        else
        {
            tempData.dieId = item.dieId;
            tempData.bw1 = item.metrics[0];
            tempData.bw2 = item.metrics[1];
            tempData.bw3 = item.metrics[2];
            tempData.bw4 = item.metrics[3];
            tempData.bw5 = item.metrics[4];
            tempData.bw6 = item.metrics[5];
            tempData.bw7 = item.metrics[6];
            tempData.bw8 = item.metrics[7];
            tempData.bw9 = item.metrics[8];
            tempData.bw10 = item.metrics[9];
        }
        HPFloat timestamp = item.timestamp;
        tempData.timestamp = GetLocalTime(timestamp, localtimeContext.timeRecord).Uint64();
        formatData.push_back(tempData);
    }
    return formatData;
}
}  // namespace Domain
}  // namespace Analysis
