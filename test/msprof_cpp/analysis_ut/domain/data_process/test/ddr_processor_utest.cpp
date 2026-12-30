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
#include <memory>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/data_process/system/ddr_processor.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/utils/thread_pool.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"
#include "reserve_mock_utils.h"

using namespace Analysis::Domain;
using namespace Analysis::Utils;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Test;
using namespace Analysis;
namespace
{
const int DEPTH = 0;
const std::string BASE_PATH = "./ddr_path";
const std::string DEVICE_SUFFIX = "device_0";
const std::string DB_SUFFIX = "ddr.db";
const std::string SQLITE_SUFFIX = "sqlite";
const std::string PROF_PATH_A = File::PathJoin({BASE_PATH, "./PROF_000001_20231125090304037_02333394MBJNQLKJ"});
const std::string PROF_PATH_B = File::PathJoin({BASE_PATH, "./PROF_000001_20231125090304037_012333MBJNQLKJ"});
const std::set<std::string> PROF_PATHS = {PROF_PATH_A, PROF_PATH_B};
const std::string TABLE_NAME = "DDRMetricData";
using OriDDRDataFormat = std::vector<std::tuple<uint32_t, uint32_t, double, double, double, double, double>>;
using ProcessedFormat = std::vector<DDRData>;

OriDDRDataFormat DATA_A{{0, 0, 88698103395630, 528.971354166667, 122.0703125, 0, 0},
                        {0, 0, 88698124060630, 94.6377196497702, 974.332568087648, 0, 0}};
OriDDRDataFormat DATA_B{{0, 0, 88698144030630, 20.3216201255008, 26.076712725338, 0, 0},
                        {0, 0, 88698163950630, 21.5430815057103, 25.6335400194528, 0, 0}};
}  // namespace

class DDRProcessorUTest : public testing::Test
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
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_B, DEVICE_SUFFIX})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE_SUFFIX})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_B, DEVICE_SUFFIX, SQLITE_SUFFIX})));
        CreateDDRMetricData(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE_SUFFIX, DB_SUFFIX}), DATA_A);
        CreateDDRMetricData(File::PathJoin({PROF_PATH_B, DEVICE_SUFFIX, SQLITE_SUFFIX, DB_SUFFIX}), DATA_B);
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
    virtual void TearDown()
    {
        EXPECT_TRUE(File::RemoveDir(BASE_PATH, DEPTH));
        MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
    }
    static void CreateDDRMetricData(const std::string& dbPath, OriDDRDataFormat data)
    {
        std::shared_ptr<DDRDB> database;
        MAKE_SHARED0_RETURN_VOID(database, DDRDB);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dbPath);
        auto cols = database->GetTableCols(TABLE_NAME);
        dbRunner->CreateTable(TABLE_NAME, cols);
        dbRunner->InsertData(TABLE_NAME, data);
    }
};

TEST_F(DDRProcessorUTest, TestRunShouldConsumeInventoryRowsBeforeDb)
{
    DataInventory::GetInstance().Reset();
    auto rows = std::make_shared<std::vector<DDRMetricRow>>();
    rows->push_back(DDRMetricRow{36471130547330ULL, 10.0, 20.0});
    ASSERT_TRUE(DataInventory::GetInstance().Inject(std::move(rows), 0));

    auto processor = DDRProcessor(PROF_PATH_A);
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_DDR));

    auto data = DataInventory::GetInstance().GetPtr<std::vector<DDRData>>();
    ASSERT_NE(nullptr, data);
    ASSERT_EQ(1U, data->size());
    EXPECT_NEAR(10.0 * Analysis::Common::BYTE_SIZE * Analysis::Common::BYTE_SIZE, data->front().fluxRead, 1e-6);
    EXPECT_NEAR(20.0 * Analysis::Common::BYTE_SIZE * Analysis::Common::BYTE_SIZE, data->front().fluxWrite, 1e-6);
    EXPECT_GT(data->front().timestamp, 0U);
}

TEST_F(DDRProcessorUTest, TestRunShouldReturnTrueWhenProcessorRunSuccess)
{
    for (auto path : PROF_PATHS)
    {
        auto processor = DDRProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        EXPECT_TRUE(processor.Run(PROCESSOR_NAME_DDR));
    }
}

TEST_F(DDRProcessorUTest, TestRunShouldReturnFalseWhenProcessorFail)
{
    auto processor = DDRProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_DDR));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();

    MOCKER_CPP(&Context::GetClockMonotonicRaw).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_DDR));
    MOCKER_CPP(&Context::GetClockMonotonicRaw).reset();

    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).stubs().will(returnValue(static_cast<uint16_t>(UINT16_MAX)));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_DDR));
    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).reset();

    MOCKER_CPP(&DataProcessor::SaveToDataInventory<DDRData>).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_DDR));
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<DDRData>).reset();
}

TEST_F(DDRProcessorUTest, TestRunShouldReturnFalseWhenSourceTableNotExist)
{
    auto dbPath = File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE_SUFFIX, DB_SUFFIX});
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED0_NO_OPERATION(dbRunner, DBRunner, dbPath);
    dbRunner->DropTable(TABLE_NAME);
    dbPath = File::PathJoin({PROF_PATH_B, DEVICE_SUFFIX, SQLITE_SUFFIX, DB_SUFFIX});
    MAKE_SHARED0_NO_OPERATION(dbRunner, DBRunner, dbPath);
    dbRunner->DropTable(TABLE_NAME);
    for (auto path : PROF_PATHS)
    {
        auto processor = DDRProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        EXPECT_FALSE(processor.Run(PROCESSOR_NAME_DDR));
    }
}

TEST_F(DDRProcessorUTest, TestRunShouldReturnFalseWhenCheckPathFailed)
{
    MOCKER_CPP(&Analysis::Utils::File::Check).stubs().will(returnValue(false));
    for (auto path : PROF_PATHS)
    {
        auto processor = DDRProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        EXPECT_FALSE(processor.Run(PROCESSOR_NAME_DDR));
    }
    MOCKER_CPP(&Analysis::Utils::File::Check).reset();
}

TEST_F(DDRProcessorUTest, TestRunShouldReturnTrueWhenNoDb)
{
    std::vector<std::string> deviceList = {File::PathJoin({BASE_PATH, "test", "device_1"})};
    MOCKER_CPP(&Utils::File::GetFilesWithPrefix).stubs().will(returnValue(deviceList));
    auto processor = DDRProcessor({File::PathJoin({BASE_PATH, "test"})});
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_DDR));
    MOCKER_CPP(&Utils::File::GetFilesWithPrefix).reset();
}

TEST_F(DDRProcessorUTest, TestRunShouldReturnFalseWhenReserveFailed)
{
    StubReserveFailureForVector<ProcessedFormat>();
    for (auto path : PROF_PATHS)
    {
        auto processor = DDRProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        EXPECT_FALSE(processor.Run(PROCESSOR_NAME_DDR));
    }
    ResetReserveFailureForVector<ProcessedFormat>();
}

TEST_F(DDRProcessorUTest, TestRunShouldReturnFalseWhenConstructDBRunnerFailed)
{
    MOCKER_CPP(&DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    for (auto path : PROF_PATHS)
    {
        auto processor = DDRProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        EXPECT_FALSE(processor.Run(PROCESSOR_NAME_DDR));
    }
    MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();
}

TEST_F(DDRProcessorUTest, TestRunShouldConvertFluxToBytesAndKeepTimestampDelta)
{
    auto processor = DDRProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_DDR));
    auto res = dataInventory.GetPtr<std::vector<DDRData>>();
    ASSERT_NE(res, nullptr);
    ASSERT_EQ(res->size(), DATA_A.size());

    // db 中 flux 的单位是 MB，处理器乘 BYTE_SIZE 两次换算成字节
    const double expectedRead0 = 528.971354166667 * 1024.0 * 1024.0;
    const double expectedWrite0 = 122.0703125 * 1024.0 * 1024.0;
    const double expectedRead1 = 94.6377196497702 * 1024.0 * 1024.0;
    const double expectedWrite1 = 974.332568087648 * 1024.0 * 1024.0;
    // 源表没有 ORDER BY，按 flux 值匹配而不依赖行序
    bool foundFirst = false;
    bool foundSecond = false;
    for (const auto& data : *res)
    {
        EXPECT_EQ(data.deviceId, 0);
        if (std::fabs(data.fluxRead - expectedRead0) < 1e-3)
        {
            EXPECT_DOUBLE_EQ(data.fluxWrite, expectedWrite0);
            foundFirst = true;
        }
        else if (std::fabs(data.fluxRead - expectedRead1) < 1e-3)
        {
            EXPECT_DOUBLE_EQ(data.fluxWrite, expectedWrite1);
            foundSecond = true;
        }
    }
    EXPECT_TRUE(foundFirst);
    EXPECT_TRUE(foundSecond);
    // 两条采样共用同一个本地时间偏移，时间戳差应等于库中原始时间差
    // 本地时间在 1e18 ns 量级上换算，double 精度只保证到百 ns 级，故留 256ns 容差
    ASSERT_GE(res->size(), 2UL);
    const double delta = std::fabs(static_cast<double>((*res)[0].timestamp) - static_cast<double>((*res)[1].timestamp));
    EXPECT_NEAR(delta, 20665000.0, 256.0);
}
