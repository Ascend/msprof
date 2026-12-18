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

#include "analysis/csrc/domain/data_process/system/aicore_freq_processor.h"

#include <algorithm>
#include <map>
#include <memory>
#include <set>
#include <utility>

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
// freq.db 的 FreqParse 表有两类写方，且只运行在互斥的芯片场景：
//   FreqPersistence    -> std::vector<FreqRow>    （310B / V6 上的变频采样）
//   LpmInfoPersistence -> std::vector<FreqLpmRow> （910B 上的 AIC 频率补充）
// DataInventory 的 (type, deviceId) 只允许一个生产者，所以两类数据分别发布；
// 读方两份都取、按 deviceId 合并，任一写方的数据都不会被丢弃。
template <typename Sample>
void MergeInventorySamples(
    const std::shared_ptr<const std::map<uint16_t, std::shared_ptr<const std::vector<Sample>>>>& inventory,
    std::map<uint16_t, std::vector<FreqRow>>& mergedSamples)
{
    if (inventory == nullptr)
    {
        return;
    }
    for (const auto& item : *inventory)
    {
        if (item.second == nullptr || item.second->empty())
        {
            continue;
        }
        auto& samples = mergedSamples[item.first];
        samples.reserve(samples.size() + item.second->size());
        for (const auto& sample : *item.second)
        {
            samples.push_back(FreqRow{sample.sysCnt, sample.freq});
        }
    }
}
}  // namespace

AicoreFreqProcessor::AicoreFreqProcessor(const std::string& profPath) : DataProcessor(profPath) {}

bool AicoreFreqProcessor::Process()
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    auto version = Context::GetInstance().GetPlatformVersion(DEFAULT_DEVICE_ID, profPath_);
    if (version != static_cast<int>(Chip::CHIP_V4_1_0) && version != static_cast<int>(Chip::CHIP_V1_1_1))
    {
        // 当前仅支持910b 和 310b处理低功耗变频数据
        WARN("This platformVersion: % does not support the processing of aicore freq data.", version);
        return true;
    }
    bool flag = true;
    std::vector<LowPowerData> res;
    // 数据中心已有 FreqParse 行时一次性取出全部设备（不再按设备逐个查中间库），
    // 逐设备只做时间对齐与格式化；数据中心没有的设备再回退读中间库。
    std::map<uint16_t, std::vector<FreqRow>> inventorySamples;
    MergeInventorySamples(dataInventory.GetAll<std::vector<FreqRow>>(), inventorySamples);
    MergeInventorySamples(dataInventory.GetAll<std::vector<FreqLpmRow>>(), inventorySamples);
    std::set<uint16_t> servedIds;
    for (const auto& item : inventorySamples)
    {
        LocaltimeContext localtimeContext;
        localtimeContext.deviceId = item.first;
        const uint16_t deviceId = localtimeContext.deviceId;
        if (!Context::GetInstance().GetProfTimeRecordInfo(localtimeContext.timeRecord, profPath_, deviceId))
        {
            ERROR("Failed to GetProfTimeRecordInfo, fileDir is %, device id is %.", profPath_, deviceId);
            flag = false;
            continue;
        }
        Utils::SyscntConversionParams params;
        if (!Context::GetInstance().GetSyscntConversionParams(params, deviceId, profPath_))
        {
            ERROR("GetSyscntConversionParams failed, profPath is %.", profPath_);
            flag = false;
            continue;
        }
        std::vector<LowPowerData> processedData;
        if (!FormatData(localtimeContext, params, item.second, processedData))
        {
            ERROR("FormatData failed, device id is %.", deviceId);
            flag = false;
            continue;
        }
        res.insert(res.end(), processedData.begin(), processedData.end());
        servedIds.insert(deviceId);
    }
    auto deviceList = File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX);
    for (const auto& devicePath : deviceList)
    {
        // 解析不出设备号时按「未由数据中心提供」处理，避免与数据中心里的无效键误匹配。
        const uint16_t inventoryDeviceId = GetDeviceIdByDevicePath(devicePath);
        const bool servedByInventory =
            inventoryDeviceId != Analysis::Common::INVALID_DEVICE_ID && servedIds.count(inventoryDeviceId) > 0;
        flag = ProcessSingleDevice(devicePath, servedByInventory, res) && flag;
    }
    if (!SaveToDataInventory<LowPowerData>(std::move(res), PROCESSOR_NAME_AICORE_FREQ))
    {
        flag = false;
        ERROR("Save data failed, %.", PROCESSOR_NAME_AICORE_FREQ);
    }
    return flag;
}

bool AicoreFreqProcessor::ProcessSingleDevice(const std::string& devicePath, bool skipDetailData,
                                              std::vector<LowPowerData>& allProcessedData)
{
    auto deviceId = GetDeviceIdByDevicePath(devicePath);
    if (deviceId == INVALID_DEVICE_ID)
    {
        ERROR("The invalid deviceId cannot to be identified.");
        return false;
    }
    // 该设备的 FreqParse 行已由数据中心提供，这里不再重复读库，避免同一份数据被消费两次。
    if (skipDetailData)
    {
        return true;
    }
    LocaltimeContext localtimeContext;
    localtimeContext.deviceId = deviceId;
    if (!Context::GetInstance().GetProfTimeRecordInfo(localtimeContext.timeRecord, profPath_, deviceId))
    {
        ERROR("Failed to GetProfTimeRecordInfo, fileDir is %, device id is %.", profPath_, deviceId);
        return false;
    }
    Utils::SyscntConversionParams params;
    if (!Context::GetInstance().GetSyscntConversionParams(params, deviceId, profPath_))
    {
        ERROR("GetSyscntConversionParams failed, profPath is %.", profPath_);
        return false;
    }
    std::vector<FreqRow> freqData;
    if (!ProcessData(devicePath, freqData))
    {
        ERROR("Get original data failed.");
        return false;
    }
    std::vector<LowPowerData> processedData;
    if (!FormatData(localtimeContext, params, freqData, processedData))
    {
        ERROR("FormatData failed, fileDir is %.", devicePath);
        return false;
    }
    allProcessedData.insert(allProcessedData.end(), processedData.begin(), processedData.end());
    return true;
}

bool AicoreFreqProcessor::ProcessData(const std::string& devicePath, std::vector<FreqRow>& freqData)
{
    DBInfo dbInfo("freq.db", "FreqParse");
    std::string dbPath = File::PathJoin({devicePath, SQLITE, dbInfo.dbName});
    if (!dbInfo.ConstructDBRunner(dbPath))
    {
        return false;
    }
    auto status = CheckPathAndTable(dbPath, dbInfo);
    if (status == CHECK_FAILED)
    {
        return false;
    }
    else if (status == CHECK_SUCCESS)
    {
        freqData = ToFreqSamples(LoadData(dbPath, dbInfo));
    }
    if (freqData.empty())
    {
        WARN("Original data is empty. DBPath is %", dbPath);
    }
    return true;
}

AicoreFreqProcessor::OriFreqDataFormat AicoreFreqProcessor::LoadData(const std::string& dbPath, DBInfo& freqDB)
{
    INFO("AicoreFreqProcessor GetData, dir is %", dbPath);
    AicoreFreqProcessor::OriFreqDataFormat oriData;
    if (freqDB.dbRunner == nullptr)
    {
        ERROR("Create % connection failed.", dbPath);
        return oriData;
    }
    std::string sql = "SELECT syscnt, freq FROM " + freqDB.tableName;
    if (!freqDB.dbRunner->QueryData(sql, oriData))
    {
        ERROR("Query freq data failed, db path is %.", dbPath);
        return oriData;
    }
    return oriData;
}

std::vector<FreqRow> AicoreFreqProcessor::ToFreqSamples(const AicoreFreqProcessor::OriFreqDataFormat& oriData)
{
    std::vector<FreqRow> samples;
    samples.reserve(oriData.size());
    for (const auto& row : oriData)
    {
        // 与 SQL 读取的列序保持一致：syscnt, freq
        FreqRow sample;
        std::tie(sample.sysCnt, sample.freq) = row;
        samples.push_back(sample);
    }
    return samples;
}

bool AicoreFreqProcessor::FormatData(const LocaltimeContext& localtimeContext,
                                     const Utils::SyscntConversionParams& params, const std::vector<FreqRow>& freqData,
                                     std::vector<LowPowerData>& processedData)
{
    INFO("AicoreFreqProcessor FormatData.");
    const uint16_t deviceId = localtimeContext.deviceId;
    double freq = 0.0;
    if (!Context::GetInstance().GetPmuFreq(freq, deviceId, profPath_))
    {
        ERROR("Get default freq data failed.");
        return false;
    }
    if (freqData.empty())
    {
        WARN("freq original data is empty, it will use default freq.");
    }
    // 2是开始和结束的两条记录
    if (!Reserve(processedData, freqData.size() + 2))
    {
        ERROR("Reserve for freq data failed.");
        return false;
    }
    LowPowerData lowPowerData;
    // 将频率置为默认频率，避免最后插入结束记录时 频率为0
    lowPowerData.freq = freq;
    lowPowerData.deviceId = deviceId;
    for (const auto& sample : freqData)
    {
        lowPowerData.freq = sample.freq;
        HPFloat hostTimestamp{GetTimeFromSyscnt(sample.sysCnt, params)};
        lowPowerData.timestamp = GetLocalTime(hostTimestamp, localtimeContext.timeRecord).Uint64();
        if (lowPowerData.timestamp < localtimeContext.timeRecord.startTimeNs)
        {
            freq = lowPowerData.freq;
            continue;
        }
        processedData.push_back(lowPowerData);
    }
    if (localtimeContext.timeRecord.endTimeNs != localtimeContext.timeRecord.startTimeNs + DEFAULT_DURATION_TIME_NS)
    {
        lowPowerData.timestamp = localtimeContext.timeRecord.endTimeNs;
        // 结束时间的freq为最后一条记录的freq
        processedData.push_back(lowPowerData);
    }
    // 如果开始时间前无记录，则使用默认freq；如果有记录，则使用开始时间前的freq(此时添加
    // db里的数据将为乱序，但不影响数据读取)
    lowPowerData.timestamp = localtimeContext.timeRecord.startTimeNs;
    lowPowerData.freq = freq;
    processedData.push_back(lowPowerData);
    std::sort(processedData.begin(), processedData.end(),
              [](const LowPowerData& ld, const LowPowerData& rd) { return ld.timestamp < rd.timestamp; });
    return true;
}
}  // namespace Domain
}  // namespace Analysis
