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
#include "analysis/csrc/domain/data_process/system/sio_processor.h"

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
// 通信类：字节按 1000 换算。dataSize(Byte) × (1e9 / 10^6) / duration(ns) = MB/s
constexpr double TMP_UINT = static_cast<double>(NANO_SECOND) / static_cast<double>(COMM_BYTES_PER_MB);
const std::unordered_map<uint16_t, std::string> SERIES_MAP{{0, "die 0"}, {1, "die 1"}};
const std::unordered_map<uint16_t, std::string> SERIES_V6_MAP{{0, "D-DIE0"}, {2, "U-DIE0"}, {3, "U-DIE1"}};
}  // namespace

SioProcessor::SioProcessor(const std::string &profPath) : DataProcessor(profPath) {}

bool SioProcessor::Process()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    bool flag = true;
    std::vector<SioData> allProcessedData;
    auto version = Context::GetInstance().GetPlatformVersion(DEFAULT_DEVICE_ID, profPath_);
    if (Context::GetInstance().IsChipV6(version))
    {
        seriesMap_ = SERIES_V6_MAP;
    }
    else if (Context::GetInstance().IsChipV4(version) || version == static_cast<int>(Chip::CHIP_V1_1_1))
    {
        seriesMap_ = SERIES_MAP;
    }
    else
    {
        INFO("Current platform % does not support sioData", version);
        return true;
    }
    auto deviceList = File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX);
    // 数据中心已有该类型数据时一次性取出全部设备（不再按 deviceId 逐个查中间库），
    // 逐设备只做时间对齐与格式化；数据中心没有的设备再回退读中间库。
    std::set<uint16_t> inventoryDevices;
    const auto inventoryData = dataInventory.GetAll<std::vector<HalSioBandwidthRow>>();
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
            auto processedData = FormatData(*item.second, localtimeContext);
            FilterDataByStartTime(processedData, localtimeContext.timeRecord.startTimeNs, PROCESSOR_NAME_SIO);
            allProcessedData.insert(allProcessedData.end(), processedData.begin(), processedData.end());
            inventoryDevices.insert(item.first);
        }
    }
    for (const auto &devicePath : deviceList)
    {
        // 解析不出设备号时按「未由数据中心提供」处理，避免与数据中心里的无效键误匹配。
        const uint16_t inventoryDeviceId = GetDeviceIdByDevicePath(devicePath);
        const bool servedByInventory =
            inventoryDeviceId != Analysis::Common::INVALID_DEVICE_ID && inventoryDevices.count(inventoryDeviceId) > 0;
        flag = ProcessSingleDevice(devicePath, servedByInventory, allProcessedData) && flag;
    }
    if (!SaveToDataInventory<SioData>(std::move(allProcessedData), PROCESSOR_NAME_SIO))
    {
        flag = false;
        ERROR("Save sio Data To DataInventory failed, profPath is %.", profPath_);
    }
    return flag;
}

bool SioProcessor::ProcessSingleDevice(const std::string &devicePath, bool skipDetailData,
                                       std::vector<SioData> &allProcessedData)
{
    if (skipDetailData)
    {
        // 明细已由数据中心提供，无需再访问中间库。
        return true;
    }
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
    DBInfo sioDB("sio.db", "Sio");
    std::string dbPath = File::PathJoin({devicePath, SQLITE, sioDB.dbName});
    if (!sioDB.ConstructDBRunner(dbPath) || sioDB.dbRunner == nullptr)
    {
        ERROR("Create % connection failed.", dbPath);
        return false;
    }
    // 并不是所有场景都有sio数据
    auto status = CheckPathAndTable(dbPath, sioDB);
    if (status != CHECK_SUCCESS)
    {
        if (status == CHECK_FAILED)
        {
            return false;
        }
        return true;
    }
    SioProcessor::OriSioData oriData = LoadData(sioDB);
    if (oriData.empty())
    {
        ERROR("Get % data failed, profPath is %, device is %", sioDB.tableName, profPath_, localtimeContext.deviceId);
        return false;
    }
    auto processedData = FormatData(ToSamples(oriData), localtimeContext);
    if (processedData.empty())
    {
        ERROR("Format sio data error, dbPath is %.", dbPath);
        return false;
    }
    FilterDataByStartTime(processedData, localtimeContext.timeRecord.startTimeNs, PROCESSOR_NAME_SIO);
    allProcessedData.insert(allProcessedData.end(), processedData.begin(), processedData.end());
    return true;
}

SioProcessor::OriSioData SioProcessor::LoadData(const DBInfo &sioDB)
{
    SioProcessor::OriSioData oriData;
    std::string sql{"SELECT acc_id, timestamp, req_rx, rsp_rx, snp_rx, dat_rx, req_tx, rsp_tx, snp_tx, dat_tx FROM " +
                    sioDB.tableName};
    if (!sioDB.dbRunner->QueryData(sql, oriData) || oriData.empty())
    {
        ERROR("Failed to obtain data from the % table.", sioDB.tableName);
    }
    return oriData;
}

std::vector<HalSioBandwidthRow> SioProcessor::ToSamples(const SioProcessor::OriSioData &oriData)
{
    std::vector<HalSioBandwidthRow> samples;
    samples.reserve(oriData.size());
    for (const auto &row : oriData)
    {
        HalSioBandwidthRow sample;
        std::tie(sample.accId, sample.timestamp, sample.bandwidth[0], sample.bandwidth[1], sample.bandwidth[2],
                 sample.bandwidth[3], sample.bandwidth[4], sample.bandwidth[5], sample.bandwidth[6],
                 sample.bandwidth[7]) = row;
        samples.emplace_back(std::move(sample));
    }
    return samples;
}

std::vector<SioData> SioProcessor::FormatData(const std::vector<HalSioBandwidthRow> &samples,
                                              const LocaltimeContext &localtimeContext)
{
    std::vector<SioData> formatData;
    if (!Reserve(formatData, samples.size()))
    {
        ERROR("Reserve for sio data failed, profPath is %, deviceId is %.", profPath_, localtimeContext.deviceId);
        return formatData;
    }
    SioData tempData;
    tempData.deviceId = localtimeContext.deviceId;
    std::unordered_map<uint16_t, double> timestampMap;
    for (const auto &sample : samples)
    {
        tempData.dieId = sample.accId;
        const double oriTimestamp = sample.timestamp;
        const uint32_t reqRxDataSize = sample.bandwidth[0];
        const uint32_t rspRxDataSize = sample.bandwidth[1];
        const uint32_t snpRxDataSize = sample.bandwidth[2];
        const uint32_t datRxDataSize = sample.bandwidth[3];
        const uint32_t reqTxDataSize = sample.bandwidth[4];
        const uint32_t rspTxDataSize = sample.bandwidth[5];
        const uint32_t snpTxDataSize = sample.bandwidth[6];
        const uint32_t datTxDataSize = sample.bandwidth[7];
        if (seriesMap_.find(tempData.dieId) != seriesMap_.end())
        {
            tempData.name = seriesMap_[tempData.dieId];
        }
        if (timestampMap.find(tempData.dieId) != timestampMap.end() && timestampMap[tempData.dieId] < oriTimestamp)
        {
            double lastTimeStamp = timestampMap[tempData.dieId];
            double duration = oriTimestamp - lastTimeStamp;
            tempData.reqRxBandwidth = reqRxDataSize * TMP_UINT / duration;
            tempData.rspRxBandwidth = rspRxDataSize * TMP_UINT / duration;
            tempData.snpRxBandwidth = snpRxDataSize * TMP_UINT / duration;
            tempData.datRxBandwidth = datRxDataSize * TMP_UINT / duration;
            tempData.reqTxBandwidth = reqTxDataSize * TMP_UINT / duration;
            tempData.rspTxBandwidth = rspTxDataSize * TMP_UINT / duration;
            tempData.snpTxBandwidth = snpTxDataSize * TMP_UINT / duration;
            tempData.datTxBandwidth = datTxDataSize * TMP_UINT / duration;
            timestampMap[tempData.dieId] = oriTimestamp;
        }
        else
        {
            timestampMap.insert({tempData.dieId, oriTimestamp});
            continue;
        }
        HPFloat timestamp = oriTimestamp;
        tempData.timestamp = GetLocalTime(timestamp, localtimeContext.timeRecord).Uint64();
        formatData.push_back(tempData);
    }
    return formatData;
}
}  // namespace Domain
}  // namespace Analysis
