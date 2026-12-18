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
#include "analysis/csrc/domain/data_process/system/host_pmu_counter_processor.h"

#include <cmath>
#include <map>
#include <memory>
#include <utility>
#include <vector>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/pmu_counter_data.h"
#include "analysis/csrc/domain/services/persistence/host/pmu_counter_db_dumper.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/utils/common_constant.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Infra;

namespace
{

using MetaRow = std::tuple<int64_t, int64_t, int64_t, uint64_t, uint64_t, uint64_t>;
using DictRow = std::tuple<int64_t, int64_t, std::string, int64_t, std::string>;
using SampleRow = std::tuple<int64_t, uint64_t, uint64_t, uint64_t, uint64_t, double, int64_t, int64_t>;

// Converts a CLOCK_MONOTONIC row timestamp to epoch ns. The ftrace anchor cannot be reused: it is
// CLOCK_MONOTONIC_RAW, and the offset between the two clocks exceeds one sampling interval.
bool ToEpochNs(const PmuCounterBundle &bundle, uint64_t rawNs, uint64_t &epochNs)
{
    if (bundle.anchorMonoNs == 0 || bundle.anchorEpochNs == 0)
    {
        return false;
    }
    if (rawNs >= bundle.anchorMonoNs)
    {
        return Utils::AddWithoutOverflow(bundle.anchorEpochNs, rawNs - bundle.anchorMonoNs, epochNs);
    }
    // A row older than the anchor would need subtraction; guard against underflow and reject it.
    const uint64_t delta = bundle.anchorMonoNs - rawNs;
    if (delta > bundle.anchorEpochNs)
    {
        return false;
    }
    epochNs = bundle.anchorEpochNs - delta;
    return true;
}

bool ReadMeta(DBRunner &runner, std::map<int64_t, PmuCounterBundle> &bundles)
{
    std::vector<MetaRow> rows;
    if (!runner.QueryData("SELECT id, pid, cpu, interval_ns, anchor_mono_ns, anchor_epoch_ns "
                          "FROM " +
                              PMU_COUNTER_META_TABLE + " ORDER BY id",
                          rows))
    {
        ERROR("Read % failed.", PMU_COUNTER_META_TABLE);
        return false;
    }
    for (const auto &row : rows)
    {
        PmuCounterBundle bundle;
        int64_t id = 0;
        int64_t pid = -1;
        int64_t cpu = -1;
        std::tie(id, pid, cpu, bundle.intervalNs, bundle.anchorMonoNs, bundle.anchorEpochNs) = row;
        bundle.pid = static_cast<int32_t>(pid);
        bundle.cpu = static_cast<int32_t>(cpu);
        bundles[id] = std::move(bundle);
    }
    return true;
}

bool ReadDict(DBRunner &runner, std::map<int64_t, PmuCounterBundle> &bundles)
{
    std::vector<DictRow> rows;
    if (!runner.QueryData("SELECT meta_id, counter_index, name, source, unit FROM " + PMU_COUNTER_DICT_TABLE +
                              " ORDER BY meta_id, counter_index",
                          rows))
    {
        ERROR("Read % failed.", PMU_COUNTER_DICT_TABLE);
        return false;
    }
    for (const auto &row : rows)
    {
        int64_t metaId = 0;
        int64_t counterIndex = 0;
        std::string name;
        int64_t source = 0;
        std::string unit;
        std::tie(metaId, counterIndex, name, source, unit) = row;
        const auto entry = bundles.find(metaId);
        if (entry == bundles.end() || counterIndex < 0)
        {
            ERROR("Read % failed: dangling meta_id %.", PMU_COUNTER_DICT_TABLE, metaId);
            return false;
        }
        auto &counters = entry->second.counters;
        counters.resize(static_cast<size_t>(counterIndex) + 1);
        PmuCounterDef &def = counters[static_cast<size_t>(counterIndex)];
        def.name = std::move(name);
        def.source = static_cast<PmuCounterSource>(source);
        def.unit = std::move(unit);
    }
    return true;
}

bool ReadSamples(DBRunner &runner, std::map<int64_t, PmuCounterBundle> &bundles)
{
    for (auto &entry : bundles)
    {
        const int64_t metaId = entry.first;
        std::vector<SampleRow> rows;
        if (!runner.QueryData("SELECT counter_index, timestamp_ns, raw_value, time_enabled, time_running, "
                              "value, is_valid, has_raw FROM " +
                                  PMU_COUNTER_SAMPLE_TABLE + " WHERE meta_id = " + std::to_string(metaId) +
                                  " ORDER BY timestamp_ns, counter_index",
                              rows))
        {
            ERROR("Read % failed for meta_id %.", PMU_COUNTER_SAMPLE_TABLE, metaId);
            return false;
        }
        PmuCounterBundle &bundle = entry.second;
        bool hasCurrent = false;
        uint64_t currentTs = 0;
        for (const auto &row : rows)
        {
            int64_t counterIndex = 0;
            uint64_t timestampNs = 0;
            uint64_t rawValue = 0;
            uint64_t timeEnabled = 0;
            uint64_t timeRunning = 0;
            double value = 0.0;
            int64_t isValid = 0;
            int64_t hasRaw = 0;
            std::tie(counterIndex, timestampNs, rawValue, timeEnabled, timeRunning, value, isValid, hasRaw) = row;
            if (counterIndex < 0)
            {
                ERROR("Read % failed: bad counter_index %. in meta_id %.", PMU_COUNTER_SAMPLE_TABLE, counterIndex,
                      metaId);
                return false;
            }
            if (!hasCurrent || timestampNs != currentTs)
            {
                currentTs = timestampNs;
                hasCurrent = true;
                bundle.samples.emplace_back();
                bundle.samples.back().timestampNs = timestampNs;
            }
            PmuCounterSample &sample = bundle.samples.back();
            const size_t index = static_cast<size_t>(counterIndex);
            if (sample.values.size() < index + 1)
            {
                sample.values.resize(index + 1, std::nan(""));
            }
            // A reading the collector marked unavailable stays NaN, which is what the saver expects.
            sample.values[index] = isValid == 0 ? std::nan("") : value;
            if (hasRaw != 0)
            {
                if (sample.rawValues.size() < index + 1)
                {
                    sample.rawValues.resize(index + 1, 0);
                    sample.timeEnabled.resize(index + 1, 0);
                    sample.timeRunning.resize(index + 1, 0);
                }
                sample.rawValues[index] = rawValue;
                sample.timeEnabled[index] = timeEnabled;
                sample.timeRunning[index] = timeRunning;
            }
        }
    }
    return true;
}

}  // namespace

HostPmuCounterProcessor::HostPmuCounterProcessor(const std::string &profPath) : DataProcessor(profPath) {}

bool HostPmuCounterProcessor::Process()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    // The parsing stage already consumed <prof>/host/data/pmu and stored the result; read it back instead of
    // re-parsing, so a reused host intermediate stays cheap.
    const std::string dbPath = Utils::File::PathJoin({profPath_, Common::HOST, Common::SQLITE, PMU_COUNTER_DB_NAME});
    if (!Utils::File::Exist(dbPath))
    {
        // Normal for a run that did not enable PMU collection; not an error.
        INFO("No host PMU counter database under %, skip.", dbPath);
        return true;
    }
    DBRunner runner(dbPath);
    std::map<int64_t, PmuCounterBundle> readBundles;
    if (!runner.CheckTableExists(PMU_COUNTER_META_TABLE) || !runner.CheckTableExists(PMU_COUNTER_DICT_TABLE) ||
        !runner.CheckTableExists(PMU_COUNTER_SAMPLE_TABLE))
    {
        ERROR("Host PMU counter database lacks its tables, path is %.", dbPath);
        return false;
    }
    if (!ReadMeta(runner, readBundles) || !ReadDict(runner, readBundles) || !ReadSamples(runner, readBundles))
    {
        ERROR("Read host PMU counter database failed, path is %.", dbPath);
        return false;
    }
    if (readBundles.empty())
    {
        INFO("Empty host PMU counter database, skip.");
        return true;
    }

    std::vector<PmuCounterBundle> bundles;
    bundles.reserve(readBundles.size());
    for (auto &entry : readBundles)
    {
        PmuCounterBundle &bundle = entry.second;
        if (bundle.anchorMonoNs == 0 || bundle.anchorEpochNs == 0)
        {
            WARN("Host PMU counter for pid % cpu % has no clock anchor, skipping its samples.", bundle.pid, bundle.cpu);
            continue;
        }
        std::vector<PmuCounterSample> converted;
        converted.reserve(bundle.samples.size());
        size_t dropped = 0;
        for (auto &sample : bundle.samples)
        {
            const uint64_t rawNs = sample.timestampNs;
            uint64_t epochNs = 0;
            if (!ToEpochNs(bundle, rawNs, epochNs))
            {
                // Older than the anchor: cannot be placed on the timeline, drop just this row.
                ++dropped;
                continue;
            }
            sample.timestampNs = epochNs;
            converted.push_back(std::move(sample));
        }
        bundle.samples = std::move(converted);
        if (dropped > 0)
        {
            WARN("Host PMU counter for pid % cpu % dropped % row(s) older than the clock anchor.", bundle.pid,
                 bundle.cpu, dropped);
        }
        if (bundle.samples.empty())
        {
            // Keep the bundle: a counter with no samples still records that the CPU was collected,
            // which is different from "never requested".
            WARN("Host PMU counter for pid % cpu % has no usable sample; its counters are kept without samples.",
                 bundle.pid, bundle.cpu);
        }
        bundles.emplace_back(std::move(bundle));
    }

    if (bundles.empty())
    {
        WARN("Host PMU counter database under % has no usable bundle, skip.", dbPath);
        return true;
    }
    if (!SaveToDataInventory(std::move(bundles), PROCESSOR_NAME_HOST_PMU_COUNTER, Analysis::Common::HOST_ID))
    {
        ERROR("Save host PMU counter data to inventory failed.");
        return false;
    }
    return true;
}
}  // namespace Domain
}  // namespace Analysis
