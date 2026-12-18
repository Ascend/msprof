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
#include "analysis/csrc/domain/data_process/system/aicore_freq_processor.h"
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

// syscnt, freq
using FreqDataFormat = std::vector<std::tuple<uint64_t, double>>;
// deviceId, timestampNs, freq
using ProcessedDataVecFormat = std::vector<LowPowerData>;
// deviceId, timestampNs, freq

const std::string DATA_DIR = "./freq";
const std::string MSPROF = "msprof.db";
const std::string DB_PATH = File::PathJoin({DATA_DIR, MSPROF});
const std::string PROF = File::PathJoin({DATA_DIR, "PROF"});

const FreqDataFormat FREQ_DATA = {
    {484500000000000, 200}, {484576969200418, 1650}, {484576973402096, 1650},
    {484576973456197, 800}, {484576973512465, 1650}, {484577067389576, 1650},
};

class AicoreFreqProcessorUTest : public testing::Test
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
        std::shared_ptr<FreqDB> database;
        MAKE_SHARED0_RETURN_VALUE(database, FreqDB, false);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VALUE(dbRunner, DBRunner, false, File::PathJoin({sqlitePath, database->GetDBName()}));
        EXPECT_TRUE(dbRunner->CreateTable("FreqParse", database->GetTableCols("FreqParse")));
        EXPECT_TRUE(dbRunner->InsertData("FreqParse", FREQ_DATA));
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
            {"platform_version", "5"},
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

TEST_F(AicoreFreqProcessorUTest, TestRunShouldReturnTrueWhenRunSuccess)
{
    auto processor = AicoreFreqProcessor(PROF);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    std::string processorName = "AICORE_FREQ";
    EXPECT_TRUE(processor.Run(processorName));

    // 有一条数据在采集范围外，将被过滤后，再新增两条开始结束记录
    uint16_t expectNum = FREQ_DATA.size() - 1 + 2;
    auto res = dataInventory.GetPtr<std::vector<LowPowerData>>();
    EXPECT_EQ(expectNum, res->size());
}

TEST_F(AicoreFreqProcessorUTest, TestRunShouldNotAddEndTimeRecordWhenEndTimeIsDefault)
{
    // endTimeNs == startTimeNs + DEFAULT_DURATION_TIME_NS时不追加结束时间记录
    if (!File::Exist(File::PathJoin({PROF, DEVICE_PREFIX + "0", SQLITE, "freq.db"})))
    {
        EXPECT_TRUE(CreateFreqDB(File::PathJoin({PROF, DEVICE_PREFIX + "0", SQLITE})));
    }
    nlohmann::json record = {
        {"startCollectionTimeBegin", "1715760307197379"},
        {"startClockMonotonicRaw", "9691377159398230"},
        {"hostMonotonic", "9691377161797070"},
        {"platform_version", "5"},
        {"CPU", {{{"Frequency", "100.000000"}}}},
        {"DeviceInfo", {{{"hwts_frequency", "50"}, {"aic_frequency", "1650"}}}},
        {"devCntvct", "484576969200418"},
        {"hostCntvctDiff", "0"},
    };
    MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));

    auto processor = AicoreFreqProcessor(PROF);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_AICORE_FREQ));

    // 无结束时间记录，过滤后的数据 + 开始时间记录
    uint16_t expectNum = FREQ_DATA.size() + 1;
    auto res = dataInventory.GetPtr<std::vector<LowPowerData>>();
    EXPECT_EQ(expectNum, res->size());
}

TEST_F(AicoreFreqProcessorUTest, TestRunShouldReturnTrueWhenNoDb)
{
    if (File::Exist(File::PathJoin({PROF, DEVICE_PREFIX + "0", SQLITE, "freq.db"})))
    {
        EXPECT_TRUE(File::DeleteFile(File::PathJoin({PROF, DEVICE_PREFIX + "0", SQLITE, "freq.db"})));
    }
    auto processor = AicoreFreqProcessor(PROF);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    std::string processorName = "AICORE_FREQ";
    EXPECT_TRUE(processor.Run(processorName));

    uint16_t expectNum = 2;
    auto res = dataInventory.GetPtr<std::vector<LowPowerData>>();
    EXPECT_EQ(expectNum, res->size());
}

TEST_F(AicoreFreqProcessorUTest, TestProcessShouldReturnTrueWhenChipNotStars)
{
    MOCKER_CPP(&Context::GetPlatformVersion).stubs().will(returnValue(1));
    auto processor = AicoreFreqProcessor(PROF);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    std::string processorName = "AICORE_FREQ";
    EXPECT_TRUE(processor.Run(processorName));
}

TEST_F(AicoreFreqProcessorUTest, TestProcessShouldReturnFalseWhenProcessFailed)
{
    auto processor = AicoreFreqProcessor(PROF);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_AICORE_FREQ));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();

    MOCKER_CPP(&DataProcessor::CheckPathAndTable).stubs().will(returnValue(CHECK_FAILED));
    auto processor2 = AicoreFreqProcessor(PROF);
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_AICORE_FREQ));
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).reset();

    MOCKER_CPP(&Context::GetSyscntConversionParams).stubs().will(returnValue(false));
    auto processor3 = AicoreFreqProcessor(PROF);
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_AICORE_FREQ));
    MOCKER_CPP(&Context::GetSyscntConversionParams).reset();

    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).stubs().will(returnValue(static_cast<uint16_t>(UINT16_MAX)));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_AICORE_FREQ));
    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).reset();

    MOCKER_CPP(&DataProcessor::SaveToDataInventory<LowPowerData>).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_AICORE_FREQ));
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<LowPowerData>).reset();

    MOCKER_CPP(&DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_AICORE_FREQ));
    MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();
}

TEST_F(AicoreFreqProcessorUTest, TestLoadDataShouldReturnOriDataWhenDbIsNull)
{
    auto processor = AicoreFreqProcessor(PROF);
    DBInfo dbInfo("freq.db", "FreqParse");
    dbInfo.dbRunner = nullptr;
    EXPECT_EQ(processor.LoadData("", dbInfo).size(), 0ul);
}

TEST_F(AicoreFreqProcessorUTest, TestFormatDataShouldReturnFalseWhenFormatDataFailed)
{
    // GetPmuFreq failed
    MOCKER_CPP(&Context::GetPmuFreq).stubs().will(returnValue(false));
    auto processor1 = AicoreFreqProcessor(PROF);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    std::string processorName = "AICORE_FREQ";
    EXPECT_FALSE(processor1.Run(processorName));
    MOCKER_CPP(&Context::GetPmuFreq).reset();

    // Reserve failed
    StubReserveFailureForVector<ProcessedDataVecFormat>();
    auto processor2 = AicoreFreqProcessor(PROF);
    EXPECT_FALSE(processor2.Run(processorName));
    ResetReserveFailureForVector<ProcessedDataVecFormat>();
}

namespace
{
// 期望时间戳由 SetUp 中 info.json 的取值按 FormatData 的换算公式推导：
//   T(syscnt) = hostMonotonic + (syscnt - devCntvct) * 1000 / hwts_frequency
//               + (startTimeNs - startClockMonotonicRaw)
// 代入 hostMonotonic=9691377161797070、devCntvct=484576969200418、hwts_frequency=50、
// startCollectionTimeBegin=1715760307197379(us)、startClockMonotonicRaw=9691377159398230(ns)：
//   T(syscnt) = 1715760307199777840 + (syscnt - 484576969200418) * 20
const uint64_t AICORE_START_TIME_NS = 1715760307197379000ULL;  // startCollectionTimeBegin * 1000
const uint64_t AICORE_END_TIME_NS = 1715760313397397000ULL;    // endCollectionTimeEnd * 1000
// 精度说明：采样时间戳为 1e18 ns 量级，HPFloat 由 double 经 6 位小数转换后按 10^3 移位，
// 再截断为 uint64，误差可达数百 ns，因此采样记录统一用 2048ns 容差；
// 首尾两条记录的时间戳直接取自 timeRecord，无浮点换算，可精确比较。
const double AICORE_TIME_TOLERANCE_NS = 2048.0;
}  // namespace

TEST_F(AicoreFreqProcessorUTest, TestRunShouldVerifyStartAndEndBoundaryRecords)
{
    // 既有用例会删除 freq.db，这里按需重建，避免新用例依赖用例执行顺序
    if (!File::Exist(File::PathJoin({PROF, DEVICE_PREFIX + "0", SQLITE, "freq.db"})))
    {
        EXPECT_TRUE(CreateFreqDB(File::PathJoin({PROF, DEVICE_PREFIX + "0", SQLITE})));
    }
    auto processor = AicoreFreqProcessor(PROF);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_AICORE_FREQ));

    auto res = dataInventory.GetPtr<std::vector<LowPowerData>>();
    ASSERT_NE(res, nullptr);
    // FREQ_DATA 首条(syscnt 484500000000000)早于采集开始时间被过滤，剩余 5 条再补首尾 2 条
    ASSERT_EQ(FREQ_DATA.size() + 1, res->size());

    // 首条记录：时间戳为采集开始时间，频率继承开始前最后一条记录的 200MHz(而非默认 1650MHz)
    EXPECT_EQ(AICORE_START_TIME_NS, res->front().timestamp);
    EXPECT_DOUBLE_EQ(200.0, res->front().freq);
    // 末条记录：时间戳为采集结束时间，频率取末条采样记录的 1650MHz
    EXPECT_EQ(AICORE_END_TIME_NS, res->back().timestamp);
    EXPECT_DOUBLE_EQ(1650.0, res->back().freq);
    // 所有记录都归属 device_0
    for (const auto& item : *res)
    {
        EXPECT_EQ(0, item.deviceId);
    }
    // 输出必须按 timestamp 严格升序
    for (size_t i = 1; i < res->size(); ++i)
    {
        EXPECT_LT(res->at(i - 1).timestamp, res->at(i).timestamp) << "index: " << i;
    }
}

TEST_F(AicoreFreqProcessorUTest, TestRunShouldVerifySampledFreqRecordsInAscendingOrder)
{
    if (!File::Exist(File::PathJoin({PROF, DEVICE_PREFIX + "0", SQLITE, "freq.db"})))
    {
        EXPECT_TRUE(CreateFreqDB(File::PathJoin({PROF, DEVICE_PREFIX + "0", SQLITE})));
    }
    auto processor = AicoreFreqProcessor(PROF);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_AICORE_FREQ));

    auto res = dataInventory.GetPtr<std::vector<LowPowerData>>();
    ASSERT_NE(res, nullptr);
    ASSERT_EQ(FREQ_DATA.size() + 1, res->size());

    // 采样记录的时间戳按 T(syscnt) 公式推导，首尾为采集开始/结束时间（补充记录）
    const std::vector<uint64_t> expectTimestamp = {
        AICORE_START_TIME_NS,    // 开始记录，freq 继承起始前最后一条
        1715760307199777840ULL,  // syscnt 484576969200418
        1715760307283811400ULL,  // syscnt 484576973402096
        1715760307284893420ULL,  // syscnt 484576973456197
        1715760307286018780ULL,  // syscnt 484576973512465
        1715760309163561000ULL,  // syscnt 484577067389576
        AICORE_END_TIME_NS,      // 结束记录，freq 取末条采样
    };
    const std::vector<double> expectFreq = {200.0, 1650.0, 1650.0, 800.0, 1650.0, 1650.0, 1650.0};
    ASSERT_EQ(expectTimestamp.size(), res->size());
    ASSERT_EQ(expectFreq.size(), res->size());
    for (size_t i = 0; i < expectTimestamp.size(); ++i)
    {
        if (i == 0 || i + 1 == expectTimestamp.size())
        {
            EXPECT_EQ(expectTimestamp[i], res->at(i).timestamp) << "index: " << i;
        }
        else
        {
            EXPECT_NEAR(static_cast<double>(expectTimestamp[i]), static_cast<double>(res->at(i).timestamp),
                        AICORE_TIME_TOLERANCE_NS)
                << "index: " << i;
        }
        EXPECT_DOUBLE_EQ(expectFreq[i], res->at(i).freq) << "index: " << i;
    }
}

namespace
{
// 中间库行(syscnt, freq) -> 数据中心交接结构体；字段序与读库 SQL / 落库列序一致，
// 保证两条路径的输入完全相同。fixture 的芯片场景为 platform_version=5(910B)，
// 该场景下 FreqParse 由 LpmInfoPersistence 写入，对应交接类型 FreqLpmRow。
std::vector<FreqLpmRow> ToFreqLpmSamples()
{
    std::vector<FreqLpmRow> samples;
    samples.reserve(FREQ_DATA.size());
    for (const auto &row : FREQ_DATA)
    {
        FreqLpmRow sample;
        sample.sysCnt = std::get<0>(row);
        sample.freq = std::get<1>(row);
        samples.emplace_back(sample);
    }
    return samples;
}
}  // namespace

// P0：数据中心命中路径与中间库回退路径的输出必须逐字段一致
TEST_F(AicoreFreqProcessorUTest, InventoryHitMatchesDbPath)
{
    const std::string profPath = File::PathJoin({DATA_DIR, "PROF_inventory_hit"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_PREFIX + "0"});
    const std::string sqlitePath = File::PathJoin({devicePath, SQLITE});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    ASSERT_TRUE(CreateFreqDB(sqlitePath));

    // 1) 中间库回退路径基线
    AicoreFreqProcessor dbProcessor(profPath);
    DataInventory& dbInventory = DataInventory::GetInstance();
    dbInventory.Reset();
    ASSERT_TRUE(dbProcessor.Run(PROCESSOR_NAME_AICORE_FREQ));
    const auto dbData = dbInventory.GetPtr<std::vector<LowPowerData>>();
    ASSERT_NE(nullptr, dbData);
    // 首条采样早于采集开始时间被过滤，再补首尾两条记录；先硬断言条数避免两条路径都为空
    ASSERT_EQ(FREQ_DATA.size() - 1 + 2, dbData->size());

    // 2) 数据中心命中路径：第二轮前删掉 sqlite 目录，证明该路径完全不依赖中间库
    ASSERT_TRUE(File::RemoveDir(sqlitePath, 0));
    ASSERT_FALSE(File::Exist(File::PathJoin({sqlitePath, "freq.db"})));
    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    ASSERT_EQ(static_cast<uint16_t>(0), deviceId);
    auto samples = std::make_shared<std::vector<FreqLpmRow>>(ToFreqLpmSamples());
    DataInventory& dcInventory = DataInventory::GetInstance();
    dcInventory.Reset();
    ASSERT_TRUE(dcInventory.Inject(std::move(samples), deviceId));

    AicoreFreqProcessor dcProcessor(profPath);
    ASSERT_TRUE(dcProcessor.Run(PROCESSOR_NAME_AICORE_FREQ));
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
TEST_F(AicoreFreqProcessorUTest, InventoryHitOmitsDbRead)
{
    const std::string profPath = File::PathJoin({DATA_DIR, "PROF_inventory_hit_no_db"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_PREFIX + "0"});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    // 故意不建 sqlite/freq.db
    ASSERT_FALSE(File::Exist(File::PathJoin({devicePath, SQLITE, "freq.db"})));

    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    auto samples = std::make_shared<std::vector<FreqLpmRow>>(ToFreqLpmSamples());
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(inventory.Inject(std::move(samples), deviceId));

    AicoreFreqProcessor processor(profPath);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_AICORE_FREQ));
    const auto data = inventory.GetPtr<std::vector<LowPowerData>>();
    ASSERT_NE(nullptr, data);
    EXPECT_EQ(FREQ_DATA.size() - 1 + 2, data->size());
    for (const auto &item : *data)
    {
        EXPECT_EQ(deviceId, item.deviceId);
    }
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}
