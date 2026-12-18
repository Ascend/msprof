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
#include "analysis/csrc/domain/data_process/system/npu_mem_processor.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"
#include "reserve_mock_utils.h"

using namespace Analysis::Domain;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Application;
using namespace Analysis::Common;
using namespace Analysis;
namespace
{
const int DEPTH = 0;
const std::string NPU_MEM_DIR = "./npu_mem";
const std::string DEVICE_SUFFIX = "device_0";
const std::string DB_SUFFIX = "npu_mem.db";
const std::string PROF0 = File::PathJoin({NPU_MEM_DIR, "./PROF_0"});
const std::string TABLE_NAME = "NpuMem";
using OriDataFormat = std::vector<std::tuple<std::string, uint64_t, uint64_t, double, uint64_t>>;
const OriDataFormat DATA_0{{"0", 0, 47243669504, 4, 47243669504}, {"1", 0, 47414005760, 212, 47414005760}};
}  // namespace

class NpuMemProcessorUTest : public testing::Test
{
   protected:
    static void SetUpTestCase()
    {
        GlobalMockObject::verify();
        EXPECT_TRUE(File::CreateDir(NPU_MEM_DIR));
        EXPECT_TRUE(File::CreateDir(PROF0));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF0, DEVICE_SUFFIX})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF0, DEVICE_SUFFIX, SQLITE})));
        CreateNpuMem(File::PathJoin({PROF0, DEVICE_SUFFIX, SQLITE, DB_SUFFIX}), DATA_0);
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
        EXPECT_TRUE(File::RemoveDir(NPU_MEM_DIR, DEPTH));
        GlobalMockObject::verify();
    }
    static void CreateNpuMem(const std::string &dbPath, OriDataFormat data)
    {
        std::shared_ptr<NpuMemDB> database;
        MAKE_SHARED0_RETURN_VOID(database, NpuMemDB);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dbPath);
        auto cols = database->GetTableCols(TABLE_NAME);
        dbRunner->CreateTable(TABLE_NAME, cols);
        dbRunner->InsertData(TABLE_NAME, data);
    }
};

TEST_F(NpuMemProcessorUTest, TestRunShouldReturnTrueWhenProcessorRunSuccess)
{
    DataInventory::GetInstance().Reset();
    auto processor = NpuMemProcessor(PROF0);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_NPU_MEM));
}

TEST_F(NpuMemProcessorUTest, TestRunShouldReturnFalseWhenProcessorFail)
{
    DataInventory::GetInstance().Reset();
    auto processor = NpuMemProcessor(PROF0);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NPU_MEM));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();
    MOCKER_CPP(&DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NPU_MEM));
    MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).stubs().will(returnValue(CHECK_FAILED));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NPU_MEM));
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).reset();
    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).stubs().will(returnValue(static_cast<uint16_t>(UINT16_MAX)));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NPU_MEM));
    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).reset();
    // save inventory failed
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<NpuMemData>).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NPU_MEM));
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<NpuMemData>).reset();
}

TEST_F(NpuMemProcessorUTest, TestRunShouldReturnFalseWhenFormatDataFail)
{
    DataInventory::GetInstance().Reset();
    auto processor = NpuMemProcessor(PROF0);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    Analysis::Test::StubReserveFailureForVector<std::vector<NpuMemData>>();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NPU_MEM));
    Analysis::Test::ResetReserveFailureForVector<std::vector<NpuMemData>>();
}
