/* -------------------------------------------------------------------------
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
 * -------------------------------------------------------------------------*/

#include "analysis/csrc/application/summary/hbm_summary_assembler.h"

#include <cmath>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_hbm.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Application
{
using namespace Analysis::Domain;
using namespace Analysis::Utils;

namespace
{
// 中间库位置：{devicePath}/sqlite/hbm.db 的 HBMbwData 表，与原实现的库表一致。
const std::string HBM_DB_NAME = "hbm.db";
const std::string HBM_BW_TABLE = "HBMbwData";
// 回退路径沿用旧实现的汇总 SQL（hbm_processor.cpp::ProcessSummaryData），聚合口径与行序都不允许改动。
const std::string HBM_SUMMARY_SQL =
    "SELECT hbmid, event_type, AVG(bandwidth) FROM " + HBM_BW_TABLE +
    " WHERE event_type IN ('read', 'write') AND bandwidth IS NOT NULL AND hbmid BETWEEN 0 AND " +
    std::to_string(UINT8_MAX) + " GROUP BY hbmid, event_type";

// 单个 hbmId 的读/写累计量。按样本顺序累加，不排序、不做补偿求和，与原 SQL 的 AVG 逐行累加等价。
struct BandwidthGroup
{
    double readSum = 0;
    size_t readCount = 0;
    double writeSum = 0;
    size_t writeCount = 0;
};

// 该方向的组均值；无该方向样本时为 0（等价原汇总结构体的默认值）。
double GroupMean(double sum, size_t count) { return count == 0 ? 0.0 : sum / static_cast<double>(count); }

// 两条路径共用的收尾：把一个设备的分组结果转成 CSV 行。Average 行在前，hbmId 升序。
void AppendDeviceSummary(uint16_t deviceId, const std::map<uint8_t, BandwidthGroup> &groups,
                         std::vector<std::vector<std::string>> &res)
{
    if (groups.empty())
    {
        return;
    }
    // Average 行：先求每个 hbmId 的组均值，再对有该方向数据的 hbmId 求平均（不是逐样本平均）。
    double readAverage = 0;
    double writeAverage = 0;
    size_t readHbmCount = 0;
    size_t writeHbmCount = 0;
    for (const auto &entry : groups)
    {
        if (entry.second.readCount != 0)
        {
            readAverage += GroupMean(entry.second.readSum, entry.second.readCount);
            ++readHbmCount;
        }
        if (entry.second.writeCount != 0)
        {
            writeAverage += GroupMean(entry.second.writeSum, entry.second.writeCount);
            ++writeHbmCount;
        }
    }
    const std::string deviceIdStr = std::to_string(deviceId);
    res.emplace_back(std::vector<std::string>{deviceIdStr, "Average", DoubleToStr(GroupMean(readAverage, readHbmCount)),
                                              DoubleToStr(GroupMean(writeAverage, writeHbmCount))});
    for (const auto &entry : groups)
    {
        res.emplace_back(
            std::vector<std::string>{deviceIdStr, std::to_string(entry.first),
                                     DoubleToStr(GroupMean(entry.second.readSum, entry.second.readCount)),
                                     DoubleToStr(GroupMean(entry.second.writeSum, entry.second.writeCount))});
    }
}

// 数据中心交接层样本按 hbmId 聚合。
// 旧读库 SQL 的 WHERE 条件不再照抄：交接结构体的 bandwidth 由写方直接给出数值，不存在 SQL 的 NULL
// （落库才可能出现 NULL），因此不做 NaN 判断；eventType 只有 read/write 两种方向；hbmId 在 0..255，
// 这里对越界值保留一道收窄保护（交付结构 HbmData.hbmId 为 uint8）。
void GroupInventorySamples(const std::vector<HbmBandwidthRow> &samples, std::map<uint8_t, BandwidthGroup> &groups)
{
    for (const auto &sample : samples)
    {
        if (sample.hbmId > static_cast<uint32_t>(UINT8_MAX))
        {
            continue;
        }
        if (sample.eventType != "read" && sample.eventType != "write")
        {
            continue;
        }
        auto &group = groups[static_cast<uint8_t>(sample.hbmId)];
        if (sample.eventType == "read")
        {
            group.readSum += sample.bandwidth;
            ++group.readCount;
        }
        else
        {
            group.writeSum += sample.bandwidth;
            ++group.writeCount;
        }
    }
}

// 回退路径：取单个设备中间库的汇总结果。库/表不存在或查询失败都只跳过该设备，不中断导出。
std::vector<std::tuple<uint32_t, std::string, double>> QueryDeviceAverages(const std::string &dbPath, uint16_t deviceId)
{
    std::vector<std::tuple<uint32_t, std::string, double>> avgRows;
    if (!File::Exist(dbPath))
    {
        return avgRows;
    }
    Infra::DBRunner runner(dbPath);
    if (!runner.CheckTableExists(HBM_BW_TABLE))
    {
        WARN("Table % does not exist in %, skip device %.", HBM_BW_TABLE, dbPath, deviceId);
        return avgRows;
    }
    if (!runner.QueryData(HBM_SUMMARY_SQL, avgRows))
    {
        WARN("Failed to obtain avg bandwidth from the % table, dbPath is %, deviceId is %.", HBM_BW_TABLE, dbPath,
             deviceId);
    }
    return avgRows;
}

// 回退路径：把单台设备中间库的汇总行装载成分组结果。库/表不存在或查询失败都只跳过该设备，不中断导出。
void GroupDeviceAverages(const std::string &dbPath, uint16_t deviceId, std::map<uint8_t, BandwidthGroup> &groups)
{
    // SQL 已按 hbmid 过滤并按 (hbmid, event_type) 分组，这里只做装载累加：每个方向只有一条组均值，
    // 因此 readSum/readCount 求均值即等于原实现里的 AVG 值，口径不变。
    for (const auto &row : QueryDeviceAverages(dbPath, deviceId))
    {
        uint32_t hbmId = 0;
        std::string eventType;
        double avgBandwidth = 0;
        std::tie(hbmId, eventType, avgBandwidth) = row;
        if (hbmId > static_cast<uint32_t>(UINT8_MAX))
        {
            continue;
        }
        auto &group = groups[static_cast<uint8_t>(hbmId)];
        if (eventType == "read")
        {
            group.readSum += avgBandwidth;
            ++group.readCount;
        }
        else
        {
            group.writeSum += avgBandwidth;
            ++group.writeCount;
        }
    }
}
}  // namespace

HbmSummaryAssembler::HbmSummaryAssembler(const std::string &name, const std::string &profPath)
    : SummaryAssembler(name, profPath)
{
    headers_ = {"Device_id", "Metric", "Read(MB/s)", "Write(MB/s)"};
}

uint8_t HbmSummaryAssembler::AssembleData()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    // 交接层样本就是中间库 HBMbwData 的原始行（bandwidth 单位 MB/s，注入时不做时间过滤），
    // 因此这里直接聚合即可与原实现（SQL AVG）逐值一致；明细 HbmData 带采集起点过滤，不能用来算汇总。
    const auto allSamples = dataInventory.GetAll<std::vector<HbmBandwidthRow>>();
    res_.clear();
    // 逐设备择优：设备顺序沿用旧实现（GetFilesWithPrefix 返回序）；某设备有交接层非空切片就用样本，
    // 否则（该设备复用了中间库、本次没有 persistence）读它自己的 hbm.db，避免混合复用时静默丢行。
    std::set<uint16_t> handledDevices;
    size_t fallbackDevices = 0;
    for (const auto &devicePath : File::GetFilesWithPrefix(profPath_, Analysis::Common::DEVICE_PREFIX))
    {
        const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
        if (deviceId == Analysis::Common::INVALID_DEVICE_ID)
        {
            WARN("The invalid deviceId cannot be identified, devicePath is %.", devicePath);
            continue;
        }
        handledDevices.insert(deviceId);
        std::map<uint8_t, BandwidthGroup> groups;
        bool usedInventorySamples = false;
        if (allSamples != nullptr)
        {
            const auto slice = allSamples->find(deviceId);
            if (slice != allSamples->end() && slice->second != nullptr && !slice->second->empty())
            {
                usedInventorySamples = true;
                GroupInventorySamples(*slice->second, groups);
            }
        }
        if (!usedInventorySamples)
        {
            ++fallbackDevices;
            GroupDeviceAverages(File::PathJoin({devicePath, Analysis::Common::SQLITE, HBM_DB_NAME}), deviceId, groups);
        }
        AppendDeviceSummary(deviceId, groups, res_);
    }
    // 数据中心里有、但磁盘上没有对应设备目录的槽位（单测/边界场景）按 deviceId 升序补齐。
    if (allSamples != nullptr)
    {
        for (const auto &device : *allSamples)
        {
            if (handledDevices.count(device.first) != 0 || device.second == nullptr || device.second->empty())
            {
                continue;
            }
            std::map<uint8_t, BandwidthGroup> groups;
            GroupInventorySamples(*device.second, groups);
            AppendDeviceSummary(device.first, groups, res_);
        }
    }
    if (fallbackDevices != 0)
    {
        WARN("HBM summary falls back to intermediate DB for % device(s).", fallbackDevices);
    }
    if (res_.empty())
    {
        // 没有交接层样本时沿用旧语义：视为「无此类数据」，由 Run 记 WARN，不算导出失败。
        if (allSamples == nullptr)
        {
            WARN("No data to export HBM summary.");
            return DATA_NOT_EXIST;
        }
        ERROR("No HBM summary data was generated.");
        return ASSEMBLE_FAILED;
    }
    WriteToFile(File::PathJoin({profPath_, Analysis::Common::OUTPUT_PATH, HBM_SUMMARY_NAME}), {});
    return ASSEMBLE_SUCCESS;
}
}  // namespace Application
}  // namespace Analysis
