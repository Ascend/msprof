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

#ifndef MSPROF_ANALYSIS_HAL_METRIC_H
#define MSPROF_ANALYSIS_HAL_METRIC_H

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace Analysis
{
namespace Domain
{
// metric_summary.db 的两张表在本领域内交接：
//   MetricSummary：每算子一行的 AIC/AIV PMU 结果，由 MetricSummaryPersistence 落库；
//   V6BlockPmu  ：V6 芯片上每个 block 的 PMU 记录，同样由 MetricSummaryPersistence 落库。
// 落库成功后写方把同一份行发布到数据中心，读方（MetricProcessor / UnifiedPmuProcessor /
// BlockDetailProcessor）优先取交接数据，取不到的设备再回退读中间库，两条路径共用同一个 FormatData。
// C++11 下不加默认成员初始化，保持聚合类型，便于聚合初始化构造。

// MetricSummary 表一行。字段与表列一一对应，列序由写方 GetTableColumn 生成：
//   task_id, stream_id, subtask_id, batch_id,
//   aic_total_time, aic_total_cycles, aic_<aicHeader...>,
//   aiv_total_time, aiv_total_cycles, aiv_<aivHeader...>, end_time
// 其中 aic_/aiv_ 前缀的 PMU 列个数随芯片的 PMU 配置变化，因此按列保存为 vector。
struct MetricSummaryRow
{
    uint16_t deviceId;
    uint32_t taskId;
    uint32_t streamId;
    uint32_t subtaskId;  // subtask_id 列，写方落库的是 TaskId.contextId
    uint32_t batchId;
    uint64_t endTime;  // end_time 列，host 开机 monotonic ns，读方按原 WHERE 口径做 warmup 过滤
    double aicTotalTime;
    uint64_t aicTotalCycles;
    std::vector<double> aicPmuResult;
    double aivTotalTime;
    uint64_t aivTotalCycles;
    std::vector<double> aivPmuResult;

    // 计算 AIC/AIV 的 PMU 列在表列序中的区间 [begin, end)：
    // AIC 段紧跟 aic_total_cycles，到 aiv_total_time 之前；AIV 段紧跟 aiv_total_cycles，到 end_time 之前。
    // 表列序不是写方生成的那一种（例如 python 侧建出的老表）时返回 false。
    static bool GetPmuColumnRange(const std::vector<std::string> &tableColumns, size_t &aicBegin, size_t &aicEnd,
                                  size_t &aivBegin, size_t &aivEnd)
    {
        const size_t size = tableColumns.size();
        size_t aicCycles = size;
        size_t aivTime = size;
        size_t aivCycles = size;
        size_t endTime = size;
        for (size_t index = 0; index < size; ++index)
        {
            if (tableColumns[index] == "aic_total_cycles")
            {
                aicCycles = index;
            }
            else if (tableColumns[index] == "aiv_total_time")
            {
                aivTime = index;
            }
            else if (tableColumns[index] == "aiv_total_cycles")
            {
                aivCycles = index;
            }
            else if (tableColumns[index] == "end_time")
            {
                endTime = index;
            }
        }
        if (aicCycles == size || aivTime == size || aivCycles == size || endTime == size)
        {
            return false;
        }
        if (aicCycles == 0 || tableColumns[aicCycles - 1] != "aic_total_time")
        {
            return false;
        }
        if (aivCycles == 0 || tableColumns[aivCycles - 1] != "aiv_total_time")
        {
            return false;
        }
        if (aicCycles >= aivTime || aivTime >= aivCycles || aivCycles >= endTime)
        {
            return false;
        }
        aicBegin = aicCycles + 1;
        aicEnd = aivTime;
        aivBegin = aivCycles + 1;
        aivEnd = endTime;
        return true;
    }

    // 校验交接行携带的 PMU 列个数与中间库表列结构一致；不一致说明读写两侧表结构不同，读方应回退读中间库。
    bool IsLayoutValid(const std::vector<std::string> &tableColumns) const
    {
        size_t aicBegin = 0;
        size_t aicEnd = 0;
        size_t aivBegin = 0;
        size_t aivEnd = 0;
        if (!GetPmuColumnRange(tableColumns, aicBegin, aicEnd, aivBegin, aivEnd))
        {
            return false;
        }
        return (aicEnd - aicBegin) == aicPmuResult.size() && (aivEnd - aivBegin) == aivPmuResult.size();
    }

    // 按中间库列名取该行的列值，供读方把交接行还原成与读库逐列一致的原始数据。
    // 注意：cycles 列以 double 返回（与读库时按 double 取列一致），需要整型文本的读方按列名单独处理。
    bool GetColumnValue(const std::vector<std::string> &tableColumns, const std::string &columnName,
                        double &value) const
    {
        if (columnName == "aic_total_time")
        {
            value = aicTotalTime;
            return true;
        }
        if (columnName == "aic_total_cycles")
        {
            value = static_cast<double>(aicTotalCycles);
            return true;
        }
        if (columnName == "aiv_total_time")
        {
            value = aivTotalTime;
            return true;
        }
        if (columnName == "aiv_total_cycles")
        {
            value = static_cast<double>(aivTotalCycles);
            return true;
        }
        size_t aicBegin = 0;
        size_t aicEnd = 0;
        size_t aivBegin = 0;
        size_t aivEnd = 0;
        if (!GetPmuColumnRange(tableColumns, aicBegin, aicEnd, aivBegin, aivEnd))
        {
            return false;
        }
        for (size_t index = 0; index < tableColumns.size(); ++index)
        {
            if (tableColumns[index] != columnName)
            {
                continue;
            }
            if (index >= aicBegin && index < aicEnd)
            {
                const size_t pmuIndex = index - aicBegin;
                if (pmuIndex >= aicPmuResult.size())
                {
                    return false;
                }
                value = aicPmuResult[pmuIndex];
                return true;
            }
            if (index >= aivBegin && index < aivEnd)
            {
                const size_t pmuIndex = index - aivBegin;
                if (pmuIndex >= aivPmuResult.size())
                {
                    return false;
                }
                value = aivPmuResult[pmuIndex];
                return true;
            }
            return false;
        }
        return false;
    }
};

// V6BlockPmu 表一行。列序（Infra::V6BlockPmu）：
//   stream_id, task_id, subtask_id, batch_id, start_time, duration, core_type, core_id
// C++ 写方不落 fake_end_time 列（该列只在 python 侧建表时存在），交接行固定为 0，
// 与读方在列缺失时补 0 的口径一致。
struct V6BlockPmuRow
{
    uint16_t deviceId;
    uint32_t streamId;
    uint32_t taskId;
    uint32_t subtaskId;
    uint32_t batchId;
    uint64_t startTime;  // start_time 列：写方落库前已按原口径截断为整型 ns
    double duration;
    uint64_t coreType;
    uint16_t coreId;
    uint64_t fakeEndTime;
};

// 数据中心里 MetricSummary 交接行的只读视图：deviceId -> 该设备的全部行。
// 读方在入口处一次性取出，设备循环内不再按 deviceId 逐个取。
using MetricSummaryInventory = std::map<uint16_t, std::shared_ptr<const std::vector<MetricSummaryRow>>>;
}  // namespace Domain
}  // namespace Analysis

#endif  // MSPROF_ANALYSIS_HAL_METRIC_H
