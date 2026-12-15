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

#ifndef ANALYSIS_DOMAIN_SERVICES_PERSISTENCE_HOST_PMU_COUNTER_DB_DUMPER_H
#define ANALYSIS_DOMAIN_SERVICES_PERSISTENCE_HOST_PMU_COUNTER_DB_DUMPER_H

#include <cstdint>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include "analysis/csrc/domain/entities/viewer_data/system/include/pmu_counter_data.h"
#include "analysis/csrc/domain/services/persistence/host/base_dumper.h"

namespace Analysis
{
namespace Domain
{
// The host PMU counter intermediate store and its tables. The dumper writes them and
// HostPmuCounterProcessor reads them, so both sides share this single definition.
const std::string PMU_COUNTER_DB_NAME = "pmu_counter.db";
const std::string PMU_COUNTER_META_TABLE = "PmuCounterMeta";
const std::string PMU_COUNTER_DICT_TABLE = "PmuCounterDict";
const std::string PMU_COUNTER_SAMPLE_TABLE = "PmuCounterSample";

// One row per parsed data file: the file's own clock anchor and sampling interval.
using PmuCounterMetaDBData = std::vector<std::tuple<int64_t, int64_t, int64_t, uint64_t, uint64_t, uint64_t>>;
// The counter dictionary of one meta row: which events the file recorded and their unit/source.
using PmuCounterDictDBData = std::vector<std::tuple<int64_t, int64_t, std::string, int64_t, std::string>>;
// One row per counter reading; is_valid is 0 when the collector reported the value as unavailable.
using PmuCounterSampleDBData =
    std::vector<std::tuple<int64_t, int64_t, uint64_t, uint64_t, uint64_t, uint64_t, double, int64_t, int64_t>>;

class PmuCounterMetaDBDumper final : public BaseDumper<PmuCounterMetaDBDumper>
{
   public:
    explicit PmuCounterMetaDBDumper(const std::string &hostFilePath);
    PmuCounterMetaDBData GenerateData(const std::vector<std::shared_ptr<PmuCounterBundle>> &bundles);
};

class PmuCounterDictDBDumper final : public BaseDumper<PmuCounterDictDBDumper>
{
   public:
    explicit PmuCounterDictDBDumper(const std::string &hostFilePath);
    PmuCounterDictDBData GenerateData(const std::vector<std::shared_ptr<PmuCounterBundle>> &bundles);
};

class PmuCounterSampleDBDumper final : public BaseDumper<PmuCounterSampleDBDumper>
{
   public:
    explicit PmuCounterSampleDBDumper(const std::string &hostFilePath);
    // Unlike BaseDumper::DumpData, an empty sample set still creates the table: a file with counters but no
    // usable reading is a legal capture result, and the processor requires all three tables to exist.
    bool DumpData(const std::vector<std::shared_ptr<PmuCounterBundle>> &bundles);
    PmuCounterSampleDBData GenerateData(const std::vector<std::shared_ptr<PmuCounterBundle>> &bundles);
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_SERVICES_PERSISTENCE_HOST_PMU_COUNTER_DB_DUMPER_H
