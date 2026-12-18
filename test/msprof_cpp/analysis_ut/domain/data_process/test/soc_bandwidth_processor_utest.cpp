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
#include "analysis/csrc/domain/data_process/system/soc_bandwidth_processor.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/utils/thread_pool.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"
#include "reserve_mock_utils.h"

using namespace Analysis::Application;
using namespace Analysis::Utils;
using namespace Analysis::Domain;
using namespace Analysis::Common;
using namespace Analysis;
using ProcessedFormat = std::vector<SocBandwidthData>;
namespace
{
const int DEPTH = 0;
const std::string BASE_PATH = "./soc_path";
const std::string DEVICE = "device_0";
const std::string DB_NAME = "soc_profiler.db";
const std::string PROF_PATH_A = File::PathJoin({BASE_PATH, "./PROF_000001_20231125090304037_02333394MBJNQLKJ"});
const std::string PROF_PATH_B = File::PathJoin({BASE_PATH, "./PROF_000001_20231125090304037_02333394DFSFSQCD"});
const std::set<std::string> PROF_PATHS = {PROF_PATH_A, PROF_PATH_B};
const std::string TABLE_NAME = "InterSoc";

using OriDataFormat = std::vector<std::tuple<uint32_t, uint32_t, double>>;
OriDataFormat DATA_A{{0, 0, 236368325745670}, {0, 0, 236368325747550}};
OriDataFormat DATA_B{{0, 0, 236365909133170}, {0, 0, 236366032012930}};
}  // namespace
class SocBandwidthProcessorUTest : public testing::Test
{
   protected:
    virtual void SetUp()
    {
        DataInventory::GetInstance().Reset();

        if (File::Check(BASE_PATH))
        {
            File::RemoveDir(BASE_PATH, DEPTH);
        }
        EXPECT_TRUE(File::CreateDir(BASE_PATH));
        EXPECT_TRUE(File::CreateDir(PROF_PATH_A));
        EXPECT_TRUE(File::CreateDir(PROF_PATH_B));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_A, DEVICE})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_A, DEVICE, SQLITE})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_B, DEVICE})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_B, DEVICE, SQLITE})));
        CreateSocMetricData(File::PathJoin({PROF_PATH_A, DEVICE, SQLITE, DB_NAME}), DATA_A);
        CreateSocMetricData(File::PathJoin({PROF_PATH_B, DEVICE, SQLITE, DB_NAME}), DATA_B);
        nlohmann::json record = {
            {"startCollectionTimeBegin", "1701069323851824"},
            {"endCollectionTimeEnd", "1701069338041681"},
            {"startClockMonotonicRaw", "36470610791630"},
        };
        MOCKER_CPP(&Analysis::Domain::Environment::Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    }
    virtual void TearDown()
    {
        MOCKER_CPP(&Analysis::Domain::Environment::Context::GetInfoByDeviceId).reset();
        EXPECT_TRUE(File::RemoveDir(BASE_PATH, DEPTH));
    }
    static void CreateSocMetricData(const std::string& dbPath, OriDataFormat data)
    {
        std::shared_ptr<SocProfilerDB> database;
        MAKE_SHARED0_RETURN_VOID(database, SocProfilerDB);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dbPath);
        auto cols = database->GetTableCols(TABLE_NAME);
        dbRunner->CreateTable(TABLE_NAME, cols);
        dbRunner->InsertData(TABLE_NAME, data);
    }
};

TEST_F(SocBandwidthProcessorUTest, TestRunShouldReturnTrueWhenProcessorRunSuccess)
{
    for (auto path : PROF_PATHS)
    {
        auto processor = SocBandwidthProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        EXPECT_TRUE(processor.Run(PROCESSOR_NAME_SOC));
    }
}

TEST_F(SocBandwidthProcessorUTest, TestRunShouldReturnFalseWhenSourceTableNotExist)
{
    auto dbPath = File::PathJoin({PROF_PATH_A, DEVICE, SQLITE, DB_NAME});
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED0_NO_OPERATION(dbRunner, DBRunner, dbPath);
    dbRunner->DropTable(TABLE_NAME);
    dbPath = File::PathJoin({PROF_PATH_B, DEVICE, SQLITE, DB_NAME});
    MAKE_SHARED0_NO_OPERATION(dbRunner, DBRunner, dbPath);
    dbRunner->DropTable(TABLE_NAME);
    for (auto path : PROF_PATHS)
    {
        auto processor = SocBandwidthProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        EXPECT_FALSE(processor.Run(PROCESSOR_NAME_SOC));
    }
}

TEST_F(SocBandwidthProcessorUTest, TestRunShouldReturnFalseWhenCheckPathFailed)
{
    MOCKER_CPP(&Analysis::Utils::File::Check).stubs().will(returnValue(false));
    for (auto path : PROF_PATHS)
    {
        auto processor = SocBandwidthProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        EXPECT_FALSE(processor.Run(PROCESSOR_NAME_SOC));
    }
    MOCKER_CPP(&Analysis::Utils::File::Check).reset();
}

TEST_F(SocBandwidthProcessorUTest, TestRunShouldReturnTrueWhenNoDb)
{
    std::vector<std::string> deviceList = {File::PathJoin({BASE_PATH, "test", "device_1"})};
    MOCKER_CPP(&Utils::File::GetFilesWithPrefix).stubs().will(returnValue(deviceList));
    auto processor = SocBandwidthProcessor(File::PathJoin({BASE_PATH, "test"}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_SOC));
    MOCKER_CPP(&Utils::File::GetFilesWithPrefix).reset();
}

TEST_F(SocBandwidthProcessorUTest, TestRunShouldReturnFalseWhenReserveFailed)
{
    Analysis::Test::StubReserveFailureForVector<ProcessedFormat>();
    for (auto path : PROF_PATHS)
    {
        auto processor = SocBandwidthProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        EXPECT_FALSE(processor.Run(PROCESSOR_NAME_SOC));
    }
    Analysis::Test::ResetReserveFailureForVector<ProcessedFormat>();
}

TEST_F(SocBandwidthProcessorUTest, TestRunShouldReturnFalseWhenConstructDBRunnerFailed)
{
    MOCKER_CPP(&DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    for (auto path : PROF_PATHS)
    {
        auto processor = SocBandwidthProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        EXPECT_FALSE(processor.Run(PROCESSOR_NAME_SOC));
    }
    MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();
}

TEST_F(SocBandwidthProcessorUTest, TestLoadDataShouldReturnOriDataWhenDbIsNull)
{
    for (auto path : PROF_PATHS)
    {
        auto processor = SocBandwidthProcessor(path);
        DBInfo socProfilerDB("soc_profiler.db", "InterSoc");
        socProfilerDB.dbRunner = nullptr;
        EXPECT_EQ(processor.LoadData(socProfilerDB, "").size(), 0ul);
    }
}

TEST_F(SocBandwidthProcessorUTest, TestFormatDataShouldReturnFalseWhenProcessDataFailed)
{
    for (auto path : PROF_PATHS)
    {
        auto processor = SocBandwidthProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();

        MOCKER_CPP(&DataProcessor::SaveToDataInventory<SocBandwidthData>).stubs().will(returnValue(false));
        EXPECT_FALSE(processor.Run(PROCESSOR_NAME_SOC));
        MOCKER_CPP(&DataProcessor::SaveToDataInventory<SocBandwidthData>).reset();
    }
}

TEST_F(SocBandwidthProcessorUTest, TestRunShouldReturnFalseWhenProcessSingleDeviceFailed)
{
    for (auto path : PROF_PATHS)
    {
        auto processor = SocBandwidthProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();

        MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).stubs().will(returnValue(static_cast<uint16_t>(UINT16_MAX)));
        EXPECT_FALSE(processor.Run(PROCESSOR_NAME_SOC));
        MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).reset();
    }
}

namespace
{
// 中间库行(l2_buffer_bw_level, mata_bw_level, sys_time) -> 数据中心交接结构体；
// 与 SocBandwidthProcessor 回退路径的填法保持一致（device_info 的 mock 由 SetUp 统一提供）
std::vector<InterSocRow> ToInterSocSamples(const OriDataFormat& rows)
{
    std::vector<InterSocRow> samples;
    samples.reserve(rows.size());
    for (const auto& row : rows)
    {
        InterSocRow sample;
        sample.l2BufferBwLevel = std::get<0>(row);
        sample.mataBwLevel = std::get<1>(row);
        sample.sysTime = std::get<2>(row);
        samples.emplace_back(sample);
    }
    return samples;
}
}  // namespace

// P0：数据中心命中路径与中间库回退路径的输出必须逐字段一致
TEST_F(SocBandwidthProcessorUTest, InventoryHitMatchesDbPath)
{
    const std::string profPath = File::PathJoin({BASE_PATH, "PROF_inventory_hit"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE});
    const std::string sqlitePath = File::PathJoin({devicePath, SQLITE});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    ASSERT_TRUE(File::CreateDir(sqlitePath));
    // sys_time 需晚于采集开始时间(1701069323851824000ns)，否则会被 FilterDataByStartTime 全部过滤掉
    const OriDataFormat rows = {{10, 20, 80273335147180.0}, {30, 40, 80273335147181.0}};
    CreateSocMetricData(File::PathJoin({sqlitePath, DB_NAME}), rows);

    // 1) 中间库回退路径基线
    SocBandwidthProcessor dbProcessor(profPath);
    DataInventory& dbInventory = DataInventory::GetInstance();
    dbInventory.Reset();
    ASSERT_TRUE(dbProcessor.Run(PROCESSOR_NAME_SOC));
    const auto dbRes = dbInventory.GetPtr<std::vector<SocBandwidthData>>();
    ASSERT_NE(nullptr, dbRes);
    ASSERT_EQ(rows.size(), dbRes->size());

    // 2) 数据中心命中路径：先删掉中间库目录，再注入与库里完全相同的数据
    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    ASSERT_EQ(static_cast<uint16_t>(0), deviceId);
    ASSERT_TRUE(File::RemoveDir(sqlitePath, 0));
    auto samples = std::make_shared<std::vector<InterSocRow>>(ToInterSocSamples(rows));
    DataInventory& dcInventory = DataInventory::GetInstance();
    dcInventory.Reset();
    ASSERT_TRUE(dcInventory.Inject(std::move(samples), deviceId));
    SocBandwidthProcessor dcProcessor(profPath);
    ASSERT_TRUE(dcProcessor.Run(PROCESSOR_NAME_SOC));
    const auto dcRes = dcInventory.GetPtr<std::vector<SocBandwidthData>>();
    ASSERT_NE(nullptr, dcRes);
    ASSERT_EQ(dbRes->size(), dcRes->size());
    for (std::size_t i = 0; i < dbRes->size(); ++i)
    {
        const auto& expected = dbRes->at(i);
        const auto& actual = dcRes->at(i);
        EXPECT_EQ(expected.timestamp, actual.timestamp);
        EXPECT_EQ(expected.deviceId, actual.deviceId);
        EXPECT_EQ(expected.l2BufferBwLevel, actual.l2BufferBwLevel);
        EXPECT_EQ(expected.mataBwLevel, actual.mataBwLevel);
    }
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}

// P1：只注入数据中心数据、完全不建中间库，Run 仍应成功且条数与注入一致
TEST_F(SocBandwidthProcessorUTest, InventoryHitOmitsDbRead)
{
    const std::string profPath = File::PathJoin({BASE_PATH, "PROF_inventory_hit_no_db"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    // 故意不建 sqlite/soc_profiler.db
    ASSERT_FALSE(File::Exist(File::PathJoin({devicePath, SQLITE, DB_NAME})));

    const OriDataFormat rows = {{10, 20, 80273335147180.0}, {30, 40, 80273335147181.0}};
    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    ASSERT_EQ(static_cast<uint16_t>(0), deviceId);
    auto samples = std::make_shared<std::vector<InterSocRow>>(ToInterSocSamples(rows));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(inventory.Inject(std::move(samples), deviceId));

    SocBandwidthProcessor processor(profPath);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_SOC));
    const auto res = inventory.GetPtr<std::vector<SocBandwidthData>>();
    ASSERT_NE(nullptr, res);
    EXPECT_FALSE(res->empty());
    EXPECT_EQ(rows.size(), res->size());
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}
