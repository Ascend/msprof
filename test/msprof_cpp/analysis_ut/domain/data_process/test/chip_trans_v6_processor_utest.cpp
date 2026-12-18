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
#include <string>
#include <tuple>
#include <vector>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/data_process/system/chip_trans_v6_processor.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"

using namespace Analysis::Domain;
using namespace Analysis::Utils;
using namespace Analysis::Common;
namespace
{
const int DEPTH = 0;
const std::string CHIP_TRAINS_PATH = "./chip_trains";
const std::string DEVICE_SUFFIX = "device_0";
const std::string DB_SUFFIX = "chip_trans.db";
const std::string PROF_PATH = File::PathJoin({CHIP_TRAINS_PATH, "./PROF_000001"});
const std::string PCIE_TABLE_NAME = "PcieInfoV6";

const OriPcieV6Format DATA_PCIE{
    {0, 932007903232, 1262720385024, 80273355627200.0},
    {1, 8589934592, 137438953472, 80273355627200.0},
    {0, 0, 0, 80273355627200.0},
    {0, 12884901888, 146028888064, 80273355627200.0},
    {1, 0, 0, 80273355627200.0},
    {1, 0, 0, 80273355627200.0},
    {1, 55834574848, 292057776128, 80273355627200.0},
    {0, 111669149696, 167503724544, 80273355627200.0},
};
}  // namespace
class ChipTransV6ProcessorUTest : public testing::Test
{
   protected:
    virtual void SetUp()
    {
        DataInventory::GetInstance().Reset();

        if (File::Exist(CHIP_TRAINS_PATH))
        {
            File::RemoveDir(CHIP_TRAINS_PATH, DEPTH);
        }
        EXPECT_TRUE(File::CreateDir(CHIP_TRAINS_PATH));
        EXPECT_TRUE(File::CreateDir(PROF_PATH));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH, DEVICE_SUFFIX})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH, DEVICE_SUFFIX, SQLITE})));
        CreatePcieInfo(File::PathJoin({PROF_PATH, DEVICE_SUFFIX, SQLITE, DB_SUFFIX}), DATA_PCIE);
        MOCKER_CPP(&Analysis::Domain::Environment::Context::GetProfTimeRecordInfo).stubs().will(returnValue(true));
    }
    virtual void TearDown()
    {
        EXPECT_TRUE(File::RemoveDir(CHIP_TRAINS_PATH, DEPTH));
        MOCKER_CPP(&Analysis::Domain::Environment::Context::GetProfTimeRecordInfo).reset();
    }

    static void CreatePcieInfo(const std::string& dbPath, OriPcieV6Format data)
    {
        std::shared_ptr<ChipTransDB> database;
        MAKE_SHARED0_RETURN_VOID(database, ChipTransDB);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dbPath);
        auto cols = database->GetTableCols(PCIE_TABLE_NAME);
        dbRunner->CreateTable(PCIE_TABLE_NAME, cols);
        dbRunner->InsertData(PCIE_TABLE_NAME, data);
    }
};

TEST_F(ChipTransV6ProcessorUTest, TestRunShouldReturnTrueWhenProcessorRunSuccess)
{
    auto processor = ChipTransV6Processor(PROF_PATH);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_CHIP_TRAINS_V6));
}

TEST_F(ChipTransV6ProcessorUTest, TestRunShouldReturnFalseWhenProcessFailed)
{
    auto processor = ChipTransV6Processor(PROF_PATH);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();

    MOCKER_CPP(&DataProcessor::SaveToDataInventory<PcieInfoV6Data>).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_CHIP_TRAINS_V6));
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<PcieInfoV6Data>).reset();
}

TEST_F(ChipTransV6ProcessorUTest, TestRunShouldReturnTrueWhenNoDb)
{
    if (File::Exist(File::PathJoin({PROF_PATH, DEVICE_SUFFIX, SQLITE, DB_SUFFIX})))
    {
        EXPECT_TRUE(File::DeleteFile(File::PathJoin({PROF_PATH, DEVICE_SUFFIX, SQLITE, DB_SUFFIX})));
    }
    auto processor = ChipTransV6Processor(PROF_PATH);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_CHIP_TRAINS_V6));
}

TEST_F(ChipTransV6ProcessorUTest, TestRunShouldReturnFalseWhenCheckPathFailed)
{
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).stubs().will(returnValue(CHECK_FAILED));
    auto processor = ChipTransV6Processor(PROF_PATH);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_CHIP_TRAINS_V6));
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).reset();
}

TEST_F(ChipTransV6ProcessorUTest, TestRunShouldReturnFalseWhenConstructDBRunnerFailed)
{
    MOCKER_CPP(&DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    auto processor = ChipTransV6Processor(PROF_PATH);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_CHIP_TRAINS_V6));
    MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();
}

TEST_F(ChipTransV6ProcessorUTest, TestRunShouldReturnTrueWhenNoData)
{
    auto dbPath = File::PathJoin({PROF_PATH, DEVICE_SUFFIX, SQLITE, DB_SUFFIX});
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED0_NO_OPERATION(dbRunner, DBRunner, dbPath);

    MOCKER_CPP(&OriPcieV6Format::empty).stubs().will(returnValue(true));
    auto processor = ChipTransV6Processor(PROF_PATH);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_CHIP_TRAINS_V6));
    MOCKER_CPP(&OriPcieV6Format::empty).reset();
}

namespace
{
// 数据中心命中用例自己建立 device_info 的 mock，保证两条路径拿到完全相同的 ProfTimeRecord
nlohmann::json MakeChipTransV6DeviceInfo()
{
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069323851824"},
        {"endCollectionTimeEnd", "1701069338041681"},
        {"startClockMonotonicRaw", "36470610791630"},
        {"CPU", {{{"Frequency", "100.000000"}}}},
    };
    return record;
}

void StubChipTransV6DeviceInfo()
{
    nlohmann::json record = MakeChipTransV6DeviceInfo();
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetProfTimeRecordInfo).reset();
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetInfoByDeviceId).reset();
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetInfoByDeviceId).stubs().will(returnValue(record));
}

// 构造与数据中心交接结构体完全等价的中间库行。
// PcieInfoV6 的物理列序是 (die_id, sys_time, pcie_write_bandwidth, pcie_read_bandwidth)，
// 而 DBRunner::InsertData 走 "INSERT INTO t VALUES(?,?,?,?)" 按物理列序位置绑定，
// 所以 tuple 顺序必须与物理列序一致（与落库端 V6Row 相同），不能按 SQL 的 SELECT 列序写。
void CreatePcieInfoV6Db(const std::string& dbPath, const std::vector<ChipTransPcieV6Row>& rows)
{
    std::shared_ptr<ChipTransDB> database;
    MAKE_SHARED0_RETURN_VOID(database, ChipTransDB);
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dbPath);
    dbRunner->CreateTable(PCIE_TABLE_NAME, database->GetTableCols(PCIE_TABLE_NAME));
    using PcieV6DbRow = std::tuple<int32_t, double, uint64_t, uint64_t>;
    std::vector<PcieV6DbRow> dbRows;
    dbRows.reserve(rows.size());
    for (const auto& row : rows)
    {
        dbRows.emplace_back(row.dieId, row.sysTime, row.writeBandwidth, row.readBandwidth);
    }
    dbRunner->InsertData(PCIE_TABLE_NAME, dbRows);
}
}  // namespace

// P0：数据中心命中路径与中间库回退路径的输出必须逐字段一致
TEST_F(ChipTransV6ProcessorUTest, InventoryHitMatchesDbPath)
{
    StubChipTransV6DeviceInfo();
    const std::string profPath = File::PathJoin({CHIP_TRAINS_PATH, "PROF_inventory_hit"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_SUFFIX});
    const std::string sqlitePath = File::PathJoin({devicePath, SQLITE});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    ASSERT_TRUE(File::CreateDir(sqlitePath));
    // sys_time 需晚于采集开始时间(1701069323851824000ns)，否则会被 FilterDataByStartTime 全部过滤掉
    // ChipTransPcieV6Row 字段序：dieId, sysTime, writeBandwidth, readBandwidth
    const std::vector<ChipTransPcieV6Row> rows = {{0, 80273355627200.0, 932007903232ULL, 1262720385024ULL},
                                                     {1, 80273355627201.0, 8589934592ULL, 137438953472ULL}};
    CreatePcieInfoV6Db(File::PathJoin({sqlitePath, DB_SUFFIX}), rows);

    // 1) 中间库回退路径基线
    ChipTransV6Processor dbProcessor(profPath);
    DataInventory& dbInventory = DataInventory::GetInstance();
    dbInventory.Reset();
    ASSERT_TRUE(dbProcessor.Run(PROCESSOR_NAME_CHIP_TRAINS_V6));
    const auto dbRes = dbInventory.GetPtr<std::vector<PcieInfoV6Data>>();
    ASSERT_NE(nullptr, dbRes);
    ASSERT_EQ(rows.size(), dbRes->size());

    // 2) 数据中心命中路径：先删掉中间库目录，再注入与库里完全相同的数据
    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    ASSERT_EQ(static_cast<uint16_t>(0), deviceId);
    ASSERT_TRUE(File::RemoveDir(sqlitePath, 0));
    auto samples = std::make_shared<std::vector<ChipTransPcieV6Row>>(rows);
    DataInventory& dcInventory = DataInventory::GetInstance();
    dcInventory.Reset();
    ASSERT_TRUE(dcInventory.Inject(std::move(samples), deviceId));
    ChipTransV6Processor dcProcessor(profPath);
    ASSERT_TRUE(dcProcessor.Run(PROCESSOR_NAME_CHIP_TRAINS_V6));
    const auto dcRes = dcInventory.GetPtr<std::vector<PcieInfoV6Data>>();
    ASSERT_NE(nullptr, dcRes);
    ASSERT_EQ(dbRes->size(), dcRes->size());
    for (std::size_t i = 0; i < dbRes->size(); ++i)
    {
        const auto& expected = dbRes->at(i);
        const auto& actual = dcRes->at(i);
        EXPECT_EQ(expected.timestamp, actual.timestamp);
        EXPECT_EQ(expected.deviceId, actual.deviceId);
        EXPECT_EQ(expected.dieId, actual.dieId);
        EXPECT_EQ(expected.pcieWriteBandwidth, actual.pcieWriteBandwidth);
        EXPECT_EQ(expected.pcieReadBandwidth, actual.pcieReadBandwidth);
    }
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetInfoByDeviceId).reset();
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}

// P1：只注入数据中心数据、完全不建中间库，Run 仍应成功且条数与注入一致
TEST_F(ChipTransV6ProcessorUTest, InventoryHitOmitsDbRead)
{
    StubChipTransV6DeviceInfo();
    const std::string profPath = File::PathJoin({CHIP_TRAINS_PATH, "PROF_inventory_hit_no_db"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_SUFFIX});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    // 故意不建 sqlite/chip_trans.db
    ASSERT_FALSE(File::Exist(File::PathJoin({devicePath, SQLITE, DB_SUFFIX})));

    const std::vector<ChipTransPcieV6Row> rows = {{0, 80273355627200.0, 932007903232ULL, 1262720385024ULL},
                                                     {1, 80273355627201.0, 8589934592ULL, 137438953472ULL}};
    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    ASSERT_EQ(static_cast<uint16_t>(0), deviceId);
    auto samples = std::make_shared<std::vector<ChipTransPcieV6Row>>(rows);
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(inventory.Inject(std::move(samples), deviceId));

    ChipTransV6Processor processor(profPath);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_CHIP_TRAINS_V6));
    const auto res = inventory.GetPtr<std::vector<PcieInfoV6Data>>();
    ASSERT_NE(nullptr, res);
    EXPECT_FALSE(res->empty());
    EXPECT_EQ(rows.size(), res->size());
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetInfoByDeviceId).reset();
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}
