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
        const std::vector<std::string> zero{"3", "4", zeroHitRate, "0.0"};
        EXPECT_EQ(nonzero, data->front().rows[0]);
        EXPECT_EQ(zero, data->front().rows[1]);
    }
};

TEST_F(L2CacheProcessorUTest, NonStarsChipPreservesStoredHitRateIncludingZero)
{
    ASSERT_NO_FATAL_FAILURE(ExpectHitRate(Environment::Chip::CHIP_V3_3_0, "0.8", "0.0"));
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
}  // namespace Domain
}  // namespace Analysis
