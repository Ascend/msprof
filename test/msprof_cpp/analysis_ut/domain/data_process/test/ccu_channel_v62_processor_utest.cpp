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

#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"

#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include "analysis/csrc/domain/data_process/ai_task/ccu_summary_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_ccu.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/db/include/database.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/utils/common_constant.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include <nlohmann/json.hpp>

using namespace Analysis::Domain;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Infra;
using namespace Analysis::Utils;
using namespace Analysis::Common;

namespace
{
const int DEPTH = 0;
const std::string BASE_PATH = "./ccu_channel_v62_processor_utest";
const std::string PROF_PATH = File::PathJoin({BASE_PATH, "PROF_0"});
const std::string DEVICE_STR = File::PathJoin({PROF_PATH, DEVICE_PREFIX + "0"});
const std::string SQLITE_PATH = File::PathJoin({DEVICE_STR, SQLITE});
const std::string DB_PATH = File::PathJoin({SQLITE_PATH, "ccu.db"});
const std::string CHANNEL_TABLE = "OriginChannelV62";

nlohmann::json MakeDeviceInfo()
{
    return {
        {"startCollectionTimeBegin", "0"},
        {"endCollectionTimeEnd", "999999999"},
        {"startClockMonotonicRaw", "0"},
        {"hostCntvct", "0"},
        {"devCntvct", "0"},
        {"CPU", {{{"Frequency", "1000.000000"}}}},
        {"DeviceInfo", {{{"hwts_frequency", "1000.000000"}}}},
        {"hostMonotonic", "0"},
        {"hostCntvctDiff", "0"},
    };
}

void CreateChannelTable(const std::vector<std::tuple<uint16_t, std::string, uint64_t, uint64_t, uint16_t>> &rows)
{
    CCUDB database;
    DBRunner runner(DB_PATH);
    ASSERT_TRUE(runner.CreateTable(CHANNEL_TABLE, database.GetTableCols(CHANNEL_TABLE)));
    ASSERT_TRUE(runner.InsertData(CHANNEL_TABLE, rows));
}

class CCUChannelV62ProcessorUTest : public testing::Test
{
   protected:
    void SetUp() override
    {
        DataInventory::GetInstance().Reset();
        if (File::Check(BASE_PATH))
        {
            File::RemoveDir(BASE_PATH, DEPTH);
        }
        ASSERT_TRUE(File::CreateDir(BASE_PATH));
        ASSERT_TRUE(File::CreateDir(PROF_PATH));
        ASSERT_TRUE(File::CreateDir(DEVICE_STR));
        ASSERT_TRUE(File::CreateDir(SQLITE_PATH));
    }

    void TearDown() override
    {
        GlobalMockObject::verify();
        DataInventory::GetInstance().Reset();
        if (File::Check(BASE_PATH))
        {
            EXPECT_TRUE(File::RemoveDir(BASE_PATH, DEPTH));
        }
    }
};

TEST_F(CCUChannelV62ProcessorUTest, ShouldConvertSyscntAndSkipZeroTimestampRows)
{
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(MakeDeviceInfo()));
    CreateChannelTable({
        {17, "500000", 50, 10, 0},
        {21, "6000000", 500, 100, 1},
        {18, "0", 1, 2, 0},
    });

    auto &inventory = DataInventory::GetInstance();
    CCUChannelSummaryProcessor processor(PROF_PATH);
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_CCU_CHANNEL));

    const auto data = inventory.GetPtr<std::vector<CCUChannelV62SummaryData>>();
    ASSERT_NE(nullptr, data);
    ASSERT_EQ(2UL, data->size());
    EXPECT_EQ(0U, (*data)[0].deviceId);
    EXPECT_EQ(17U, (*data)[0].channelId);
    EXPECT_EQ(0U, (*data)[0].dieId);
    EXPECT_EQ(500000ULL, (*data)[0].timestamp);
    EXPECT_EQ(10U, (*data)[0].avgDelay);
    EXPECT_EQ(50U, (*data)[0].maxDelay);
    EXPECT_EQ(21U, (*data)[1].channelId);
    EXPECT_EQ(1U, (*data)[1].dieId);
    EXPECT_EQ(6000000ULL, (*data)[1].timestamp);
    EXPECT_EQ(100U, (*data)[1].avgDelay);
    EXPECT_EQ(500U, (*data)[1].maxDelay);
}

TEST_F(CCUChannelV62ProcessorUTest, ShouldReturnTrueWithoutChannelTable)
{
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(MakeDeviceInfo()));

    auto &inventory = DataInventory::GetInstance();
    CCUChannelSummaryProcessor processor(PROF_PATH);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_CCU_CHANNEL));
    EXPECT_EQ(nullptr, inventory.GetPtr<std::vector<CCUChannelV62SummaryData>>());
}

TEST_F(CCUChannelV62ProcessorUTest, ShouldFailOnInvalidTimestamp)
{
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(MakeDeviceInfo()));
    CreateChannelTable({{17, "not_a_number", 50, 10, 0}});

    CCUChannelSummaryProcessor processor(PROF_PATH);
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_CCU_CHANNEL));
}

TEST_F(CCUChannelV62ProcessorUTest, ShouldReturnTrueWhenNoDevicePath)
{
    ASSERT_TRUE(File::RemoveDir(DEVICE_STR, DEPTH));

    auto &inventory = DataInventory::GetInstance();
    CCUChannelSummaryProcessor processor(PROF_PATH);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_CCU_CHANNEL));
    EXPECT_EQ(nullptr, inventory.GetPtr<std::vector<CCUChannelV62SummaryData>>());
}

TEST_F(CCUChannelV62ProcessorUTest, InvalidDevicePathShouldFailBeforeUsingTheDefaultInventoryKey)
{
    ASSERT_TRUE(File::RemoveDir(DEVICE_STR, DEPTH));
    ASSERT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH, DEVICE_PREFIX + std::to_string(INVALID_DEVICE_ID)})));
    ASSERT_TRUE(DataInventory::GetInstance().Inject(std::make_shared<std::vector<CcuChannelV62Row>>()));
    EXPECT_FALSE(CCUChannelSummaryProcessor(PROF_PATH).Run(PROCESSOR_NAME_CCU_CHANNEL));
}

TEST_F(CCUChannelV62ProcessorUTest, EmptyChannelCacheShouldNotLoadStaleV62RowsFromDatabase)
{
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(MakeDeviceInfo()));
    CreateChannelTable({{17, "500000", 50, 10, 0}});
    auto &inventory = DataInventory::GetInstance();
    for (bool v62 : {false, true})
    {
        SCOPED_TRACE(v62 ? "V6.2" : "V6.1");
        inventory.Reset();
        if (v62)
        {
            ASSERT_TRUE(inventory.Inject(std::make_shared<std::vector<CcuChannelV62Row>>(), 0));
        }
        else
        {
            ASSERT_TRUE(inventory.Inject(std::make_shared<std::vector<CcuChannelRow>>(), 0));
        }
        ASSERT_TRUE(CCUChannelSummaryProcessor(PROF_PATH).Run(PROCESSOR_NAME_CCU_CHANNEL));
        EXPECT_EQ(nullptr, inventory.GetPtr<std::vector<CCUChannelSummaryData>>());
        EXPECT_EQ(nullptr, inventory.GetPtr<std::vector<CCUChannelV62SummaryData>>());
    }
}

TEST_F(CCUChannelV62ProcessorUTest, ShouldPreferV62ChannelCacheForTheSelectedDevice)
{
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(MakeDeviceInfo()));
    ASSERT_TRUE(File::RemoveDir(DEVICE_STR, DEPTH));
    ASSERT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH, DEVICE_PREFIX + "7"})));
    auto &inventory = DataInventory::GetInstance();
    ASSERT_TRUE(inventory.Inject(
        std::make_shared<std::vector<CcuChannelRow>>(std::vector<CcuChannelRow>{{3, 1500, 4000, 1000, 3000}}), 7));
    ASSERT_TRUE(inventory.Inject(
        std::make_shared<std::vector<CcuChannelV62Row>>(std::vector<CcuChannelV62Row>{{17, 1, 10, 50, 500000}}), 7));

    CCUChannelSummaryProcessor processor(PROF_PATH);
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_CCU_CHANNEL));

    const auto data = inventory.GetPtr<std::vector<CCUChannelV62SummaryData>>();
    ASSERT_NE(nullptr, data);
    ASSERT_EQ(1UL, data->size());
    EXPECT_EQ(7U, (*data)[0].deviceId);
    EXPECT_EQ(17U, (*data)[0].channelId);
    EXPECT_EQ(1U, (*data)[0].dieId);
    EXPECT_EQ(500000ULL, (*data)[0].timestamp);
    EXPECT_EQ(10U, (*data)[0].avgDelay);
    EXPECT_EQ(50U, (*data)[0].maxDelay);
}
}  // namespace
