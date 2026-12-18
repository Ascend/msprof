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
 * -------------------------------------------------------------------------
 */
#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/data_process/system/npu_op_mem_summary_processor.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"
#include "reserve_mock_utils.h"

using namespace Analysis::Domain;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Application;
using namespace Analysis::Common;
namespace
{
const int DEPTH = 0;
const std::string NPU_OP_MEM_DIR = "./npu_op_mem_summary";
const std::string DB_SUFFIX = "task_memory.db";
const std::string PROF0 = File::PathJoin({NPU_OP_MEM_DIR, "./PROF_0"});
const std::string TABLE_NAME = "NpuOpMem";
// 与 NpuOpMem 表结构一致：operator, size, allocation_time, release_time, duration, allocation_total_allocated,
// allocation_total_reserved, release_total_allocated, release_total_reserved, device_type, name
using OriDataFormat = std::vector<std::tuple<std::string, int64_t, double, double, double, uint64_t, uint64_t,
                                             uint64_t, uint64_t, std::string, std::string>>;
const OriDataFormat DATA_A{
    {"12345", 196608, 7686603804672, 7686603809555, 4883, 262144, 623706112, 65536, 623706112, "NPU:1", "MatMul"},
    {"67890", 32768, 7686603805000, 7686603807500, 2500, 131072, 311853056, 32768, 311853056, "NPU:3", "Conv"}};
}  // namespace

class NpuOpMemSummaryProcessorUTest : public testing::Test
{
   protected:
    static void SetUpTestCase()
    {
        GlobalMockObject::verify();
        EXPECT_TRUE(File::CreateDir(NPU_OP_MEM_DIR));
        EXPECT_TRUE(File::CreateDir(PROF0));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF0, DEVICE_PREFIX + "1"})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF0, HOST})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF0, HOST, SQLITE})));
        CreateNpuOpMem(File::PathJoin({PROF0, HOST, SQLITE, DB_SUFFIX}), DATA_A);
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
    static void TearDownTestCase()
    {
        EXPECT_TRUE(File::RemoveDir(NPU_OP_MEM_DIR, DEPTH));
        GlobalMockObject::verify();
    }
    static void CreateNpuOpMem(const std::string &dbPath, OriDataFormat data)
    {
        std::shared_ptr<TaskMemoryDB> database;
        MAKE_SHARED0_RETURN_VOID(database, TaskMemoryDB);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dbPath);
        auto cols = database->GetTableCols(TABLE_NAME);
        dbRunner->CreateTable(TABLE_NAME, cols);
        dbRunner->InsertData(TABLE_NAME, data);
    }
};

TEST_F(NpuOpMemSummaryProcessorUTest, TestRunShouldReturnTrueWhenProcessorRunSuccess)
{
    DataInventory::GetInstance().Reset();
    auto processor = NpuOpMemSummaryProcessor(PROF0);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_NPU_OP_MEM_SUMMARY));
    auto data = dataInventory.GetPtr<std::vector<NpuOpMemSummaryData>>();
    ASSERT_NE(data, nullptr);
    ASSERT_EQ(data->size(), 2UL);
    EXPECT_EQ((*data)[0].deviceId, 1);
    EXPECT_EQ((*data)[1].deviceId, 3);
}

TEST_F(NpuOpMemSummaryProcessorUTest, TestRunShouldReturnTrueWhenNoData)
{
    DataInventory::GetInstance().Reset();
    auto processor = NpuOpMemSummaryProcessor(PROF0);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).stubs().will(returnValue(NOT_EXIST));
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_NPU_OP_MEM_SUMMARY));
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).reset();
}

TEST_F(NpuOpMemSummaryProcessorUTest, TestRunShouldReturnFalseWhenProcessorFail)
{
    DataInventory::GetInstance().Reset();
    auto processor = NpuOpMemSummaryProcessor(PROF0);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NPU_OP_MEM_SUMMARY));
    MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).stubs().will(returnValue(CHECK_FAILED));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NPU_OP_MEM_SUMMARY));
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).reset();
    MOCKER_CPP(&Context::GetSyscntConversionParams).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NPU_OP_MEM_SUMMARY));
    MOCKER_CPP(&Context::GetSyscntConversionParams).reset();
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NPU_OP_MEM_SUMMARY));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();
}

TEST_F(NpuOpMemSummaryProcessorUTest, TestRunShouldReturnFalseWhenReserveFail)
{
    DataInventory::GetInstance().Reset();
    auto processor = NpuOpMemSummaryProcessor(PROF0);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    Analysis::Test::StubReserveFailureForVector<std::vector<NpuOpMemSummaryData>>();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NPU_OP_MEM_SUMMARY));
    Analysis::Test::ResetReserveFailureForVector<std::vector<NpuOpMemSummaryData>>();
}
