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
#include "analysis/csrc/domain/data_process/system/ub_processor.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/domain/services/persistence/device/ub_persistence.h"
#include "analysis/csrc/infrastructure/db/include/database.h"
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
const std::string BASE_PATH = "./ub_processor_data";
const std::string DEVICE_SUFFIX = "device_0";
const std::string DB_NAME = "ub.db";
const std::string TABLE_NAME = "UBBwData";
const std::string PROF_PATH_A = File::PathJoin({BASE_PATH, "PROF_000001_20231125090304037_02333394MBJNQLKJ"});
const std::string SQLITE_SUFFIX = "sqlite";

using OriUbFormat = std::vector<UbBwRow>;
using ProcessedFormat = std::vector<UbData>;

OriUbFormat DATA_A{{0, 0, 3758215093862910, 100, 200, 1000, 0, 0, 0, 0, 0, 2000, 0, 0, 0, 0, 0},
                   {0, 1, 3758215114581640, 150, 250, 1500, 0, 0, 0, 0, 0, 2500, 0, 0, 0, 0, 0}};

// 中间库行(device_id, port_id, time_stamp 及 14 列 metrics) -> 数据中心交接结构体。
// 与 ub_processor.cpp 的 ToSamples 列序一致：metrics[0]=udma_rx_bind、metrics[1]=udma_tx_bind、
// metrics[2]=rx_port_band_width、metrics[8]=tx_port_band_width。
std::vector<HalUbBwData> ToUbSamples(const OriUbFormat &rows)
{
    std::vector<HalUbBwData> samples;
    samples.reserve(rows.size());
    for (const auto &row : rows)
    {
        HalUbBwData sample;
        sample.deviceId = std::get<0>(row);
        sample.portId = std::get<1>(row);
        sample.timestamp = std::get<2>(row);
        sample.metrics[0] = std::get<3>(row);
        sample.metrics[1] = std::get<4>(row);
        sample.metrics[2] = std::get<5>(row);
        sample.metrics[8] = std::get<11>(row);
        samples.emplace_back(sample);
    }
    return samples;
}
}  // namespace

class UbProcessorUTest : public testing::Test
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
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE_SUFFIX})));
        CreateUbData(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE_SUFFIX, DB_NAME}), DATA_A);
        nlohmann::json record = {
            {"startCollectionTimeBegin", "1701069323851824"},
            {"endCollectionTimeEnd", "1701069338041681"},
            {"startClockMonotonicRaw", "36470610791630"},
            {"hostMonotonic", "36471130547330"},
            {"devMonotonic", "36471130547330"},
            {"CPU", {{{"Frequency", "100.000000"}}}},
        };
        MOCKER_CPP(&Analysis::Domain::Environment::Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    }
    virtual void TearDown()
    {
        EXPECT_TRUE(File::RemoveDir(BASE_PATH, DEPTH));
        MOCKER_CPP(&Analysis::Domain::Environment::Context::GetInfoByDeviceId).reset();
    }
    static void CreateUbData(const std::string& dbPath, OriUbFormat data)
    {
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dbPath);
        dbRunner->CreateTable(TABLE_NAME, Analysis::Infra::UbDB().GetTableCols("UBBwData"));
        if (!data.empty())
        {
            dbRunner->InsertData(TABLE_NAME, data);
        }
    }
};

TEST_F(UbProcessorUTest, TestRunShouldReturnTrueWhenProcessorRunSuccess)
{
    auto processor = UbProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_UB));
    auto res = dataInventory.GetPtr<ProcessedFormat>();
    EXPECT_EQ(DATA_A.size(), res->size());
}

TEST_F(UbProcessorUTest, TestRunShouldReturnFalseWhenGetClockMonotonicRawFailed)
{
    auto processor = UbProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetClockMonotonicRaw).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_UB));
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetClockMonotonicRaw).reset();
}

TEST_F(UbProcessorUTest, TestRunShouldReturnFalseWhenGetProfTimeRecordInfoFailed)
{
    auto processor = UbProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetProfTimeRecordInfo).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_UB));
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetProfTimeRecordInfo).reset();
}

TEST_F(UbProcessorUTest, TestRunShouldReturnFalseWhenConstructDBRunnerFailed)
{
    auto processor = UbProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_UB));
    MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();
}

TEST_F(UbProcessorUTest, TestRunShouldReturnTrueWhenDbFileNotExist)
{
    auto processor = UbProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&Utils::File::Exist).stubs().will(returnValue(false));
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_UB));
    MOCKER_CPP(&Utils::File::Exist).reset();
}

TEST_F(UbProcessorUTest, TestRunShouldReturnFalseWhenFileReaderCheckFailed)
{
    auto processor = UbProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&Utils::FileReader::Check).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_UB));
    MOCKER_CPP(&Utils::FileReader::Check).reset();
}

TEST_F(UbProcessorUTest, TestRunShouldReturnFalseWhenSaveToDataInventoryFailed)
{
    auto processor = UbProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<UbData>).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_UB));
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<UbData>).reset();
}

TEST_F(UbProcessorUTest, TestRunShouldReturnFalseWhenReserveFailed)
{
    StubReserveFailureForVector<ProcessedFormat>();
    auto processor = UbProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_UB));
    ResetReserveFailureForVector<ProcessedFormat>();
}

TEST_F(UbProcessorUTest, TestRunShouldReturnTrueWhenNoDeviceFound)
{
    std::vector<std::string> emptyList;
    MOCKER_CPP(&Utils::File::GetFilesWithPrefix).stubs().will(returnValue(emptyList));
    auto processor = UbProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_UB));
    MOCKER_CPP(&Utils::File::GetFilesWithPrefix).reset();
}

TEST_F(UbProcessorUTest, TestRunShouldReturnFalseWhenLoadUbDataReturnsEmpty)
{
    auto processor = UbProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    // Recreate DB with empty data so LoadUbData returns empty
    if (File::Check(BASE_PATH))
    {
        File::RemoveDir(BASE_PATH, DEPTH);
    }
    File::CreateDir(BASE_PATH);
    File::CreateDir(PROF_PATH_A);
    File::CreateDir(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX}));
    File::CreateDir(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE_SUFFIX}));
    CreateUbData(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE_SUFFIX, DB_NAME}), OriUbFormat{});
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_UB));
}

TEST_F(UbProcessorUTest, TestRunShouldKeepColumnMappingOfUbData)
{
    auto processor = UbProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_UB));
    auto res = dataInventory.GetPtr<ProcessedFormat>();
    ASSERT_NE(nullptr, res);
    ASSERT_EQ(DATA_A.size(), res->size());
    // UBBwData 表列序为 device_id, port_id, time_stamp, udma_rx_bind, udma_tx_bind, rx_port_band_width,
    // rx_packet_rate, rx_bytes, rx_packets, rx_errors, rx_dropped, tx_port_band_width, ...
    // 故 DATA_A 的索引 3/4/5/11 依次对应 udma_rx_bind/udma_tx_bind/rx_port_band_width/tx_port_band_width
    EXPECT_EQ(0, res->at(0).deviceId);
    EXPECT_EQ(0, res->at(0).portId);
    EXPECT_EQ(100u, res->at(0).udmaRxBind);
    EXPECT_EQ(200u, res->at(0).udmaTxBind);
    EXPECT_EQ(1000u, res->at(0).rxPortBandWidth);
    EXPECT_EQ(2000u, res->at(0).txPortBandWidth);
    EXPECT_EQ(0, res->at(1).deviceId);
    EXPECT_EQ(1, res->at(1).portId);
    EXPECT_EQ(150u, res->at(1).udmaRxBind);
    EXPECT_EQ(250u, res->at(1).udmaTxBind);
    EXPECT_EQ(1500u, res->at(1).rxPortBandWidth);
    EXPECT_EQ(2500u, res->at(1).txPortBandWidth);
}

TEST_F(UbProcessorUTest, TestRunShouldConvertTimeStampToLocalTime)
{
    auto processor = UbProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_UB));
    auto res = dataInventory.GetPtr<ProcessedFormat>();
    ASSERT_NE(nullptr, res);
    ASSERT_EQ(DATA_A.size(), res->size());
    // timestamp = time_stamp(us) * MS_TO_US(1000) + hostMonotonic + (startTimeNs - baseTimeNs)
    // 中间结果已达 1e18 量级，double 转换会引入百 ns 级误差，故绝对时间只校验量级，换算比例用行间差值断言
    EXPECT_GT(res->at(0).timestamp, 1600000000000000000ULL);
    // 两行 time_stamp 相差 20718730us，换算后应为 20718730000ns
    constexpr double EXPECTED_DELTA_NS = 20718730000.0;
    constexpr double TOLERANCE_NS = 4096.0;
    EXPECT_LT(res->at(0).timestamp, res->at(1).timestamp);
    EXPECT_NEAR(EXPECTED_DELTA_NS, static_cast<double>(res->at(1).timestamp - res->at(0).timestamp), TOLERANCE_NS);
}

// P0：数据中心命中路径与中间库回退路径的输出必须逐字段一致
TEST_F(UbProcessorUTest, InventoryHitMatchesDbPath)
{
    // 1) 中间库回退路径基线（SetUp 已建好 ub.db/UBBwData 与 device_info mock）
    UbProcessor dbProcessor(PROF_PATH_A);
    DataInventory& dbInventory = DataInventory::GetInstance();
    dbInventory.Reset();
    ASSERT_TRUE(dbProcessor.Run(PROCESSOR_NAME_UB));
    const auto dbData = dbInventory.GetPtr<ProcessedFormat>();
    ASSERT_NE(nullptr, dbData);
    ASSERT_EQ(DATA_A.size(), dbData->size());

    // 2) 数据中心命中路径：注入与中间库完全相同的数据
    const std::string devicePath = File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX});
    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    ASSERT_EQ(static_cast<uint16_t>(0), deviceId);
    auto samples = std::make_shared<std::vector<HalUbBwData>>(ToUbSamples(DATA_A));
    DataInventory& dcInventory = DataInventory::GetInstance();
    dcInventory.Reset();
    ASSERT_TRUE(dcInventory.Inject(std::move(samples), deviceId));
    UbProcessor dcProcessor(PROF_PATH_A);
    ASSERT_TRUE(dcProcessor.Run(PROCESSOR_NAME_UB));
    const auto dcData = dcInventory.GetPtr<ProcessedFormat>();
    ASSERT_NE(nullptr, dcData);

    ASSERT_EQ(dbData->size(), dcData->size());
    for (std::size_t i = 0; i < dbData->size(); ++i)
    {
        const auto &expected = dbData->at(i);
        const auto &actual = dcData->at(i);
        EXPECT_EQ(expected.timestamp, actual.timestamp);
        EXPECT_EQ(expected.deviceId, actual.deviceId);
        EXPECT_EQ(expected.portId, actual.portId);
        EXPECT_EQ(expected.udmaRxBind, actual.udmaRxBind);
        EXPECT_EQ(expected.udmaTxBind, actual.udmaTxBind);
        EXPECT_EQ(expected.rxPortBandWidth, actual.rxPortBandWidth);
        EXPECT_EQ(expected.txPortBandWidth, actual.txPortBandWidth);
    }
}

// P1：注入命中后即使中间库文件不存在，Run 仍应成功且输出非空（证明没有依赖 DB）
TEST_F(UbProcessorUTest, InventoryHitOmitsDbRead)
{
    const std::string profPath = File::PathJoin({BASE_PATH, "PROF_inventory_hit_no_db"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_SUFFIX});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    // 故意不建 sqlite/ub.db
    const std::string dbPath = File::PathJoin({devicePath, SQLITE_SUFFIX, DB_NAME});
    ASSERT_FALSE(File::Exist(dbPath));

    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    auto samples = std::make_shared<std::vector<HalUbBwData>>(ToUbSamples(DATA_A));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(inventory.Inject(std::move(samples), deviceId));

    UbProcessor processor(profPath);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_UB));
    const auto res = inventory.GetPtr<ProcessedFormat>();
    ASSERT_NE(nullptr, res);
    EXPECT_EQ(DATA_A.size(), res->size());
}
