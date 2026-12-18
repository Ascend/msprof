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
#include "analysis/csrc/domain/data_process/system/low_power_processor.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"

using namespace Analysis::Domain;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Common;
using namespace Analysis;

using LowPowerDataFormat =
    std::vector<std::tuple<uint64_t, uint16_t, uint16_t, uint16_t, uint16_t, uint16_t, uint16_t, uint16_t, uint16_t,
                           uint16_t, uint16_t, uint16_t, double, uint16_t, uint16_t, uint16_t, uint16_t, uint16_t,
                           uint16_t, uint16_t, uint16_t, uint16_t>>;

const std::string DATA_DIR = "./lowpower";
const std::string MSPROF = "msprof.db";
const std::string DB_PATH = File::PathJoin({DATA_DIR, MSPROF});
const std::string PROF = File::PathJoin({DATA_DIR, "PROF"});

const LowPowerDataFormat FREQ_DATA = {
    {484500000000000, 0, 2, 22, 23, 11, 13, 0, 0, 14, 6, 0, 200, 119, 231, 123, 135, 145, 147, 89, 765, 43},
    {484576969200418, 0, 18, 22, 31, 11, 13, 0, 32, 10, 6, 16, 1650, 119, 231, 123, 135, 145, 147, 89, 765, 43},
    {484576973402096, 0, 29, 36, 23, 11, 13, 0, 0, 14, 6, 18, 1650, 119, 231, 123, 135, 145, 147, 89, 765, 43},
    {484576973456197, 0, 11, 263, 3, 11, 8, 0, 0, 14, 17, 23, 800, 119, 231, 123, 135, 145, 147, 89, 765, 43},
    {484576973512465, 0, 12, 42, 3, 11, 2, 0, 0, 14, 90, 139, 1650, 119, 231, 123, 135, 145, 147, 89, 765, 43},
    {484577067389576, 0, 73, 332, 22, 11, 45, 0, 0, 120, 96, 118, 1650, 119, 231, 123, 135, 145, 147, 89, 765, 43},
    {484500000000000, 1, 22, 222, 26, 11, 13, 0, 0, 14, 6, 182, 300, 119, 231, 123, 135, 145, 147, 89, 765, 43},
    {484576969200418, 1, 27, 221, 6, 11, 13, 0, 0, 14, 60, 186, 1650, 119, 231, 123, 135, 145, 147, 89, 765, 43},
    {484576973402096, 1, 79, 24, 38, 11, 13, 0, 0, 14, 60, 183, 1650, 119, 231, 123, 135, 145, 147, 89, 765, 43},
    {484576973456197, 1, 211, 22, 23, 11, 13, 0, 0, 14, 76, 108, 1000, 119, 231, 123, 135, 145, 147, 89, 765, 43},
    {484576973512465, 1, 17, 62, 93, 11, 13, 0, 0, 14, 66, 128, 2000, 119, 231, 123, 135, 145, 147, 89, 765, 43},
    {484577067389576, 1, 7, 18, 3, 11, 13, 0, 0, 14, 61, 118, 2650, 119, 231, 123, 135, 145, 147, 89, 765, 43},
};

class LowPowerProcessorUTest : public testing::Test
{
   protected:
    static void SetUpTestCase()
    {
        EXPECT_TRUE(File::CreateDir(DATA_DIR));
        EXPECT_TRUE(File::CreateDir(PROF));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF, DEVICE_PREFIX + "0"})));
        EXPECT_TRUE(CreateFreqDB(File::PathJoin({PROF, DEVICE_PREFIX + "0", SQLITE})));
    }

    static bool CreateFreqDB(const std::string& sqlitePath)
    {
        EXPECT_TRUE(File::CreateDir(sqlitePath));
        std::shared_ptr<LowPowerDB> database;
        MAKE_SHARED0_RETURN_VALUE(database, LowPowerDB, false);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VALUE(dbRunner, DBRunner, false, File::PathJoin({sqlitePath, database->GetDBName()}));
        EXPECT_TRUE(dbRunner->CreateTable("LowPower", database->GetTableCols("LowPower")));
        EXPECT_TRUE(dbRunner->InsertData("LowPower", FREQ_DATA));
        return true;
    }

    static void TearDownTestCase() { EXPECT_TRUE(File::RemoveDir(DATA_DIR, 0)); }

    virtual void SetUp()
    {
        DataInventory::GetInstance().Reset();

        nlohmann::json record = {
            {"startCollectionTimeBegin", "1715760307197379"},
            {"endCollectionTimeEnd", "1715760313397397"},
            {"startClockMonotonicRaw", "9691377159398230"},
            {"hostMonotonic", "9691377161797070"},
            {"platform_version", "15"},
            {"CPU", {{{"Frequency", "100.000000"}}}},
            {"DeviceInfo", {{{"hwts_frequency", "50"}, {"aic_frequency", "1650"}}}},
            {"devCntvct", "484576969200418"},
            {"hostCntvctDiff", "0"},
        };
        MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    }

    virtual void TearDown()
    {
        if (File::Exist(DB_PATH))
        {
            EXPECT_TRUE(File::DeleteFile(DB_PATH));
        }
        GlobalMockObject::verify();
    }
};

TEST_F(LowPowerProcessorUTest, TestRunShouldReturnTrueWhenRunSuccess)
{
    auto processor = LowPowerProcessor(PROF);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    std::string processorName = "LOW_POWER";
    MOCKER_CPP(&Context::IsChipV6).stubs().will(returnValue(true));
    EXPECT_TRUE(processor.Run(processorName));

    uint16_t expectNum = FREQ_DATA.size();
    auto res = dataInventory.GetPtr<std::vector<LowPowerData>>();
    EXPECT_EQ(expectNum, res->size());
}

TEST_F(LowPowerProcessorUTest, TestProcessShouldReturnTrueWhenChipNotStars)
{
    MOCKER_CPP(&Context::IsChipV6).stubs().will(returnValue(true));
    auto processor = LowPowerProcessor(PROF);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    std::string processorName = "LOW_POWER";
    EXPECT_TRUE(processor.Run(processorName));
    MOCKER_CPP(&Context::IsChipV6).reset();
}

TEST_F(LowPowerProcessorUTest, TestProcessShouldReturnFalseWhenProcessFailed)
{
    auto processor = LowPowerProcessor(PROF);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(false));
    MOCKER_CPP(&Context::IsChipV6).stubs().will(returnValue(true));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_LOW_POWER));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();

    MOCKER_CPP(&DataProcessor::CheckPathAndTable).stubs().will(returnValue(CHECK_FAILED));
    auto processor2 = LowPowerProcessor(PROF);
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_LOW_POWER));
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).reset();

    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).stubs().will(returnValue(UINT16_MAX));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_LOW_POWER));
    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).reset();

    MOCKER_CPP(&DataProcessor::SaveToDataInventory<LowPowerData>).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_LOW_POWER));
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<LowPowerData>).reset();

    MOCKER_CPP(&DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_LOW_POWER));
    MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();
    MOCKER_CPP(&Context::IsChipV6).reset();
}

TEST_F(LowPowerProcessorUTest, TestLoadDataShouldReturnOriDataWhenDbIsNull)
{
    auto processor = LowPowerProcessor(PROF);
    DBInfo dbInfo("lowpower.db", "LowPower");
    dbInfo.dbRunner = nullptr;
    EXPECT_EQ(processor.LoadData("", dbInfo).size(), 0ul);
}

namespace
{
// 落库列序：timestamp, die_id, data0_hard..data9_hard, data0_soft..data9_soft（共 22 列）；
// 读方只消费 timestamp / die_id / data0_soft 三列，故这里时间戳取唯一值保证排序后顺序确定。
const LowPowerDataFormat INVENTORY_LOW_POWER_DATA = {
    {1746926653520000ULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 200.0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {1746947297520000ULL, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1650.0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {1746965912520000ULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 800.0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {1746984498520000ULL, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1000.0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
};

// 中间库行(timestamp, die_id, data0_soft) -> 数据中心交接结构体；字段序与读库 SQL 一致，
// 保证两条路径的输入完全相同。
std::vector<LowPowerRow> ToLowPowerSamples()
{
    std::vector<LowPowerRow> samples;
    samples.reserve(INVENTORY_LOW_POWER_DATA.size());
    for (const auto &row : INVENTORY_LOW_POWER_DATA)
    {
        LowPowerRow sample;
        sample.timestamp = std::get<0>(row);
        sample.dieId = std::get<1>(row);
        sample.data0Soft = std::get<12>(row);
        samples.emplace_back(sample);
    }
    return samples;
}

// 建一套独立的 PROF 目录与中间库，避免动 fixture 共用的 PROF（用例内会删 sqlite 目录）
bool CreateLowPowerProf(const std::string &profPath)
{
    const std::string devicePath = File::PathJoin({profPath, DEVICE_PREFIX + "0"});
    if (!File::CreateDir(profPath) || !File::CreateDir(devicePath) ||
        !File::CreateDir(File::PathJoin({devicePath, SQLITE})))
    {
        return false;
    }
    std::shared_ptr<LowPowerDB> database;
    MAKE_SHARED0_RETURN_VALUE(database, LowPowerDB, false);
    const std::string dbPath = File::PathJoin({devicePath, SQLITE, database->GetDBName()});
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED_RETURN_VALUE(dbRunner, DBRunner, false, dbPath);
    return dbRunner->CreateTable("LowPower", database->GetTableCols("LowPower")) &&
           dbRunner->InsertData("LowPower", INVENTORY_LOW_POWER_DATA);
}
}  // namespace

// P0：数据中心命中路径与中间库回退路径的输出必须逐字段一致
TEST_F(LowPowerProcessorUTest, InventoryHitMatchesDbPath)
{
    const std::string profPath = File::PathJoin({DATA_DIR, "PROF_inventory_hit"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_PREFIX + "0"});
    const std::string sqlitePath = File::PathJoin({devicePath, SQLITE});
    ASSERT_TRUE(CreateLowPowerProf(profPath));

    // 1) 中间库回退路径基线
    LowPowerProcessor dbProcessor(profPath);
    DataInventory& dbInventory = DataInventory::GetInstance();
    dbInventory.Reset();
    ASSERT_TRUE(dbProcessor.Run(PROCESSOR_NAME_LOW_POWER));
    const auto dbData = dbInventory.GetPtr<std::vector<LowPowerData>>();
    ASSERT_NE(nullptr, dbData);
    // 先硬断言条数，避免两条路径都为空时逐字段比较形同虚设
    ASSERT_EQ(INVENTORY_LOW_POWER_DATA.size(), dbData->size());

    // 2) 数据中心命中路径：第二轮前删掉 sqlite 目录，证明该路径完全不依赖中间库
    ASSERT_TRUE(File::RemoveDir(sqlitePath, 0));
    ASSERT_FALSE(File::Exist(File::PathJoin({sqlitePath, "lowpower.db"})));
    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    ASSERT_EQ(static_cast<uint16_t>(0), deviceId);
    auto samples = std::make_shared<std::vector<LowPowerRow>>(ToLowPowerSamples());
    DataInventory& dcInventory = DataInventory::GetInstance();
    dcInventory.Reset();
    ASSERT_TRUE(dcInventory.Inject(std::move(samples), deviceId));

    LowPowerProcessor dcProcessor(profPath);
    ASSERT_TRUE(dcProcessor.Run(PROCESSOR_NAME_LOW_POWER));
    const auto dcData = dcInventory.GetPtr<std::vector<LowPowerData>>();
    ASSERT_NE(nullptr, dcData);
    ASSERT_EQ(dbData->size(), dcData->size());
    for (std::size_t i = 0; i < dbData->size(); ++i)
    {
        const auto &expected = dbData->at(i);
        const auto &actual = dcData->at(i);
        EXPECT_EQ(expected.timestamp, actual.timestamp);
        EXPECT_EQ(expected.deviceId, actual.deviceId);
        EXPECT_EQ(expected.dieId, actual.dieId);
        EXPECT_DOUBLE_EQ(expected.freq, actual.freq);
    }
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}

// P1：注入命中后即使中间库文件不存在，Run 仍应成功且输出非空（证明没有依赖 DB）
TEST_F(LowPowerProcessorUTest, InventoryHitOmitsDbRead)
{
    const std::string profPath = File::PathJoin({DATA_DIR, "PROF_inventory_hit_no_db"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_PREFIX + "0"});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    // 故意不建 sqlite/lowpower.db
    ASSERT_FALSE(File::Exist(File::PathJoin({devicePath, SQLITE, "lowpower.db"})));

    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    auto samples = std::make_shared<std::vector<LowPowerRow>>(ToLowPowerSamples());
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(inventory.Inject(std::move(samples), deviceId));

    LowPowerProcessor processor(profPath);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_LOW_POWER));
    const auto data = inventory.GetPtr<std::vector<LowPowerData>>();
    ASSERT_NE(nullptr, data);
    EXPECT_EQ(INVENTORY_LOW_POWER_DATA.size(), data->size());
    for (const auto &item : *data)
    {
        EXPECT_EQ(deviceId, item.deviceId);
    }
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}
