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
#include <memory>
#include <tuple>
#include <vector>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/data_process/system/acc_pmu_processor.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"
#include "reserve_mock_utils.h"

using namespace Analysis::Utils;
using namespace Analysis::Domain;
using namespace Analysis::Application;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Test;
using namespace Analysis::Common;
using namespace Analysis;
namespace
{
const int DEPTH = 0;
const std::string BASE_PATH = "./acc_path";
const std::string DEVICE = "device_0";
const std::string DB_NAME = "acc_pmu.db";
const std::string PROF_PATH_A = File::PathJoin({BASE_PATH, "./PROF_0"});
const std::string TABLE_NAME = "AccPmu";
OriAccPmuData ACC_PMU_DATA{{1, 0, 0, 0, 0, 236368325745670}, {5, 0, 0, 0, 0, 236368325747550}};
}  // namespace

class AccPmuProcessorUTest : public testing::Test
{
   protected:
    static void SetUpTestCase()
    {
        if (File::Check(BASE_PATH))
        {
            File::RemoveDir(BASE_PATH, DEPTH);
        }
        EXPECT_TRUE(File::CreateDir(BASE_PATH));
        EXPECT_TRUE(File::CreateDir(PROF_PATH_A));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_A, DEVICE})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_A, DEVICE, SQLITE})));
        CreateAccPmuMetricData(File::PathJoin({PROF_PATH_A, DEVICE, SQLITE, DB_NAME}), ACC_PMU_DATA);
    }
    static void TearDownTestCase() { EXPECT_TRUE(File::RemoveDir(BASE_PATH, DEPTH)); }
    virtual void TearDown() { GlobalMockObject::verify(); }
    static void CreateAccPmuMetricData(const std::string& dbPath, OriAccPmuData data)
    {
        std::shared_ptr<AccPmuDB> database;
        MAKE_SHARED0_RETURN_VOID(database, AccPmuDB);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dbPath);
        auto cols = database->GetTableCols(TABLE_NAME);
        dbRunner->CreateTable(TABLE_NAME, cols);
        dbRunner->InsertData(TABLE_NAME, data);
    }
};

TEST_F(AccPmuProcessorUTest, ShouldReturnTrueWhenProcessRunSuccess)
{
    DataInventory::GetInstance().Reset();
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = AccPmuProcessor(PROF_PATH_A);
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069324370978"},
        {"endCollectionTimeEnd", "1701069338159976"},
        {"startClockMonotonicRaw", "36471129942580"},
        {"pid", "10"},
        {"hostCntvct", "65177261204177"},
        {"CPU", {{{"Frequency", "100.000000"}}}},
        {"hostMonotonic", "651599377155020"},
    };
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_ACC_PMU));
    auto res = dataInventory.GetPtr<std::vector<AccPmuData>>();
    EXPECT_EQ(2ul, res->size());
}

TEST_F(AccPmuProcessorUTest, ShouldReturnFalseWhenCheckFailed)
{
    DataInventory::GetInstance().Reset();
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = AccPmuProcessor(PROF_PATH_A);
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_ACC_PMU));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();

    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(true));
    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).stubs().will(returnValue(static_cast<uint16_t>(INVALID_DEVICE_ID)));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_ACC_PMU));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();
    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).reset();

    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(true));
    MOCKER_CPP(&Utils::FileReader::Check).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_ACC_PMU));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();
    MOCKER_CPP(&Utils::FileReader::Check).reset();
}

TEST_F(AccPmuProcessorUTest, TestRunShouldReturnFalseWhenProcessFailed)
{
    DataInventory::GetInstance().Reset();
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = AccPmuProcessor(PROF_PATH_A);
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<AccPmuData>).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_ACC_PMU));
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<AccPmuData>).reset();
    MOCKER_CPP(&DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_ACC_PMU));
    MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();
    MOCKER_CPP(&AccPmuProcessor::LoadData).stubs().will(returnValue({}));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_ACC_PMU));
    MOCKER_CPP(&AccPmuProcessor::LoadData).reset();
}

TEST_F(AccPmuProcessorUTest, TestLoadDataShouldReturnOriDataWhenDbRunnerIsNull)
{
    DataInventory::GetInstance().Reset();
    auto processor = AccPmuProcessor(PROF_PATH_A);
    DBInfo accPmuDB("acc_pmu.db", "AccPmu");
    accPmuDB.dbRunner = nullptr;
    EXPECT_EQ(processor.LoadData(accPmuDB, "").size(), 0ul);
}

TEST_F(AccPmuProcessorUTest, ShouldReturnFalseWhenReserveException)
{
    DataInventory::GetInstance().Reset();
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = AccPmuProcessor(PROF_PATH_A);
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(true));
    StubReserveFailureForVector<std::vector<AccPmuData>>();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_ACC_PMU));
    ResetReserveFailureForVector<std::vector<AccPmuData>>();
}

namespace
{
// 数据中心命中用例自己建立 device_info 的 mock，保证两条路径拿到完全相同的 ProfTimeRecord
nlohmann::json MakeAccPmuDeviceInfo()
{
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069323851824"},
        {"endCollectionTimeEnd", "1701069338041681"},
        {"startClockMonotonicRaw", "36470610791630"},
        {"CPU", {{{"Frequency", "100.000000"}}}},
    };
    return record;
}

void StubAccPmuDeviceInfo()
{
    nlohmann::json record = MakeAccPmuDeviceInfo();
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetInfoByDeviceId).reset();
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetInfoByDeviceId).stubs().will(returnValue(record));
}

// 中间库行 -> 数据中心交接结构体；与 AccPmuProcessor 回退路径的填法保持一致
std::vector<AccPmuRow> ToAccPmuSamples(const OriAccPmuData& rows)
{
    std::vector<AccPmuRow> samples;
    samples.reserve(rows.size());
    for (const auto& row : rows)
    {
        AccPmuRow sample;
        sample.accId = std::get<0>(row);
        sample.readBandwidth = std::get<1>(row);
        sample.writeBandwidth = std::get<2>(row);
        sample.readOst = std::get<3>(row);
        sample.writeOst = std::get<4>(row);
        sample.timestamp = std::get<5>(row);
        samples.emplace_back(sample);
    }
    return samples;
}
}  // namespace

// P0：数据中心命中路径与中间库回退路径的输出必须逐字段一致
TEST_F(AccPmuProcessorUTest, InventoryHitMatchesDbPath)
{
    DataInventory::GetInstance().Reset();
    StubAccPmuDeviceInfo();
    const std::string profPath = File::PathJoin({BASE_PATH, "PROF_inventory_hit"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE});
    const std::string sqlitePath = File::PathJoin({devicePath, SQLITE});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    ASSERT_TRUE(File::CreateDir(sqlitePath));
    // 按 timestamp 升序排列，与中间库 SQL 的 ORDER BY timestamp ASC, acc_id ASC 保持一致
    const OriAccPmuData rows = {{1, 100, 200, 300, 400, 236368325745670.0},
                                {5, 101, 201, 301, 401, 236368325747550.0}};
    CreateAccPmuMetricData(File::PathJoin({sqlitePath, DB_NAME}), rows);

    // 1) 中间库回退路径基线
    AccPmuProcessor dbProcessor(profPath);
    DataInventory& dbInventory = DataInventory::GetInstance();
    dbInventory.Reset();
    ASSERT_TRUE(dbProcessor.Run(PROCESSOR_NAME_ACC_PMU));
    const auto dbRes = dbInventory.GetPtr<std::vector<AccPmuData>>();
    ASSERT_NE(nullptr, dbRes);
    ASSERT_EQ(rows.size(), dbRes->size());

    // 2) 数据中心命中路径：先删掉中间库目录，再注入与库里完全相同的数据
    const uint16_t deviceId = Utils::GetDeviceIdByDevicePath(devicePath);
    ASSERT_EQ(static_cast<uint16_t>(0), deviceId);
    ASSERT_TRUE(File::RemoveDir(sqlitePath, 0));
    auto samples = std::make_shared<std::vector<AccPmuRow>>(ToAccPmuSamples(rows));
    DataInventory& dcInventory = DataInventory::GetInstance();
    dcInventory.Reset();
    ASSERT_TRUE(dcInventory.Inject(std::move(samples), deviceId));
    AccPmuProcessor dcProcessor(profPath);
    ASSERT_TRUE(dcProcessor.Run(PROCESSOR_NAME_ACC_PMU));
    const auto dcRes = dcInventory.GetPtr<std::vector<AccPmuData>>();
    ASSERT_NE(nullptr, dcRes);
    ASSERT_EQ(dbRes->size(), dcRes->size());
    for (std::size_t i = 0; i < dbRes->size(); ++i)
    {
        const auto& expected = dbRes->at(i);
        const auto& actual = dcRes->at(i);
        EXPECT_EQ(expected.timestamp, actual.timestamp);
        EXPECT_EQ(expected.deviceId, actual.deviceId);
        EXPECT_EQ(expected.accId, actual.accId);
        EXPECT_EQ(expected.readBwLevel, actual.readBwLevel);
        EXPECT_EQ(expected.writeBwLevel, actual.writeBwLevel);
        EXPECT_EQ(expected.readOstLevel, actual.readOstLevel);
        EXPECT_EQ(expected.writeOstLevel, actual.writeOstLevel);
    }
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetInfoByDeviceId).reset();
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}

// P1：只注入数据中心数据、完全不建中间库，Run 仍应成功且条数与注入一致
TEST_F(AccPmuProcessorUTest, InventoryHitOmitsDbRead)
{
    DataInventory::GetInstance().Reset();
    StubAccPmuDeviceInfo();
    const std::string profPath = File::PathJoin({BASE_PATH, "PROF_inventory_hit_no_db"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    // 故意不建 sqlite/acc_pmu.db
    ASSERT_FALSE(File::Exist(File::PathJoin({devicePath, SQLITE, DB_NAME})));

    const OriAccPmuData rows = {{1, 100, 200, 300, 400, 236368325745670.0},
                                {5, 101, 201, 301, 401, 236368325747550.0}};
    const uint16_t deviceId = Utils::GetDeviceIdByDevicePath(devicePath);
    ASSERT_EQ(static_cast<uint16_t>(0), deviceId);
    auto samples = std::make_shared<std::vector<AccPmuRow>>(ToAccPmuSamples(rows));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(inventory.Inject(std::move(samples), deviceId));

    AccPmuProcessor processor(profPath);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_ACC_PMU));
    const auto res = inventory.GetPtr<std::vector<AccPmuData>>();
    ASSERT_NE(nullptr, res);
    EXPECT_FALSE(res->empty());
    EXPECT_EQ(rows.size(), res->size());
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetInfoByDeviceId).reset();
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}
