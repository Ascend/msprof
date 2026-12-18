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
#include "analysis/csrc/domain/data_process/system/ub_processor.h"

#include <cstddef>
#include <set>
#include <utility>

#include "analysis/csrc/domain/services/environment/context.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Domain::Environment;
using namespace Analysis::Common;

namespace
{
// UBBwData 建表列序（database.cpp 中的 UBBwData）：device_id、port_id、time_stamp 之后的 14 列依次为
// udma_rx_bind, udma_tx_bind, rx_port_band_width, rx_packet_rate, rx_bytes, rx_packets,
// rx_errors, rx_dropped, tx_port_band_width, tx_packet_rate, tx_bytes, tx_packets, tx_errors, tx_dropped。
// 写方 ub_persistence 的 MakeUbRow 用 MakeIndexSequence<14> 把 metrics[0..13] 按该顺序落库，
// 因此 metrics[0]=udma_rx_bind、metrics[1]=udma_tx_bind、metrics[2]=rx_port_band_width、
// metrics[8]=tx_port_band_width；读方只用到这 4 列。
constexpr std::size_t UB_METRIC_UDMA_RX_BIND = 0;
constexpr std::size_t UB_METRIC_UDMA_TX_BIND = 1;
constexpr std::size_t UB_METRIC_RX_PORT_BAND_WIDTH = 2;
constexpr std::size_t UB_METRIC_TX_PORT_BAND_WIDTH = 8;

UbProcessor::OriUbFormat LoadUbData(const DBInfo &dbInfo)
{
    UbProcessor::OriUbFormat oriData;
    std::string sql{
        "SELECT device_id, port_id, time_stamp, udma_rx_bind,"
        " udma_tx_bind, rx_port_band_width, tx_port_band_width FROM " +
        dbInfo.tableName};
    if (!dbInfo.dbRunner->QueryData(sql, oriData))
    {
        ERROR("Failed to obtain data from the % table.", dbInfo.tableName);
    }
    return oriData;
}
}  // namespace

UbProcessor::UbProcessor(const std::string &profPath) : DataProcessor(profPath) {}

std::vector<HalUbBwData> UbProcessor::ToSamples(const UbProcessor::OriUbFormat &oriData)
{
    std::vector<HalUbBwData> samples;
    samples.reserve(oriData.size());
    for (const auto &row : oriData)
    {
        HalUbBwData sample;
        // 与 SQL 列序一致：device_id, port_id, time_stamp 及读方用到的 4 个 metrics 列，其余 metrics 留默认值
        std::tie(sample.deviceId, sample.portId, sample.timestamp, sample.metrics[UB_METRIC_UDMA_RX_BIND],
                 sample.metrics[UB_METRIC_UDMA_TX_BIND], sample.metrics[UB_METRIC_RX_PORT_BAND_WIDTH],
                 sample.metrics[UB_METRIC_TX_PORT_BAND_WIDTH]) = row;
        samples.emplace_back(std::move(sample));
    }
    return samples;
}

std::vector<UbData> UbProcessor::FormatData(const std::vector<HalUbBwData> &samples,
                                            const LocaltimeContext &localtimeContext)
{
    std::vector<UbData> formatData;
    if (!Utils::Reserve(formatData, samples.size()))
    {
        ERROR("Reserve for ub data failed.");
        return formatData;
    }
    UbData tempData;
    for (const auto &sample : samples)
    {
        // 与改造前一致：device_id/port_id 取自样本行，时间戳按 host 单调时钟对齐 localtimeContext
        tempData.deviceId = static_cast<uint16_t>(sample.deviceId);
        tempData.portId = sample.portId;
        tempData.udmaRxBind = static_cast<uint32_t>(sample.metrics[UB_METRIC_UDMA_RX_BIND]);
        tempData.udmaTxBind = static_cast<uint32_t>(sample.metrics[UB_METRIC_UDMA_TX_BIND]);
        tempData.rxPortBandWidth = static_cast<uint32_t>(sample.metrics[UB_METRIC_RX_PORT_BAND_WIDTH]);
        tempData.txPortBandWidth = static_cast<uint32_t>(sample.metrics[UB_METRIC_TX_PORT_BAND_WIDTH]);
        const double timestampCnt = static_cast<double>(sample.timestamp);
        HPFloat timestamp = GetTimeBySamplingTimestamp(timestampCnt * MS_TO_US, localtimeContext.hostMonotonic, 0);
        tempData.timestamp = GetLocalTime(timestamp, localtimeContext.timeRecord).Uint64();
        formatData.push_back(tempData);
    }
    return formatData;
}

bool UbProcessor::GetLocaltimeContext(uint16_t deviceId, LocaltimeContext &localtimeContext) const
{
    localtimeContext.deviceId = deviceId;
    if (!Context::GetInstance().GetClockMonotonicRaw(localtimeContext.hostMonotonic, true, deviceId, profPath_) ||
        !Context::GetInstance().GetClockMonotonicRaw(localtimeContext.deviceMonotonic, false, deviceId, profPath_))
    {
        ERROR("Device MonotonicRaw is invalid in path: %., device id is %", profPath_, deviceId);
        return false;
    }
    if (!Context::GetInstance().GetProfTimeRecordInfo(localtimeContext.timeRecord, profPath_, deviceId))
    {
        ERROR("Failed to obtain the time in start_info and end_info, profPath is %.", profPath_);
        return false;
    }
    return true;
}

bool UbProcessor::ProcessSingleDevice(const std::string &devicePath, bool skipDetailData,
                                      std::vector<UbData> &allProcessedData)
{
    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    if (deviceId == INVALID_DEVICE_ID)
    {
        ERROR("the invalid deviceId cannot to be identified, profPath is %.", profPath_);
        return false;
    }
    if (skipDetailData)
    {
        // 明细数据已由数据中心提供，无需再按设备访问中间库。
        return true;
    }
    LocaltimeContext localtimeContext;
    if (!GetLocaltimeContext(deviceId, localtimeContext))
    {
        return false;
    }
    DBInfo ubDB("ub.db", "UBBwData");
    std::string dbPath = Utils::File::PathJoin({devicePath, SQLITE, ubDB.dbName});
    if (!ubDB.ConstructDBRunner(dbPath) || ubDB.dbRunner == nullptr)
    {
        ERROR("Create % connection failed.", dbPath);
        return false;
    }
    auto status = CheckPathAndTable(dbPath, ubDB);
    if (status != CHECK_SUCCESS)
    {
        if (status == CHECK_FAILED)
        {
            return false;
        }
        return true;
    }
    UbProcessor::OriUbFormat oriData = LoadUbData(ubDB);
    if (oriData.empty())
    {
        ERROR("Get % data failed in %.", ubDB.tableName, dbPath);
        return false;
    }
    auto processedData = FormatData(ToSamples(oriData), localtimeContext);
    if (processedData.empty())
    {
        ERROR("Format ub data error, dbPath is %.", dbPath);
        return false;
    }
    allProcessedData.insert(allProcessedData.end(), processedData.begin(), processedData.end());
    return true;
}

bool UbProcessor::Process()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    bool flag = true;
    std::vector<UbData> allProcessedData;
    // 数据中心已有该类型数据时一次性取出全部设备（不再按 deviceId 逐个查中间库），
    // 逐设备只做时间对齐与格式化；数据中心没有的设备再回退读中间库。两条路径共用同一份 FormatData。
    std::set<uint16_t> servedIds;
    const auto all = dataInventory.GetAll<std::vector<HalUbBwData>>();
    if (all != nullptr)
    {
        for (const auto &item : *all)
        {
            if (item.second == nullptr || item.second->empty())
            {
                continue;
            }
            LocaltimeContext localtimeContext;
            if (!GetLocaltimeContext(item.first, localtimeContext))
            {
                flag = false;
                continue;
            }
            auto processedData = FormatData(*item.second, localtimeContext);
            if (processedData.empty())
            {
                ERROR("Format ub data error, device id is %.", item.first);
                flag = false;
                continue;
            }
            allProcessedData.insert(allProcessedData.end(), processedData.begin(), processedData.end());
            servedIds.insert(item.first);
        }
    }
    auto deviceList = File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX);
    for (const auto &devicePath : deviceList)
    {
        // 解析不出设备号时按「未由数据中心提供」处理，避免与数据中心里的无效键误匹配。
        const uint16_t inventoryDeviceId = GetDeviceIdByDevicePath(devicePath);
        const bool servedByInventory =
            inventoryDeviceId != Analysis::Common::INVALID_DEVICE_ID && servedIds.count(inventoryDeviceId) > 0;
        flag = ProcessSingleDevice(devicePath, servedByInventory, allProcessedData) && flag;
    }
    if (!SaveToDataInventory<UbData>(std::move(allProcessedData), PROCESSOR_NAME_UB))
    {
        flag = false;
        ERROR("Save ub Data To DataInventory failed, profPath is %.", profPath_);
    }
    return flag;
}
}  // namespace Domain
}  // namespace Analysis
