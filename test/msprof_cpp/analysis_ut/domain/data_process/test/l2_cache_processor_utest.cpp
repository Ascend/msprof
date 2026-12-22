/* -------------------------------------------------------------------------
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This file is part of the MindStudio project.
 *
 * MindStudio is licensed under Mulan PSL v2.
 * You can use this software according to the terms and conditions of the Mulan PSL v2.
 * You may obtain a copy of Mulan PSL v2 at:
 *
 *    http://license.coscl.org.cn/MulanPSL2
 *
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
 * EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
 * MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
 * See the Mulan PSL v2 for more details.
 * -------------------------------------------------------------------------*/

#include <gtest/gtest.h>

#include <string>
#include <tuple>
#include <vector>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/data_process/system/l2_cache_processor.h"
#include "analysis/csrc/domain/services/calculator/l2_cache/l2_cache_task_calculator.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/db/include/database.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "mockcpp/mockcpp.hpp"

namespace Analysis
{
namespace Domain
{
class L2CacheProcessorUTest : public testing::Test
{
   protected:
    const std::string root = "./l2_cache_processor_utest";

    void SetUp() override
    {
        Infra::DataInventory::GetInstance().Reset();

        ASSERT_TRUE(Utils::File::CreateDir(root));
        ASSERT_TRUE(Utils::File::CreateDir(root + "/device_0"));
        ASSERT_TRUE(Utils::File::CreateDir(root + "/device_0/sqlite"));
        Infra::DBRunner db(root + "/device_0/sqlite/l2cache.db");
        const Infra::TableColumns columns{{"stream_id", Infra::SQL_NUMERIC_TYPE},
                                          {"task_id", Infra::SQL_NUMERIC_TYPE},
                                          {"hit_rate", Infra::SQL_REAL_TYPE},
                                          {"victim_rate", Infra::SQL_REAL_TYPE}};
        ASSERT_TRUE(db.CreateTable("L2CacheSummary", columns));
        const std::vector<std::tuple<uint32_t, uint32_t, double, double>> rows{{1, 2, 0.8, 0.2}, {3, 4, 0.0, 0.0}};
        ASSERT_TRUE(db.InsertData("L2CacheSummary", rows));
    }

    void TearDown() override
    {
        GlobalMockObject::verify();
        EXPECT_TRUE(Utils::File::RemoveDir(root, 0));
    }

    void ExpectHitRate(Environment::Chip chip, const std::string &hitRate, const std::string &zeroHitRate)
    {
        MOCKER_CPP(&Environment::Context::GetPlatformVersion).stubs().will(returnValue(static_cast<uint16_t>(chip)));
        L2CacheProcessor processor(root);
        Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
        inventory.Reset();
        ASSERT_TRUE(processor.Run(Application::PROCESSOR_NAME_L2_CACHE));
        const auto data = inventory.GetPtr<std::vector<L2CacheSummaryData>>();
        ASSERT_NE(nullptr, data);
        ASSERT_EQ(1U, data->size());
        ASSERT_EQ(2U, data->front().rows.size());
        const std::vector<std::string> nonzero{"1", "2", hitRate, "0.2"};
        const std::vector<std::string> zero{"3", "4", zeroHitRate, "0"};
        EXPECT_EQ(nonzero, data->front().rows[0]);
        EXPECT_EQ(zero, data->front().rows[1]);
    }
};

TEST_F(L2CacheProcessorUTest, NonStarsChipPreservesStoredHitRateIncludingZero)
{
    ASSERT_NO_FATAL_FAILURE(ExpectHitRate(Environment::Chip::CHIP_V3_3_0, "0.8", "0"));
}

TEST_F(L2CacheProcessorUTest, V4MasksHitRateWithoutChangingVictimRate)
{
    ASSERT_NO_FATAL_FAILURE(ExpectHitRate(Environment::Chip::CHIP_V4_1_0, "N/A", "N/A"));
}

TEST_F(L2CacheProcessorUTest, V6MasksHitRateWithoutChangingVictimRate)
{
    ASSERT_NO_FATAL_FAILURE(ExpectHitRate(Environment::Chip::CHIP_V6_1_0, "N/A", "N/A"));
}

TEST_F(L2CacheProcessorUTest, V1StarsChipAlsoMasksHitRate)
{
    ASSERT_NO_FATAL_FAILURE(ExpectHitRate(Environment::Chip::CHIP_V1_1_1, "N/A", "N/A"));
}

TEST_F(L2CacheProcessorUTest, MissingTableSkipsWithoutSnapshot)
{
    // l2cache.db 或表不存在属于"该场景没有数据"，不是错误
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).stubs().will(returnValue(NOT_EXIST));
    L2CacheProcessor processor(root);
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    EXPECT_TRUE(processor.Run(Application::PROCESSOR_NAME_L2_CACHE));
    EXPECT_EQ(nullptr, inventory.GetPtr<std::vector<L2CacheSummaryData>>());
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).reset();
}

TEST_F(L2CacheProcessorUTest, FailedTableCheckReturnsFalse)
{
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).stubs().will(returnValue(CHECK_FAILED));
    L2CacheProcessor processor(root);
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    EXPECT_FALSE(processor.Run(Application::PROCESSOR_NAME_L2_CACHE));
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).reset();
}

TEST_F(L2CacheProcessorUTest, FailedConnectionReturnsFalse)
{
    MOCKER_CPP(&Infra::DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    L2CacheProcessor processor(root);
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    EXPECT_FALSE(processor.Run(Application::PROCESSOR_NAME_L2_CACHE));
    MOCKER_CPP(&Infra::DBInfo::ConstructDBRunner).reset();
}

TEST_F(L2CacheProcessorUTest, SaveFailureReturnsFalse)
{
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<L2CacheSummaryData>).stubs().will(returnValue(false));
    L2CacheProcessor processor(root);
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    EXPECT_FALSE(processor.Run(Application::PROCESSOR_NAME_L2_CACHE));
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<L2CacheSummaryData>).reset();
}

TEST_F(L2CacheProcessorUTest, EmptySummaryLeavesNoSnapshot)
{
    const std::string emptyRoot = "./l2_cache_processor_utest_empty";
    ASSERT_TRUE(Utils::File::CreateDir(emptyRoot));
    ASSERT_TRUE(Utils::File::CreateDir(emptyRoot + "/device_0"));
    ASSERT_TRUE(Utils::File::CreateDir(emptyRoot + "/device_0/sqlite"));
    {
        Infra::DBRunner db(emptyRoot + "/device_0/sqlite/l2cache.db");
        const Infra::TableColumns columns{{"stream_id", Infra::SQL_NUMERIC_TYPE},
                                          {"task_id", Infra::SQL_NUMERIC_TYPE},
                                          {"hit_rate", Infra::SQL_REAL_TYPE},
                                          {"victim_rate", Infra::SQL_REAL_TYPE}};
        ASSERT_TRUE(db.CreateTable("L2CacheSummary", columns));
    }
    // 空表不应产出快照，避免下游拿到没有行数据的 device
    L2CacheProcessor processor(emptyRoot);
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    EXPECT_TRUE(processor.Run(Application::PROCESSOR_NAME_L2_CACHE));
    EXPECT_EQ(nullptr, inventory.GetPtr<std::vector<L2CacheSummaryData>>());
    EXPECT_TRUE(Utils::File::RemoveDir(emptyRoot, 0));
}

// inventory 命中（L2CacheSummaryRow）与 DB 回退路径产出的 summary 行应一致。
TEST_F(L2CacheProcessorUTest, InventoryHitMatchesDbPath)
{
    MOCKER_CPP(&Environment::Context::GetPlatformVersion)
        .stubs()
        .will(returnValue(static_cast<uint16_t>(Environment::Chip::CHIP_V3_3_0)));
    L2CacheProcessor processor(root);
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(processor.Run(Application::PROCESSOR_NAME_L2_CACHE));
    const auto dbData = inventory.GetPtr<std::vector<L2CacheSummaryData>>();
    ASSERT_NE(dbData, nullptr);
    ASSERT_EQ(dbData->size(), 1U);
    const auto expectedRows = dbData->front().rows;
    ASSERT_EQ(expectedRows.size(), 2U);

    inventory.Reset();
    auto summaryRows = std::make_shared<std::vector<L2CacheSummaryRow>>();
    L2CacheSummaryRow first;
    first.taskType = 0;
    first.streamId = 1;
    first.taskId = 2;
    first.hitRate = 0.8;
    first.victimRate = 0.2;
    summaryRows->push_back(first);
    L2CacheSummaryRow second;
    second.taskType = 0;
    second.streamId = 3;
    second.taskId = 4;
    second.hitRate = 0.0;
    second.victimRate = 0.0;
    summaryRows->push_back(second);
    ASSERT_TRUE(inventory.Inject(std::move(summaryRows), 0));

    ASSERT_TRUE(processor.Run(Application::PROCESSOR_NAME_L2_CACHE));
    const auto invData = inventory.GetPtr<std::vector<L2CacheSummaryData>>();
    ASSERT_NE(invData, nullptr);
    ASSERT_EQ(invData->size(), 1U);
    EXPECT_EQ(invData->front().deviceId, dbData->front().deviceId);
    EXPECT_EQ(invData->front().hasOpName, dbData->front().hasOpName);
    EXPECT_EQ(invData->front().rows, expectedRows);
}
}  // namespace Domain
}  // namespace Analysis
