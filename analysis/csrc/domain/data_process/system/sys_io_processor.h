/* -------------------------------------------------------------------------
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
 * -------------------------------------------------------------------------*/
#ifndef ANALYSIS_DOMAIN_SYS_IO_PROCESSOR_H
#define ANALYSIS_DOMAIN_SYS_IO_PROCESSOR_H

#include <memory>
#include <utility>

#include "analysis/csrc/domain/data_process/data_processor.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/sys_io_data.h"
#include "analysis/csrc/infrastructure/utils/time_utils.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Utils;
// timestamp, bandwidth, rxpacket, rxbyte, rxpackets, rxbytes, rxerrors, rxdropped,
// txpacket, txbyte, txpackets, txbytes, txerrors, txdropped, funcid
using OriSysIOData = std::vector<std::tuple<uint64_t, uint32_t, double, double, uint64_t, uint64_t, uint64_t, uint64_t,
                                            double, double, uint64_t, uint64_t, uint64_t, uint64_t, uint16_t>>;

using OriSysIOReportData =
    std::vector<std::tuple<double, double, double, double, double, double, double, double, double, double, uint16_t>>;

// timestamp, rx_bandwidth_efficiency, rx_packets, rx_error_rate, rx_dropped_rate
// tx_bandwidth_efficiency, tx_packets, tx_error_rate, tx_dropped_rate, func_id
using OriSysIOReceiveSendData =
    std::vector<std::tuple<uint64_t, double, double, double, double, double, double, double, double, uint16_t>>;

class SysIOProcessorBase : public DataProcessor
{
   public:
    SysIOProcessorBase() = default;
    explicit SysIOProcessorBase(const std::string &profPath, const std::string &processorName);

   protected:
    template <typename Wrapper, typename Data>
    bool SaveSysIOData(std::vector<Data> &data, std::vector<Data> Wrapper::*member, const std::string &dataName)
    {
        if (data.empty())
        {
            return true;
        }
        std::vector<Wrapper> wrappers(1);
        wrappers.front().*member = std::move(data);
        if (!SaveToDataInventory<Wrapper>(std::move(wrappers), processorName_))
        {
            ERROR("Save % Data To DataInventory failed, profPath is %", dataName, profPath_);
            return false;
        }
        return true;
    }

    bool IsNic() const;
    std::shared_ptr<const SysIoPersistenceData> LoadDataFromInventory(uint16_t deviceId);
    // processed 为真时对应数据即权威结果；输出为空表示本轮无数据，不应回退中间库。
    bool IsInventoryProcessed(const SysIoPersistenceData &data) const;

   protected:
    std::string processorName_;
};

// 处理SYS IO原始数据（NIC/RoCE OriginalData）
class SysIOProcessor : public SysIOProcessorBase
{
   public:
    SysIOProcessor() = default;
    explicit SysIOProcessor(const std::string &profPath, const std::string &processorName);

   private:
    bool Process() override;
    bool ProcessSingleDevice(const std::string &devicePath, std::vector<SysIOOriginalData> &timelineData);
    bool ProcessTimelineData(const OriSysIOData &oriData, LocaltimeContext &localtimeContext,
                             std::vector<SysIOOriginalData> &timelineData);
    bool ProcessInventoryData(const SysIoPersistenceData &data, LocaltimeContext &localtimeContext,
                              std::vector<SysIOOriginalData> &timelineData);
    uint8_t LoadData(const std::string &devicePath, OriSysIOData &oriData);
    virtual bool SaveOriginalData(std::vector<SysIOOriginalData> &timelineData) = 0;
};

// 考虑到NIC和RoCE的数据格式和处理流程在2024.2.21之前均相同,这里采用同一个父类来处理。
// 后续若有差异，则分别在各自processor中做子类自己的处理

// 处理NIC数据
class NicProcessor : public SysIOProcessor
{
   public:
    NicProcessor() = default;
    NicProcessor(const std::string &profPath);

   private:
    bool SaveOriginalData(std::vector<SysIOOriginalData> &timelineData) override;
};

// 处理RoCE数据
class RoCEProcessor : public SysIOProcessor
{
   public:
    RoCEProcessor() = default;
    RoCEProcessor(const std::string &profPath);

   private:
    bool SaveOriginalData(std::vector<SysIOOriginalData> &timelineData) override;
};

// 处理SYS IO汇总数据（NIC/RoCE ReportData）
class SysIOReportProcessor : public SysIOProcessorBase
{
   public:
    SysIOReportProcessor() = default;
    explicit SysIOReportProcessor(const std::string &profPath, const std::string &processorName);

   private:
    bool Process() override;
    bool ProcessSingleDevice(const std::string &devicePath, std::vector<SysIOReportData> &summaryData);
    bool ProcessSummaryData(const OriSysIOReportData &reportData, const LocaltimeContext &localtimeContext,
                            std::vector<SysIOReportData> &summaryData);
    bool ProcessInventoryData(const SysIoPersistenceData &data, const LocaltimeContext &localtimeContext,
                              std::vector<SysIOReportData> &summaryData);
    uint8_t LoadReportData(const std::string &devicePath, OriSysIOReportData &reportData);
    virtual bool SaveReportData(std::vector<SysIOReportData> &summaryData) = 0;
};

// 处理NIC汇总数据
class NicReportProcessor : public SysIOReportProcessor
{
   public:
    NicReportProcessor() = default;
    NicReportProcessor(const std::string &profPath);

   private:
    bool SaveReportData(std::vector<SysIOReportData> &summaryData) override;
};

// 处理RoCE汇总数据
class RoCEReportProcessor : public SysIOReportProcessor
{
   public:
    RoCEReportProcessor() = default;
    RoCEReportProcessor(const std::string &profPath);

   private:
    bool SaveReportData(std::vector<SysIOReportData> &summaryData) override;
};

// 该类用于定义处理SYS IO的相关数据：当前仅包括 NIC和RoCE,与上面不同的是，该类处理的是rocereceivesend_table.db
class SysIOTimelineProcessor : public SysIOProcessorBase
{
   public:
    SysIOTimelineProcessor() = default;
    explicit SysIOTimelineProcessor(const std::string &profPath, const std::string &processorName);

   protected:
    template <typename Wrapper>
    bool SaveReceiveSendDataToInventory(std::vector<SysIOReceiveSendData> &data)
    {
        std::vector<Wrapper> wrappers(1);
        wrappers.front().sysIOReceiveSendData = std::move(data);
        if (!SaveToDataInventory<Wrapper>(std::move(wrappers), processorName_))
        {
            ERROR("Save % Data To DataInventory failed, profPath is %", processorName_, profPath_);
            return false;
        }
        return true;
    }

   private:
    bool Process() override;
    bool ProcessSingleDevice(const std::string &devicePath, std::vector<SysIOReceiveSendData> &allProcessedData);
    bool LoadDataFromInventory(uint16_t deviceId, OriSysIOReceiveSendData &result);
    uint8_t LoadData(const std::string &devicePath, OriSysIOReceiveSendData &oriData);
    std::vector<SysIOReceiveSendData> FormatData(const OriSysIOReceiveSendData &oriData,
                                                 const LocaltimeContext &localtimeContext);
    virtual bool SaveReceiveSendData(std::vector<SysIOReceiveSendData> &data) = 0;
};

// 处理NIC timeline数据
class NicTimelineProcessor : public SysIOTimelineProcessor
{
   public:
    NicTimelineProcessor() = default;
    NicTimelineProcessor(const std::string &profPath);

   private:
    bool SaveReceiveSendData(std::vector<SysIOReceiveSendData> &data) override;
};

// 处理RoCE timeline数据
class RoCETimelineProcessor : public SysIOTimelineProcessor
{
   public:
    RoCETimelineProcessor() = default;
    RoCETimelineProcessor(const std::string &profPath);

   private:
    bool SaveReceiveSendData(std::vector<SysIOReceiveSendData> &data) override;
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_SYS_IO_PROCESSOR_H
