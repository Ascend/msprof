/* -------------------------------------------------------------------------
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This file is part of the MindStudio project.
 *
 * MindStudio is licensed under Mulan PSL v2.
 * You can use this software according to the terms and conditions of the Mulan
 * PSL v2. You may obtain a copy of Mulan PSL v2 at:
 *
 *    http://license.coscl.org.cn/MulanPSL2
 *
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY
 * KIND, EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO
 * NON-INFRINGEMENT, MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE. See the
 * Mulan PSL v2 for more details.
 * -------------------------------------------------------------------------*/

#include <gtest/gtest.h>

#include <cstring>

#include "analysis/csrc/domain/entities/hal/include/hal_l2_cache.h"
#include "analysis/csrc/domain/entities/hal/include/hal_soc_pmu.h"
#include "analysis/csrc/domain/services/calculator/l2_cache/l2_cache_task_calculator.h"
#include "analysis/csrc/domain/services/parser/l2_cache/include/l2_cache_parser.h"
#include "analysis/csrc/domain/services/parser/l2_cache/include/soc_pmu_parser.h"
#include "analysis/csrc/domain/services/persistence/device/l2_cache_persistence.h"
#include "analysis/csrc/domain/services/persistence/device/soc_pmu_persistence.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/resource/chip_id.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "test/msprof_cpp/analysis_ut/domain/services/test/fake_generator.h"

namespace Analysis
{
namespace Domain
{
class SocPmuPipelineUTest : public testing::Test
{
   protected:
    const std::string root = "./soc_pmu_pipeline_utest";
    void SetUp() override
    {
        Infra::DataInventory::GetInstance().Reset();

        ASSERT_TRUE(Utils::File::CreateDir(root));
        ASSERT_TRUE(Utils::File::CreateDir(root + "/data"));
        ASSERT_TRUE(Utils::File::CreateDir(root + "/sqlite"));
    }
    void TearDown() override { EXPECT_TRUE(Utils::File::RemoveDir(root, 0)); }
    DeviceContext Context(uint32_t chip)
    {
        DeviceContext ctx;
        ctx.deviceContextInfo.deviceInfo.chipID = chip;
        ctx.deviceContextInfo.deviceFilePath = root;
        ctx.deviceContextInfo.sampleInfo.npuEventsStr = "OTHER:0xff; smmu: 0x8a, 0x8c, 0x8d, 0x2";
        ctx.deviceContextInfo.sampleInfo.l2CacheTaskProfilingEventsStr = "0x00,0x81,0x82,0x83,0x74,0x75";
        return ctx;
    }
    bool WriteMixedL2Record()
    {
        HalL2CacheRaw row{};
        row.taskType = 7;
        row.streamId = 11;
        row.taskId = 123;
        row.events[0] = 100;
        row.events[1] = 20;
        std::vector<uint8_t> bytes(sizeof(row));
        std::memcpy(bytes.data(), &row, sizeof(row));
        return WriteBin(bytes, root + "/data", "l2_cache.data.0.slice_0");
    }

    std::vector<uint8_t> Record(bool chip6, uint16_t type, uint32_t task)
    {
        std::vector<uint8_t> bytes(80, 0);
        const uint16_t fields[4] = {type, 7, 11, static_cast<uint16_t>(task)};
        if (chip6)
        {
            std::memcpy(bytes.data() + 6, fields, 6);
            std::memcpy(bytes.data() + 12, &task, 4);
        }
        else
        {
            const uint16_t oldFields[4] = {7, 11, static_cast<uint16_t>(task), type};
            std::memcpy(bytes.data() + 8, oldFields, 8);
        }
        const uint64_t counts[8] = {100, 50, 30, 20, 0, 0, 0, 0};
        std::memcpy(bytes.data() + 16, counts, 64);
        return bytes;
    }
};
TEST_F(SocPmuPipelineUTest, Chip6PreservesWideTaskIdAndDispatchesAllTypes)
{
    auto bytes = Record(true, 2, 0xf1234567);
    for (const auto type : {1, 4, 9})
    {
        const auto next = Record(true, type, 0xf1234567);
        bytes.insert(bytes.end(), next.begin(), next.end());
    }
    bytes.push_back(0xff);
    ASSERT_TRUE(WriteBin(bytes, root + "/data", "socpmu.data.0.slice_0"));
    auto ctx = Context(CHIP_V6_1_0);
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(WriteMixedL2Record());
    L2CacheParser l2Parser;
    ASSERT_EQ(ANALYSIS_OK, l2Parser.Run(ctx));
    SocPmuParser parser;
    ASSERT_EQ(ANALYSIS_OK, parser.Run(ctx));
    const auto parsed = inventory.GetPtr<std::vector<HalSocPmu>>();
    ASSERT_NE(nullptr, parsed);
    ASSERT_EQ(3U, parsed->size());
    EXPECT_EQ(0xf1234567U, parsed->front().taskId);
    SocPmuPersistence persistence;
    ASSERT_EQ(ANALYSIS_OK, persistence.Run(ctx));
    ASSERT_EQ(ANALYSIS_OK, persistence.Run(ctx));
    Infra::DBRunner db(root + "/sqlite/soc_pmu.db");
    std::vector<std::tuple<uint32_t, double, double>> summary;
    ASSERT_TRUE(db.QueryData("SELECT task_id, hit_rate, miss_rate FROM SocPmuSummary", summary));
    ASSERT_EQ(1U, summary.size());
    uint32_t taskId = 0;
    double hitRate = 0.0;
    double missRate = 0.0;
    std::tie(taskId, hitRate, missRate) = summary[0];
    EXPECT_EQ(0xf1234567U, taskId);
    EXPECT_DOUBLE_EQ(0.8, hitRate);
    EXPECT_DOUBLE_EQ(0.2, missRate);
    EXPECT_TRUE(db.CheckTableExists("PageFault"));
    L2CacheTaskCalculator haCalculator;
    L2CachePersistence haPersistence;
    ASSERT_EQ(ANALYSIS_OK, haCalculator.Run(ctx));
    ASSERT_EQ(ANALYSIS_OK, haPersistence.Run(ctx));
    ASSERT_EQ(ANALYSIS_OK, haPersistence.Run(ctx));
    Infra::DBRunner ha(root + "/sqlite/l2cache.db");
    EXPECT_TRUE(ha.CheckTableExists("L2CacheParse"));
    EXPECT_TRUE(ha.CheckTableExists("L2CacheSummary"));
    std::vector<std::tuple<uint32_t>> haIds;
    ASSERT_TRUE(ha.QueryData("SELECT task_id FROM L2CacheSummary", haIds));
    ASSERT_EQ(2U, haIds.size());
    EXPECT_EQ(std::make_tuple(123U), haIds[0]);
    EXPECT_EQ(std::make_tuple(0xf1234567U), haIds[1]);
}
TEST_F(SocPmuPipelineUTest, Chip4UsesLegacyLayoutAndInvalidEventsKeepRawData)
{
    auto bytes = Record(false, 2, 1234);
    ASSERT_TRUE(WriteBin(bytes, root + "/data", "socpmu.data.0.slice_0"));
    auto ctx = Context(CHIP_V4_1_0);
    ctx.deviceContextInfo.sampleInfo.npuEventsStr = "SMMU:0x8a";
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    SocPmuParser parser;
    ASSERT_EQ(ANALYSIS_OK, parser.Run(ctx));
    auto parsed = inventory.GetPtr<std::vector<HalSocPmu>>();
    ASSERT_NE(nullptr, parsed);
    ASSERT_EQ(1U, parsed->size());
    EXPECT_EQ(7U, parsed->front().taskType);
    EXPECT_EQ(11U, parsed->front().streamId);
    EXPECT_EQ(1234U, parsed->front().taskId);
    SocPmuPersistence persistence;
    ASSERT_EQ(ANALYSIS_OK, persistence.Run(ctx));
    Infra::DBRunner db(root + "/sqlite/soc_pmu.db");
    EXPECT_TRUE(db.CheckTableExists("SocPmu"));
    EXPECT_FALSE(db.CheckTableExists("SocPmuSummary"));
}
TEST_F(SocPmuPipelineUTest, Chip4IndependentL2CacheParsesCalculatesAndPersists)
{
    HalL2CacheRaw raw{};
    raw.taskType = 7;
    raw.streamId = 11;
    raw.taskId = 1234;
    raw.events[0] = 100;
    raw.events[2] = 50;
    raw.events[3] = 30;
    raw.events[4] = 20;
    std::vector<uint8_t> bytes(sizeof(raw));
    std::memcpy(bytes.data(), &raw, sizeof(raw));
    ASSERT_TRUE(WriteBin(bytes, root + "/data", "l2_cache.data.0.slice_0"));
    auto ctx = Context(CHIP_V4_1_0);
    ctx.deviceContextInfo.sampleInfo.l2CacheTaskProfilingEventsStr = "0xfb,0xfc,0x90,0x91,0x9c";
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    L2CacheParser parser;
    L2CacheTaskCalculator calculator;
    L2CachePersistence persistence;
    ASSERT_EQ(ANALYSIS_OK, parser.Run(ctx));
    ASSERT_EQ(ANALYSIS_OK, calculator.Run(ctx));
    ASSERT_EQ(ANALYSIS_OK, persistence.Run(ctx));
    ASSERT_EQ(ANALYSIS_OK, persistence.Run(ctx));
    Infra::DBRunner runner(root + "/sqlite/l2cache.db");
    std::vector<std::tuple<uint32_t, double, double>> rows;
    ASSERT_TRUE(runner.QueryData("SELECT task_id, hit_rate, victim_rate FROM L2CacheSummary", rows));
    ASSERT_EQ(1U, rows.size());
    uint32_t taskId = 0;
    double hitRate = 0.0;
    double victimRate = 0.0;
    std::tie(taskId, hitRate, victimRate) = rows[0];
    EXPECT_EQ(1234U, taskId);
    EXPECT_DOUBLE_EQ(0.8, hitRate);
    EXPECT_DOUBLE_EQ(0.2, victimRate);
}
TEST_F(SocPmuPipelineUTest, EmptyInventoryDoesNotCreateDatabase)
{
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    SocPmuPersistence persistence;
    EXPECT_EQ(ANALYSIS_OK, persistence.Run(Context(CHIP_V4_1_0)));
    EXPECT_FALSE(Utils::File::Exist(root + "/sqlite/soc_pmu.db"));
}

TEST_F(SocPmuPipelineUTest, MalformedSmmuConfigKeepsRawRowsButSkipsSummary)
{
    auto bytes = Record(true, 2, 0xf1234567);
    ASSERT_TRUE(WriteBin(bytes, root + "/data", "socpmu.data.0.slice_0"));
    auto ctx = Context(CHIP_V6_1_0);
    // 缺少冒号的配置项被跳过，等价于没有配置 SMMU 事件
    ctx.deviceContextInfo.sampleInfo.npuEventsStr = "SMMU";
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    SocPmuParser parser;
    ASSERT_EQ(ANALYSIS_OK, parser.Run(ctx));
    SocPmuPersistence persistence;
    ASSERT_EQ(ANALYSIS_OK, persistence.Run(ctx));
    Infra::DBRunner db(root + "/sqlite/soc_pmu.db");
    EXPECT_TRUE(db.CheckTableExists("SocPmu"));
    EXPECT_FALSE(db.CheckTableExists("SocPmuSummary"));
}

TEST_F(SocPmuPipelineUTest, UnknownSmmuEventKeepsRawRowsButSkipsSummary)
{
    auto bytes = Record(true, 2, 0xf1234567);
    ASSERT_TRUE(WriteBin(bytes, root + "/data", "socpmu.data.0.slice_0"));
    auto ctx = Context(CHIP_V6_1_0);
    // 事件不在允许列表内，整段 SMMU 配置作废，但原始行仍要落库
    ctx.deviceContextInfo.sampleInfo.npuEventsStr = "SMMU:0xff";
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    SocPmuParser parser;
    ASSERT_EQ(ANALYSIS_OK, parser.Run(ctx));
    SocPmuPersistence persistence;
    ASSERT_EQ(ANALYSIS_OK, persistence.Run(ctx));
    Infra::DBRunner db(root + "/sqlite/soc_pmu.db");
    EXPECT_TRUE(db.CheckTableExists("SocPmu"));
    EXPECT_FALSE(db.CheckTableExists("SocPmuSummary"));
}

TEST_F(SocPmuPipelineUTest, TooManySmmuEventsKeepRawRowsButSkipsSummary)
{
    auto bytes = Record(true, 2, 0xf1234567);
    ASSERT_TRUE(WriteBin(bytes, root + "/data", "socpmu.data.0.slice_0"));
    auto ctx = Context(CHIP_V6_1_0);
    // 超过 SOC_PMU_EVENT_SLOT_COUNT(8) 个事件时配置作废
    ctx.deviceContextInfo.sampleInfo.npuEventsStr = "SMMU:0x8a,0x8c,0x8d,0x2,0x2,0x2,0x2,0x2,0x2";
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    SocPmuParser parser;
    ASSERT_EQ(ANALYSIS_OK, parser.Run(ctx));
    SocPmuPersistence persistence;
    ASSERT_EQ(ANALYSIS_OK, persistence.Run(ctx));
    Infra::DBRunner db(root + "/sqlite/soc_pmu.db");
    EXPECT_TRUE(db.CheckTableExists("SocPmu"));
    EXPECT_FALSE(db.CheckTableExists("SocPmuSummary"));
}
}  // namespace Domain
}  // namespace Analysis
