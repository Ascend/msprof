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

#ifndef ANALYSIS_DOMAIN_SYS_IO_FORMAT_PROCESSOR_H
#define ANALYSIS_DOMAIN_SYS_IO_FORMAT_PROCESSOR_H

#include <string>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_sys_io.h"
#include "analysis/csrc/domain/entities/viewer_data/basic_data.h"

namespace Analysis
{
namespace Domain
{
// Summary metrics are nonnegative. This value is rendered as an empty field.
constexpr double SYS_IO_UNAVAILABLE_METRIC = -1.0;

struct SysIOOriginalData : public BasicData
{
    uint16_t deviceId = UINT16_MAX;
    uint16_t funcId = UINT16_MAX;  // 功能号，又名func_id（如果一个device有多个端口的时候，区分不同端口使用）
    uint64_t rxPackets = 0;     // 累计收包数量(Packet)
    uint64_t rxBytes = 0;       // 累计接收字节量(Byte)
    uint64_t rxErrors = 0;      // 接收错误数量(Packet)
    uint64_t rxDropped = 0;     // 接收丢包量(Packet)
    uint64_t txPackets = 0;     // 累计发包数量(Packet)
    uint64_t txBytes = 0;       // 累计发包字节量(Byte)
    uint64_t txErrors = 0;      // 发送错误量(Packet)
    uint64_t txDropped = 0;     // 发送丢包量(Packet)
    double txPacketRate = 0.0;  // 发包速率(Packet/s)
    double txByteRate = 0.0;    // 发送字节速率(Byte/s)
    double rxPacketRate = 0.0;  // 收包速率(Packet/s)
    double rxByteRate = 0.0;    // 接收字节速率(Byte/s)
    uint64_t bandwidth = 0;     // 带宽(B/s)
};

struct SysIOReportData : public BasicData
{
    uint16_t deviceId = UINT16_MAX;
    uint16_t funcId = UINT16_MAX;
    double rxBandwidthEfficiency = 0.0;  // 接收包带宽利用率(%)
    double rxPacketRate = 0.0;           // 每秒接收包速率(Packet/s)
    double rxErrorRate = 0.0;            // 接收包错误率(%)
    double rxDroppedRate = 0.0;          // 接收包丢包率(%)
    double txBandwidthEfficiency = 0.0;  // 接收包带宽利用率(%)
    double txPacketRate = 0.0;           // 每秒接收包速率(Packet/s)
    double txErrorRate = 0.0;            // 接收包错误率(%)
    double txDroppedRate = 0.0;          // 接收包丢包率(%)
    double bandwidth = 0.0;              // 带宽(MB/s)
};

struct SysIOReceiveSendData : public BasicData
{
    uint16_t deviceId = UINT16_MAX;
    uint16_t funcId = UINT16_MAX;
    double rxBandwidthEfficiency = 0.0;  // 接收包带宽利用率(%)
    double rxPacketRate = 0.0;           // 每秒接收包速率(Packet/s)
    double rxErrorRate = 0.0;            // 接收包错误率(%)
    double rxDroppedRate = 0.0;          // 接收包丢包率(%)
    double txBandwidthEfficiency = 0.0;  // 接收包带宽利用率(%)
    double txPacketRate = 0.0;           // 每秒接收包速率(Packet/s)
    double txErrorRate = 0.0;            // 接收包错误率(%)
    double txDroppedRate = 0.0;          // 接收包丢包率(%)
};

// Intermediate rows handed from SysIoPersistence to SysIOProcessor/SysIOTimelineProcessor.
using SysIoOriginalRow = HalSysIoData;

struct SysIoReportRow
{
    double duration = 0.0;
    double bandwidth = 0.0;
    double rxBandwidthEfficiency = 0.0;
    double rxPacketRate = 0.0;
    double rxErrorRate = 0.0;
    double rxDroppedRate = 0.0;
    double txBandwidthEfficiency = 0.0;
    double txPacketRate = 0.0;
    double txErrorRate = 0.0;
    double txDroppedRate = 0.0;
    uint16_t funcId = 0;
};

struct SysIoReceiveSendRow : public BasicData
{
    double rxBandwidthEfficiency = 0.0;
    double rxPacketRate = 0.0;
    double rxErrorRate = 0.0;
    double rxDroppedRate = 0.0;
    double txBandwidthEfficiency = 0.0;
    double txPacketRate = 0.0;
    double txErrorRate = 0.0;
    double txDroppedRate = 0.0;
    uint16_t funcId = 0;
};

struct SysIoPersistenceData
{
    bool nicProcessed = false;
    bool roceProcessed = false;
    std::vector<SysIoOriginalRow> nicOriginal;
    std::vector<SysIoReportRow> nicReport;
    std::vector<SysIoReceiveSendRow> nicReceive;
    std::vector<SysIoOriginalRow> roceOriginal;
    std::vector<SysIoReportRow> roceReport;
    std::vector<SysIoReceiveSendRow> roceReceive;
};

struct NicOriginalData
{
    std::vector<SysIOOriginalData> sysIOOriginalData;
};

struct NicReportData
{
    std::vector<SysIOReportData> sysIOReportData;
};

struct NicReceiveSendData
{
    std::vector<SysIOReceiveSendData> sysIOReceiveSendData;
};

struct RoceOriginalData
{
    std::vector<SysIOOriginalData> sysIOOriginalData;
};

struct RoceReportData
{
    std::vector<SysIOReportData> sysIOReportData;
};

struct RoceReceiveSendData
{
    std::vector<SysIOReceiveSendData> sysIOReceiveSendData;
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_SYS_IO_FORMAT_PROCESSOR_H
