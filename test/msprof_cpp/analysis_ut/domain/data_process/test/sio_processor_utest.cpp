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
#include "analysis/csrc/domain/data_process/system/sio_processor.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"
#include "reserve_mock_utils.h"

using namespace Analysis::Domain;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Common;
using namespace Analysis;

namespace
{
const int DEPTH = 0;
const std::string SIO_DIR = "./sio";
const std::string DEVICE_SUFFIX = "device_0";
const std::string DB_SUFFIX = "sio.db";
const std::string PROF_DIR = File::PathJoin({SIO_DIR, "./PROF_0"});
const std::string TABLE_NAME = "Sio";
// die_id, req_rx, rsp_rx, snp_rx, dat_rx, req_tx, rsp_tx, snp_tx, dat_tx, timestamp
using SioDataFormat = std::vector<
    std::tuple<uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, double>>;
;
const SioDataFormat SIO_DATA = {{0, 70781, 69062, 0, 68889, 1776, 4069, 775, 2784, 38626510749920.817},
                                {1, 1355, 5017, 407, 2800, 37082, 136926, 0, 34704, 38626510749920.817},
                                {0, 70622, 69165, 1, 68980, 1658, 3517, 1177, 2629, 38626551718192.833},
                                {1, 1197, 5147, 436, 2570, 37010, 136822, 2, 34665, 38626551718192.833},
                                {0, 70860, 69384, 0, 69140, 656, 3053, 1387, 2669, 38626592686344.825},
                                {1, 1197, 3667, 252, 2125, 36176, 136729, 1, 34637, 38626592686344.825}};

// 数据中心命中用例自己建立 device_info 的 mock，保证每个用例可单独运行、不依赖其它用例残留的 mock
nlohmann::json MakeSioDeviceInfo()
{
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069323851824"},
        {"endCollectionTimeEnd", "1701069338041681"},
        {"startClockMonotonicRaw", "36470610791630"},
        {"hostMonotonic", "36471130547330"},
        {"devMonotonic", "36471130547330"},
        {"platform_version", "5"},
        {"CPU", {{{"Frequency", "100.000000"}}}},
    };
    return record;
}

void StubSioDeviceInfo()
{
    nlohmann::json record = MakeSioDeviceInfo();
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
}

// 中间库行(acc_id, req_rx, rsp_rx, snp_rx, dat_rx, req_tx, rsp_tx, snp_tx, dat_tx, timestamp)
// -> 数据中心交接结构体；字段序与 LoadData/ToSamples 一致，保证两条路径输入完全相同。
std::vector<HalSioBandwidthRow> ToSioSamples(const SioDataFormat &rows)
{
    std::vector<HalSioBandwidthRow> samples;
    samples.reserve(rows.size());
    for (const auto &row : rows)
    {
        HalSioBandwidthRow sample;
        sample.accId = std::get<0>(row);
        sample.timestamp = std::get<9>(row);
        sample.bandwidth[0] = std::get<1>(row);
        sample.bandwidth[1] = std::get<2>(row);
        sample.bandwidth[2] = std::get<3>(row);
        sample.bandwidth[3] = std::get<4>(row);
        sample.bandwidth[4] = std::get<5>(row);
        sample.bandwidth[5] = std::get<6>(row);
        sample.bandwidth[6] = std::get<7>(row);
        sample.bandwidth[7] = std::get<8>(row);
        samples.emplace_back(sample);
    }
    return samples;
}
}  // namespace

class SioProcessorUTest : public testing::Test
{
   protected:
    static void SetUpTestCase()
    {
        GlobalMockObject::verify();
        EXPECT_TRUE(File::CreateDir(SIO_DIR));
        EXPECT_TRUE(File::CreateDir(PROF_DIR));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_DIR, DEVICE_SUFFIX})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_DIR, DEVICE_SUFFIX, SQLITE})));
        EXPECT_TRUE(CreateSioDB(File::PathJoin({PROF_DIR, DEVICE_SUFFIX, SQLITE, DB_SUFFIX})));
        nlohmann::json record = {
            {"startCollectionTimeBegin", "1701069323851824"},
            {"endCollectionTimeEnd", "1701069338041681"},
            {"startClockMonotonicRaw", "36470610791630"},
            {"hostMonotonic", "36471130547330"},
            {"devMonotonic", "36471130547330"},
            {"platform_version", "5"},
            {"CPU", {{{"Frequency", "100.000000"}}}},
        };
        MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    }

    static bool CreateSioDB(const std::string& dbPath)
    {
        std::shared_ptr<SioDB> database;
        MAKE_SHARED0_RETURN_VALUE(database, SioDB, false);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VALUE(dbRunner, DBRunner, false, dbPath);
        EXPECT_TRUE(dbRunner->CreateTable(TABLE_NAME, database->GetTableCols(TABLE_NAME)));
        EXPECT_TRUE(dbRunner->InsertData(TABLE_NAME, SIO_DATA));
        return true;
    }

    static void TearDownTestCase()
    {
        EXPECT_TRUE(File::RemoveDir(SIO_DIR, DEPTH));
        GlobalMockObject::verify();
    }
};

TEST_F(SioProcessorUTest, TestRunShouldReturnTrueWhenRunSuccess)
{
    DataInventory::GetInstance().Reset();
    auto processor = SioProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_SIO));
}

TEST_F(SioProcessorUTest, TestRunShouldReturnFalseWhenProcessorFail)
{
    DataInventory::GetInstance().Reset();
    auto processor = SioProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_SIO));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();
    // make DBRunner shared ptr failed
    MOCKER_CPP(&DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_SIO));
    MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();
    // db里面表不存在
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).stubs().will(returnValue(CHECK_FAILED));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_SIO));
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).reset();

    MOCKER_CPP(&DataProcessor::SaveToDataInventory<SioData>).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_SIO));
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<SioData>).reset();
}

TEST_F(SioProcessorUTest, TestRunDataShouldReturnFalseWhenProcessDataFailed)
{
    DataInventory::GetInstance().Reset();
    auto processor = SioProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    // LoadData failed
    MOCKER_CPP(&SioProcessor::OriSioData::empty).stubs().will(returnValue(true));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_SIO));
    MOCKER_CPP(&SioProcessor::OriSioData::empty).reset();
    // Reserve failed
    Analysis::Test::StubReserveFailureForVector<std::vector<SioData>>();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_SIO));
    Analysis::Test::ResetReserveFailureForVector<std::vector<SioData>>();
}

TEST_F(SioProcessorUTest, TestRunShouldReturnFalseWhenProcessSingleDeviceFailed)
{
    DataInventory::GetInstance().Reset();
    auto processor = SioProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();

    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).stubs().will(returnValue(static_cast<uint16_t>(INVALID_DEVICE_ID)));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_SIO));
    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).reset();
}

TEST_F(SioProcessorUTest, TestRunShouldSetNameFromSeriesMapForStars)
{
    DataInventory::GetInstance().Reset();
    auto processor = SioProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_SIO));
    auto res = dataInventory.GetPtr<std::vector<SioData>>();
    ASSERT_NE(res, nullptr);
    ASSERT_GT(res->size(), 0);
    for (const auto& data : *res)
    {
        if (data.dieId == 0)
        {
            EXPECT_EQ(data.name, "die 0");
        }
    }
}

TEST_F(SioProcessorUTest, TestRunShouldSetNameFromSeriesMapForV5)
{
    DataInventory::GetInstance().Reset();
    // 清理SetUpTestCase里的mock
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069323851824"},
        {"endCollectionTimeEnd", "1701069338041681"},
        {"startClockMonotonicRaw", "36470610791630"},
        {"hostMonotonic", "36471130547330"},
        {"devMonotonic", "36471130547330"},
        {"platform_version", "15"},
        {"CPU", {{{"Frequency", "100.000000"}}}},
    };
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    auto processor = SioProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_SIO));
    auto res = dataInventory.GetPtr<std::vector<SioData>>();
    ASSERT_NE(res, nullptr);
    ASSERT_GT(res->size(), 0);
    for (const auto& data : *res)
    {
        if (data.dieId == 0)
        {
            EXPECT_EQ(data.name, "D-DIE0");
        }
    }
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
}

TEST_F(SioProcessorUTest, TestRunShouldSetNameFromSeriesMapForOtherThenGetNullptr)
{
    DataInventory::GetInstance().Reset();
    // 清理SetUpTestCase里的mock
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069323851824"},
        {"endCollectionTimeEnd", "1701069338041681"},
        {"startClockMonotonicRaw", "36470610791630"},
        {"hostMonotonic", "36471130547330"},
        {"devMonotonic", "36471130547330"},
        {"platform_version", "4"},
        {"CPU", {{{"Frequency", "100.000000"}}}},
    };
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    auto processor = SioProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_SIO));
    auto res = dataInventory.GetPtr<std::vector<SioData>>();
    ASSERT_EQ(res, nullptr);
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
}

// P0：数据中心命中路径与中间库回退路径的输出必须逐字段一致
TEST_F(SioProcessorUTest, InventoryHitMatchesDbPath)
{
    DataInventory::GetInstance().Reset();
    StubSioDeviceInfo();
    // 1) 中间库回退路径基线
    SioProcessor dbProcessor(PROF_DIR);
    DataInventory& dbInventory = DataInventory::GetInstance();
    dbInventory.Reset();
    ASSERT_TRUE(dbProcessor.Run(PROCESSOR_NAME_SIO));
    const auto dbData = dbInventory.GetPtr<std::vector<SioData>>();
    ASSERT_NE(nullptr, dbData);
    ASSERT_FALSE(dbData->empty());

    // 2) 数据中心命中路径：注入与中间库完全相同的数据
    const std::string devicePath = File::PathJoin({PROF_DIR, DEVICE_SUFFIX});
    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    ASSERT_EQ(static_cast<uint16_t>(0), deviceId);
    auto samples = std::make_shared<std::vector<HalSioBandwidthRow>>(ToSioSamples(SIO_DATA));
    DataInventory& dcInventory = DataInventory::GetInstance();
    dcInventory.Reset();
    ASSERT_TRUE(dcInventory.Inject(std::move(samples), deviceId));
    SioProcessor dcProcessor(PROF_DIR);
    ASSERT_TRUE(dcProcessor.Run(PROCESSOR_NAME_SIO));
    const auto dcData = dcInventory.GetPtr<std::vector<SioData>>();
    ASSERT_NE(nullptr, dcData);

    ASSERT_EQ(dbData->size(), dcData->size());
    for (std::size_t i = 0; i < dbData->size(); ++i)
    {
        const auto &expected = dbData->at(i);
        const auto &actual = dcData->at(i);
        EXPECT_EQ(expected.timestamp, actual.timestamp);
        EXPECT_EQ(expected.deviceId, actual.deviceId);
        EXPECT_EQ(expected.dieId, actual.dieId);
        EXPECT_DOUBLE_EQ(expected.reqRxBandwidth, actual.reqRxBandwidth);
        EXPECT_DOUBLE_EQ(expected.rspRxBandwidth, actual.rspRxBandwidth);
        EXPECT_DOUBLE_EQ(expected.snpRxBandwidth, actual.snpRxBandwidth);
        EXPECT_DOUBLE_EQ(expected.datRxBandwidth, actual.datRxBandwidth);
        EXPECT_DOUBLE_EQ(expected.reqTxBandwidth, actual.reqTxBandwidth);
        EXPECT_DOUBLE_EQ(expected.rspTxBandwidth, actual.rspTxBandwidth);
        EXPECT_DOUBLE_EQ(expected.snpTxBandwidth, actual.snpTxBandwidth);
        EXPECT_DOUBLE_EQ(expected.datTxBandwidth, actual.datTxBandwidth);
        EXPECT_EQ(expected.name, actual.name);
    }
}

// P1：注入命中后即使中间库文件不存在，Run 仍应成功且输出非空（证明没有依赖 DB）
TEST_F(SioProcessorUTest, InventoryHitOmitsDbRead)
{
    DataInventory::GetInstance().Reset();
    StubSioDeviceInfo();
    const std::string profPath = File::PathJoin({SIO_DIR, "PROF_inventory_hit_no_db"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_SUFFIX});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    // 故意不建 sqlite/sio.db
    const std::string dbPath = File::PathJoin({devicePath, SQLITE, DB_SUFFIX});
    ASSERT_FALSE(File::Exist(dbPath));

    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    auto samples = std::make_shared<std::vector<HalSioBandwidthRow>>(ToSioSamples(SIO_DATA));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(inventory.Inject(std::move(samples), deviceId));

    SioProcessor processor(profPath);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_SIO));
    const auto data = inventory.GetPtr<std::vector<SioData>>();
    ASSERT_NE(nullptr, data);
    ASSERT_FALSE(data->empty());
    for (const auto &item : *data)
    {
        EXPECT_EQ(deviceId, item.deviceId);
    }
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}
