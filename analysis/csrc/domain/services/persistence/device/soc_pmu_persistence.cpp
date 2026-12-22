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

#include "analysis/csrc/domain/services/persistence/device/soc_pmu_persistence.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <tuple>

#include "analysis/csrc/domain/entities/hal/include/hal_soc_pmu.h"
#include "analysis/csrc/domain/services/calculator/l2_cache/l2_cache_task_calculator.h"
#include "analysis/csrc/domain/services/persistence/device/persistence_utils.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"

using namespace Analysis::Common;

namespace Analysis
{
namespace Domain
{
namespace
{
using RawRow = std::tuple<uint32_t, uint32_t, uint32_t, std::string>;
using SummaryRow = std::tuple<uint32_t, uint32_t, uint32_t, double, double>;
std::string Trim(std::string value)
{
    const auto first = value.find_first_not_of(" \t\r\n");
    const auto last = value.find_last_not_of(" \t\r\n");
    return first == std::string::npos ? "" : value.substr(first, last - first + 1);
}
std::vector<std::string> SmmuEvents(const std::string &config)
{
    for (const auto &item : Utils::Split(config, ";"))
    {
        const auto fields = Utils::Split(item, ":");
        if (fields.size() < 2)
        {
            continue;
        }
        auto key = Trim(fields[0]);
        std::transform(key.begin(), key.end(), key.begin(), [](unsigned char ch) { return std::toupper(ch); });
        if (key != "SMMU")
        {
            continue;
        }
        auto events = Utils::Split(Trim(fields[1]), ",");
        for (auto &event : events)
        {
            event = Trim(event);
            std::transform(event.begin(), event.end(), event.begin(),
                           [](unsigned char ch) { return std::tolower(ch); });
            if (event != "0x2" && event != "0x8a" && event != "0x8b" && event != "0x8c" && event != "0x8d")
            {
                return {};
            }
        }
        return events.size() <= SOC_PMU_EVENT_SLOT_COUNT ? events : std::vector<std::string>{};
    }
    return {};
}
using EventIndexes = std::array<size_t, 4>;

struct SocPmuRows
{
    std::vector<RawRow> smmu;
    std::vector<RawRow> faults;
    std::vector<SummaryRow> summary;
};

bool BuildEventIndexes(const std::vector<std::string> &events, EventIndexes &indexes)
{
    const std::array<std::string, 4> required{{"0x8a", "0x8c", "0x8d", "0x2"}};
    bool valid = !events.empty();
    for (size_t i = 0; i < required.size(); ++i)
    {
        const auto found = std::find(events.begin(), events.end(), required[i]);
        valid = valid && found != events.end();
        indexes[i] = std::distance(events.begin(), found);
    }
    return valid;
}

RawRow FormatRawRow(const HalSocPmu &row)
{
    std::vector<std::string> counts;
    for (const auto value : row.events)
    {
        counts.emplace_back(std::to_string(value));
    }
    return RawRow(row.taskType, row.streamId, row.taskId, Utils::Join(counts, ","));
}

SummaryRow CalculateSummaryRow(const HalSocPmu &row, const EventIndexes &indexes)
{
    const auto request = row.events[indexes[0]];
    const long double hit = static_cast<long double>(row.events[indexes[1]]) + row.events[indexes[2]];
    const double hitRate = request == 0 ? 0.0 : RoundTaskPmuRatio(static_cast<double>(hit / request));
    const double missRate =
        request == 0
            ? 0.0
            : RoundTaskPmuRatio(static_cast<double>(static_cast<long double>(row.events[indexes[3]]) / request));
    return SummaryRow(row.taskType, row.streamId, row.taskId, hitRate, missRate);
}

SocPmuRows FormatSocPmuRows(const std::vector<HalSocPmu> &parsed, const std::vector<std::string> &events)
{
    EventIndexes indexes{};
    const bool canCalculate = BuildEventIndexes(events, indexes);
    SocPmuRows rows;
    for (const auto &row : parsed)
    {
        if (row.dataType == SOC_PMU_DATA_PAGE_FAULT)
        {
            rows.faults.emplace_back(FormatRawRow(row));
        }
        else if (row.dataType == SOC_PMU_DATA_SMMU)
        {
            rows.smmu.emplace_back(FormatRawRow(row));
            if (canCalculate)
            {
                rows.summary.emplace_back(CalculateSummaryRow(row, indexes));
            }
        }
    }
    return rows;
}

bool SaveSocPmuRows(const SocPmuRows &rows, std::string path)
{
    if (rows.smmu.empty() && rows.faults.empty() && rows.summary.empty())
    {
        return true;
    }
    DBInfo info("soc_pmu.db", "SocPmu");
    MAKE_SHARED0_RETURN_VALUE(info.database, Infra::SocPmuDB, false);
    MAKE_SHARED_RETURN_VALUE(info.dbRunner, Infra::DBRunner, false, path);
    if (!rows.smmu.empty() && !info.dbRunner->CheckTableExists(info.tableName))
    {
        if (!SaveData(rows.smmu, info, path))
        {
            ERROR("Save SocPmu rows failed, table %.", info.tableName);
            return false;
        }
    }
    info.tableName = "PageFault";
    if (!rows.faults.empty() && !info.dbRunner->CheckTableExists(info.tableName))
    {
        if (!SaveData(rows.faults, info, path))
        {
            ERROR("Save SocPmu rows failed, table %.", info.tableName);
            return false;
        }
    }
    info.tableName = "SocPmuSummary";
    if (!rows.summary.empty() && !info.dbRunner->CheckTableExists(info.tableName))
    {
        if (!SaveData(rows.summary, info, path))
        {
            ERROR("Save SocPmu rows failed, table %.", info.tableName);
            return false;
        }
    }
    return true;
}
}  // namespace

uint32_t SocPmuPersistence::ProcessEntry(const Infra::Context &context)
{
    DataInventory &inventory = DataInventory::GetInstance();

    const auto parsed = inventory.GetPtr<std::vector<HalSocPmu>>(context.GetDeviceId());
    if (!parsed || parsed->empty())
    {
        return ANALYSIS_OK;
    }
    const auto &device = static_cast<const DeviceContext &>(context);
    SampleInfo sample;
    device.Getter(sample);
    const auto rows = FormatSocPmuRows(*parsed, SmmuEvents(sample.npuEventsStr));
    const auto path = Utils::File::PathJoin({device.GetDeviceFilePath(), SQLITE, "soc_pmu.db"});
    if (!SaveSocPmuRows(rows, path))
    {
        return ANALYSIS_ERROR;
    }
    if (!rows.summary.empty())
    {
        std::vector<SocPmuSummaryRow> summaryRows;
        summaryRows.reserve(rows.summary.size());
        for (const auto &row : rows.summary)
        {
            SocPmuSummaryRow item;
            std::tie(item.taskType, item.streamId, item.taskId, item.hitRate, item.missRate) = row;
            summaryRows.emplace_back(item);
        }
        auto data = std::make_shared<std::vector<SocPmuSummaryRow>>(std::move(summaryRows));
        if (!inventory.Inject(std::move(data), context.GetDeviceId()))
        {
            // 发布失败只影响优化效果（读方回退读库），不影响落库结果。
            ERROR("Inject SocPmu summary rows failed, deviceId: %.", context.GetDeviceId());
        }
    }
    return ANALYSIS_OK;
}
}  // namespace Domain
}  // namespace Analysis
