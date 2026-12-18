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

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/data_process/system/hccs_processor.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"
#include "reserve_mock_utils.h"

using namespace Analysis::Domain;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Test;
using namespace Analysis::Common;
using namespace Analysis;

namespace
{
const std::string HCCS_DIR = "./hccs";
const std::string DEVICE_SUFFIX = "device_0";
const std::string DB_SUFFIX = "hccs.db";
const std::string PROF_DIR = File::PathJoin({HCCS_DIR, "./PROF_0"});
const std::string TABLE_NAME = "HCCSEventsData";
// device_id, timestamp, txthroughput, rxthroughput
using HccsDataFormat = std::vector<std::tuple<uint32_t, double, double, double>>;
const HccsDataFormat HCCS_DATA = {
    {0, 331124176903000, 280146.575, 10.125},
    {0, 331124196902780, 280146.903, 20.25},
    {0, 331124216902500, 280146.937, 30.375},
    {0, 331124236902500, 280146.26, 40.5},
};
}  // namespace
class HCCSProcessorUTest : public testing::Test
{
   protected:
    static void SetUpTestCase()
    {
        GlobalMockObject::verify();
        EXPECT_TRUE(File::CreateDir(HCCS_DIR));
        EXPECT_TRUE(File::CreateDir(PROF_DIR));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_DIR, DEVICE_SUFFIX})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_DIR, DEVICE_SUFFIX, SQLITE})));
        EXPECT_TRUE(CreateHCCSDB(File::PathJoin({PROF_DIR, DEVICE_SUFFIX, SQLITE, DB_SUFFIX})));
        nlohmann::json record = {
            {"startCollectionTimeBegin", "1701069323851824"},
            {"endCollectionTimeEnd", "1701069338041681"},
            {"startClockMonotonicRaw", "36470610791630"},
            {"hostMonotonic", "36471130547330"},
            {"devMonotonic", "36471130547330"},
            {"CPU", {{{"Frequency", "100.000000"}}}},
        };
        MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    }

    static bool CreateHCCSDB(const std::string& dbPath)
    {
        std::shared_ptr<HCCSDB> database;
        MAKE_SHARED0_RETURN_VALUE(database, HCCSDB, false);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VALUE(dbRunner, DBRunner, false, dbPath);
        EXPECT_TRUE(dbRunner->CreateTable("HCCSEventsData", database->GetTableCols(TABLE_NAME)));
        EXPECT_TRUE(dbRunner->InsertData("HCCSEventsData", HCCS_DATA));
        return true;
    }

    static void TearDownTestCase()
    {
        EXPECT_TRUE(File::RemoveDir(HCCS_DIR, 0));
        GlobalMockObject::verify();
    }
};

TEST_F(HCCSProcessorUTest, TestRunShouldReturnTrueWhenRunSuccess)
{
    DataInventory::GetInstance().Reset();
    auto processor = HCCSProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_HCCS));
    const auto data = dataInventory.GetPtr<std::vector<HccsData>>();
    ASSERT_NE(nullptr, data);
    ASSERT_EQ(HCCS_DATA.size(), data->size());
    EXPECT_DOUBLE_EQ(280146.575, data->front().txThroughput);
    EXPECT_DOUBLE_EQ(10.125, data->front().rxThroughput);
}

TEST_F(HCCSProcessorUTest, TestRunShouldReturnFalseWhenProcessorFail)
{
    DataInventory::GetInstance().Reset();
    auto processor = HCCSProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_HCCS));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();
    // make DBRunner shared ptr failed
    MOCKER_CPP(&DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_HCCS));
    MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();
    // db里面表不存在
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).stubs().will(returnValue(CHECK_FAILED));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_HCCS));
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).reset();
}

TEST_F(HCCSProcessorUTest, TestFormatDataShouldReturnFalseWhenProcessDataFailed)
{
    DataInventory::GetInstance().Reset();
    auto processor = HCCSProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    // 时间相关信息不存在
    MOCKER_CPP(&Context::GetClockMonotonicRaw).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_HCCS));
    MOCKER_CPP(&Context::GetClockMonotonicRaw).reset();
    // LoadData failed
    MOCKER_CPP(&OriHccsData::empty).stubs().will(returnValue(true));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_HCCS));
    MOCKER_CPP(&OriHccsData::empty).reset();
    // Reserve failed
    StubReserveFailureForVector<std::vector<HccsData>>();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_HCCS));
    ResetReserveFailureForVector<std::vector<HccsData>>();

    MOCKER_CPP(&DataProcessor::SaveToDataInventory<HccsData>).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_HCCS));
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<HccsData>).reset();

    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).stubs().will(returnValue(static_cast<uint16_t>(UINT16_MAX)));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_HCCS));
    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).reset();
}
