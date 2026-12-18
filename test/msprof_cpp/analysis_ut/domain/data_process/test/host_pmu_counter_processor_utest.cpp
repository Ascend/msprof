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

#include <cmath>
#include <limits>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/data_process/system/host_pmu_counter_processor.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/pmu_counter_data.h"
#include "analysis/csrc/domain/services/persistence/host/pmu_counter_db_dumper.h"
#include "analysis/csrc/infrastructure/db/include/database.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"

namespace Analysis
{
namespace Domain
{
namespace
{
const std::string TEST_ROOT = "./host_pmu_counter_processor_utest";
const std::string HOST_DIR = TEST_ROOT + "/host";
const std::string SQLITE_DIR = HOST_DIR + "/sqlite";

using MetaRow = std::tuple<int64_t, int64_t, int64_t, uint64_t, uint64_t, uint64_t>;
using DictRow = std::tuple<int64_t, int64_t, std::string, int64_t, std::string>;
using SampleRow = std::tuple<int64_t, int64_t, uint64_t, uint64_t, uint64_t, uint64_t, double, int64_t, int64_t>;
}  // namespace

class HostPmuCounterProcessorUTest : public testing::Test
{
   protected:
    void SetUp() override
    {
        Infra::DataInventory::GetInstance().Reset();

        if (Utils::File::Exist(TEST_ROOT))
        {
            ASSERT_TRUE(Utils::File::RemoveDir(TEST_ROOT, 0));
        }
        ASSERT_TRUE(Utils::File::CreateDir(TEST_ROOT));
    }

    void TearDown() override
    {
        GlobalMockObject::verify();
        EXPECT_TRUE(Utils::File::RemoveDir(TEST_ROOT, 0));
    }

    static std::vector<PmuCounterDef> MakeCounters()
    {
        // PmuCounterDef has default member initializers, so it is not an aggregate under C++11: fill the
        // fields explicitly instead of using a braced initializer list.
        PmuCounterDef cycles;
        cycles.name = "cycles";
        cycles.source = PmuCounterSource::SYSFS;
        cycles.unit = "count";
        PmuCounterDef instructions;
        instructions.name = "instructions";
        instructions.source = PmuCounterSource::GENERIC;
        instructions.unit = "count";
        return {cycles, instructions};
    }

    static PmuCounterSample MakeSample(uint64_t timestamp, double cycles, double instructions)
    {
        PmuCounterSample sample;
        sample.timestampNs = timestamp;
        sample.values = {cycles, instructions};
        return sample;
    }

    // The processor reads the intermediate store written by the host parsing stage, so these cases seed
    // pmu_counter.db instead of the raw host_pmu_*.data files.
    static void WritePmuDb(const std::vector<PmuCounterBundle> &bundles)
    {
        ASSERT_TRUE(Utils::File::CreateDir(HOST_DIR));
        ASSERT_TRUE(Utils::File::CreateDir(SQLITE_DIR));
        Infra::PmuCounterDB schema;
        Infra::DBRunner runner(Utils::File::PathJoin({SQLITE_DIR, schema.GetDBName()}));
        ASSERT_TRUE(runner.CreateTable(PMU_COUNTER_META_TABLE, schema.GetTableCols(PMU_COUNTER_META_TABLE)));
        ASSERT_TRUE(runner.CreateTable(PMU_COUNTER_DICT_TABLE, schema.GetTableCols(PMU_COUNTER_DICT_TABLE)));
        ASSERT_TRUE(runner.CreateTable(PMU_COUNTER_SAMPLE_TABLE, schema.GetTableCols(PMU_COUNTER_SAMPLE_TABLE)));

        std::vector<MetaRow> metaRows;
        std::vector<DictRow> dictRows;
        std::vector<SampleRow> sampleRows;
        for (size_t index = 0; index < bundles.size(); ++index)
        {
            const PmuCounterBundle &bundle = bundles[index];
            metaRows.emplace_back(static_cast<int64_t>(index), static_cast<int64_t>(bundle.pid),
                                  static_cast<int64_t>(bundle.cpu), bundle.intervalNs, bundle.anchorMonoNs,
                                  bundle.anchorEpochNs);
            for (size_t counter = 0; counter < bundle.counters.size(); ++counter)
            {
                const PmuCounterDef &def = bundle.counters[counter];
                dictRows.emplace_back(static_cast<int64_t>(index), static_cast<int64_t>(counter), def.name,
                                      static_cast<int64_t>(def.source), def.unit);
            }
            for (const PmuCounterSample &sample : bundle.samples)
            {
                for (size_t counter = 0; counter < bundle.counters.size(); ++counter)
                {
                    const bool present = counter < sample.values.size();
                    const double value = present ? sample.values[counter] : 0.0;
                    const bool valid = present && std::isfinite(value);
                    const bool hasRaw = counter < sample.rawValues.size();
                    sampleRows.emplace_back(static_cast<int64_t>(index), static_cast<int64_t>(counter),
                                            sample.timestampNs, hasRaw ? sample.rawValues[counter] : 0, 0, 0,
                                            valid ? value : 0.0, valid ? 1 : 0, hasRaw ? 1 : 0);
                }
            }
        }
        ASSERT_TRUE(runner.InsertData(PMU_COUNTER_META_TABLE, metaRows));
        ASSERT_TRUE(runner.InsertData(PMU_COUNTER_DICT_TABLE, dictRows));
        if (!sampleRows.empty())
        {
            ASSERT_TRUE(runner.InsertData(PMU_COUNTER_SAMPLE_TABLE, sampleRows));
        }
    }

    static PmuCounterBundle MakeBundle(uint64_t anchorMonoNs, uint64_t anchorEpochNs)
    {
        PmuCounterBundle bundle;
        bundle.pid = 123;
        bundle.cpu = 0;
        bundle.intervalNs = 100000000;
        bundle.anchorMonoNs = anchorMonoNs;
        bundle.anchorEpochNs = anchorEpochNs;
        bundle.counters = MakeCounters();
        return bundle;
    }

    static bool RunProcessor()
    {
        HostPmuCounterProcessor processor(TEST_ROOT);
        return processor.Run(Application::PROCESSOR_NAME_HOST_PMU_COUNTER);
    }
};

TEST_F(HostPmuCounterProcessorUTest, SkipsWhenNoPmuDirectory)
{
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    // No intermediate database: PMU collection was not enabled, which is normal rather than an error.
    EXPECT_TRUE(RunProcessor());
    EXPECT_EQ(nullptr, inventory.GetPtr<std::vector<PmuCounterBundle>>(Analysis::Common::HOST_ID));
}

TEST_F(HostPmuCounterProcessorUTest, SkipsFileWithoutClockAnchor)
{
    PmuCounterBundle bundle = MakeBundle(0, 0);
    bundle.samples.emplace_back(MakeSample(1500, 100.0, 200.0));
    WritePmuDb({bundle});

    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    EXPECT_TRUE(RunProcessor());
    EXPECT_EQ(nullptr, inventory.GetPtr<std::vector<PmuCounterBundle>>(Analysis::Common::HOST_ID));
}

TEST_F(HostPmuCounterProcessorUTest, ConvertsSampleTimesToEpochWithAnchor)
{
    PmuCounterBundle bundle = MakeBundle(1000, 2000);
    bundle.samples.emplace_back(MakeSample(1500, 100.0, 200.0));
    bundle.samples.emplace_back(MakeSample(1600, 110.0, 210.0));
    WritePmuDb({bundle});

    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(RunProcessor());
    auto data = inventory.GetPtr<std::vector<PmuCounterBundle>>(Analysis::Common::HOST_ID);
    ASSERT_NE(nullptr, data);
    ASSERT_EQ(1U, data->size());
    EXPECT_EQ(123, data->front().pid);
    ASSERT_EQ(2U, data->front().counters.size());
    EXPECT_EQ("cycles", data->front().counters[0].name);
    EXPECT_EQ(PmuCounterSource::SYSFS, data->front().counters[0].source);
    ASSERT_EQ(2U, data->front().samples.size());
    // epoch = anchorEpochNs + (rawNs - anchorMonoNs)
    EXPECT_EQ(2500U, data->front().samples[0].timestampNs);
    EXPECT_EQ(2600U, data->front().samples[1].timestampNs);
    EXPECT_DOUBLE_EQ(100.0, data->front().samples[0].values[0]);
    EXPECT_DOUBLE_EQ(210.0, data->front().samples[1].values[1]);
}

TEST_F(HostPmuCounterProcessorUTest, DropsRowOlderThanAnchorWhenUnderflow)
{
    // The row is older than the anchor by more than the epoch, so the conversion cannot underflow back.
    PmuCounterBundle bundle = MakeBundle(1000, 100);
    bundle.samples.emplace_back(MakeSample(500, 100.0, 200.0));
    WritePmuDb({bundle});

    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(RunProcessor());
    auto data = inventory.GetPtr<std::vector<PmuCounterBundle>>(Analysis::Common::HOST_ID);
    ASSERT_NE(nullptr, data);
    ASSERT_EQ(1U, data->size());
    // Keeping the bundle with its counters distinguishes "collected but no usable sample" from "not collected".
    EXPECT_TRUE(data->front().samples.empty());
    EXPECT_EQ(2U, data->front().counters.size());
}

TEST_F(HostPmuCounterProcessorUTest, DropsRowWhenAnchorOffsetOverflows)
{
    PmuCounterBundle bundle = MakeBundle(1, std::numeric_limits<uint64_t>::max());
    bundle.samples.emplace_back(MakeSample(std::numeric_limits<uint64_t>::max(), 100.0, 200.0));
    WritePmuDb({bundle});

    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(RunProcessor());
    auto data = inventory.GetPtr<std::vector<PmuCounterBundle>>(Analysis::Common::HOST_ID);
    ASSERT_NE(nullptr, data);
    ASSERT_EQ(1U, data->size());
    EXPECT_TRUE(data->front().samples.empty());
}

TEST_F(HostPmuCounterProcessorUTest, KeepsRowsThatStayInsideAnchorRange)
{
    // anchor(1000/100): the row at 500 is older by 500 > 100 and is dropped; the other rows convert normally.
    PmuCounterBundle bundle = MakeBundle(1000, 100);
    bundle.samples.emplace_back(MakeSample(500, 100.0, 200.0));
    bundle.samples.emplace_back(MakeSample(1050, 110.0, 210.0));
    bundle.samples.emplace_back(MakeSample(1100, 120.0, 220.0));
    WritePmuDb({bundle});

    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(RunProcessor());
    auto data = inventory.GetPtr<std::vector<PmuCounterBundle>>(Analysis::Common::HOST_ID);
    ASSERT_NE(nullptr, data);
    ASSERT_EQ(1U, data->size());
    ASSERT_EQ(2U, data->front().samples.size());
    EXPECT_EQ(150U, data->front().samples[0].timestampNs);
    EXPECT_EQ(200U, data->front().samples[1].timestampNs);
}

TEST_F(HostPmuCounterProcessorUTest, KeepsParsableBundleWhenSiblingFileFails)
{
    PmuCounterBundle good = MakeBundle(1000, 2000);
    good.samples.emplace_back(MakeSample(1500, 100.0, 200.0));
    PmuCounterBundle noAnchor = MakeBundle(0, 0);
    noAnchor.pid = 456;
    noAnchor.samples.emplace_back(MakeSample(1500, 100.0, 200.0));
    WritePmuDb({good, noAnchor});

    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(RunProcessor());
    auto data = inventory.GetPtr<std::vector<PmuCounterBundle>>(Analysis::Common::HOST_ID);
    ASSERT_NE(nullptr, data);
    ASSERT_EQ(1U, data->size());
    EXPECT_EQ(123, data->front().pid);
}

TEST_F(HostPmuCounterProcessorUTest, ReturnsFalseWhenSaveToInventoryFails)
{
    PmuCounterBundle bundle = MakeBundle(1000, 2000);
    bundle.samples.emplace_back(MakeSample(1500, 100.0, 200.0));
    WritePmuDb({bundle});

    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<PmuCounterBundle>).stubs().will(returnValue(false));
    EXPECT_FALSE(RunProcessor());
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<PmuCounterBundle>).reset();
}
TEST_F(HostPmuCounterProcessorUTest, ReadsEachBundleIndependently)
{
    PmuCounterBundle first = MakeBundle(1000, 2000);
    first.samples.emplace_back(MakeSample(1500, 100.0, 200.0));
    first.samples.emplace_back(MakeSample(1600, 110.0, 210.0));
    PmuCounterBundle second = MakeBundle(1000, 2000);
    second.pid = 456;
    second.cpu = 1;
    second.samples.emplace_back(MakeSample(1500, 300.0, 400.0));
    second.samples.emplace_back(MakeSample(1700, 310.0, 410.0));
    WritePmuDb({first, second});

    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(RunProcessor());
    auto data = inventory.GetPtr<std::vector<PmuCounterBundle>>(Analysis::Common::HOST_ID);
    ASSERT_NE(nullptr, data);
    ASSERT_EQ(2U, data->size());
    EXPECT_EQ(2U, data->at(0).samples.size());
    EXPECT_EQ(2500U, data->at(0).samples[0].timestampNs);
    EXPECT_DOUBLE_EQ(100.0, data->at(0).samples[0].values[0]);
    EXPECT_EQ(2U, data->at(1).samples.size());
    EXPECT_EQ(2700U, data->at(1).samples[1].timestampNs);
    EXPECT_DOUBLE_EQ(310.0, data->at(1).samples[1].values[0]);
}
}  // namespace Domain
}  // namespace Analysis
