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

#include "chip_trans_processor.h"

#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "analysis/csrc/domain/services/environment/context.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Utils;
using namespace Environment;
using namespace Analysis::Common;

namespace
{
// 中间库 sys_time 列为 REAL，历史读方按整型列读取（sqlite3_column_int64 向零截断）。
// 数据中心业务结构体保存的是落库前的 double，这里用同一截断规则换算，
// 保证「数据中心」与「落库回退」两条路径的 FormatData 结果逐值一致。
uint64_t ToSysTimeUint64(double sysTime) { return static_cast<uint64_t>(sysTime); }

// 与 SQL 的列序一致：pa_link_id, pa_link_traffic_monit_rx, pa_link_traffic_monit_tx, sys_time(REAL)
using PaRow = std::tuple<int32_t, std::string, std::string, double>;
// 与 SQL 的列序一致：pcie_id, pcie_write_bandwidth, pcie_read_bandwidth, sys_time(REAL)
using PcieRow = std::tuple<int32_t, uint64_t, uint64_t, double>;

}  // namespace

ChipTransProcessor::ChipTransProcessor(const std::string& profPaths) : DataProcessor(profPaths) {}

bool ChipTransProcessor::Process()
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    auto version = Context::GetInstance().GetPlatformVersion(DEFAULT_DEVICE_ID, profPath_);
    if (Context::GetInstance().IsChipV6(version))
    {
        // V6 芯片只有 PcieInfoV6 一张表，由 ChipTransV6Processor 独占处理（两种类型不重叠、不会重复注入）。
        // 这里直接转交，不执行 PaLink/Pcie 的数据中心读取，避免无谓的全量查询。
        ChipTransV6Processor chipTransV6Processor(profPath_);
        return chipTransV6Processor.Process();
    }
    auto deviceList = Utils::File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX);
    bool flag = true;
    ChipTransData chipTransData;
    // 数据中心已有该类型数据时一次性取出全部设备（不再按 deviceId 逐个查中间库），
    // 逐设备只做时间对齐与格式化；数据中心没有的设备再回退读中间库。
    const auto paInventory = dataInventory.GetAll<std::vector<ChipTransPaLinkRow>>();
    const auto pcieInventory = dataInventory.GetAll<std::vector<ChipTransPcieRow>>();
    // 设备集合取两类交接样本的并集：任一类型在数据中心里命中即视为该设备已由数据中心提供。
    std::set<uint16_t> inventoryDevices;
    if (paInventory != nullptr)
    {
        for (const auto& item : *paInventory)
        {
            if (item.second != nullptr && !item.second->empty())
            {
                inventoryDevices.insert(item.first);
            }
        }
    }
    if (pcieInventory != nullptr)
    {
        for (const auto& item : *pcieInventory)
        {
            if (item.second != nullptr && !item.second->empty())
            {
                inventoryDevices.insert(item.first);
            }
        }
    }
    std::set<uint16_t> servedIds;
    const std::vector<ChipTransPaLinkRow> emptyPaSamples;
    const std::vector<ChipTransPcieRow> emptyPcieSamples;
    for (const auto& deviceId : inventoryDevices)
    {
        LocaltimeContext localtimeContext;
        localtimeContext.deviceId = deviceId;
        if (!Context::GetInstance().GetProfTimeRecordInfo(localtimeContext.timeRecord, profPath_, deviceId))
        {
            ERROR("Failed to obtain the time in start_info and end_info. Path is %, device id is %.", profPath_,
                  deviceId);
            flag = false;
            continue;
        }
        const std::vector<ChipTransPaLinkRow>* paSamples = &emptyPaSamples;
        if (paInventory != nullptr)
        {
            const auto slice = paInventory->find(deviceId);
            if (slice != paInventory->end() && slice->second != nullptr)
            {
                paSamples = slice->second.get();
            }
        }
        const std::vector<ChipTransPcieRow>* pcieSamples = &emptyPcieSamples;
        if (pcieInventory != nullptr)
        {
            const auto slice = pcieInventory->find(deviceId);
            if (slice != pcieInventory->end() && slice->second != nullptr)
            {
                pcieSamples = slice->second.get();
            }
        }
        std::vector<PaLinkInfoData> paData;
        std::vector<PcieInfoData> pcieData;
        if (!FormatData(paData, pcieData, *paSamples, *pcieSamples, localtimeContext))
        {
            ERROR("Format data failed, %.", PROCESSOR_NAME_CHIP_TRAINS);
            flag = false;
            continue;
        }
        FilterDataByStartTime(paData, localtimeContext.timeRecord.startTimeNs, TABLE_NAME_PA_LINK_INFO);
        chipTransData.resPaData.insert(chipTransData.resPaData.end(), paData.begin(), paData.end());
        FilterDataByStartTime(pcieData, localtimeContext.timeRecord.startTimeNs, TABLE_NAME_PCIE_INFO);
        chipTransData.resPcieData.insert(chipTransData.resPcieData.end(), pcieData.begin(), pcieData.end());
        servedIds.insert(deviceId);
    }
    for (const auto& devicePath : deviceList)
    {
        // 解析不出设备号时按「未由数据中心提供」处理，避免与数据中心里的无效键误匹配。
        const uint16_t inventoryDeviceId = GetDeviceIdByDevicePath(devicePath);
        const bool servedByInventory =
            inventoryDeviceId != Analysis::Common::INVALID_DEVICE_ID && servedIds.count(inventoryDeviceId) > 0;
        if (!ProcessOneDevice(devicePath, servedByInventory, chipTransData))
        {
            flag = false;
        }
    }
    if (!SaveToDataInventory<PaLinkInfoData>(std::move(chipTransData.resPaData), TABLE_NAME_PA_LINK_INFO))
    {
        ERROR("Save data failed, %.", TABLE_NAME_PA_LINK_INFO);
        return false;
    }
    if (!SaveToDataInventory<PcieInfoData>(std::move(chipTransData.resPcieData), TABLE_NAME_PCIE_INFO))
    {
        ERROR("Save data failed, %.", TABLE_NAME_PCIE_INFO);
        return false;
    }
    return flag;
}

bool ChipTransProcessor::ProcessOneDevice(const std::string& devicePath, bool skipDetailData,
                                          ChipTransData& chipTransData)
{
    // 该设备的 PaLink/Pcie 明细行已由数据中心提供，这里不再读中间库，避免同一份数据被消费两次。
    if (skipDetailData)
    {
        return true;
    }
    LocaltimeContext localtimeContext;
    localtimeContext.deviceId = GetDeviceIdByDevicePath(devicePath);
    if (!Context::GetInstance().GetProfTimeRecordInfo(localtimeContext.timeRecord, profPath_,
                                                      localtimeContext.deviceId))
    {
        ERROR("Failed to obtain the time in start_info and end_info. Path is %, device id is %.", profPath_,
              localtimeContext.deviceId);
        return false;
    }
    DBInfo paLinkInfo("chip_trans.db", "PaLinkInfo");
    DBInfo pcieInfo("chip_trans.db", "PcieInfo");
    std::string paLinkDBPath = Utils::File::PathJoin({devicePath, SQLITE, paLinkInfo.dbName});
    std::string pcieDBPath = Utils::File::PathJoin({devicePath, SQLITE, pcieInfo.dbName});
    if (!paLinkInfo.ConstructDBRunner(paLinkDBPath) || !pcieInfo.ConstructDBRunner(pcieDBPath))
    {
        return false;
    }
    bool flag = true;
    chipTransData.oriPaData.clear();
    chipTransData.oriPcieData.clear();
    auto status = CheckPathAndTable(paLinkDBPath, paLinkInfo, false);
    if (status == CHECK_SUCCESS)
    {
        chipTransData.oriPaData = LoadPaData(paLinkInfo);
    }
    else if (status == CHECK_FAILED)
    {
        flag = false;
    }

    status = CheckPathAndTable(pcieDBPath, pcieInfo, false);
    if (status == CHECK_SUCCESS)
    {
        chipTransData.oriPcieData = LoadPcieData(pcieInfo);
    }
    else if (status == CHECK_FAILED)
    {
        flag = false;
    }

    std::vector<PaLinkInfoData> paData;
    std::vector<PcieInfoData> pcieData;
    if (!FormatData(paData, pcieData, chipTransData.oriPaData, chipTransData.oriPcieData, localtimeContext))
    {
        ERROR("Format data failed, %.", PROCESSOR_NAME_CHIP_TRAINS);
        return false;
    }
    FilterDataByStartTime(paData, localtimeContext.timeRecord.startTimeNs, TABLE_NAME_PA_LINK_INFO);
    chipTransData.resPaData.insert(chipTransData.resPaData.end(), paData.begin(), paData.end());

    FilterDataByStartTime(pcieData, localtimeContext.timeRecord.startTimeNs, TABLE_NAME_PCIE_INFO);
    chipTransData.resPcieData.insert(chipTransData.resPcieData.end(), pcieData.begin(), pcieData.end());
    return flag;
}

std::vector<ChipTransPaLinkRow> ChipTransProcessor::LoadPaData(const DBInfo& paLinkInfo)
{
    std::vector<ChipTransPaLinkRow> samples;
    std::vector<PaRow> rows;
    std::string sql{
        "SELECT pa_link_id, pa_link_traffic_monit_rx, pa_link_traffic_monit_tx, sys_time "
        "FROM " +
        paLinkInfo.tableName};
    if (!paLinkInfo.dbRunner->QueryData(sql, rows))
    {
        ERROR("Failed to obtain data from the % table.", paLinkInfo.tableName);
        return samples;
    }
    if (!Reserve(samples, rows.size()))
    {
        return samples;
    }
    for (const auto& row : rows)
    {
        // 与 SQL 列序保持一致；sys_time 保留 REAL 的 double，由 FormatData 按历史整型规则截断
        ChipTransPaLinkRow sample;
        std::tie(sample.paLinkId, sample.trafficMonitRx, sample.trafficMonitTx, sample.sysTime) = row;
        samples.push_back(sample);
    }
    return samples;
}

std::vector<ChipTransPcieRow> ChipTransProcessor::LoadPcieData(const DBInfo& pcieInfo)
{
    std::vector<ChipTransPcieRow> samples;
    std::vector<PcieRow> rows;
    std::string sql{
        "SELECT pcie_id, pcie_write_bandwidth, pcie_read_bandwidth, sys_time "
        "FROM " +
        pcieInfo.tableName};
    if (!pcieInfo.dbRunner->QueryData(sql, rows))
    {
        ERROR("Failed to obtain data from the % table.", pcieInfo.tableName);
        return samples;
    }
    if (!Reserve(samples, rows.size()))
    {
        return samples;
    }
    for (const auto& row : rows)
    {
        // 与 SQL 列序保持一致；sys_time 保留 REAL 的 double，由 FormatData 按历史整型规则截断
        ChipTransPcieRow sample;
        std::tie(sample.pcieId, sample.writeBandwidth, sample.readBandwidth, sample.sysTime) = row;
        samples.push_back(sample);
    }
    return samples;
}

bool ChipTransProcessor::FormatData(std::vector<PaLinkInfoData>& paFormatData,
                                    std::vector<PcieInfoData>& pcieFormatData,
                                    const std::vector<ChipTransPaLinkRow>& oriPaData,
                                    const std::vector<ChipTransPcieRow>& oriPcieData,
                                    const Utils::LocaltimeContext& localtimeContext)
{
    if (!Reserve(paFormatData, oriPaData.size()) || !Reserve(pcieFormatData, oriPcieData.size()))
    {
        ERROR("Reserve for Chip trains data failed.");
        return false;
    }
    PaLinkInfoData paLinkInfoData;
    paLinkInfoData.deviceId = localtimeContext.deviceId;
    for (const auto& sample : oriPaData)
    {
        paLinkInfoData.paLinkId = static_cast<uint32_t>(sample.paLinkId);
        paLinkInfoData.paLinkTrafficMonitRx = sample.trafficMonitRx;
        paLinkInfoData.paLinkTrafficMonitTx = sample.trafficMonitTx;
        HPFloat timestamp(ToSysTimeUint64(sample.sysTime));
        paLinkInfoData.timestamp = GetLocalTime(timestamp, localtimeContext.timeRecord).Uint64();
        paFormatData.push_back(paLinkInfoData);
    }
    PcieInfoData pcieInfoData;
    pcieInfoData.deviceId = localtimeContext.deviceId;
    for (const auto& sample : oriPcieData)
    {
        pcieInfoData.pcieId = static_cast<uint32_t>(sample.pcieId);
        pcieInfoData.pcieWriteBandwidth = sample.writeBandwidth;
        pcieInfoData.pcieReadBandwidth = sample.readBandwidth;
        HPFloat timestamp(ToSysTimeUint64(sample.sysTime));
        pcieInfoData.timestamp = GetLocalTime(timestamp, localtimeContext.timeRecord).Uint64();
        pcieFormatData.push_back(pcieInfoData);
    }
    return true;
}

}  // namespace Domain
}  // namespace Analysis
