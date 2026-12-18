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

#include "chip_trans_v6_processor.h"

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
// 数据中心业务结构体保存的是落库前的 double，这里用同一截断规则换算，保证两条路径的 FormatData 结果逐值一致。
uint64_t ToSysTimeUint64(double sysTime) { return static_cast<uint64_t>(sysTime); }

using PcieV6SampleInventory =
    std::shared_ptr<const std::map<uint16_t, std::shared_ptr<const std::vector<ChipTransPcieV6Row>>>>;

void CollectInventoryDeviceIds(const PcieV6SampleInventory& inventory, std::set<uint16_t>& deviceIds)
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
        deviceIds.insert(item.first);
    }
}

const std::vector<ChipTransPcieV6Row>& GetInventorySamples(const PcieV6SampleInventory& inventory, uint16_t deviceId,
                                                           const std::vector<ChipTransPcieV6Row>& emptySamples)
{
    if (inventory != nullptr)
    {
        const auto slice = inventory->find(deviceId);
        if (slice != inventory->end() && slice->second != nullptr)
        {
            return *slice->second;
        }
    }
    return emptySamples;
}
}  // namespace

ChipTransV6Processor::ChipTransV6Processor(const std::string& profPaths) : DataProcessor(profPaths) {}

bool ChipTransV6Processor::Process()
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    ChipTransV6Data chipTransV6Data;
    auto deviceList = Utils::File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX);
    bool flag = true;
    // 数据中心已有 PcieInfoV6 数据时一次性取出全部设备（不再按 deviceId 逐个查中间库），
    // 逐设备只做时间对齐与格式化；数据中心没有的设备再回退读中间库。
    const auto inventoryData = dataInventory.GetAll<std::vector<ChipTransPcieV6Row>>();
    std::set<uint16_t> inventoryDevices;
    CollectInventoryDeviceIds(inventoryData, inventoryDevices);
    std::set<uint16_t> servedIds;
    const std::vector<ChipTransPcieV6Row> emptySamples;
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
        std::vector<PcieInfoV6Data> pcieV6Data;
        if (!FormatData(pcieV6Data, GetInventorySamples(inventoryData, deviceId, emptySamples), localtimeContext))
        {
            ERROR("Format data failed, %.", PROCESSOR_NAME_CHIP_TRAINS_V6);
            flag = false;
            continue;
        }
        FilterDataByStartTime(pcieV6Data, localtimeContext.timeRecord.startTimeNs, TABLE_NAME_PCIE_INFO);
        chipTransV6Data.resPcieV6Data.insert(chipTransV6Data.resPcieV6Data.end(), pcieV6Data.begin(), pcieV6Data.end());
        servedIds.insert(deviceId);
    }
    for (const auto& devicePath : deviceList)
    {
        // 解析不出设备号时按「未由数据中心提供」处理，避免与数据中心里的无效键误匹配。
        const uint16_t inventoryDeviceId = GetDeviceIdByDevicePath(devicePath);
        const bool servedByInventory =
            inventoryDeviceId != Analysis::Common::INVALID_DEVICE_ID && servedIds.count(inventoryDeviceId) > 0;
        if (!ProcessOneDevice(devicePath, servedByInventory, chipTransV6Data))
        {
            flag = false;
        }
    }
    if (!SaveToDataInventory<PcieInfoV6Data>(std::move(chipTransV6Data.resPcieV6Data), TABLE_NAME_PCIE_INFO_V6))
    {
        ERROR("Save data failed, %.", TABLE_NAME_PCIE_INFO_V6);
        return false;
    }
    return flag;
}

bool ChipTransV6Processor::ProcessOneDevice(const std::string& devicePath, bool skipDetailData,
                                            ChipTransV6Data& chipTransV6Data)
{
    // 该设备的 PcieInfoV6 明细行已由数据中心提供，这里不再读中间库，避免同一份数据被消费两次。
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
    DBInfo pcieInfo("chip_trans.db", "PcieInfoV6");
    std::string pcieDBPath = Utils::File::PathJoin({devicePath, SQLITE, pcieInfo.dbName});
    if (!pcieInfo.ConstructDBRunner(pcieDBPath))
    {
        ERROR("Create % connection failed.", pcieDBPath);
        return false;
    }
    bool flag = true;

    auto status = CheckPathAndTable(pcieDBPath, pcieInfo, false);
    if (status == CHECK_SUCCESS)
    {
        chipTransV6Data.oriPcieV6Data = LoadPcieV6Data(pcieInfo);
    }
    else if (status == CHECK_FAILED)
    {
        flag = false;
    }
    else if (status == NOT_EXIST)
    {
        return true;
    }

    std::vector<PcieInfoV6Data> pcieV6Data;
    if (!FormatData(pcieV6Data, chipTransV6Data.oriPcieV6Data, localtimeContext))
    {
        ERROR("Format data failed, %.", PROCESSOR_NAME_CHIP_TRAINS_V6);
        return false;
    }

    FilterDataByStartTime(pcieV6Data, localtimeContext.timeRecord.startTimeNs, TABLE_NAME_PCIE_INFO);
    chipTransV6Data.resPcieV6Data.insert(chipTransV6Data.resPcieV6Data.end(), pcieV6Data.begin(), pcieV6Data.end());
    return flag;
}

std::vector<ChipTransPcieV6Row> ChipTransV6Processor::LoadPcieV6Data(const DBInfo& pcieInfo)
{
    std::vector<ChipTransPcieV6Row> samples;
    OriPcieV6Format oriPcieV6Data;
    std::string sql{
        "SELECT die_id, pcie_write_bandwidth, pcie_read_bandwidth, sys_time "
        "FROM " +
        pcieInfo.tableName};
    if (!pcieInfo.dbRunner->QueryData(sql, oriPcieV6Data))
    {
        ERROR("Failed to obtain data from the % table.", pcieInfo.tableName);
        return samples;
    }
    if (!Reserve(samples, oriPcieV6Data.size()))
    {
        return samples;
    }
    for (const auto& row : oriPcieV6Data)
    {
        // ChipTransPcieV6Row 与落库行 ChipTransPcieV6 同形：die_id, sys_time(REAL), write, read。
        // 因此按落库行的位置填充：第 2 位存 sys_time(double)，第 3/4 位分别存 write/read。
        // 与 SQL 列序的对应关系由字段类型唯一确定，不能按字段名对应。
        samples.push_back(ChipTransPcieV6Row{std::get<0>(row), std::get<3>(row), std::get<1>(row), std::get<2>(row)});
    }
    return samples;
}

bool ChipTransV6Processor::FormatData(std::vector<PcieInfoV6Data>& pcieV6FormatData,
                                      const std::vector<ChipTransPcieV6Row>& oriPcieV6Data,
                                      const Utils::LocaltimeContext& localtimeContext)
{
    if (!Reserve(pcieV6FormatData, oriPcieV6Data.size()))
    {
        ERROR("Reserve for chip trains V6 data failed.");
        return false;
    }
    PcieInfoV6Data pcieInfoV6Data;
    pcieInfoV6Data.deviceId = localtimeContext.deviceId;
    for (const auto& sample : oriPcieV6Data)
    {
        // 与落库行 (die_id, sys_time, write, read) 逐字段对应
        pcieInfoV6Data.dieId = static_cast<uint32_t>(sample.dieId);
        pcieInfoV6Data.pcieWriteBandwidth = sample.writeBandwidth;
        pcieInfoV6Data.pcieReadBandwidth = sample.readBandwidth;
        HPFloat timestamp(ToSysTimeUint64(sample.sysTime));
        pcieInfoV6Data.timestamp = GetLocalTime(timestamp, localtimeContext.timeRecord).Uint64();
        pcieV6FormatData.emplace_back(pcieInfoV6Data);
    }
    return true;
}
}  // namespace Domain
}  // namespace Analysis
