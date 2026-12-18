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
#include "analysis/csrc/domain/data_process/system/chip_trans_processor.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"
#include "reserve_mock_utils.h"

using namespace Analysis::Domain;
using namespace Analysis::Utils;
using namespace Analysis::Test;
using namespace Analysis::Common;
namespace
{
const int DEPTH = 0;
const std::string CHIP_TRAINS_PATH = "./chip_trains";
const std::string DEVICE_SUFFIX = "device_0";
const std::string DB_SUFFIX = "chip_trans.db";
const std::string PROF_PATH = File::PathJoin({CHIP_TRAINS_PATH, "./PROF_000001"});
const std::string PA_TABLE_NAME = "PaLinkInfo";
const std::string PCIE_TABLE_NAME = "PcieInfo";

// 中间库 PaLinkInfo/PcieInfo 的列序与类型，仅用于造库（与处理器 PaRow/PcieRow 一致）
using PaRow = std::tuple<int32_t, std::string, std::string, double>;
using PcieRow = std::tuple<int32_t, uint64_t, uint64_t, double>;

// 数据中心交接结构体：读方从中间库读回的行与数据中心发布的数据形状一致
const std::vector<ChipTransPaLinkRow> DATA_PA{{0, "949187772416", "1374389534720", 80273335147180.0},
                                                 {1, "8589934592", "137438953472", 80273335147180.0},
                                                 {2, "0", "0", 80273335147180.0},
                                                 {3, "0", "0", 80273335147180.0},
                                                 {4, "0", "0", 80273335147180.0},
                                                 {5, "0", "0", 80273335147180.0},
                                                 {6, "25769803776", "81604378624", 80273335147180.0},
                                                 {7, "137438953472", "412316860416", 80273335147180.0}};

const std::vector<ChipTransPcieRow> DATA_PCIE{
    {0, 932007903232, 1262720385024, 80273355627200.0},
    {1, 8589934592, 137438953472, 80273355627200.0},
    {2, 0, 0, 80273355627200.0},
    {3, 12884901888, 146028888064, 80273355627200.0},
    {4, 0, 0, 80273355627200.0},
    {5, 0, 0, 80273355627200.0},
    {6, 55834574848, 292057776128, 80273355627200.0},
    {7, 111669149696, 167503724544, 80273355627200.0},
};
}  // namespace
class ChipTrainsProcessorUTest : public testing::Test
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
        CreatePaLinkInfo(File::PathJoin({PROF_PATH, DEVICE_SUFFIX, SQLITE, DB_SUFFIX}), DATA_PA);
        CreatePcieInfo(File::PathJoin({PROF_PATH, DEVICE_SUFFIX, SQLITE, DB_SUFFIX}), DATA_PCIE);
        MOCKER_CPP(&Analysis::Domain::Environment::Context::GetProfTimeRecordInfo).stubs().will(returnValue(true));
    }
    virtual void TearDown()
    {
        EXPECT_TRUE(File::RemoveDir(CHIP_TRAINS_PATH, DEPTH));
        MOCKER_CPP(&Analysis::Domain::Environment::Context::GetProfTimeRecordInfo).reset();
    }
    static void CreatePaLinkInfo(const std::string& dbPath, const std::vector<ChipTransPaLinkRow>& data)
    {
        std::shared_ptr<ChipTransDB> database;
        MAKE_SHARED0_RETURN_VOID(database, ChipTransDB);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dbPath);
        auto cols = database->GetTableCols(PA_TABLE_NAME);
        dbRunner->CreateTable(PA_TABLE_NAME, cols);
        std::vector<PaRow> rows;
        rows.reserve(data.size());
        for (const auto& sample : data)
        {
            rows.emplace_back(sample.paLinkId, sample.trafficMonitRx, sample.trafficMonitTx, sample.sysTime);
        }
        dbRunner->InsertData(PA_TABLE_NAME, rows);
    }
    static void CreatePcieInfo(const std::string& dbPath, const std::vector<ChipTransPcieRow>& data)
    {
        std::shared_ptr<ChipTransDB> database;
        MAKE_SHARED0_RETURN_VOID(database, ChipTransDB);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dbPath);
        auto cols = database->GetTableCols(PCIE_TABLE_NAME);
        dbRunner->CreateTable(PCIE_TABLE_NAME, cols);
        std::vector<PcieRow> rows;
        rows.reserve(data.size());
        for (const auto& sample : data)
        {
            rows.emplace_back(sample.pcieId, sample.writeBandwidth, sample.readBandwidth, sample.sysTime);
        }
        dbRunner->InsertData(PCIE_TABLE_NAME, rows);
    }
    // 只建表不插数据：用于覆盖「表存在但无数据」的场景
    static void CreateEmptyChipTransDb(const std::string& dbPath)
    {
        std::shared_ptr<ChipTransDB> database;
        MAKE_SHARED0_RETURN_VOID(database, ChipTransDB);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dbPath);
        dbRunner->CreateTable(PA_TABLE_NAME, database->GetTableCols(PA_TABLE_NAME));
        dbRunner->CreateTable(PCIE_TABLE_NAME, database->GetTableCols(PCIE_TABLE_NAME));
    }
};

TEST_F(ChipTrainsProcessorUTest, TestRunShouldReturnTrueWhenProcessorRunSuccess)
{
    auto processor = ChipTransProcessor(PROF_PATH);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_CHIP_TRAINS));
}

TEST_F(ChipTrainsProcessorUTest, TestRunShouldReturnFalseWhenProcessFailed)
{
    auto processor = ChipTransProcessor(PROF_PATH);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();

    MOCKER_CPP(&DataProcessor::SaveToDataInventory<PaLinkInfoData>).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_CHIP_TRAINS));
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<PaLinkInfoData>).reset();

    MOCKER_CPP(&DataProcessor::SaveToDataInventory<PcieInfoData>).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_CHIP_TRAINS));
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<PcieInfoData>).reset();
}

TEST_F(ChipTrainsProcessorUTest, TestRunShouldReturnTrueWhenNoDb)
{
    if (File::Exist(File::PathJoin({PROF_PATH, DEVICE_SUFFIX, SQLITE, DB_SUFFIX})))
    {
        EXPECT_TRUE(File::DeleteFile(File::PathJoin({PROF_PATH, DEVICE_SUFFIX, SQLITE, DB_SUFFIX})));
    }
    auto processor = ChipTransProcessor(PROF_PATH);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_CHIP_TRAINS));
}

TEST_F(ChipTrainsProcessorUTest, TestRunShouldReturnTrueWhenSourceTableNotExist)
{
    auto dbPath = File::PathJoin({PROF_PATH, DEVICE_SUFFIX, SQLITE, DB_SUFFIX});
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED0_NO_OPERATION(dbRunner, DBRunner, dbPath);
    dbRunner->DropTable(PA_TABLE_NAME);
    dbRunner->DropTable(PCIE_TABLE_NAME);
    auto processor = ChipTransProcessor(PROF_PATH);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_CHIP_TRAINS));
}

TEST_F(ChipTrainsProcessorUTest, TestRunShouldReturnFalseWhenCheckPathFailed)
{
    MOCKER_CPP(&Analysis::Utils::File::Check).stubs().will(returnValue(false));
    auto processor = ChipTransProcessor(PROF_PATH);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_CHIP_TRAINS));
    MOCKER_CPP(&Analysis::Utils::File::Check).reset();
}

TEST_F(ChipTrainsProcessorUTest, TestRunShouldReturnFalseWhenReserveFailed)
{
    StubReserveFailureForVector<std::vector<PaLinkInfoData>>();
    StubReserveFailureForVector<std::vector<PcieInfoData>>();
    auto processor = ChipTransProcessor(PROF_PATH);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_CHIP_TRAINS));
    ResetReserveFailureForVector<std::vector<PaLinkInfoData>>();
    ResetReserveFailureForVector<std::vector<PcieInfoData>>();
}

TEST_F(ChipTrainsProcessorUTest, TestRunShouldReturnFalseWhenConstructDBRunnerFailed)
{
    MOCKER_CPP(&DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    auto processor = ChipTransProcessor(PROF_PATH);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_CHIP_TRAINS));
    MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();
}

TEST_F(ChipTrainsProcessorUTest, TestRunShouldReturnTrueWhenNoData)
{
    auto dbPath = File::PathJoin({PROF_PATH, DEVICE_SUFFIX, SQLITE, DB_SUFFIX});
    ASSERT_TRUE(File::DeleteFile(dbPath));
    CreateEmptyChipTransDb(dbPath);
    auto processor = ChipTransProcessor(PROF_PATH);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_CHIP_TRAINS));
}

TEST_F(ChipTrainsProcessorUTest, TestLoadDataShouldKeepColumnMappingOfPaLinkAndPcie)
{
    auto processor = ChipTransProcessor(PROF_PATH);
    DBInfo paLinkInfo(DB_SUFFIX, PA_TABLE_NAME);
    DBInfo pcieInfo(DB_SUFFIX, PCIE_TABLE_NAME);
    std::string dbPath = File::PathJoin({PROF_PATH, DEVICE_SUFFIX, SQLITE, DB_SUFFIX});
    ASSERT_TRUE(paLinkInfo.ConstructDBRunner(dbPath));
    ASSERT_TRUE(pcieInfo.ConstructDBRunner(dbPath));
    // SELECT pa_link_id, pa_link_traffic_monit_rx, pa_link_traffic_monit_tx, sys_time FROM PaLinkInfo
    auto oriPaData = processor.LoadPaData(paLinkInfo);
    ASSERT_EQ(DATA_PA.size(), oriPaData.size());
    EXPECT_EQ(0, oriPaData[0].paLinkId);
    EXPECT_EQ("949187772416", oriPaData[0].trafficMonitRx);
    EXPECT_EQ("1374389534720", oriPaData[0].trafficMonitTx);
    EXPECT_DOUBLE_EQ(80273335147180.0, oriPaData[0].sysTime);
    EXPECT_EQ(6, oriPaData[6].paLinkId);
    EXPECT_EQ("25769803776", oriPaData[6].trafficMonitRx);
    EXPECT_EQ("81604378624", oriPaData[6].trafficMonitTx);
    // SELECT pcie_id, pcie_write_bandwidth, pcie_read_bandwidth, sys_time FROM PcieInfo
    auto oriPcieData = processor.LoadPcieData(pcieInfo);
    ASSERT_EQ(DATA_PCIE.size(), oriPcieData.size());
    EXPECT_EQ(0, oriPcieData[0].pcieId);
    EXPECT_EQ(932007903232ULL, oriPcieData[0].writeBandwidth);
    EXPECT_EQ(1262720385024ULL, oriPcieData[0].readBandwidth);
    EXPECT_DOUBLE_EQ(80273355627200.0, oriPcieData[0].sysTime);
    EXPECT_EQ(3, oriPcieData[3].pcieId);
    EXPECT_EQ(12884901888ULL, oriPcieData[3].writeBandwidth);
    EXPECT_EQ(146028888064ULL, oriPcieData[3].readBandwidth);
}

TEST_F(ChipTrainsProcessorUTest, TestFormatDataShouldConvertSysTimeWithLocalOffset)
{
    auto processor = ChipTransProcessor(PROF_PATH);
    // sys_time 本身已是 ns，实现中不做单位换算，GetLocalTime 只叠加 (startTimeNs - baseTimeNs)
    LocaltimeContext localtimeContext;
    localtimeContext.deviceId = 0;
    localtimeContext.timeRecord = ProfTimeRecord(1701069323851824000ULL, 1701069338041681000ULL, 80270000000000ULL);
    std::vector<PaLinkInfoData> paData;
    std::vector<PcieInfoData> pcieData;
    ASSERT_TRUE(processor.FormatData(paData, pcieData, DATA_PA, DATA_PCIE, localtimeContext));
    ASSERT_EQ(DATA_PA.size(), paData.size());
    ASSERT_EQ(DATA_PCIE.size(), pcieData.size());
    // 本地偏移 = 1701069323851824000 - 80270000000000 = 1700989053851824000
    // PaLinkInfo: 1700989053851824000 + 80273335147180 = 1701069327186971180
    // PcieInfo:   1700989053851824000 + 80273355627200 = 1701069327207451200
    EXPECT_EQ(1701069327186971180ULL, paData[0].timestamp);
    EXPECT_EQ(1701069327207451200ULL, pcieData[0].timestamp);
    EXPECT_EQ(0, paData[0].deviceId);
    EXPECT_EQ(0u, paData[0].paLinkId);
    EXPECT_EQ("949187772416", paData[0].paLinkTrafficMonitRx);
    EXPECT_EQ("1374389534720", paData[0].paLinkTrafficMonitTx);
    EXPECT_EQ(0u, pcieData[0].pcieId);
    EXPECT_EQ(932007903232ULL, pcieData[0].pcieWriteBandwidth);
    EXPECT_EQ(1262720385024ULL, pcieData[0].pcieReadBandwidth);
    EXPECT_EQ(0, pcieData[0].deviceId);
}

namespace
{
// 数据中心命中用例自己建立 device_info 的 mock：
// 既提供真实的 ProfTimeRecord，也提供非 V6 的 platform_version（否则会被转交给 V6 处理器）
nlohmann::json MakeChipTransDeviceInfo()
{
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1701069323851824"},
        {"endCollectionTimeEnd", "1701069338041681"},
        {"startClockMonotonicRaw", "36470610791630"},
        {"CPU", {{{"Frequency", "100.000000"}}}},
        {"platform_version", "5"},
    };
    return record;
}

void StubChipTransDeviceInfo()
{
    nlohmann::json record = MakeChipTransDeviceInfo();
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetProfTimeRecordInfo).reset();
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetInfoByDeviceId).reset();
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetInfoByDeviceId).stubs().will(returnValue(record));
}
}  // namespace

// P0：数据中心命中路径与中间库回退路径的输出必须逐字段一致（PaLink 明细 + Pcie 明细）
TEST_F(ChipTrainsProcessorUTest, InventoryHitMatchesDbPath)
{
    StubChipTransDeviceInfo();
    const std::string profPath = File::PathJoin({CHIP_TRAINS_PATH, "PROF_inventory_hit"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_SUFFIX});
    const std::string sqlitePath = File::PathJoin({devicePath, SQLITE});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    ASSERT_TRUE(File::CreateDir(sqlitePath));
    // sys_time 需晚于采集开始时间(1701069323851824000ns)，否则会被 FilterDataByStartTime 全部过滤掉
    const std::vector<ChipTransPaLinkRow> paRows = {{0, "949187772416", "1374389534720", 80273335147180.0},
                                                       {1, "8589934592", "137438953472", 80273335147181.0}};
    const std::vector<ChipTransPcieRow> pcieRows = {{0, 932007903232, 1262720385024, 80273355627200.0},
                                                       {3, 12884901888, 146028888064, 80273355627201.0}};
    const std::string dbPath = File::PathJoin({sqlitePath, DB_SUFFIX});
    CreatePaLinkInfo(dbPath, paRows);
    CreatePcieInfo(dbPath, pcieRows);

    // 1) 中间库回退路径基线
    ChipTransProcessor dbProcessor(profPath);
    DataInventory& dbInventory = DataInventory::GetInstance();
    dbInventory.Reset();
    ASSERT_TRUE(dbProcessor.Run(PROCESSOR_NAME_CHIP_TRAINS));
    const auto dbPa = dbInventory.GetPtr<std::vector<PaLinkInfoData>>();
    const auto dbPcie = dbInventory.GetPtr<std::vector<PcieInfoData>>();
    ASSERT_NE(nullptr, dbPa);
    ASSERT_NE(nullptr, dbPcie);
    ASSERT_EQ(paRows.size(), dbPa->size());
    ASSERT_EQ(pcieRows.size(), dbPcie->size());

    // 2) 数据中心命中路径：先删掉中间库目录，再注入与库里完全相同的两种数据
    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    ASSERT_EQ(static_cast<uint16_t>(0), deviceId);
    ASSERT_TRUE(File::RemoveDir(sqlitePath, 0));
    auto paSamples = std::make_shared<std::vector<ChipTransPaLinkRow>>(paRows);
    auto pcieSamples = std::make_shared<std::vector<ChipTransPcieRow>>(pcieRows);
    DataInventory& dcInventory = DataInventory::GetInstance();
    dcInventory.Reset();
    ASSERT_TRUE(dcInventory.Inject(std::move(paSamples), deviceId));
    ASSERT_TRUE(dcInventory.Inject(std::move(pcieSamples), deviceId));
    ChipTransProcessor dcProcessor(profPath);
    ASSERT_TRUE(dcProcessor.Run(PROCESSOR_NAME_CHIP_TRAINS));
    const auto dcPa = dcInventory.GetPtr<std::vector<PaLinkInfoData>>();
    const auto dcPcie = dcInventory.GetPtr<std::vector<PcieInfoData>>();
    ASSERT_NE(nullptr, dcPa);
    ASSERT_NE(nullptr, dcPcie);
    ASSERT_EQ(dbPa->size(), dcPa->size());
    ASSERT_EQ(dbPcie->size(), dcPcie->size());
    for (std::size_t i = 0; i < dbPa->size(); ++i)
    {
        const auto& expected = dbPa->at(i);
        const auto& actual = dcPa->at(i);
        EXPECT_EQ(expected.timestamp, actual.timestamp);
        EXPECT_EQ(expected.deviceId, actual.deviceId);
        EXPECT_EQ(expected.paLinkId, actual.paLinkId);
        EXPECT_EQ(expected.paLinkTrafficMonitRx, actual.paLinkTrafficMonitRx);
        EXPECT_EQ(expected.paLinkTrafficMonitTx, actual.paLinkTrafficMonitTx);
    }
    for (std::size_t i = 0; i < dbPcie->size(); ++i)
    {
        const auto& expected = dbPcie->at(i);
        const auto& actual = dcPcie->at(i);
        EXPECT_EQ(expected.timestamp, actual.timestamp);
        EXPECT_EQ(expected.deviceId, actual.deviceId);
        EXPECT_EQ(expected.pcieId, actual.pcieId);
        EXPECT_EQ(expected.pcieWriteBandwidth, actual.pcieWriteBandwidth);
        EXPECT_EQ(expected.pcieReadBandwidth, actual.pcieReadBandwidth);
    }
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetInfoByDeviceId).reset();
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}

// P1：只注入数据中心数据、完全不建中间库，Run 仍应成功且条数与注入一致
TEST_F(ChipTrainsProcessorUTest, InventoryHitOmitsDbRead)
{
    StubChipTransDeviceInfo();
    const std::string profPath = File::PathJoin({CHIP_TRAINS_PATH, "PROF_inventory_hit_no_db"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_SUFFIX});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    // 故意不建 sqlite/chip_trans.db
    ASSERT_FALSE(File::Exist(File::PathJoin({devicePath, SQLITE, DB_SUFFIX})));

    const std::vector<ChipTransPaLinkRow> paRows = {{0, "949187772416", "1374389534720", 80273335147180.0},
                                                       {1, "8589934592", "137438953472", 80273335147181.0}};
    const std::vector<ChipTransPcieRow> pcieRows = {{0, 932007903232, 1262720385024, 80273355627200.0}};
    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    ASSERT_EQ(static_cast<uint16_t>(0), deviceId);
    auto paSamples = std::make_shared<std::vector<ChipTransPaLinkRow>>(paRows);
    auto pcieSamples = std::make_shared<std::vector<ChipTransPcieRow>>(pcieRows);
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(inventory.Inject(std::move(paSamples), deviceId));
    ASSERT_TRUE(inventory.Inject(std::move(pcieSamples), deviceId));

    ChipTransProcessor processor(profPath);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_CHIP_TRAINS));
    const auto pa = inventory.GetPtr<std::vector<PaLinkInfoData>>();
    const auto pcie = inventory.GetPtr<std::vector<PcieInfoData>>();
    ASSERT_NE(nullptr, pa);
    ASSERT_NE(nullptr, pcie);
    EXPECT_FALSE(pa->empty());
    EXPECT_FALSE(pcie->empty());
    EXPECT_EQ(paRows.size(), pa->size());
    EXPECT_EQ(pcieRows.size(), pcie->size());
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetInfoByDeviceId).reset();
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}
