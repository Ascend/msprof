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

#include "analysis/csrc/domain/data_process/system/low_power_processor.h"

#include <algorithm>
#include <set>

#include "analysis/csrc/domain/services/environment/context.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Common;

LowPowerProcessor::LowPowerProcessor(const std::string& profPath) : DataProcessor(profPath) {}

bool LowPowerProcessor::Process()
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    auto version = Context::GetInstance().GetPlatformVersion(DEFAULT_DEVICE_ID, profPath_);
    if (!Context::GetInstance().IsChipV6(version))
    {
        WARN("This platformVersion: % does not support the processing of low power data.", version);
        return true;
    }
    bool flag = true;
    std::vector<LowPowerData> res;
    // 数据中心已有 LowPower 采样时一次性取出全部设备（不再按 deviceId 逐个查中间库），
    // 逐设备只做时间对齐与格式化；数据中心没有的设备再回退读中间库。
    const auto inventoryData = dataInventory.GetAll<std::vector<LowPowerRow>>();
    std::set<uint16_t> servedIds;
    if (inventoryData != nullptr)
    {
        for (const auto& item : *inventoryData)
        {
            if (item.second == nullptr || item.second->empty())
            {
                continue;
            }
            const uint16_t deviceId = item.first;
            ProfTimeRecord timeRecord;
            if (!Context::GetInstance().GetProfTimeRecordInfo(timeRecord, profPath_, deviceId))
            {
                ERROR("Failed to GetProfTimeRecordInfo, fileDir is %, device id is %.", profPath_, deviceId);
                flag = false;
                continue;
            }
            std::vector<LowPowerData> processedData;
            if (!FormatData(deviceId, timeRecord, *item.second, processedData))
            {
                ERROR("FormatData failed, device id is %.", deviceId);
                flag = false;
                continue;
            }
            res.insert(res.end(), processedData.begin(), processedData.end());
            servedIds.insert(deviceId);
        }
    }
    auto deviceList = File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX);
    for (const auto& devicePath : deviceList)
    {
        // 解析不出设备号时按「未由数据中心提供」处理，避免与数据中心里的无效键误匹配。
        const uint16_t inventoryDeviceId = GetDeviceIdByDevicePath(devicePath);
        const bool servedByInventory =
            inventoryDeviceId != Analysis::Common::INVALID_DEVICE_ID && servedIds.count(inventoryDeviceId) > 0;
        if (!ProcessOneDevice(devicePath, servedByInventory, res))
        {
            flag = false;
        }
    }
    if (!SaveToDataInventory<LowPowerData>(std::move(res), PROCESSOR_NAME_LOW_POWER))
    {
        flag = false;
        ERROR("Save data failed, %.", PROCESSOR_NAME_LOW_POWER);
    }
    return flag;
}

bool LowPowerProcessor::ProcessOneDevice(const std::string& devicePath, bool skipDetailData,
                                         std::vector<LowPowerData>& res)
{
    auto deviceId = GetDeviceIdByDevicePath(devicePath);
    if (deviceId == INVALID_DEVICE_ID)
    {
        ERROR("The invalid deviceId cannot to be identified.");
        return false;
    }
    // 该设备的 LowPower 采样已由数据中心提供，这里不再读中间库，避免同一份数据被消费两次。
    if (skipDetailData)
    {
        return true;
    }
    ProfTimeRecord timeRecord;
    if (!Context::GetInstance().GetProfTimeRecordInfo(timeRecord, profPath_, deviceId))
    {
        ERROR("Failed to GetProfTimeRecordInfo, fileDir is %, device id is %.", profPath_, deviceId);
        return false;
    }
    OriLowPowerDataFormat oriLowPowerData;
    if (!ProcessData(devicePath, oriLowPowerData))
    {
        ERROR("Get original data failed.");
        return false;
    }
    std::vector<LowPowerData> processedData;
    if (!FormatData(deviceId, timeRecord, ToLowPowerSamples(oriLowPowerData), processedData))
    {
        ERROR("FormatData failed, fileDir is %.", devicePath);
        return false;
    }
    res.insert(res.end(), processedData.begin(), processedData.end());
    return true;
}

bool LowPowerProcessor::ProcessData(const std::string& devicePath, OriLowPowerDataFormat& oriData)
{
    DBInfo dbInfo("lowpower.db", "LowPower");
    std::string dbPath = File::PathJoin({devicePath, SQLITE, dbInfo.dbName});
    if (!dbInfo.ConstructDBRunner(dbPath))
    {
        ERROR("Create % connection failed.", dbPath);
        return false;
    }
    auto status = CheckPathAndTable(dbPath, dbInfo, false);
    if (status == CHECK_FAILED)
    {
        return false;
    }
    else if (status == CHECK_SUCCESS)
    {
        oriData = LoadData(dbPath, dbInfo);
    }
    if (oriData.empty())
    {
        WARN("Original data is empty. DBPath is %", dbPath);
    }
    return true;
}

LowPowerProcessor::OriLowPowerDataFormat LowPowerProcessor::LoadData(const std::string& dbPath, DBInfo& lowPowerDB)
{
    INFO("LowPowerProcessor GetData, dir is %", dbPath);
    OriLowPowerDataFormat oriData;
    if (lowPowerDB.dbRunner == nullptr)
    {
        ERROR("Create % connection failed.", dbPath);
        return oriData;
    }
    std::string sql = "SELECT timestamp, die_id, data0_soft FROM " + lowPowerDB.tableName;
    if (!lowPowerDB.dbRunner->QueryData(sql, oriData))
    {
        ERROR("Query lowpower data failed, db path is %.", dbPath);
        return oriData;
    }
    return oriData;
}

std::vector<LowPowerRow> LowPowerProcessor::ToLowPowerSamples(const OriLowPowerDataFormat& oriData)
{
    std::vector<LowPowerRow> samples;
    if (!Reserve(samples, oriData.size()))
    {
        return samples;
    }
    for (const auto& row : oriData)
    {
        // 与 SQL 的列序保持一致：timestamp, die_id, data0_soft
        LowPowerRow sample;
        std::tie(sample.timestamp, sample.dieId, sample.data0Soft) = row;
        samples.push_back(sample);
    }
    return samples;
}

bool LowPowerProcessor::FormatData(const uint16_t& deviceId, const ProfTimeRecord& timeRecord,
                                   const std::vector<LowPowerRow>& oriLowPowerData,
                                   std::vector<LowPowerData>& processedData)
{
    INFO("LowPowerProcessor FormatData.");
    if (oriLowPowerData.empty())
    {
        WARN("freq original data is empty, it will use default freq.");
    }
    if (!Reserve(processedData, oriLowPowerData.size()))
    {
        ERROR("Reserve for freq data failed.");
        return false;
    }
    LowPowerData lowPowerData;
    lowPowerData.deviceId = deviceId;
    for (const auto& sample : oriLowPowerData)
    {
        // 保持改造前的取值顺序：时间戳先按落库行的整型取值转成 double，再构造 HPFloat
        double oriTimestamp = static_cast<double>(sample.timestamp);
        lowPowerData.dieId = sample.dieId;
        lowPowerData.freq = sample.data0Soft;
        HPFloat timestamp = oriTimestamp;
        lowPowerData.timestamp = GetLocalTime(timestamp, timeRecord).Uint64();
        processedData.push_back(lowPowerData);
    }
    std::sort(processedData.begin(), processedData.end(),
              [](const LowPowerData& ld, const LowPowerData& rd) { return ld.timestamp < rd.timestamp; });
    return true;
}
}  // namespace Domain
}  // namespace Analysis
