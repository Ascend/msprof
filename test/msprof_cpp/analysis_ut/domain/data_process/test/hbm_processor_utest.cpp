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
#include "analysis/csrc/domain/data_process/system/hbm_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_hbm.h"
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
const std::string HBM_DIR = "./hbm";
const std::string DEVICE_SUFFIX = "device_0";
const std::string DB_SUFFIX = "hbm.db";
const std::string PROF_DIR = File::PathJoin({HBM_DIR, "./PROF_0"});
const std::string TABLE_NAME = "HBMbwData";
// device_id, timestamp, bandwidth, hbmid, event_type
using HbmDataFormat = std::vector<std::tuple<uint32_t, double, double, uint32_t, std::string>>;
const HbmDataFormat HBM_DATA = {
    {2, 71735309797040, 20.82875495833125, 0, "read"},   {2, 71735309797040, 20.40716971570149, 1, "read"},
    {2, 71735309797040, 20.12305792175534, 2, "read"},   {2, 71735309797040, 20.75849075122629, 3, "read"},
    {2, 71735309797040, 111.44514239951948, 0, "write"}, {2, 71735309797040, 113.74247647529906, 1, "write"},
    {2, 71735309797040, 112.54798495451473, 2, "write"}, {2, 71735309797040, 114.35041461503329, 3, "write"},
};

// 数据中心命中路径与中间库路径的双跑对比数据。bandwidth 取整数，两条路径的明细都能被 double 精确表示，
// 避免浮点噪声掩盖真实差异。device_id 与 device_0 目录解析出的设备号一致。
const HbmDataFormat INVENTORY_MATCH_DATA = {
    {0, 1701069323852824000.0, 100, 0, "read"},  {0, 1701069323853824000.0, 200, 0, "read"},
    {0, 1701069323854824000.0, 100, 0, "write"}, {0, 1701069323855824000.0, 300, 1, "read"},
    {0, 1701069323856824000.0, 500, 1, "write"}, {0, 1701069323857824000.0, 400, 2, "read"},
};

// 一条 HBMbwData 行 -> 数据中心交接结构体（HBMbwData 的列序即结构体字段序）。
HbmBandwidthRow ToBandwidthSample(const HbmDataFormat::value_type& row)
{
    HbmBandwidthRow sample{};
    std::tie(sample.deviceId, sample.timestamp, sample.bandwidth, sample.hbmId, sample.eventType) = row;
    return sample;
}

std::shared_ptr<std::vector<HbmBandwidthRow>> ToBandwidthSamples(const HbmDataFormat& rows)
{
    auto samples = std::make_shared<std::vector<HbmBandwidthRow>>();
    samples->reserve(rows.size());
    for (const auto& row : rows)
    {
        samples->emplace_back(ToBandwidthSample(row));
    }
    return samples;
}
}  // namespace
class HBMProcessorUTest : public testing::Test
{
   protected:
    static void SetUpTestCase()
    {
        GlobalMockObject::verify();
        EXPECT_TRUE(File::CreateDir(HBM_DIR));
        EXPECT_TRUE(File::CreateDir(PROF_DIR));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_DIR, DEVICE_SUFFIX})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_DIR, DEVICE_SUFFIX, SQLITE})));
        EXPECT_TRUE(CreateHBMDB(File::PathJoin({PROF_DIR, DEVICE_SUFFIX, SQLITE, DB_SUFFIX})));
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

    static bool CreateHBMDB(const std::string& dbPath)
    {
        std::shared_ptr<HBMDB> database;
        MAKE_SHARED0_RETURN_VALUE(database, HBMDB, false);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VALUE(dbRunner, DBRunner, false, dbPath);
        EXPECT_TRUE(dbRunner->CreateTable(TABLE_NAME, database->GetTableCols(TABLE_NAME)));
        EXPECT_TRUE(dbRunner->InsertData(TABLE_NAME, HBM_DATA));
        return true;
    }

    static void TearDownTestCase()
    {
        EXPECT_TRUE(File::RemoveDir(HBM_DIR, 0));
        GlobalMockObject::verify();
    }
};

TEST_F(HBMProcessorUTest, TestRunShouldReturnTrueWhenRunSuccess)
{
    DataInventory::GetInstance().Reset();
    auto processor = HBMProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_HBM));
    // PROF_DIR 的样本时间早于采集起点，被 FilterDataByStartTime 全部滤除；明细为空时不会注入数据中心。
    EXPECT_EQ(dataInventory.GetPtr<std::vector<HbmData>>(), nullptr);
}

TEST_F(HBMProcessorUTest, DetailFromDbKeepsEverySampleOfSameHbmId)
{
    DataInventory::GetInstance().Reset();
    const auto profile = File::PathJoin({HBM_DIR, "PROF_uneven_hbm"});
    const auto device = File::PathJoin({profile, DEVICE_SUFFIX});
    const auto sqliteDir = File::PathJoin({device, SQLITE});
    ASSERT_TRUE(File::CreateDir(profile));
    ASSERT_TRUE(File::CreateDir(device));
    ASSERT_TRUE(File::CreateDir(sqliteDir));
    HBMDB database;
    DBRunner runner(File::PathJoin({sqliteDir, DB_SUFFIX}));
    ASSERT_TRUE(runner.CreateTable(TABLE_NAME, database.GetTableCols(TABLE_NAME)));
    ASSERT_TRUE(runner.InsertData(TABLE_NAME, HbmDataFormat{
        {2, 1701069323852824000.0, 100, 0, "read"},
        {2, 1701069323853824000.0, 200, 0, "read"},
        {2, 1701069323854824000.0, 600, 1, "read"},
    }));

    HBMProcessor processor(profile);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_HBM));
    const auto detail = dataInventory.GetPtr<std::vector<HbmData>>();
    ASSERT_NE(detail, nullptr);
    // 明细不做聚合：同一 hbmId 的多个样本按原行序全部保留。
    ASSERT_EQ(3UL, detail->size());
    EXPECT_EQ(0, detail->at(0).hbmId);
    EXPECT_DOUBLE_EQ(100, detail->at(0).bandWidth);
    EXPECT_EQ(0, detail->at(1).hbmId);
    EXPECT_DOUBLE_EQ(200, detail->at(1).bandWidth);
    EXPECT_EQ(1, detail->at(2).hbmId);
    EXPECT_DOUBLE_EQ(600, detail->at(2).bandWidth);
    for (const auto &item : *detail)
    {
        EXPECT_EQ(0, item.deviceId);
        EXPECT_EQ("read", item.eventType);
    }
    EXPECT_TRUE(File::RemoveDir(profile, 0));
}

TEST_F(HBMProcessorUTest, DetailFromDbKeepsReadOnlySample)
{
    DataInventory::GetInstance().Reset();
    const auto profile = File::PathJoin({HBM_DIR, "PROF_read_only_hbm"});
    const auto device = File::PathJoin({profile, DEVICE_SUFFIX});
    const auto sqliteDir = File::PathJoin({device, SQLITE});
    ASSERT_TRUE(File::CreateDir(profile));
    ASSERT_TRUE(File::CreateDir(device));
    ASSERT_TRUE(File::CreateDir(sqliteDir));
    const auto dbPath = File::PathJoin({sqliteDir, DB_SUFFIX});
    HBMDB database;
    DBRunner runner(dbPath);
    ASSERT_TRUE(runner.CreateTable(TABLE_NAME, database.GetTableCols(TABLE_NAME)));
    ASSERT_TRUE(runner.InsertData(TABLE_NAME, HbmDataFormat{{2, 1701069323852824000.0, 88, 0, "read"}}));

    HBMProcessor processor(profile);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_HBM));
    const auto detail = dataInventory.GetPtr<std::vector<HbmData>>();
    ASSERT_NE(detail, nullptr);
    ASSERT_EQ(1UL, detail->size());
    EXPECT_EQ(0, detail->at(0).hbmId);
    EXPECT_EQ("read", detail->at(0).eventType);
    EXPECT_DOUBLE_EQ(88, detail->at(0).bandWidth);
    EXPECT_TRUE(File::RemoveDir(profile, 0));
}

TEST_F(HBMProcessorUTest, DetailFromDbKeepsWriteOnlySample)
{
    DataInventory::GetInstance().Reset();
    const auto profile = File::PathJoin({HBM_DIR, "PROF_write_only_hbm"});
    const auto device = File::PathJoin({profile, DEVICE_SUFFIX});
    const auto sqliteDir = File::PathJoin({device, SQLITE});
    ASSERT_TRUE(File::CreateDir(profile));
    ASSERT_TRUE(File::CreateDir(device));
    ASSERT_TRUE(File::CreateDir(sqliteDir));
    HBMDB database;
    DBRunner runner(File::PathJoin({sqliteDir, DB_SUFFIX}));
    ASSERT_TRUE(runner.CreateTable(TABLE_NAME, database.GetTableCols(TABLE_NAME)));
    ASSERT_TRUE(runner.InsertData(TABLE_NAME, HbmDataFormat{{2, 1701069323852824000.0, 12, 1, "write"}}));

    HBMProcessor processor(profile);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_HBM));
    const auto detail = dataInventory.GetPtr<std::vector<HbmData>>();
    ASSERT_NE(detail, nullptr);
    ASSERT_EQ(1UL, detail->size());
    EXPECT_EQ(1, detail->at(0).hbmId);
    EXPECT_EQ("write", detail->at(0).eventType);
    EXPECT_DOUBLE_EQ(12, detail->at(0).bandWidth);
    EXPECT_TRUE(File::RemoveDir(profile, 0));
}

TEST_F(HBMProcessorUTest, DetailFromDbKeepsEveryEventTypePerHbmId)
{
    DataInventory::GetInstance().Reset();
    const auto profile = File::PathJoin({HBM_DIR, "PROF_mixed_hbm"});
    const auto device = File::PathJoin({profile, DEVICE_SUFFIX});
    const auto sqliteDir = File::PathJoin({device, SQLITE});
    ASSERT_TRUE(File::CreateDir(profile));
    ASSERT_TRUE(File::CreateDir(device));
    ASSERT_TRUE(File::CreateDir(sqliteDir));
    const auto dbPath = File::PathJoin({sqliteDir, DB_SUFFIX});
    HBMDB database;
    DBRunner runner(dbPath);
    ASSERT_TRUE(runner.CreateTable(TABLE_NAME, database.GetTableCols(TABLE_NAME)));
    ASSERT_TRUE(runner.InsertData(TABLE_NAME, HbmDataFormat{
        {2, 1701069323852824000.0, 0, 0, "read"},
        {2, 1701069323853824000.0, 12, 1, "write"},
        {2, 1701069323854824000.0, 7, 2, "unknown"},
    }));

    HBMProcessor processor(profile);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_HBM));
    const auto detail = dataInventory.GetPtr<std::vector<HbmData>>();
    ASSERT_NE(detail, nullptr);
    // 明细不按 event_type 过滤，原样保留读、写与未知事件。
    ASSERT_EQ(3UL, detail->size());
    EXPECT_EQ(0, detail->at(0).hbmId);
    EXPECT_EQ("read", detail->at(0).eventType);
    EXPECT_DOUBLE_EQ(0, detail->at(0).bandWidth);
    EXPECT_EQ(1, detail->at(1).hbmId);
    EXPECT_EQ("write", detail->at(1).eventType);
    EXPECT_DOUBLE_EQ(12, detail->at(1).bandWidth);
    EXPECT_EQ(2, detail->at(2).hbmId);
    EXPECT_EQ("unknown", detail->at(2).eventType);
    EXPECT_DOUBLE_EQ(7, detail->at(2).bandWidth);
    EXPECT_TRUE(File::RemoveDir(profile, 0));
}

TEST_F(HBMProcessorUTest, OutOfRangeHbmIdIsDroppedFromDetail)
{
    DataInventory::GetInstance().Reset();
    const auto profile = File::PathJoin({HBM_DIR, "PROF_hbm_id_range"});
    const auto device = File::PathJoin({profile, DEVICE_SUFFIX});
    const auto sqliteDir = File::PathJoin({device, SQLITE});
    ASSERT_TRUE(File::CreateDir(profile));
    ASSERT_TRUE(File::CreateDir(device));
    ASSERT_TRUE(File::CreateDir(sqliteDir));
    HBMDB database;
    DBRunner runner(File::PathJoin({sqliteDir, DB_SUFFIX}));
    ASSERT_TRUE(runner.CreateTable(TABLE_NAME, database.GetTableCols(TABLE_NAME)));
    ASSERT_TRUE(runner.InsertData(TABLE_NAME, HbmDataFormat{
        // The fixture's collection start is 1701069323851824000 ns; keep these samples after it.
        {2, 1701069323852824000.0, 10, 0, "read"},
        {2, 1701069323853824000.0, 20, 255, "read"},
        {2, 1701069323854824000.0, 30, 256, "read"},
    }));

    HBMProcessor processor(profile);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_HBM));
    const auto detail = dataInventory.GetPtr<std::vector<HbmData>>();
    ASSERT_NE(detail, nullptr);
    ASSERT_EQ(detail->size(), 2UL);
    bool hasZero = false;
    bool has255 = false;
    for (const auto &item : *detail)
    {
        hasZero |= item.hbmId == 0;
        has255 |= item.hbmId == 255;
    }
    EXPECT_TRUE(hasZero);
    EXPECT_TRUE(has255);
    EXPECT_TRUE(File::RemoveDir(profile, 0));
}

TEST_F(HBMProcessorUTest, UnknownEventsAreKeptInDetailOnly)
{
    DataInventory::GetInstance().Reset();
    const auto profile = File::PathJoin({HBM_DIR, "PROF_unknown_hbm"});
    const auto device = File::PathJoin({profile, DEVICE_SUFFIX});
    const auto sqliteDir = File::PathJoin({device, SQLITE});
    ASSERT_TRUE(File::CreateDir(profile));
    ASSERT_TRUE(File::CreateDir(device));
    ASSERT_TRUE(File::CreateDir(sqliteDir));
    HBMDB database;
    DBRunner runner(File::PathJoin({sqliteDir, DB_SUFFIX}));
    ASSERT_TRUE(runner.CreateTable(TABLE_NAME, database.GetTableCols(TABLE_NAME)));
    ASSERT_TRUE(runner.InsertData(TABLE_NAME, HbmDataFormat{{2, 1701069323852824000.0, 7, 2, "unknown"}}));

    HBMProcessor processor(profile);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    // 处理器只负责明细：未知事件不再影响 Run 的返回值，也不会产出汇总。
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_HBM));
    const auto detail = dataInventory.GetPtr<std::vector<HbmData>>();
    ASSERT_NE(detail, nullptr);
    ASSERT_EQ(detail->size(), 1UL);
    EXPECT_EQ("unknown", detail->at(0).eventType);
    EXPECT_TRUE(File::RemoveDir(profile, 0));
}

TEST_F(HBMProcessorUTest, MissingFormalTableAfterFailedParseFails)
{
    DataInventory::GetInstance().Reset();
    const auto profile = File::PathJoin({HBM_DIR, "PROF_missing_hbm"});
    const auto device = File::PathJoin({profile, DEVICE_SUFFIX});
    const auto sqliteDir = File::PathJoin({device, SQLITE});
    ASSERT_TRUE(File::CreateDir(profile));
    ASSERT_TRUE(File::CreateDir(device));
    ASSERT_TRUE(File::CreateDir(sqliteDir));
    DBRunner runner(File::PathJoin({sqliteDir, DB_SUFFIX}));
    ASSERT_TRUE(runner.CreateTable("HBMbwDataStage_interrupted", {{"value", "INTEGER"}}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    HBMProcessor processor(profile);
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_HBM));
    EXPECT_TRUE(File::RemoveDir(profile, 0));
}

TEST_F(HBMProcessorUTest, TestRunShouldReturnFalseWhenProcessorFail)
{
    DataInventory::GetInstance().Reset();
    auto processor = HBMProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_HBM));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();
    // make DBRunner shared ptr failed
    MOCKER_CPP(&DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_HBM));
    MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();
    // db里面表不存在
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).stubs().will(returnValue(CHECK_FAILED));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_HBM));
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).reset();

    MOCKER_CPP(&DataProcessor::SaveToDataInventory<HbmData>).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_HBM));
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<HbmData>).reset();

    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).stubs().will(returnValue(static_cast<uint16_t>(UINT16_MAX)));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_HBM));
    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).reset();
}

TEST_F(HBMProcessorUTest, TestFormatDataShouldReturnFalseWhenProcessDataFailed)
{
    DataInventory::GetInstance().Reset();
    auto processor = HBMProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    // LoadData failed
    MOCKER_CPP(&OriHbmData::empty).stubs().will(returnValue(true));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_HBM));
    MOCKER_CPP(&OriHbmData::empty).reset();
    // Reserve failed
    StubReserveFailureForVector<std::vector<HbmData>>();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_HBM));
    ResetReserveFailureForVector<std::vector<HbmData>>();
}

// 数据中心命中路径与中间库路径产出的明细必须逐字段一致：同一条用例内先后跑两条路径，再逐行逐字段比对。
TEST_F(HBMProcessorUTest, DetailFromInventoryMatchesDbPath)
{
    DataInventory::GetInstance().Reset();
    const auto profile = File::PathJoin({HBM_DIR, "PROF_inventory_match"});
    const auto device = File::PathJoin({profile, DEVICE_SUFFIX});
    const auto sqliteDir = File::PathJoin({device, SQLITE});
    ASSERT_TRUE(File::CreateDir(profile));
    ASSERT_TRUE(File::CreateDir(device));
    ASSERT_TRUE(File::CreateDir(sqliteDir));
    HBMDB database;
    DBRunner runner(File::PathJoin({sqliteDir, DB_SUFFIX}));
    ASSERT_TRUE(runner.CreateTable(TABLE_NAME, database.GetTableCols(TABLE_NAME)));
    ASSERT_TRUE(runner.InsertData(TABLE_NAME, INVENTORY_MATCH_DATA));

    // 第一次：不注入数据中心样本，明细全部由中间库得到。
    HBMProcessor dbProcessor(profile);
    DataInventory& dbInventory = DataInventory::GetInstance();
    dbInventory.Reset();
    ASSERT_TRUE(dbProcessor.Run(PROCESSOR_NAME_HBM));
    const auto dbDetail = dbInventory.GetPtr<std::vector<HbmData>>();
    ASSERT_NE(dbDetail, nullptr);
    ASSERT_EQ(dbDetail->size(), INVENTORY_MATCH_DATA.size());

    // 删掉中间库：第二次运行的明细只能来自数据中心样本，若实现仍回读中间库就会失败。
    ASSERT_TRUE(File::RemoveDir(sqliteDir, 0));

    // 第二次：新建 DataInventory 注入同一批数据的数据中心样本，设备号取自 device_0 目录名。
    const uint16_t deviceId = GetDeviceIdByDevicePath(device);
    ASSERT_EQ(deviceId, 0);
    auto samples = ToBandwidthSamples(INVENTORY_MATCH_DATA);
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(inventory.Inject(std::move(samples), deviceId));
    HBMProcessor inventoryProcessor(profile);
    ASSERT_TRUE(inventoryProcessor.Run(PROCESSOR_NAME_HBM));
    const auto inventoryDetail = inventory.GetPtr<std::vector<HbmData>>();
    ASSERT_NE(inventoryDetail, nullptr);

    // 行数、行序、每个字段都必须与中间库路径完全相等。
    ASSERT_EQ(dbDetail->size(), inventoryDetail->size());
    for (size_t i = 0; i < dbDetail->size(); ++i)
    {
        const auto& expected = dbDetail->at(i);
        const auto& actual = inventoryDetail->at(i);
        SCOPED_TRACE(i);
        EXPECT_EQ(expected.deviceId, actual.deviceId);
        EXPECT_EQ(expected.hbmId, actual.hbmId);
        EXPECT_EQ(expected.eventType, actual.eventType);
        EXPECT_EQ(expected.timestamp, actual.timestamp);
        EXPECT_DOUBLE_EQ(expected.bandWidth, actual.bandWidth);
    }
    EXPECT_TRUE(File::RemoveDir(profile, 0));
}

// 数据中心命中时明细直接来自样本，中间库不再参与；unknown 事件也照样保留在明细里。
TEST_F(HBMProcessorUTest, DetailFromInventorySkipsDbWhenOnlyUnknownEvents)
{
    DataInventory::GetInstance().Reset();
    const auto profile = File::PathJoin({HBM_DIR, "PROF_inventory_unknown"});
    const auto device = File::PathJoin({profile, DEVICE_SUFFIX});
    const auto sqliteDir = File::PathJoin({device, SQLITE});
    ASSERT_TRUE(File::CreateDir(profile));
    ASSERT_TRUE(File::CreateDir(device));
    ASSERT_TRUE(File::CreateDir(sqliteDir));
    HBMDB database;
    DBRunner runner(File::PathJoin({sqliteDir, DB_SUFFIX}));
    ASSERT_TRUE(runner.CreateTable(TABLE_NAME, database.GetTableCols(TABLE_NAME)));
    ASSERT_TRUE(runner.InsertData(TABLE_NAME, HbmDataFormat{{0, 1701069323852824000.0, 7, 2, "unknown"}}));

    const uint16_t deviceId = GetDeviceIdByDevicePath(device);
    ASSERT_EQ(deviceId, 0);
    auto samples = ToBandwidthSamples(HbmDataFormat{{0, 1701069323853824000.0, 9, 3, "unknown"}});
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(inventory.Inject(std::move(samples), deviceId));

    HBMProcessor processor(profile);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_HBM));
    const auto detail = inventory.GetPtr<std::vector<HbmData>>();
    ASSERT_NE(detail, nullptr);
    // 只应有数据中心的那一条样本：若仍回读中间库，会多出中间库里的那条 unknown 记录。
    ASSERT_EQ(detail->size(), 1UL);
    EXPECT_EQ("unknown", detail->at(0).eventType);
    EXPECT_DOUBLE_EQ(9, detail->at(0).bandWidth);
    EXPECT_TRUE(File::RemoveDir(profile, 0));
}
