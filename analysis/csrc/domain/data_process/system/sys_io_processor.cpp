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
#include "analysis/csrc/domain/data_process/system/sys_io_processor.h"

#include <algorithm>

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
const std::unordered_map<std::string, std::pair<std::string, std::string>> ORIGINAL_DB_INFO_TABLE = {
    {PROCESSOR_NAME_NIC, std::make_pair("nic.db", "NicOriginalData")},
    {PROCESSOR_NAME_ROCE, std::make_pair("roce.db", "RoceOriginalData")},
};

const std::unordered_map<std::string, std::pair<std::string, std::string>> REPORT_DB_INFO_TABLE = {
    {PROCESSOR_NAME_NIC_REPORT, std::make_pair("nic.db", "NicReportData")},
    {PROCESSOR_NAME_ROCE_REPORT, std::make_pair("roce.db", "RoceReportData")},
};

const std::unordered_map<std::string, std::tuple<std::string, std::string>> RECEIVE_SEND_DB_INFO_TABLE = {
    {PROCESSOR_NAME_NIC_TIMELINE, std::make_tuple("nicreceivesend_table.db", "NicReceiveSend")},
    {PROCESSOR_NAME_ROCE_TIMELINE, std::make_tuple("rocereceivesend_table.db", "RoceReceiveSend")},
};

uint64_t GetSamplingLocalTime(uint64_t timestampNs, const LocaltimeContext &context)
{
    HPFloat timestamp = HPFloat(timestampNs) + HPFloat(context.hostMonotonic) - HPFloat(context.deviceMonotonic);
    return GetLocalTime(timestamp, context.timeRecord).Uint64();
}

bool InitLocaltimeContext(const std::string &profPath, const std::string &devicePath,
                          LocaltimeContext &localtimeContext)
{
    localtimeContext.deviceId = GetDeviceIdByDevicePath(devicePath);
    if (localtimeContext.deviceId == INVALID_DEVICE_ID)
    {
        ERROR("Invalid deviceId cannot be identified, profPath is %.", profPath);
        return false;
    }
    if (!Context::GetInstance().GetProfTimeRecordInfo(localtimeContext.timeRecord, profPath, localtimeContext.deviceId))
    {
        ERROR(
            "Failed to obtain the time in start_info and end_info, "
            "profPath is %, device id is %.",
            profPath, localtimeContext.deviceId);
        return false;
    }
    return true;
}

bool LoadClockMonotonicRaw(const std::string &profPath, LocaltimeContext &localtimeContext)
{
    if (!Context::GetInstance().GetClockMonotonicRaw(localtimeContext.hostMonotonic, true, localtimeContext.deviceId,
                                                     profPath) ||
        !Context::GetInstance().GetClockMonotonicRaw(localtimeContext.deviceMonotonic, false, localtimeContext.deviceId,
                                                     profPath))
    {
        ERROR("Device MonotonicRaw is invalid in path: %, device id is %.", profPath, localtimeContext.deviceId);
        return false;
    }
    return true;
}
}  // namespace

SysIOProcessorBase::SysIOProcessorBase(const std::string &profPath, const std::string &processorName)
    : DataProcessor(profPath), processorName_(processorName)
{
}

bool SysIOProcessorBase::IsNic() const
{
    return processorName_ == PROCESSOR_NAME_NIC || processorName_ == PROCESSOR_NAME_NIC_REPORT ||
           processorName_ == PROCESSOR_NAME_NIC_TIMELINE;
}

std::shared_ptr<const SysIoPersistenceData> SysIOProcessorBase::LoadDataFromInventory(uint16_t deviceId)
{
    return DataInventory::GetInstance().GetPtr<SysIoPersistenceData>(deviceId);
}

bool SysIOProcessorBase::IsInventoryProcessed(const SysIoPersistenceData &data) const
{
    return IsNic() ? data.nicProcessed : data.roceProcessed;
}

SysIOProcessor::SysIOProcessor(const std::string &profPath, const std::string &processorName)
    : SysIOProcessorBase(profPath, processorName)
{
}

bool SysIOProcessor::Process()
{
    bool flag = true;
    std::vector<SysIOOriginalData> allProcessedData;
    auto deviceList = File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX);
    std::sort(deviceList.begin(), deviceList.end());
    for (const auto &devicePath : deviceList)
    {
        flag = ProcessSingleDevice(devicePath, allProcessedData) && flag;
    }
    return SaveOriginalData(allProcessedData) && flag;
}

bool SysIOProcessor::ProcessSingleDevice(const std::string &devicePath, std::vector<SysIOOriginalData> &timelineData)
{
    LocaltimeContext localtimeContext;
    if (!InitLocaltimeContext(profPath_, devicePath, localtimeContext))
    {
        return false;
    }
    const auto handoff = LoadDataFromInventory(localtimeContext.deviceId);
    if (handoff && IsInventoryProcessed(*handoff))
    {
        return ProcessInventoryData(*handoff, localtimeContext, timelineData);
    }
    OriSysIOData oriData;
    auto status = LoadData(devicePath, oriData);
    if (status == CHECK_SUCCESS)
    {
        return ProcessTimelineData(oriData, localtimeContext, timelineData);
    }
    return status != CHECK_FAILED;
}

bool SysIOProcessor::ProcessTimelineData(const OriSysIOData &oriData, LocaltimeContext &localtimeContext,
                                         std::vector<SysIOOriginalData> &timelineData)
{
    if (!LoadClockMonotonicRaw(profPath_, localtimeContext))
    {
        return false;
    }
    if (oriData.empty())
    {
        ERROR("Failed to obtain timeline data.");
        return false;
    }
    std::vector<SysIOOriginalData> processedData;
    if (!Reserve(processedData, oriData.size()))
    {
        ERROR("Reserve for % data failed, profPath is %, deviceId is %.", processorName_, profPath_,
              localtimeContext.deviceId);
        return false;
    }
    SysIOOriginalData tempData;
    tempData.deviceId = localtimeContext.deviceId;
    uint64_t oriTimestamp;
    for (const auto &row : oriData)
    {
        std::tie(oriTimestamp, tempData.bandwidth, tempData.rxPacketRate, tempData.rxByteRate, tempData.rxPackets,
                 tempData.rxBytes, tempData.rxErrors, tempData.rxDropped, tempData.txPacketRate, tempData.txByteRate,
                 tempData.txPackets, tempData.txBytes, tempData.txErrors, tempData.txDropped, tempData.funcId) = row;
        tempData.timestamp = GetSamplingLocalTime(oriTimestamp, localtimeContext);
        // 通信类（NIC/RoCE）：按 1000 换算，MB/s -> B/s
        tempData.bandwidth = tempData.bandwidth * Common::COMM_BYTES_PER_MB;
        processedData.push_back(tempData);
    }
    FilterDataByStartTime(processedData, localtimeContext.timeRecord.startTimeNs, processorName_);
    timelineData.insert(timelineData.end(), processedData.begin(), processedData.end());
    return true;
}

uint8_t SysIOProcessor::LoadData(const std::string &devicePath, OriSysIOData &oriData)
{
    const auto &dbInfo = ORIGINAL_DB_INFO_TABLE.find(processorName_)->second;
    const std::string &dbName = dbInfo.first;
    const std::string &oriTableName = dbInfo.second;
    DBInfo timelineDb(dbName, oriTableName);
    std::string dbPath = File::PathJoin({devicePath, SQLITE, dbName});
    if (!timelineDb.ConstructDBRunner(dbPath) || timelineDb.dbRunner == nullptr)
    {
        ERROR("Create % connection failed.", dbPath);
        return CHECK_FAILED;
    }
    auto status = CheckPathAndTable(dbPath, timelineDb);
    if (status != CHECK_SUCCESS)
    {
        return status;
    }
    std::string sql =
        "SELECT timestamp, bandwidth, rxpacket, rxbyte, rxpackets, rxbytes, rxerrors, "
        "rxdropped, txpacket, txbyte, txpackets, txbytes, txerrors, txdropped, funcid "
        "FROM " +
        timelineDb.tableName;
    if (!timelineDb.dbRunner->QueryData(sql, oriData))
    {
        ERROR("Failed to obtain data from the % table.", timelineDb.tableName);
        return CHECK_FAILED;
    }
    return CHECK_SUCCESS;
}

bool SysIOProcessor::ProcessInventoryData(const SysIoPersistenceData &data, LocaltimeContext &localtimeContext,
                                          std::vector<SysIOOriginalData> &timelineData)
{
    const auto &originals = IsNic() ? data.nicOriginal : data.roceOriginal;
    if (originals.empty())
    {
        return true;
    }
    if (!LoadClockMonotonicRaw(profPath_, localtimeContext))
    {
        return false;
    }
    std::vector<SysIOOriginalData> processedData;
    if (!Reserve(processedData, originals.size()))
    {
        ERROR("Reserve for % inventory data failed.", processorName_);
        return false;
    }
    SysIOOriginalData tempData;
    tempData.deviceId = localtimeContext.deviceId;
    for (const auto &row : originals)
    {
        tempData.timestamp = GetSamplingLocalTime(row.timestamp, localtimeContext);
        std::tie(tempData.bandwidth, tempData.rxPacketRate, tempData.rxByteRate, tempData.rxPackets, tempData.rxBytes,
                 tempData.rxErrors, tempData.rxDropped, tempData.txPacketRate, tempData.txByteRate, tempData.txPackets,
                 tempData.txBytes, tempData.txErrors, tempData.txDropped, tempData.funcId) =
            std::tie(row.bandwidth, row.rxPacket, row.rxByte, row.rxPackets, row.rxBytes, row.rxErrors, row.rxDropped,
                     row.txPacket, row.txByte, row.txPackets, row.txBytes, row.txErrors, row.txDropped, row.funcId);
        tempData.bandwidth = static_cast<uint64_t>(tempData.bandwidth * Common::COMM_BYTES_PER_MB);
        processedData.push_back(tempData);
    }
    FilterDataByStartTime(processedData, localtimeContext.timeRecord.startTimeNs, processorName_);
    timelineData.insert(timelineData.end(), processedData.begin(), processedData.end());
    return true;
}

SysIOReportProcessor::SysIOReportProcessor(const std::string &profPath, const std::string &processorName)
    : SysIOProcessorBase(profPath, processorName)
{
}

bool SysIOReportProcessor::Process()
{
    bool flag = true;
    std::vector<SysIOReportData> allSummaryData;
    auto deviceList = File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX);
    std::sort(deviceList.begin(), deviceList.end());
    for (const auto &devicePath : deviceList)
    {
        flag = ProcessSingleDevice(devicePath, allSummaryData) && flag;
    }
    return SaveReportData(allSummaryData) && flag;
}

bool SysIOReportProcessor::ProcessSingleDevice(const std::string &devicePath, std::vector<SysIOReportData> &summaryData)
{
    LocaltimeContext localtimeContext;
    if (!InitLocaltimeContext(profPath_, devicePath, localtimeContext))
    {
        return false;
    }
    const auto handoff = LoadDataFromInventory(localtimeContext.deviceId);
    // processed 为真时，空 report 也是权威结果，不回退 DB。
    if (handoff && IsInventoryProcessed(*handoff))
    {
        return ProcessInventoryData(*handoff, localtimeContext, summaryData);
    }
    OriSysIOReportData reportData;
    auto status = LoadReportData(devicePath, reportData);
    if (status == CHECK_SUCCESS)
    {
        return ProcessSummaryData(reportData, localtimeContext, summaryData);
    }
    return status != CHECK_FAILED;
}

bool SysIOReportProcessor::ProcessSummaryData(const OriSysIOReportData &reportData,
                                              const LocaltimeContext &localtimeContext,
                                              std::vector<SysIOReportData> &summaryData)
{
    SysIOReportData tempData;
    std::vector<SysIOReportData> processedData;
    if (reportData.empty())
    {
        ERROR("Failed to obtain throughput data, profPath is %, deviceId is %.", profPath_, localtimeContext.deviceId);
        return false;
    }
    tempData.deviceId = localtimeContext.deviceId;
    double duration;
    for (const auto &row : reportData)
    {
        std::tie(duration, tempData.bandwidth, tempData.rxBandwidthEfficiency, tempData.txBandwidthEfficiency,
                 tempData.rxPacketRate, tempData.rxErrorRate, tempData.rxDroppedRate, tempData.txPacketRate,
                 tempData.txErrorRate, tempData.txDroppedRate, tempData.funcId) = row;
        HPFloat timestamp = HPFloat(duration);
        tempData.timestamp = GetLocalTime(timestamp, localtimeContext.timeRecord).Uint64();
        processedData.push_back(tempData);
    }
    summaryData.insert(summaryData.end(), processedData.begin(), processedData.end());
    return true;
}

uint8_t SysIOReportProcessor::LoadReportData(const std::string &devicePath, OriSysIOReportData &reportData)
{
    const auto &dbInfo = REPORT_DB_INFO_TABLE.find(processorName_)->second;
    const std::string &dbName = dbInfo.first;
    const std::string &reportTableName = dbInfo.second;
    DBInfo summaryDb(dbName, reportTableName);
    std::string dbPath = File::PathJoin({devicePath, SQLITE, dbName});
    if (!summaryDb.ConstructDBRunner(dbPath) || summaryDb.dbRunner == nullptr)
    {
        ERROR("Create % connection failed.", dbPath);
        return CHECK_FAILED;
    }
    auto status = CheckPathAndTable(dbPath, summaryDb);
    if (status != CHECK_SUCCESS)
    {
        return status;
    }
    const std::string sql =
        "SELECT duration, bandwidth, rxbandwidth, txbandwidth, rxpacket, rxerrorrate, "
        "rxdroppedrate, txpacket, txerrorrate, txdroppedrate, funcid FROM " +
        summaryDb.tableName;
    if (!summaryDb.dbRunner->QueryData(sql, reportData))
    {
        ERROR("Failed to obtain throughput data from the % table.", summaryDb.tableName);
        return CHECK_FAILED;
    }
    return CHECK_SUCCESS;
}

bool SysIOReportProcessor::ProcessInventoryData(const SysIoPersistenceData &data,
                                                const LocaltimeContext &localtimeContext,
                                                std::vector<SysIOReportData> &summaryData)
{
    const auto &reports = IsNic() ? data.nicReport : data.roceReport;
    if (reports.empty())
    {
        return true;
    }
    std::vector<SysIOReportData> processedData;
    if (!Reserve(processedData, reports.size()))
    {
        ERROR("Reserve for % report inventory data failed.", processorName_);
        return false;
    }
    SysIOReportData tempData;
    tempData.deviceId = localtimeContext.deviceId;
    for (const auto &row : reports)
    {
        HPFloat timestamp(row.duration);
        tempData.timestamp = GetLocalTime(timestamp, localtimeContext.timeRecord).Uint64();
        std::tie(tempData.funcId, tempData.bandwidth, tempData.rxBandwidthEfficiency, tempData.rxPacketRate,
                 tempData.rxErrorRate, tempData.rxDroppedRate, tempData.txBandwidthEfficiency, tempData.txPacketRate,
                 tempData.txErrorRate, tempData.txDroppedRate) =
            std::tie(row.funcId, row.bandwidth, row.rxBandwidthEfficiency, row.rxPacketRate, row.rxErrorRate,
                     row.rxDroppedRate, row.txBandwidthEfficiency, row.txPacketRate, row.txErrorRate,
                     row.txDroppedRate);
        processedData.push_back(tempData);
    }
    summaryData.insert(summaryData.end(), processedData.begin(), processedData.end());
    return true;
}

NicProcessor::NicProcessor(const std::string &profPath) : SysIOProcessor(profPath, PROCESSOR_NAME_NIC) {}

RoCEProcessor::RoCEProcessor(const std::string &profPath) : SysIOProcessor(profPath, PROCESSOR_NAME_ROCE) {}

NicReportProcessor::NicReportProcessor(const std::string &profPath)
    : SysIOReportProcessor(profPath, PROCESSOR_NAME_NIC_REPORT)
{
}

RoCEReportProcessor::RoCEReportProcessor(const std::string &profPath)
    : SysIOReportProcessor(profPath, PROCESSOR_NAME_ROCE_REPORT)
{
}

bool NicProcessor::SaveOriginalData(std::vector<SysIOOriginalData> &timelineData)
{
    return SaveSysIOData<NicOriginalData>(timelineData, &NicOriginalData::sysIOOriginalData, "NicOriginalData");
}

bool RoCEProcessor::SaveOriginalData(std::vector<SysIOOriginalData> &timelineData)
{
    return SaveSysIOData<RoceOriginalData>(timelineData, &RoceOriginalData::sysIOOriginalData, "RoceOriginalData");
}

bool NicReportProcessor::SaveReportData(std::vector<SysIOReportData> &summaryData)
{
    return SaveSysIOData<NicReportData>(summaryData, &NicReportData::sysIOReportData, "NicReportData");
}

bool RoCEReportProcessor::SaveReportData(std::vector<SysIOReportData> &summaryData)
{
    return SaveSysIOData<RoceReportData>(summaryData, &RoceReportData::sysIOReportData, "RoceReportData");
}

SysIOTimelineProcessor::SysIOTimelineProcessor(const std::string &profPath, const std::string &processorName)
    : SysIOProcessorBase(profPath, processorName)
{
}

bool SysIOTimelineProcessor::Process()
{
    bool flag = true;
    std::vector<SysIOReceiveSendData> allProcessedData;
    auto deviceList = File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX);
    for (const auto &devicePath : deviceList)
    {
        flag = ProcessSingleDevice(devicePath, allProcessedData) && flag;
    }
    if (allProcessedData.empty())
    {
        WARN("No % data to save into dataInventory", processorName_);
        return flag;
    }
    return SaveReceiveSendData(allProcessedData) && flag;
}

bool SysIOTimelineProcessor::ProcessSingleDevice(const std::string &devicePath,
                                                 std::vector<SysIOReceiveSendData> &allProcessedData)
{
    LocaltimeContext localtimeContext;
    if (!InitLocaltimeContext(profPath_, devicePath, localtimeContext) ||
        !LoadClockMonotonicRaw(profPath_, localtimeContext))
    {
        return false;
    }
    OriSysIOReceiveSendData oriData;
    if (LoadDataFromInventory(localtimeContext.deviceId, oriData))
    {
        if (oriData.empty())
        {
            return true;
        }
    }
    else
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
    }
    if (oriData.empty())
    {
        ERROR("Load % ReceiveSendData error, path is %.", processorName_, devicePath);
        return false;
    }

    auto processedData = FormatData(oriData, localtimeContext);
    if (processedData.empty())
    {
        ERROR("Format % ReceiveSendData error, path is %.", processorName_, devicePath);
        return false;
    }
    FilterDataByStartTime(processedData, localtimeContext.timeRecord.startTimeNs, processorName_);
    allProcessedData.insert(allProcessedData.end(), processedData.begin(), processedData.end());
    return true;
}

bool SysIOTimelineProcessor::LoadDataFromInventory(uint16_t deviceId, OriSysIOReceiveSendData &result)
{
    const auto handoff = DataInventory::GetInstance().GetPtr<SysIoPersistenceData>(deviceId);
    if (!handoff || !(IsNic() ? handoff->nicProcessed : handoff->roceProcessed))
    {
        return false;
    }
    const auto &rows = IsNic() ? handoff->nicReceive : handoff->roceReceive;
    result.reserve(rows.size());
    for (const auto &row : rows)
    {
        result.emplace_back(row.timestamp, row.rxBandwidthEfficiency, row.rxPacketRate, row.rxErrorRate,
                            row.rxDroppedRate, row.txBandwidthEfficiency, row.txPacketRate, row.txErrorRate,
                            row.txDroppedRate, row.funcId);
    }
    return true;
}

uint8_t SysIOTimelineProcessor::LoadData(const std::string &devicePath, OriSysIOReceiveSendData &oriData)
{
    std::string oriDbName;
    std::string oriTableName;
    std::tie(oriDbName, oriTableName) = RECEIVE_SEND_DB_INFO_TABLE.find(processorName_)->second;
    DBInfo sysIOReceiveSendDB(oriDbName, oriTableName);
    std::string dbPath = File::PathJoin({devicePath, SQLITE, sysIOReceiveSendDB.dbName});
    if (!sysIOReceiveSendDB.ConstructDBRunner(dbPath) || sysIOReceiveSendDB.dbRunner == nullptr)
    {
        ERROR("Create % connection failed.", dbPath);
        return CHECK_FAILED;
    }
    auto status = CheckPathAndTable(dbPath, sysIOReceiveSendDB);
    if (status != CHECK_SUCCESS)
    {
        return status;
    }
    std::string sql{
        "SELECT timestamp, rx_bandwidth_efficiency, rx_packets, rx_error_rate, rx_dropped_rate, "
        "tx_bandwidth_efficiency, tx_packets, tx_error_rate, tx_dropped_rate, func_id FROM " +
        sysIOReceiveSendDB.tableName};
    if (!sysIOReceiveSendDB.dbRunner->QueryData(sql, oriData))
    {
        ERROR("Failed to obtain data from the % table.", sysIOReceiveSendDB.tableName);
        return CHECK_FAILED;
    }
    return CHECK_SUCCESS;
}

std::vector<SysIOReceiveSendData> SysIOTimelineProcessor::FormatData(const OriSysIOReceiveSendData &oriData,
                                                                     const LocaltimeContext &localtimeContext)
{
    std::vector<SysIOReceiveSendData> formatData;
    if (!Reserve(formatData, oriData.size()))
    {
        ERROR("Reserve for % data failed, profPath is %, deviceId is %.", processorName_, profPath_,
              localtimeContext.deviceId);
        return formatData;
    }
    SysIOReceiveSendData tempData;
    tempData.deviceId = localtimeContext.deviceId;
    uint64_t oriTimestamp;
    for (const auto &row : oriData)
    {
        std::tie(oriTimestamp, tempData.rxBandwidthEfficiency, tempData.rxPacketRate, tempData.rxErrorRate,
                 tempData.rxDroppedRate, tempData.txBandwidthEfficiency, tempData.txPacketRate, tempData.txErrorRate,
                 tempData.txDroppedRate, tempData.funcId) = row;
        tempData.timestamp = GetSamplingLocalTime(oriTimestamp, localtimeContext);
        formatData.push_back(tempData);
    }
    return formatData;
}

NicTimelineProcessor::NicTimelineProcessor(const std::string &profPath)
    : SysIOTimelineProcessor(profPath, PROCESSOR_NAME_NIC_TIMELINE)
{
}

RoCETimelineProcessor::RoCETimelineProcessor(const std::string &profPath)
    : SysIOTimelineProcessor(profPath, PROCESSOR_NAME_ROCE_TIMELINE)
{
}

bool NicTimelineProcessor::SaveReceiveSendData(std::vector<SysIOReceiveSendData> &data)
{
    return SaveReceiveSendDataToInventory<NicReceiveSendData>(data);
}

bool RoCETimelineProcessor::SaveReceiveSendData(std::vector<SysIOReceiveSendData> &data)
{
    return SaveReceiveSendDataToInventory<RoceReceiveSendData>(data);
}

}  // namespace Domain
}  // namespace Analysis
