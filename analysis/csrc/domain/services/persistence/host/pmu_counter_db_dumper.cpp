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

#include "analysis/csrc/domain/services/persistence/host/pmu_counter_db_dumper.h"

#include <cmath>

#include "analysis/csrc/infrastructure/db/include/database.h"
#include "analysis/csrc/infrastructure/dfx/log.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
namespace
{
const char *const PMU_COUNTER_SAMPLE_INDEX = "PmuCounterSampleTsIndex";
}
PmuCounterMetaDBDumper::PmuCounterMetaDBDumper(const std::string &hostFilePath)
    : BaseDumper<PmuCounterMetaDBDumper>(hostFilePath, PMU_COUNTER_META_TABLE)
{
    MAKE_SHARED0_NO_OPERATION(database_, Infra::PmuCounterDB);
}

PmuCounterMetaDBData PmuCounterMetaDBDumper::GenerateData(const std::vector<std::shared_ptr<PmuCounterBundle>> &bundles)
{
    PmuCounterMetaDBData data;
    if (!Utils::Reserve(data, bundles.size()))
    {
        ERROR("PmuCounterMetaDBDumper: Reserve data failed.");
        return {};
    }
    for (size_t index = 0; index < bundles.size(); ++index)
    {
        if (bundles[index] == nullptr)
        {
            ERROR("PmuCounterMetaDBDumper: The bundle is null.");
            return {};
        }
        const PmuCounterBundle &bundle = *bundles[index];
        data.emplace_back(static_cast<int64_t>(index), static_cast<int64_t>(bundle.pid),
                          static_cast<int64_t>(bundle.cpu), bundle.intervalNs, bundle.anchorMonoNs,
                          bundle.anchorEpochNs);
    }
    return data;
}

PmuCounterDictDBDumper::PmuCounterDictDBDumper(const std::string &hostFilePath)
    : BaseDumper<PmuCounterDictDBDumper>(hostFilePath, PMU_COUNTER_DICT_TABLE)
{
    MAKE_SHARED0_NO_OPERATION(database_, Infra::PmuCounterDB);
}

PmuCounterDictDBData PmuCounterDictDBDumper::GenerateData(const std::vector<std::shared_ptr<PmuCounterBundle>> &bundles)
{
    PmuCounterDictDBData data;
    for (size_t index = 0; index < bundles.size(); ++index)
    {
        if (bundles[index] == nullptr)
        {
            ERROR("PmuCounterDictDBDumper: The bundle is null.");
            return {};
        }
        const PmuCounterBundle &bundle = *bundles[index];
        for (size_t counter = 0; counter < bundle.counters.size(); ++counter)
        {
            const PmuCounterDef &def = bundle.counters[counter];
            data.emplace_back(static_cast<int64_t>(index), static_cast<int64_t>(counter), def.name,
                              static_cast<int64_t>(def.source), def.unit);
        }
    }
    return data;
}

PmuCounterSampleDBDumper::PmuCounterSampleDBDumper(const std::string &hostFilePath)
    : BaseDumper<PmuCounterSampleDBDumper>(hostFilePath, PMU_COUNTER_SAMPLE_TABLE)
{
    MAKE_SHARED0_NO_OPERATION(database_, Infra::PmuCounterDB);
}

bool PmuCounterSampleDBDumper::DumpData(const std::vector<std::shared_ptr<PmuCounterBundle>> &bundles)
{
    if (bundles.empty())
    {
        return true;
    }
    MAKE_SHARED_RETURN_VALUE(dbRunner_, DBRunner, false, Utils::File::PathJoin({dbPath_, database_->GetDBName()}));
    if (!dbRunner_->CreateTable(tableName_, database_->GetTableCols(tableName_)))
    {
        ERROR("Create table: % failed", tableName_);
        return false;
    }
    const auto createIndex = [this]()
    {
        if (!dbRunner_->CreateIndex(tableName_, PMU_COUNTER_SAMPLE_INDEX, {"meta_id", "timestamp_ns", "counter_index"}))
        {
            WARN("Create index % for % failed, continue without it.", PMU_COUNTER_SAMPLE_INDEX, tableName_);
        }
    };
    const PmuCounterSampleDBData data = GenerateData(bundles);
    if (data.empty())
    {
        // Counters without any usable reading: keep the table so the processor sees "no samples", not
        // "table missing", which is how the final DB treats the same capture result.
        WARN("No host PMU counter sample, the % table is left empty.", tableName_);
        createIndex();
        return true;
    }
    if (!dbRunner_->InsertData(tableName_, data))
    {
        ERROR("Dump table: % failed", tableName_);
        return false;
    }
    createIndex();
    INFO("Dump % data success", tableName_);
    return true;
}

PmuCounterSampleDBData PmuCounterSampleDBDumper::GenerateData(
    const std::vector<std::shared_ptr<PmuCounterBundle>> &bundles)
{
    PmuCounterSampleDBData data;
    for (size_t index = 0; index < bundles.size(); ++index)
    {
        if (bundles[index] == nullptr)
        {
            ERROR("PmuCounterSampleDBDumper: The bundle is null.");
            return {};
        }
        const PmuCounterBundle &bundle = *bundles[index];
        for (const PmuCounterSample &sample : bundle.samples)
        {
            for (size_t counter = 0; counter < bundle.counters.size(); ++counter)
            {
                // A counter missing from this row is unknown, exactly like a nan reading: is_valid stays 0
                // and the reader restores nan instead of trusting a zero.
                const bool present = counter < sample.values.size();
                const double value = present ? sample.values[counter] : 0.0;
                const bool valid = present && std::isfinite(value);
                const bool hasRaw = counter < sample.rawValues.size();
                const uint64_t rawValue = hasRaw ? sample.rawValues[counter] : 0;
                const uint64_t timeEnabled =
                    hasRaw && counter < sample.timeEnabled.size() ? sample.timeEnabled[counter] : 0;
                const uint64_t timeRunning =
                    hasRaw && counter < sample.timeRunning.size() ? sample.timeRunning[counter] : 0;
                data.emplace_back(static_cast<int64_t>(index), static_cast<int64_t>(counter), sample.timestampNs,
                                  rawValue, timeEnabled, timeRunning, valid ? value : 0.0, valid ? 1 : 0,
                                  hasRaw ? 1 : 0);
            }
        }
    }
    return data;
}
}  // namespace Domain
}  // namespace Analysis
