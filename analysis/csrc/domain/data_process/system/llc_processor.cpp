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
#include "analysis/csrc/domain/data_process/system/llc_processor.h"

#include <cstddef>
#include <map>
#include <set>
#include <unordered_set>

#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/utils/config.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace analysis::dvvp::common::config;
using namespace Analysis::Common;

namespace
{
std::unordered_set<std::string> LLC_MODES = {LLC_PROFILING_READ, LLC_PROFILING_WRITE};

}

LLcProcessor::LLcProcessor(const std::string &profPath) : DataProcessor(profPath) {}

bool LLcProcessor::Process()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    bool flag = true;
    std::vector<LLcData> allProcessedData;
    std::vector<LLcSummaryData> allSummaryData;
    auto deviceList = File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX);
    // 数据中心优先：一次取出全部设备的 LLC 指标，逐设备只做时间对齐与格式化；
    // 未被数据中心覆盖的设备再走读库路径。
    std::set<uint16_t> servedIds;
    const auto inventoryData = dataInventory.GetAll<std::vector<LlcMetricData>>();
    if (inventoryData != nullptr)
    {
        for (const auto &item : *inventoryData)
        {
            if (item.second == nullptr)
            {
                continue;
            }
            servedIds.insert(item.first);
            flag = ProcessFromInventory(item.first, *item.second, allProcessedData, allSummaryData) && flag;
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
        flag = ProcessFromSqlite(devicePath, allProcessedData, allSummaryData) && flag;
    }
    if (!SaveToDataInventory<LLcData>(std::move(allProcessedData), PROCESSOR_NAME_LLC) ||
        !SaveToDataInventory<LLcSummaryData>(std::move(allSummaryData), PROCESSOR_NAME_LLC))
    {
        flag = false;
        ERROR("Save LLC Data To DataInventory failed, profPath is %.", profPath_);
    }
    return flag;
}

bool LLcProcessor::ProcessFromInventory(uint16_t deviceId, const std::vector<LlcMetricData> &samples,
                                        std::vector<LLcData> &allProcessedData,
                                        std::vector<LLcSummaryData> &allSummaryData)
{
    if (samples.empty())
    {
        WARN("No LLC inventory samples to format, device id is %.", deviceId);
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
    std::string mode;
    if (!GetProfilingMode(deviceId, mode))
    {
        return false;
    }
    auto processedData = FormatData(samples, localtimeContext, mode);
    if (processedData.empty())
    {
        ERROR("Format LLC data error, device id is %.", deviceId);
        return false;
    }
    FilterDataByStartTime(processedData, localtimeContext.timeRecord.startTimeNs, PROCESSOR_NAME_LLC);
    auto summaryData = ProcessSummaryData(deviceId, samples, mode);
    if (!summaryData.empty())
    {
        allSummaryData.insert(allSummaryData.end(), summaryData.begin(), summaryData.end());
    }
    allProcessedData.insert(allProcessedData.end(), processedData.begin(), processedData.end());
    return true;
}

bool LLcProcessor::ProcessFromSqlite(const std::string &devicePath, std::vector<LLcData> &allProcessedData,
                                     std::vector<LLcSummaryData> &allSummaryData)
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
    DBInfo llcDB("llc.db", "LLCMetrics");
    std::string dbPath = File::PathJoin({devicePath, SQLITE, llcDB.dbName});
    if (!llcDB.ConstructDBRunner(dbPath) || llcDB.dbRunner == nullptr)
    {
        ERROR("Create % connection failed.", dbPath);
        return false;
    }
    // 并不是所有场景都有LLC数据
    auto status = CheckPathAndTable(dbPath, llcDB);
    if (status != CHECK_SUCCESS)
    {
        if (status == CHECK_FAILED)
        {
            return false;
        }
        return true;
    }
    std::string mode;
    if (!GetProfilingMode(localtimeContext.deviceId, mode))
    {
        return false;
    }
    std::vector<LlcMetricData> metricData = LoadData(llcDB, localtimeContext.deviceId);
    if (metricData.empty())
    {
        ERROR("Get % data failed, profPath is %, device is %", llcDB.tableName, profPath_, localtimeContext.deviceId);
        return false;
    }
    auto processedData = FormatData(metricData, localtimeContext, mode);
    if (processedData.empty())
    {
        ERROR("Format LLC data error, dbPath is %.", dbPath);
        return false;
    }
    FilterDataByStartTime(processedData, localtimeContext.timeRecord.startTimeNs, PROCESSOR_NAME_LLC);

    auto summaryData = ProcessSummaryData(localtimeContext.deviceId, metricData, mode);
    if (summaryData.empty())
    {
        ERROR("Process LLC summary data error, dbPath is %.", dbPath);
        return false;
    }
    allProcessedData.insert(allProcessedData.end(), processedData.begin(), processedData.end());
    allSummaryData.insert(allSummaryData.end(), summaryData.begin(), summaryData.end());
    return true;
}

bool LLcProcessor::GetProfilingMode(uint16_t deviceId, std::string &mode)
{
    mode = Context::GetInstance().GetLLCProfiling(deviceId, profPath_);
    if (LLC_MODES.find(mode) == LLC_MODES.end())
    {
        ERROR("GetLLCProfiling failed in path: %, device id is %", profPath_, deviceId);
        return false;
    }
    return true;
}

std::vector<LLcSummaryData> LLcProcessor::ProcessSummaryData(uint16_t deviceId,
                                                             const std::vector<LlcMetricData> &metricData,
                                                             const std::string &mode)
{
    std::vector<LLcSummaryData> processedData;
    struct Totals
    {
        double hitRate = 0;
        double throughput = 0;
        std::size_t count = 0;
    };
    std::map<uint32_t, Totals> byLlcId;
    for (const auto &row : metricData)
    {
        auto &totals = byLlcId[row.l3tid];
        totals.hitRate += row.hitRate;
        totals.throughput += row.throughput;
        ++totals.count;
    }
    if (byLlcId.empty())
    {
        return processedData;
    }
    LLcSummaryData average;
    average.deviceId = deviceId;
    average.mode = mode;
    average.isAverage = true;
    double hitRateSum = 0;
    double throughputSum = 0;
    for (const auto &entry : byLlcId)
    {
        LLcSummaryData item;
        item.deviceId = deviceId;
        item.mode = mode;
        item.llcId = entry.first;
        item.hitRate = entry.second.hitRate / entry.second.count;
        item.throughput = entry.second.throughput / entry.second.count;
        item.hitRate *= PERCENTAGE;
        hitRateSum += item.hitRate;
        throughputSum += item.throughput;
        processedData.emplace_back(item);
    }
    average.hitRate = hitRateSum / processedData.size();
    average.throughput = throughputSum / processedData.size();
    processedData.insert(processedData.begin(), average);
    return processedData;
}

std::vector<LlcMetricData> LLcProcessor::LoadData(const DBInfo &llcDB, uint16_t deviceId)
{
    using LlcMetricRow = std::vector<std::tuple<uint32_t, double, double, double>>;
    LlcMetricRow rows;
    std::string sql{"SELECT l3tid, timestamp, hitrate, throughput FROM " + llcDB.tableName +
                    " WHERE device_id = " + std::to_string(deviceId)};
    if (!llcDB.dbRunner->QueryData(sql, rows) || rows.empty())
    {
        ERROR("Failed to obtain data from the % table.", llcDB.tableName);
        return {};
    }
    std::vector<LlcMetricData> metricData;
    if (!Reserve(metricData, rows.size()))
    {
        return {};
    }
    for (const auto &row : rows)
    {
        LlcMetricData item;
        item.deviceId = deviceId;
        std::tie(item.l3tid, item.timestamp, item.hitRate, item.throughput) = row;
        metricData.emplace_back(item);
    }
    return metricData;
}

std::vector<LLcData> LLcProcessor::FormatData(const std::vector<LlcMetricData> &metricData,
                                              const LocaltimeContext &localtimeContext, const std::string &mode)
{
    std::vector<LLcData> formatData;
    if (!Reserve(formatData, metricData.size()))
    {
        ERROR("Reserve for LLC data failed, profPath is %, deviceId is %.", profPath_, localtimeContext.deviceId);
        return formatData;
    }
    LLcData tempData;
    tempData.deviceId = localtimeContext.deviceId;
    tempData.mode = mode;
    for (const auto &row : metricData)
    {
        tempData.llcID = row.l3tid;
        tempData.timestamp = HPFloat(row.timestamp).Uint64();
        tempData.hitRate = row.hitRate * PERCENTAGE;
        tempData.throughput = row.throughput;
        formatData.emplace_back(tempData);
    }
    return formatData;
}
}  // namespace Domain
}  // namespace Analysis
