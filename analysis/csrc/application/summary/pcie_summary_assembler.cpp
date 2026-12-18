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

#include "analysis/csrc/application/summary/pcie_summary_assembler.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "analysis/csrc/application/summary/summary_constant.h"
#include "analysis/csrc/domain/entities/hal/include/hal_llc_pcie.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/db/include/db_info.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Application
{
using namespace Analysis::Domain;
namespace
{
// PcieOriginalData 的 21 个指标列，顺序与两条汇总 SQL 的 SELECT 列序、HalPcieData 的成员顺序一致。
// 每 3 列一组（min/max/avg）对应 CSV 的一行，共 7 组，顺序为：
// Tx_p, Tx_np, Tx_cpl, Tx_latency, Rx_p, Rx_np, Rx_cpl。
const size_t PCIE_COLUMN_COUNT = 21;
const size_t PCIE_METRIC_COUNT = 7;
const size_t PCIE_FIELD_COUNT = 3;

// 汇总指标；仅在 assembler 内部使用（PCIeData 的字段与量纲保持不变）。
struct SummaryMetric
{
    double min = 0;
    double max = 0;
    double avg = 0;
};

// 一个 device 的汇总：7 个指标，顺序与 CSV 行序一致。
struct SummaryRow
{
    uint16_t deviceId = UINT16_MAX;
    std::array<SummaryMetric, PCIE_METRIC_COUNT> metrics;
};

using PcieMetricColumn = uint32_t HalPcieData::*;
const PcieMetricColumn PCIE_METRIC_COLUMNS[PCIE_COLUMN_COUNT] = {
    &HalPcieData::txPBandwidthMin,   &HalPcieData::txPBandwidthMax,   &HalPcieData::txPBandwidthAvg,
    &HalPcieData::txNpBandwidthMin,  &HalPcieData::txNpBandwidthMax,  &HalPcieData::txNpBandwidthAvg,
    &HalPcieData::txCplBandwidthMin, &HalPcieData::txCplBandwidthMax, &HalPcieData::txCplBandwidthAvg,
    &HalPcieData::txNpLatencyMin,    &HalPcieData::txNpLatencyMax,    &HalPcieData::txNpLatencyAvg,
    &HalPcieData::rxPBandwidthMin,   &HalPcieData::rxPBandwidthMax,   &HalPcieData::rxPBandwidthAvg,
    &HalPcieData::rxNpBandwidthMin,  &HalPcieData::rxNpBandwidthMax,  &HalPcieData::rxNpBandwidthAvg,
    &HalPcieData::rxCplBandwidthMin, &HalPcieData::rxCplBandwidthMax, &HalPcieData::rxCplBandwidthAvg,
};

// 等价于 SQL 的 ROUND(x, 6)：全量累加完成后再放大取整，只在聚合末端 round 一次。
double RoundToSixDecimals(double value) { return std::round(value * 1e6) / 1e6; }

// 非 V4 的汇总 SQL：SELECT ROUND(AVG(col), 6) ... WHERE tx_p_bandwidth_max >= tx_p_bandwidth_min GROUP BY NULL
// HalPcieData 就是中间库 PcieOriginalData 的原始 uint32 列（无缩放、无截断、无时间过滤），
// 样本按注入顺序累加，与 SQLite 的 AVG 同源同量纲。
bool MakeAverageRow(uint16_t deviceId, const std::vector<HalPcieData>& samples, SummaryRow& row)
{
    std::array<double, PCIE_COLUMN_COUNT> sums{};
    size_t count = 0;
    for (const auto& sample : samples)
    {
        // 与 SQL 的 WHERE tx_p_bandwidth_max >= tx_p_bandwidth_min 一致
        if (sample.txPBandwidthMax < sample.txPBandwidthMin)
        {
            continue;
        }
        for (size_t column = 0; column < PCIE_COLUMN_COUNT; ++column)
        {
            sums[column] += static_cast<double>(sample.*(PCIE_METRIC_COLUMNS[column]));
        }
        ++count;
    }
    if (count == 0)
    {
        return false;
    }
    std::array<double, PCIE_COLUMN_COUNT> averages{};
    for (size_t column = 0; column < PCIE_COLUMN_COUNT; ++column)
    {
        averages[column] = RoundToSixDecimals(sums[column] / static_cast<double>(count));
    }
    row.deviceId = deviceId;
    for (size_t group = 0; group < PCIE_METRIC_COUNT; ++group)
    {
        row.metrics[group].min = averages[group * PCIE_FIELD_COUNT];
        row.metrics[group].max = averages[group * PCIE_FIELD_COUNT + 1];
        row.metrics[group].avg = averages[group * PCIE_FIELD_COUNT + 2];
    }
    return true;
}

// V4 的汇总 SQL：SELECT ... FROM PcieOriginalData ORDER BY timestamp DESC LIMIT 1
// 该查询没有 WHERE 过滤，异常行（max < min）也参与取最新；并列时取样本中先出现的一行。
bool MakeLatestRow(uint16_t deviceId, const std::vector<HalPcieData>& samples, SummaryRow& row)
{
    if (samples.empty())
    {
        return false;
    }
    const HalPcieData* latest = &samples.front();
    for (const auto& sample : samples)
    {
        if (sample.timestamp > latest->timestamp)
        {
            latest = &sample;
        }
    }
    row.deviceId = deviceId;
    for (size_t group = 0; group < PCIE_METRIC_COUNT; ++group)
    {
        row.metrics[group].min = static_cast<double>(latest->*(PCIE_METRIC_COLUMNS[group * PCIE_FIELD_COUNT]));
        row.metrics[group].max = static_cast<double>(latest->*(PCIE_METRIC_COLUMNS[group * PCIE_FIELD_COUNT + 1]));
        row.metrics[group].avg = static_cast<double>(latest->*(PCIE_METRIC_COLUMNS[group * PCIE_FIELD_COUNT + 2]));
    }
    return true;
}

// 与 InterConnectionView.get_domains_element 一致：仅 Min 恰为 0xFFFFF 时置 0，小数聚合值保留。
void NormalizeInvalidMinimum(std::array<SummaryMetric, PCIE_METRIC_COUNT>& metrics)
{
    constexpr double INVALID_MINIMUM = 0xFFFFF;
    for (auto& metric : metrics)
    {
        if (metric.min == INVALID_MINIMUM)
        {
            metric.min = 0;
        }
    }
}

// 中间库回退：对单台设备按旧 processor 的等价查询直接读 pcie.db，算不出返回 false。
bool QueryDeviceSummaryFromDB(uint16_t deviceId, const std::string& devicePath, bool chipV4, SummaryRow& row);

// 交接层按 deviceId 分槽注入，逐设备独立算一行汇总。
// 设备顺序与 processor 的 std::sort(deviceList) 一致（device_10 排在 device_2 之前），保证 CSV 行序不变。
std::vector<SummaryRow> BuildSummaryRows(
    const std::map<uint16_t, std::shared_ptr<const std::vector<HalPcieData>>>* allSamples, const std::string& profPath)
{
    std::vector<SummaryRow> rows;
    std::set<uint16_t> handledDevices;
    auto deviceList = Utils::File::GetFilesWithPrefix(profPath, Common::DEVICE_PREFIX);
    // 与旧实现一致：字典序排序（device_10 排在 device_2 之前），保证 CSV 的设备顺序不变。
    std::sort(deviceList.begin(), deviceList.end());
    for (const auto& devicePath : deviceList)
    {
        const uint16_t deviceId = Utils::GetDeviceIdByDevicePath(devicePath);
        if (deviceId == Common::INVALID_DEVICE_ID)
        {
            continue;
        }
        handledDevices.insert(deviceId);
        const auto platformVersion = Domain::Environment::Context::GetInstance().GetPlatformVersion(deviceId, profPath);
        SummaryRow row;
        bool hasRow = false;
        if (allSamples != nullptr)
        {
            const auto iter = allSamples->find(deviceId);
            if (iter != allSamples->end() && iter->second != nullptr && !iter->second->empty())
            {
                hasRow = Domain::Environment::Context::IsChipV4(platformVersion)
                             ? MakeLatestRow(deviceId, *iter->second, row)
                             : MakeAverageRow(deviceId, *iter->second, row);
            }
        }
        if (!hasRow)
        {
            // 该设备没有交接层样本（设备级复用中间库场景）或样本算不出汇总：读该设备的 pcie.db。
            hasRow = QueryDeviceSummaryFromDB(deviceId, devicePath,
                                              Domain::Environment::Context::IsChipV4(platformVersion), row);
        }
        if (!hasRow)
        {
            // 该设备无可用样本（非 V4 时全被 max >= min 过滤），不出行，与旧实现一致。
            continue;
        }
        NormalizeInvalidMinimum(row.metrics);
        rows.push_back(row);
    }
    if (allSamples == nullptr)
    {
        return rows;
    }
    // 数据中心里有、但磁盘上没有对应设备目录的槽位（单测/边界场景）按 deviceId 升序补齐。
    std::vector<uint16_t> extraDevices;
    for (const auto& item : *allSamples)
    {
        if (handledDevices.count(item.first) != 0 || item.second == nullptr || item.second->empty())
        {
            continue;
        }
        extraDevices.push_back(item.first);
    }
    std::sort(extraDevices.begin(), extraDevices.end(),
              [](uint16_t lhs, uint16_t rhs) { return std::to_string(lhs) < std::to_string(rhs); });
    for (const auto deviceId : extraDevices)
    {
        const auto slice = allSamples->find(deviceId);
        if (slice == allSamples->end() || slice->second == nullptr)
        {
            continue;
        }
        const auto platformVersion = Domain::Environment::Context::GetInstance().GetPlatformVersion(deviceId, profPath);
        SummaryRow row;
        const bool hasRow = Domain::Environment::Context::IsChipV4(platformVersion)
                                ? MakeLatestRow(deviceId, *slice->second, row)
                                : MakeAverageRow(deviceId, *slice->second, row);
        if (!hasRow)
        {
            continue;
        }
        NormalizeInvalidMinimum(row.metrics);
        rows.push_back(row);
    }
    return rows;
}

// ===== 中间库回退：交接层为空时按旧 processor 的等价查询直接读 pcie.db =====
// 「已分析完的目录」本次运行复用中间库、不跑 parser/persistence，交接层没有样本；
// 此时保持旧行为读中间库，避免 pcie_*.csv 直接不产出。
constexpr const char* PCIE_DB_NAME = "pcie.db";
constexpr const char* PCIE_TABLE_NAME = "PcieOriginalData";
// 与旧 CheckPathAndTable 一致：空文件视为库不存在。
constexpr uint64_t EMPTY_DB_SIZE = 0;

// 与旧 PCIeProcessor 的 SummaryRow 完全一致：PcieOriginalData 的 21 个指标列。
using DbSummaryRow = std::tuple<double, double, double, double, double, double, double, double, double, double, double,
                                double, double, double, double, double, double, double, double, double, double>;

// V4 的汇总 SQL：取最新一条（无 WHERE），列序与 PCIE_METRIC_COLUMNS 一致。
bool QueryLatestSummaryData(const Infra::DBInfo& pcieDB, std::vector<DbSummaryRow>& rows)
{
    const std::string sql =
        "SELECT tx_p_bandwidth_min, tx_p_bandwidth_max, tx_p_bandwidth_avg, "
        "tx_np_bandwidth_min, tx_np_bandwidth_max, tx_np_bandwidth_avg, "
        "tx_cpl_bandwidth_min, tx_cpl_bandwidth_max, tx_cpl_bandwidth_avg, "
        "tx_np_latency_min, tx_np_latency_max, tx_np_latency_avg, "
        "rx_p_bandwidth_min, rx_p_bandwidth_max, rx_p_bandwidth_avg, "
        "rx_np_bandwidth_min, rx_np_bandwidth_max, rx_np_bandwidth_avg, "
        "rx_cpl_bandwidth_min, rx_cpl_bandwidth_max, rx_cpl_bandwidth_avg FROM " +
        pcieDB.tableName + " ORDER BY timestamp DESC LIMIT 1";
    return pcieDB.dbRunner->QueryData(sql, rows);
}

// 非 V4 的汇总 SQL：SQL 内部已完成 ROUND(...,6)，出 CSV 前不得再 round 一次。
bool QueryAverageSummaryData(const Infra::DBInfo& pcieDB, std::vector<DbSummaryRow>& rows)
{
    const std::string sql =
        "SELECT "
        "ROUND(AVG(tx_p_bandwidth_min), 6), ROUND(AVG(tx_p_bandwidth_max), 6), ROUND(AVG(tx_p_bandwidth_avg), 6), "
        "ROUND(AVG(tx_np_bandwidth_min), 6), ROUND(AVG(tx_np_bandwidth_max), 6), ROUND(AVG(tx_np_bandwidth_avg), 6), "
        "ROUND(AVG(tx_cpl_bandwidth_min), 6), ROUND(AVG(tx_cpl_bandwidth_max), 6), "
        "ROUND(AVG(tx_cpl_bandwidth_avg), 6), "
        "ROUND(AVG(tx_np_latency_min), 6), ROUND(AVG(tx_np_latency_max), 6), ROUND(AVG(tx_np_latency_avg), 6), "
        "ROUND(AVG(rx_p_bandwidth_min), 6), ROUND(AVG(rx_p_bandwidth_max), 6), ROUND(AVG(rx_p_bandwidth_avg), 6), "
        "ROUND(AVG(rx_np_bandwidth_min), 6), ROUND(AVG(rx_np_bandwidth_max), 6), ROUND(AVG(rx_np_bandwidth_avg), 6), "
        "ROUND(AVG(rx_cpl_bandwidth_min), 6), ROUND(AVG(rx_cpl_bandwidth_max), 6), ROUND(AVG(rx_cpl_bandwidth_avg), 6) "
        "FROM " +
        pcieDB.tableName + " WHERE tx_p_bandwidth_max >= tx_p_bandwidth_min GROUP BY NULL";
    return pcieDB.dbRunner->QueryData(sql, rows);
}

// 与旧 ProcessSummaryData 的 std::tie 展开口径一致：只做 double 搬运，不做 round/缩放。
void FillSummaryRow(uint16_t deviceId, const DbSummaryRow& values, SummaryRow& row)
{
    row.deviceId = deviceId;
    // 7 组指标，组内顺序 min/max/avg，与两条 SQL 的 SELECT 列序一致。
    std::tie(row.metrics[0].min, row.metrics[0].max, row.metrics[0].avg, row.metrics[1].min, row.metrics[1].max,
             row.metrics[1].avg, row.metrics[2].min, row.metrics[2].max, row.metrics[2].avg, row.metrics[3].min,
             row.metrics[3].max, row.metrics[3].avg, row.metrics[4].min, row.metrics[4].max, row.metrics[4].avg,
             row.metrics[5].min, row.metrics[5].max, row.metrics[5].avg, row.metrics[6].min, row.metrics[6].max,
             row.metrics[6].avg) = values;
}

// 等价于旧 PCIeProcessor::ProcessOneDevice 的汇总部分：单台设备读库、单条查询、失败只跳过该设备。
bool QueryDeviceSummaryFromDB(uint16_t deviceId, const std::string& devicePath, bool chipV4, SummaryRow& row)
{
    Infra::DBInfo pcieDB(PCIE_DB_NAME, PCIE_TABLE_NAME);
    std::string dbPath = Utils::File::PathJoin({devicePath, Common::SQLITE, pcieDB.dbName});
    // 对应旧 CheckPathAndTable 的 NOT_EXIST → 跳过该设备，不整体失败。
    const bool dbNotUsable = !Utils::File::Exist(dbPath) || Utils::File::Size(dbPath) == EMPTY_DB_SIZE ||
                             !pcieDB.ConstructDBRunner(dbPath) || pcieDB.dbRunner == nullptr ||
                             !pcieDB.dbRunner->CheckTableExists(pcieDB.tableName);
    if (dbNotUsable)
    {
        return false;
    }
    std::vector<DbSummaryRow> dbRows;
    const bool success = chipV4 ? QueryLatestSummaryData(pcieDB, dbRows) : QueryAverageSummaryData(pcieDB, dbRows);
    if (!success || dbRows.empty())
    {
        return false;
    }
    FillSummaryRow(deviceId, dbRows.front(), row);
    return true;
}
}  // namespace

PcieSummaryAssembler::PcieSummaryAssembler(const std::string& name, const std::string& profPath)
    : SummaryAssembler(name, profPath)
{
    headers_ = {"Device_id", "Mode", "Min", "Max", "Avg"};
}

uint8_t PcieSummaryAssembler::AssembleData()
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    // 汇总直接消费交接层的全量原始样本（中间库 PcieOriginalData 的同源数据），不依赖被时间过滤的明细。
    const auto allSamples = dataInventory.GetAll<std::vector<HalPcieData>>();
    std::vector<SummaryRow> rows;
    if (allSamples == nullptr || allSamples->empty())
    {
        // 复用中间库的场景交接层为空，回退到中间库，保持旧实现能出 CSV 的行为。
        WARN("PCIe summary falls back to intermediate DB.");
        rows = BuildSummaryRows(nullptr, profPath_);
    }
    else
    {
        // 逐设备择优：命中非空切片用样本，缺失该设备的切片时按设备回退读库（混合复用场景）。
        rows = BuildSummaryRows(allSamples.get(), profPath_);
    }
    if (rows.empty())
    {
        return DATA_NOT_EXIST;
    }
    const std::string fileName = Utils::File::PathJoin({profPath_, Analysis::Common::OUTPUT_PATH, PCIE_SUMMARY_NAME});
    res_.clear();
    res_.reserve(rows.size() * PCIE_METRIC_COUNT);
    for (const auto& item : rows)
    {
        const auto append = [this, &item](const std::string& mode, const SummaryMetric& metric, double divisor)
        {
            res_.push_back({std::to_string(item.deviceId), mode, FormatFloatForCsv(metric.min / divisor),
                            FormatFloatForCsv(metric.max / divisor), FormatFloatForCsv(metric.avg / divisor)});
        };
        // B/us and decimal MB/s have the same numeric value; latency is stored in ns.
        append("Tx_p_avg(MB/s)", item.metrics[0], 1);
        append("Tx_np_avg(MB/s)", item.metrics[1], 1);
        append("Tx_cpl_avg(MB/s)", item.metrics[2], 1);
        append("Tx_latency_avg(us)", item.metrics[3], Common::MILLI_SECOND);
        append("Rx_p_avg(MB/s)", item.metrics[4], 1);
        append("Rx_np_avg(MB/s)", item.metrics[5], 1);
        append("Rx_cpl_avg(MB/s)", item.metrics[6], 1);
    }
    WriteToFile(fileName, {});
    return ASSEMBLE_SUCCESS;
}
}  // namespace Application
}  // namespace Analysis
