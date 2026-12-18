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
#include "analysis/csrc/domain/data_process/system/pcie_processor.h"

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
namespace
{
// Convert B/us to B/s without truncating the intermediate result to uint32_t.
void ConvertMicrosecToSec(BandwidthData& data)
{
    data.min *= MICRO_SECOND;
    data.max *= MICRO_SECOND;
    data.avg *= MICRO_SECOND;
}

// 处理 PCIeData 中的所有 BandwidthData 类型的成员, B/us -> B/s
void ConvertBandwidthData(PCIeData& data)
{
    // 无txNonpostLatency
    ConvertMicrosecToSec(data.txPost);
    ConvertMicrosecToSec(data.txNonpost);
    ConvertMicrosecToSec(data.txCpl);
    ConvertMicrosecToSec(data.rxPost);
    ConvertMicrosecToSec(data.rxNonpost);
    ConvertMicrosecToSec(data.rxCpl);
}
}  // namespace

PCIeProcessor::PCIeProcessor(const std::string& profPaths) : DataProcessor(profPaths) {}

bool PCIeProcessor::Process()
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    INFO("PCIeProcessor Process, dir is %", profPath_);
    auto deviceList = File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX);
    // Match Python's sorted(sub_dirs): device_10 precedes device_2.
    std::sort(deviceList.begin(), deviceList.end());
    std::vector<PCIeData> res;
    bool flag = true;
    // 数据中心优先：一次取出全部设备的 PCIe 原始数据，逐设备只做时间对齐与格式化；
    // 未被数据中心覆盖的设备再走读库路径。
    std::set<uint16_t> servedIds;
    const auto inventoryData = dataInventory.GetAll<std::vector<HalPcieData>>();
    if (inventoryData != nullptr)
    {
        for (const auto& item : *inventoryData)
        {
            if (item.second == nullptr)
            {
                continue;
            }
            servedIds.insert(item.first);
            flag = ProcessFromInventory(item.first, *item.second, res) && flag;
        }
    }
    for (const auto& devicePath : deviceList)
    {
        // 解析不出设备号时按「未由数据中心提供」处理，避免与数据中心里的无效键误匹配。
        const uint16_t inventoryDeviceId = GetDeviceIdByDevicePath(devicePath);
        if (inventoryDeviceId != Analysis::Common::INVALID_DEVICE_ID && servedIds.count(inventoryDeviceId) > 0)
        {
            continue;
        }
        flag = ProcessFromSqlite(devicePath, res) && flag;
    }
    if (!SaveToDataInventory<PCIeData>(std::move(res), PROCESSOR_NAME_PCIE))
    {
        flag = false;
        ERROR("Save data failed, %.", PROCESSOR_NAME_PCIE);
    }
    return flag;
}

bool PCIeProcessor::ProcessFromInventory(uint16_t deviceId, const std::vector<HalPcieData>& samples,
                                         std::vector<PCIeData>& res)
{
    if (samples.empty())
    {
        WARN("No eligible PCIe inventory samples, device id is %.", deviceId);
        return true;
    }
    std::vector<PCIeData> processedData;
    if (!FormatDeviceData(deviceId, samples, processedData))
    {
        return false;
    }
    res.insert(res.end(), processedData.begin(), processedData.end());
    return true;
}

bool PCIeProcessor::ProcessFromSqlite(const std::string& devicePath, std::vector<PCIeData>& res)
{
    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    if (deviceId == INVALID_DEVICE_ID)
    {
        ERROR("the invalid deviceId cannot to be identified.");
        return false;
    }
    DBInfo pcieDB("pcie.db", "PcieOriginalData");
    auto dbPath = File::PathJoin({devicePath, SQLITE, pcieDB.dbName});
    if (!pcieDB.ConstructDBRunner(dbPath))
    {
        ERROR("Create % connection failed, device id is %.", dbPath, deviceId);
        return false;
    }
    const auto status = CheckPathAndTable(dbPath, pcieDB, false);
    if (status == CHECK_FAILED)
    {
        return false;
    }
    if (status != CHECK_SUCCESS)
    {
        // 该设备没有 pcie 中间库表，也没有数据中心明细，视为无 pcie 数据。
        return true;
    }
    std::vector<HalPcieData> pcieData;
    if (!LoadData(dbPath, pcieDB, pcieData))
    {
        return false;
    }
    if (pcieData.empty())
    {
        INFO("No eligible PCIe Timeline samples, db path is %, device id is %.", dbPath, deviceId);
        return true;
    }
    std::vector<PCIeData> processedData;
    if (!FormatDeviceData(deviceId, pcieData, processedData))
    {
        return false;
    }
    res.insert(res.end(), processedData.begin(), processedData.end());
    return true;
}

bool PCIeProcessor::FormatDeviceData(uint16_t deviceId, const std::vector<HalPcieData>& pcieData,
                                     std::vector<PCIeData>& processedData)
{
    LocaltimeContext localtimeContext;
    if (!Context::GetInstance().GetProfTimeRecordInfo(localtimeContext.timeRecord, profPath_, deviceId))
    {
        ERROR("Failed to GetProfTimeRecordInfo, fileDir is %, device id is %.", profPath_, deviceId);
        return false;
    }
    if (!Context::GetInstance().GetClockMonotonicRaw(localtimeContext.hostMonotonic, true, deviceId, profPath_) ||
        !Context::GetInstance().GetClockMonotonicRaw(localtimeContext.deviceMonotonic, false, deviceId, profPath_))
    {
        ERROR("Device MonotonicRaw is invalid in path: %., device id is %", profPath_, deviceId);
        return false;
    }
    if (!FormatData(localtimeContext, pcieData, processedData))
    {
        ERROR("FormatData failed, fileDir is %.", profPath_);
        return false;
    }
    FilterDataByStartTime(processedData, localtimeContext.timeRecord.startTimeNs, PROCESSOR_NAME_PCIE);
    return true;
}

bool PCIeProcessor::LoadData(const std::string& dbPath, const Analysis::Infra::DBInfo& pcieDB,
                             std::vector<HalPcieData>& pcieData)
{
    INFO("PCIeProcessor GetData, dir is %.", dbPath);
    if (pcieDB.dbRunner == nullptr)
    {
        ERROR("Create % connection failed.", dbPath);
        return false;
    }
    std::string sql =
        "SELECT device_id, timestamp, tx_p_bandwidth_min, tx_p_bandwidth_max, tx_p_bandwidth_avg, "
        "tx_np_bandwidth_min, tx_np_bandwidth_max, tx_np_bandwidth_avg, tx_cpl_bandwidth_min, "
        "tx_cpl_bandwidth_max, tx_cpl_bandwidth_avg, tx_np_latency_min, tx_np_latency_max, "
        "tx_np_latency_avg, rx_p_bandwidth_min, rx_p_bandwidth_max, rx_p_bandwidth_avg, "
        "rx_np_bandwidth_min, rx_np_bandwidth_max, rx_np_bandwidth_avg, rx_cpl_bandwidth_min, "
        "rx_cpl_bandwidth_max, rx_cpl_bandwidth_avg "
        "FROM " +
        pcieDB.tableName + " WHERE tx_p_bandwidth_max >= tx_p_bandwidth_min";
    PCIeDataFormat rows;
    if (!pcieDB.dbRunner->QueryData(sql, rows))
    {
        ERROR("Query PCIe data failed, db path is %.", dbPath);
        return false;
    }
    if (!Reserve(pcieData, rows.size()))
    {
        return false;
    }
    // 与 SQL 的列序一致：device_id, timestamp, 21 个带宽/时延指标
    for (const auto& row : rows)
    {
        HalPcieData item;
        uint16_t rowDeviceId = 0;
        std::tie(rowDeviceId, item.timestamp, item.txPBandwidthMin, item.txPBandwidthMax, item.txPBandwidthAvg,
                 item.txNpBandwidthMin, item.txNpBandwidthMax, item.txNpBandwidthAvg, item.txCplBandwidthMin,
                 item.txCplBandwidthMax, item.txCplBandwidthAvg, item.txNpLatencyMin, item.txNpLatencyMax,
                 item.txNpLatencyAvg, item.rxPBandwidthMin, item.rxPBandwidthMax, item.rxPBandwidthAvg,
                 item.rxNpBandwidthMin, item.rxNpBandwidthMax, item.rxNpBandwidthAvg, item.rxCplBandwidthMin,
                 item.rxCplBandwidthMax, item.rxCplBandwidthAvg) = row;
        item.deviceId = rowDeviceId;
        pcieData.emplace_back(item);
    }
    return true;
}

bool PCIeProcessor::FormatData(const LocaltimeContext& localtimeContext, const std::vector<HalPcieData>& pcieData,
                               std::vector<PCIeData>& processedData)
{
    INFO("PCIeProcessor FormatData.");
    if (pcieData.empty())
    {
        ERROR("Pcie original data is empty.");
        return false;
    }
    if (!Reserve(processedData, pcieData.size()))
    {
        ERROR("Reserve for PCIe data failed.");
        return false;
    }
    PCIeData tempData;
    for (const auto& data : pcieData)
    {
        // 与中间库查询条件保持一致：仅保留 max >= min 的样本
        if (data.txPBandwidthMax < data.txPBandwidthMin)
        {
            continue;
        }
        tempData.deviceId = static_cast<uint16_t>(data.deviceId);
        tempData.txPost.min = data.txPBandwidthMin;
        tempData.txPost.max = data.txPBandwidthMax;
        tempData.txPost.avg = data.txPBandwidthAvg;
        tempData.txNonpost.min = data.txNpBandwidthMin;
        tempData.txNonpost.max = data.txNpBandwidthMax;
        tempData.txNonpost.avg = data.txNpBandwidthAvg;
        tempData.txCpl.min = data.txCplBandwidthMin;
        tempData.txCpl.max = data.txCplBandwidthMax;
        tempData.txCpl.avg = data.txCplBandwidthAvg;
        tempData.txNonpostLatency.min = data.txNpLatencyMin;
        tempData.txNonpostLatency.max = data.txNpLatencyMax;
        tempData.txNonpostLatency.avg = data.txNpLatencyAvg;
        tempData.rxPost.min = data.rxPBandwidthMin;
        tempData.rxPost.max = data.rxPBandwidthMax;
        tempData.rxPost.avg = data.rxPBandwidthAvg;
        tempData.rxNonpost.min = data.rxNpBandwidthMin;
        tempData.rxNonpost.max = data.rxNpBandwidthMax;
        tempData.rxNonpost.avg = data.rxNpBandwidthAvg;
        tempData.rxCpl.min = data.rxCplBandwidthMin;
        tempData.rxCpl.max = data.rxCplBandwidthMax;
        tempData.rxCpl.avg = data.rxCplBandwidthAvg;
        HPFloat timestamp = GetTimeBySamplingTimestamp(
            static_cast<double>(data.timestamp), localtimeContext.hostMonotonic, localtimeContext.deviceMonotonic);
        tempData.timestamp = GetLocalTime(timestamp, localtimeContext.timeRecord).Uint64();
        // 时延单位本身即为ns, 带宽单位 B/us -> B/s
        ConvertBandwidthData(tempData);
        processedData.push_back(tempData);
    }
    if (processedData.empty())
    {
        ERROR("PCIe data processing error.");
        return false;
    }
    return true;
}
}  // namespace Domain
}  // namespace Analysis
