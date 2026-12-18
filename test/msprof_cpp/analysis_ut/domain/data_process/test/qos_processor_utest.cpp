/*
 * -------------------------------------------------------------------------
 * This file is part of the MindStudio project.
 * Copyright (c) 2025 Huawei Technologies Co.,Ltd.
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

#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"
#include "analysis/csrc/domain/data_process/system/qos_processor.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/application/database/db_constant.h"
#include "reserve_mock_utils.h"

using namespace Analysis::Domain;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Common;
using namespace Analysis;

namespace {
const int DEPTH = 0;
const std::string QOS_DIR = "./qos";
const std::string DEVICE_SUFFIX = "device_0";
const std::string DB_SUFFIX = "qos.db";
const std::string PROF_DIR = File::PathJoin({QOS_DIR, "./PROF_0"});
const std::string TABLE_NAME = "QosBwData";
const OriQosData QOS_DATA = {
    {120332804861006.51, 0, 217, 0, 555, 0, 0, 0, 0, 0, 0, 0},
    {120332804960128.49, 0, 220, 0, 530, 0, 0, 0, 0, 0, 0, 0},
    {120332805060230.49, 1, 220, 0, 566, 0, 0, 0, 0, 0, 0, 0},
    {120332805160232.488, 1, 227, 0, 456, 0, 0, 0, 0, 0, 0, 0},
    {120332805260134.484, 1, 238, 0, 741, 0, 0, 0, 0, 0, 0, 0}
};

// 数据中心命中用例自己建立 device_info 的 mock，保证每个用例可单独运行、不依赖其它用例残留的 mock
nlohmann::json MakeQosDeviceInfo(const std::string &platformVersion)
{
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069323851824"},
        {"endCollectionTimeEnd", "1701069338041681"},
        {"startClockMonotonicRaw", "36470610791630"},
        {"hostMonotonic", "36471130547330"},
        {"devMonotonic", "36471130547330"},
        {"platform_version", platformVersion},
        {"CPU", {{{"Frequency", "100.000000"}}}},
    };
    return record;
}

void StubQosDeviceInfo(const std::string &platformVersion)
{
    nlohmann::json record = MakeQosDeviceInfo(platformVersion);
    MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
}

// V4：中间库查询用字面量 -1 覆盖 die_id，数据中心等价数据同样取 -1；
// 中间库列序 timestamp, die_id, bw1..bw10 -> metrics[0..9]
std::vector<HalQosBwData> ToQosV4Samples(const OriQosData &rows)
{
    std::vector<HalQosBwData> samples;
    samples.reserve(rows.size());
    for (const auto &row : rows)
    {
        HalQosBwData sample;
        sample.timestamp = std::get<0>(row);
        sample.dieId = -1;
        sample.metrics[0] = std::get<2>(row);
        sample.metrics[1] = std::get<3>(row);
        sample.metrics[2] = std::get<4>(row);
        sample.metrics[3] = std::get<5>(row);
        sample.metrics[4] = std::get<6>(row);
        sample.metrics[5] = std::get<7>(row);
        sample.metrics[6] = std::get<8>(row);
        sample.metrics[7] = std::get<9>(row);
        sample.metrics[8] = std::get<10>(row);
        sample.metrics[9] = std::get<11>(row);
        samples.emplace_back(sample);
    }
    return samples;
}

// V6：中间库列序 timestamp, die_id, bw1..bw10；publisher 把 10 列 metrics 原样发布成 QosProfileBwData，
// 而 FormatData 的 V6 分支只消费 metrics[2..9]（对应 bw3~bw10），bw9/bw10 输出置零。
std::vector<QosProfileBwData> ToQosV6Samples(const OriQosData &rows)
{
    std::vector<QosProfileBwData> samples;
    samples.reserve(rows.size());
    for (const auto &row : rows)
    {
        QosProfileBwData sample;
        sample.timestamp = std::get<0>(row);
        sample.dieId = std::get<1>(row);
        sample.metrics[0] = std::get<2>(row);
        sample.metrics[1] = std::get<3>(row);
        sample.metrics[2] = std::get<4>(row);
        sample.metrics[3] = std::get<5>(row);
        sample.metrics[4] = std::get<6>(row);
        sample.metrics[5] = std::get<7>(row);
        sample.metrics[6] = std::get<8>(row);
        sample.metrics[7] = std::get<9>(row);
        sample.metrics[8] = std::get<10>(row);
        sample.metrics[9] = std::get<11>(row);
        samples.emplace_back(sample);
    }
    return samples;
}
}

class QosProcessorUTest : public testing::Test {
protected:
    static void SetUpTestCase()
    {
        GlobalMockObject::verify();
        EXPECT_TRUE(File::CreateDir(QOS_DIR));
        EXPECT_TRUE(File::CreateDir(PROF_DIR));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_DIR, DEVICE_SUFFIX})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_DIR, DEVICE_SUFFIX, SQLITE})));
        EXPECT_TRUE(CreateQosDB(File::PathJoin({PROF_DIR, DEVICE_SUFFIX, SQLITE, DB_SUFFIX})));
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

    static bool CreateQosDB(const std::string& dbPath)
    {
        std::shared_ptr<QosDB> database;
        MAKE_SHARED0_RETURN_VALUE(database, QosDB, false);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VALUE(dbRunner, DBRunner, false, dbPath);
        EXPECT_TRUE(dbRunner->CreateTable(TABLE_NAME, database->GetTableCols(TABLE_NAME)));
        EXPECT_TRUE(dbRunner->InsertData(TABLE_NAME, QOS_DATA));
        return true;
    }

    static void TearDownTestCase()
    {
        EXPECT_TRUE(File::RemoveDir(QOS_DIR, DEPTH));
        GlobalMockObject::verify();
    }
};

TEST_F(QosProcessorUTest, TestRunShouldReturnTrueWhenRunSuccess)
{
    DataInventory::GetInstance().Reset();
    auto processor = QosProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_QOS));
}

TEST_F(QosProcessorUTest, TestRunShouldReturnFalseWhenProcessorFail)
{
    DataInventory::GetInstance().Reset();
    auto processor = QosProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&Context::GetProfTimeRecordInfo)
        .stubs()
        .will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_QOS));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();
    // make DBRunner shared ptr failed
    MOCKER_CPP(&DBInfo::ConstructDBRunner)
        .stubs()
        .will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_QOS));
    MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();
    // db里面表不存在
    MOCKER_CPP(&DataProcessor::CheckPathAndTable)
        .stubs()
        .will(returnValue(CHECK_FAILED));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_QOS));
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).reset();

    MOCKER_CPP(&DataProcessor::SaveToDataInventory<QosData>).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_QOS));
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<QosData>).reset();
}

TEST_F(QosProcessorUTest, TestRunShouldReturnFalseWhenProcessDataFailed)
{
    DataInventory::GetInstance().Reset();
    auto processor = QosProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    // LoadData failed
    MOCKER_CPP(&OriQosData::empty).stubs().will(returnValue(true));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_QOS));
    MOCKER_CPP(&OriQosData::empty).reset();
    // Reserve failed
    Analysis::Test::StubReserveFailureForVector<std::vector<QosData>>();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_QOS));
    Analysis::Test::ResetReserveFailureForVector<std::vector<QosData>>();
}

TEST_F(QosProcessorUTest, TestRunShouldReturnFalseWhenProcessSingleDeviceFailed)
{
    DataInventory::GetInstance().Reset();
    auto processor = QosProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();

    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).stubs().will(returnValue(static_cast<uint16_t>(INVALID_DEVICE_ID)));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_QOS));
    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).reset();
}

TEST_F(QosProcessorUTest, TestRunShouldReturnTrueWhenV6Platform)
{
    DataInventory::GetInstance().Reset();
    GlobalMockObject::verify();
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

    auto processor = QosProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_QOS));

    auto res = dataInventory.GetPtr<std::vector<QosData>>();
    ASSERT_NE(nullptr, res);
    ASSERT_FALSE(res->empty());
    ASSERT_EQ(5U, res->size());
    std::vector<uint32_t> expectedBw3 = {555, 530, 566, 456, 741};
    std::vector<uint32_t> expectedDieId = {0, 0, 1, 1, 1};
    for (size_t i = 0; i < res->size(); i++) {
        EXPECT_EQ(expectedDieId[i], (*res)[i].dieId);
        EXPECT_EQ(expectedBw3[i], (*res)[i].bw1);
    }
}

// P0：V4 数据中心命中路径（HalQosBwData）与中间库回退路径的输出必须逐字段一致
TEST_F(QosProcessorUTest, InventoryHitMatchesDbPath)
{
    DataInventory::GetInstance().Reset();
    StubQosDeviceInfo("5");
    // 1) 中间库回退路径基线
    QosProcessor dbProcessor(PROF_DIR);
    DataInventory& dbInventory = DataInventory::GetInstance();
    dbInventory.Reset();
    ASSERT_TRUE(dbProcessor.Run(PROCESSOR_NAME_QOS));
    const auto dbData = dbInventory.GetPtr<std::vector<QosData>>();
    ASSERT_NE(nullptr, dbData);
    ASSERT_EQ(QOS_DATA.size(), dbData->size());

    // 2) 数据中心命中路径：注入与中间库查询等价的数据
    const std::string devicePath = File::PathJoin({PROF_DIR, DEVICE_SUFFIX});
    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    ASSERT_EQ(static_cast<uint16_t>(0), deviceId);
    auto samples = std::make_shared<std::vector<HalQosBwData>>(ToQosV4Samples(QOS_DATA));
    DataInventory& dcInventory = DataInventory::GetInstance();
    dcInventory.Reset();
    ASSERT_TRUE(dcInventory.Inject(std::move(samples), deviceId));
    QosProcessor dcProcessor(PROF_DIR);
    ASSERT_TRUE(dcProcessor.Run(PROCESSOR_NAME_QOS));
    const auto dcData = dcInventory.GetPtr<std::vector<QosData>>();
    ASSERT_NE(nullptr, dcData);

    ASSERT_EQ(dbData->size(), dcData->size());
    for (std::size_t i = 0; i < dbData->size(); ++i)
    {
        const auto &expected = dbData->at(i);
        const auto &actual = dcData->at(i);
        EXPECT_EQ(expected.timestamp, actual.timestamp);
        EXPECT_EQ(expected.deviceId, actual.deviceId);
        EXPECT_EQ(expected.dieId, actual.dieId);
        EXPECT_EQ(expected.bw1, actual.bw1);
        EXPECT_EQ(expected.bw2, actual.bw2);
        EXPECT_EQ(expected.bw3, actual.bw3);
        EXPECT_EQ(expected.bw4, actual.bw4);
        EXPECT_EQ(expected.bw5, actual.bw5);
        EXPECT_EQ(expected.bw6, actual.bw6);
        EXPECT_EQ(expected.bw7, actual.bw7);
        EXPECT_EQ(expected.bw8, actual.bw8);
        EXPECT_EQ(expected.bw9, actual.bw9);
        EXPECT_EQ(expected.bw10, actual.bw10);
    }
}

// P1：注入命中后即使中间库文件不存在，Run 仍应成功且输出非空（证明没有依赖 DB）
TEST_F(QosProcessorUTest, InventoryHitOmitsDbRead)
{
    DataInventory::GetInstance().Reset();
    StubQosDeviceInfo("5");
    const std::string profPath = File::PathJoin({QOS_DIR, "PROF_inventory_hit_no_db"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_SUFFIX});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    // 故意不建 sqlite/qos.db
    const std::string dbPath = File::PathJoin({devicePath, SQLITE, DB_SUFFIX});
    ASSERT_FALSE(File::Exist(dbPath));

    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    auto samples = std::make_shared<std::vector<HalQosBwData>>(ToQosV4Samples(QOS_DATA));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(inventory.Inject(std::move(samples), deviceId));

    QosProcessor processor(profPath);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_QOS));
    const auto res = inventory.GetPtr<std::vector<QosData>>();
    ASSERT_NE(nullptr, res);
    ASSERT_EQ(QOS_DATA.size(), res->size());
    for (const auto &item : *res)
    {
        EXPECT_EQ(deviceId, item.deviceId);
    }
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}

// P0（V6）：V6 平台改用 QosProfileBwData 注入，输出需与中间库回退路径逐字段一致；
// 基线取完后把中间库目录删掉，同一用例内同时证明 V6 命中后不再读库。
TEST_F(QosProcessorUTest, InventoryHitMatchesDbPathForV6)
{
    DataInventory::GetInstance().Reset();
    StubQosDeviceInfo("15");
    const std::string profPath = File::PathJoin({QOS_DIR, "PROF_inventory_hit_v6"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_SUFFIX});
    const std::string sqlitePath = File::PathJoin({devicePath, SQLITE});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    ASSERT_TRUE(File::CreateDir(sqlitePath));
    auto database = std::make_shared<QosDB>();
    DBRunner runner(File::PathJoin({sqlitePath, DB_SUFFIX}));
    ASSERT_TRUE(runner.CreateTable(TABLE_NAME, database->GetTableCols(TABLE_NAME)));
    ASSERT_TRUE(runner.InsertData(TABLE_NAME, QOS_DATA));

    // 1) 中间库回退路径基线（V6 查询只取 timestamp、die_id、bw3~bw10）
    QosProcessor dbProcessor(profPath);
    DataInventory& dbInventory = DataInventory::GetInstance();
    dbInventory.Reset();
    ASSERT_TRUE(dbProcessor.Run(PROCESSOR_NAME_QOS));
    const auto dbData = dbInventory.GetPtr<std::vector<QosData>>();
    ASSERT_NE(nullptr, dbData);
    ASSERT_EQ(QOS_DATA.size(), dbData->size());

    // 2) 删掉中间库，只保留数据中心数据
    ASSERT_TRUE(File::RemoveDir(sqlitePath, 0));
    ASSERT_FALSE(File::Exist(File::PathJoin({sqlitePath, DB_SUFFIX})));
    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    ASSERT_EQ(static_cast<uint16_t>(0), deviceId);
    auto samples = std::make_shared<std::vector<QosProfileBwData>>(ToQosV6Samples(QOS_DATA));
    DataInventory& dcInventory = DataInventory::GetInstance();
    dcInventory.Reset();
    ASSERT_TRUE(dcInventory.Inject(std::move(samples), deviceId));
    QosProcessor dcProcessor(profPath);
    EXPECT_TRUE(dcProcessor.Run(PROCESSOR_NAME_QOS));
    const auto dcData = dcInventory.GetPtr<std::vector<QosData>>();
    ASSERT_NE(nullptr, dcData);

    ASSERT_EQ(dbData->size(), dcData->size());
    for (std::size_t i = 0; i < dbData->size(); ++i)
    {
        const auto &expected = dbData->at(i);
        const auto &actual = dcData->at(i);
        EXPECT_EQ(expected.timestamp, actual.timestamp);
        EXPECT_EQ(expected.deviceId, actual.deviceId);
        EXPECT_EQ(expected.dieId, actual.dieId);
        EXPECT_EQ(expected.bw1, actual.bw1);
        EXPECT_EQ(expected.bw2, actual.bw2);
        EXPECT_EQ(expected.bw3, actual.bw3);
        EXPECT_EQ(expected.bw4, actual.bw4);
        EXPECT_EQ(expected.bw5, actual.bw5);
        EXPECT_EQ(expected.bw6, actual.bw6);
        EXPECT_EQ(expected.bw7, actual.bw7);
        EXPECT_EQ(expected.bw8, actual.bw8);
        EXPECT_EQ(expected.bw9, actual.bw9);
        EXPECT_EQ(expected.bw10, actual.bw10);
    }
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}
