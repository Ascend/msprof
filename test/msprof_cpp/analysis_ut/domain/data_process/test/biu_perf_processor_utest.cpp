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
#include "analysis/csrc/domain/data_process/system/biu_perf_processor.h"
#include "analysis/csrc/domain/services/environment/context.h"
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
const std::string BASE_PATH = "./biu_perf_processor_data";
const std::string DEVICE_SUFFIX = "device_0";
const std::string DB_NAME = "biu_perf.db";
const std::string TABLE_NAME = "BiuInstrStatus";
const std::string PROF_PATH_A = File::PathJoin({BASE_PATH, "PROF_000001_20231125090304037_02333394MBJNQLKJ"});
const std::string SQLITE_SUFFIX = "sqlite";

using OriBiuPerfFormat =
    std::vector<std::tuple<uint16_t, std::string, uint16_t, std::string, uint64_t, uint64_t, uint16_t>>;
using ProcessedFormat = std::vector<BiuPerfData>;

OriBiuPerfFormat DATA_A{{0, "AI_CORE", 1, "instruction_a", 3758215093862910, 450780, 0},
                        {0, "VECTOR", 2, "instruction_b", 3758215114581640, 250260, 1}};
}  // namespace

class BiuPerfProcessorUTest : public testing::Test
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
        CreateBiuPerfData(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE_SUFFIX, DB_NAME}), DATA_A);
        nlohmann::json record = {
            {"startCollectionTimeBegin", "1701069323851824"},
            {"endCollectionTimeEnd", "1701069338041681"},
            {"startClockMonotonicRaw", "36470610791630"},
            {"hostMonotonic", "36471130547330"},
            {"devMonotonic", "36471130547330"},
            {"devCntvct", "36471130547330"},
            {"hostCntvct", "36471130547330"},
            {"CPU", {{{"Frequency", "100.000000"}}}},
            {"DeviceInfo", {{{"hwts_frequency", "100.000000"}}}},
        };
        MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    }
    virtual void TearDown()
    {
        EXPECT_TRUE(File::RemoveDir(BASE_PATH, DEPTH));
        MOCKER_CPP(&Context::GetInfoByDeviceId).reset();
    }
    static void CreateBiuPerfData(const std::string& dbPath, OriBiuPerfFormat data)
    {
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dbPath);
        dbRunner->CreateTable(TABLE_NAME, Analysis::Infra::BiuPerfDB().GetTableCols("BiuInstrStatus"));
        if (!data.empty())
        {
            dbRunner->InsertData(TABLE_NAME, data);
        }
    }
};

TEST_F(BiuPerfProcessorUTest, TestRunShouldReturnTrueWhenProcessorRunSuccess)
{
    auto processor = BiuPerfProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_NPU_MEM));
    auto res = dataInventory.GetPtr<ProcessedFormat>();
    EXPECT_EQ(DATA_A.size(), res->size());
}

TEST_F(BiuPerfProcessorUTest, TestRunShouldReturnFalseWhenGetProfTimeRecordInfoFailed)
{
    auto processor = BiuPerfProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NPU_MEM));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();
}

TEST_F(BiuPerfProcessorUTest, TestRunShouldReturnFalseWhenConstructDBRunnerFailed)
{
    auto processor = BiuPerfProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NPU_MEM));
    MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();
}

TEST_F(BiuPerfProcessorUTest, TestRunShouldReturnTrueWhenDbFileNotExist)
{
    auto processor = BiuPerfProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&Utils::File::Exist).stubs().will(returnValue(false));
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_NPU_MEM));
    MOCKER_CPP(&Utils::File::Exist).reset();
}

TEST_F(BiuPerfProcessorUTest, TestRunShouldReturnFalseWhenFileReaderCheckFailed)
{
    auto processor = BiuPerfProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&Utils::FileReader::Check).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NPU_MEM));
    MOCKER_CPP(&Utils::FileReader::Check).reset();
}

TEST_F(BiuPerfProcessorUTest, TestRunShouldReturnFalseWhenSaveToDataInventoryFailed)
{
    auto processor = BiuPerfProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<BiuPerfData>).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NPU_MEM));
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<BiuPerfData>).reset();
}

TEST_F(BiuPerfProcessorUTest, TestRunShouldReturnFalseWhenReserveFailed)
{
    StubReserveFailureForVector<ProcessedFormat>();
    auto processor = BiuPerfProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NPU_MEM));
    ResetReserveFailureForVector<ProcessedFormat>();
}

TEST_F(BiuPerfProcessorUTest, TestRunShouldReturnTrueWhenNoDeviceFound)
{
    std::vector<std::string> emptyList;
    MOCKER_CPP(&Utils::File::GetFilesWithPrefix).stubs().will(returnValue(emptyList));
    auto processor = BiuPerfProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_NPU_MEM));
    MOCKER_CPP(&Utils::File::GetFilesWithPrefix).reset();
}

TEST_F(BiuPerfProcessorUTest, TestRunShouldReturnFalseWhenLoadBiuPerfDataReturnsEmpty)
{
    auto processor = BiuPerfProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    if (File::Check(BASE_PATH))
    {
        File::RemoveDir(BASE_PATH, DEPTH);
    }
    File::CreateDir(BASE_PATH);
    File::CreateDir(PROF_PATH_A);
    File::CreateDir(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX}));
    File::CreateDir(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE_SUFFIX}));
    CreateBiuPerfData(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE_SUFFIX, DB_NAME}), OriBiuPerfFormat{});
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NPU_MEM));
}

TEST_F(BiuPerfProcessorUTest, TestRunShouldKeepBiuPerfFieldsAndConvertDuration)
{
    auto processor = BiuPerfProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_NPU_MEM));
    auto res = dataInventory.GetPtr<ProcessedFormat>();
    ASSERT_NE(nullptr, res);
    ASSERT_EQ(DATA_A.size(), res->size());
    EXPECT_EQ(0, res->at(0).groupId);
    EXPECT_EQ("AI_CORE", res->at(0).coreType);
    EXPECT_EQ(1, res->at(0).blockId);
    EXPECT_EQ("instruction_a", res->at(0).instruction);
    EXPECT_EQ(0, res->at(0).checkpointInfo);
    // duration = 计数 / hwts_frequency * 1000，450780 / 100MHz = 4507.8us，换算后为 4507800ns
    EXPECT_EQ(4507800ULL, res->at(0).duration);
    EXPECT_EQ(0, res->at(1).groupId);
    EXPECT_EQ("VECTOR", res->at(1).coreType);
    EXPECT_EQ(2, res->at(1).blockId);
    EXPECT_EQ("instruction_b", res->at(1).instruction);
    EXPECT_EQ(1, res->at(1).checkpointInfo);
    // 250260 / 100MHz = 2502.6us，换算后为 2502600ns
    EXPECT_EQ(2502600ULL, res->at(1).duration);
}

TEST_F(BiuPerfProcessorUTest, TestRunShouldConvertSyscntToLocalTime)
{
    auto processor = BiuPerfProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_NPU_MEM));
    auto res = dataInventory.GetPtr<ProcessedFormat>();
    ASSERT_NE(nullptr, res);
    ASSERT_EQ(DATA_A.size(), res->size());
    // timestamp = hostMonotonic + (timestamp - devCntvct) / hwts_frequency * 1000 + (startTimeNs - baseTimeNs)
    // 中间结果达 1e18 量级，double 转换会引入亚微秒级误差，故绝对时间只校验量级，换算比例用行间差值断言
    EXPECT_GT(res->at(0).timestamp, 1600000000000000000ULL);
    // 两行 timestamp 相差 20718730 个计数，100MHz 下即 207187300ns
    constexpr double EXPECTED_DELTA_NS = 207187300.0;
    constexpr double TOLERANCE_NS = 4096.0;
    EXPECT_LT(res->at(0).timestamp, res->at(1).timestamp);
    EXPECT_NEAR(EXPECTED_DELTA_NS, static_cast<double>(res->at(1).timestamp - res->at(0).timestamp), TOLERANCE_NS);
}
