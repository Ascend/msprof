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
#include "analysis/csrc/application/credential/id_pool.h"
#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/data_process/system/npu_op_mem_processor.h"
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
const std::string NPU_OP_MEM_DIR = "./npu_op_mem";
const std::string DB_SUFFIX = "task_memory.db";
const std::string PROF0 = File::PathJoin({NPU_OP_MEM_DIR, "./PROF_0"});
const std::string TABLE_NAME = "NpuOpMemRaw";
using OriDataFormat = std::vector<std::tuple<std::string, std::string, int64_t, double, uint32_t, uint64_t, uint64_t,
                                             uint32_t, uint32_t, std::string>>;
const OriDataFormat DATA_A{
    {"7891295173964629722", "20074680643584", 196608, 7686603804672, 2973237, 262144, 623706112, 10000, 6, "NPU:1"},
    {"7891295173964629722", "20074680643584", -196608, 7686603809555, 2973237, 65536, 623706112, 10000, 6, "NPU:1"}};
// 处理器 SELECT 只取 8 列（入库格式是 10 列），FormatData 的入参是该 8 列对应的数据中心交接结构体
using FormatInputFormat = std::vector<NpuOpMemRawRow>;
}  // namespace

class NpuOpMemProcessorUTest : public testing::Test
{
   protected:
    static void SetUpTestCase()
    {
        GlobalMockObject::verify();
        EXPECT_TRUE(File::CreateDir(NPU_OP_MEM_DIR));
        EXPECT_TRUE(File::CreateDir(PROF0));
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

TEST_F(NpuOpMemProcessorUTest, TestRunShouldReturnTrueWhenProcessorRunSuccess)
{
    DataInventory::GetInstance().Reset();
    auto processor = NpuOpMemProcessor(PROF0);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    GeHashMap geHashMap = {{"7891295173964629722", "npu"}};
    std::shared_ptr<GeHashMap> geHashMapPtr;
    MAKE_SHARED0_NO_OPERATION(geHashMapPtr, GeHashMap, std::move(geHashMap));
    dataInventory.Inject(std::move(geHashMapPtr), HOST_ID);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_NPU_OP_MEM));
}

TEST_F(NpuOpMemProcessorUTest, TestRunShouldReturnFalseWhenProcessorFail)
{
    DataInventory::GetInstance().Reset();
    auto processor = NpuOpMemProcessor(PROF0);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NPU_OP_MEM));
    MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).stubs().will(returnValue(CHECK_FAILED));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NPU_OP_MEM));
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).reset();
    MOCKER_CPP(&Context::GetSyscntConversionParams).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NPU_OP_MEM));
    MOCKER_CPP(&Context::GetSyscntConversionParams).reset();
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NPU_OP_MEM));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();

    MOCKER_CPP(&OriDataFormat::empty).stubs().will(returnValue(true));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NPU_OP_MEM));
    MOCKER_CPP(&OriDataFormat::empty).reset();
    // 覆盖dataInventory里面没有GeHashMap，写日志并返回false的分支
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NPU_OP_MEM));
}

TEST_F(NpuOpMemProcessorUTest, TestRunShouldReturnFalseWhenFormatDataFail)
{
    DataInventory::GetInstance().Reset();
    auto processor = NpuOpMemProcessor(PROF0);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(true));
    Analysis::Test::StubReserveFailureForVector<std::vector<NpuOpMemData>>();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NPU_OP_MEM));
    Analysis::Test::ResetReserveFailureForVector<std::vector<NpuOpMemData>>();
}

TEST_F(NpuOpMemProcessorUTest, TestRunShouldReturnTrueWhenCheckPathAndTableSuccess)
{
    DataInventory::GetInstance().Reset();
    auto processor = NpuOpMemProcessor(PROF0);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();

    MOCKER_CPP(&DataProcessor::CheckPathAndTable).stubs().will(returnValue(NOT_EXIST));
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_NPU_OP_MEM));
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).reset();
}

TEST_F(NpuOpMemProcessorUTest, TestGetDeviceIdShouldReturnUINT16_MAXWhenGetDeviceIdFailed)
{
    DataInventory::GetInstance().Reset();
    auto processor = NpuOpMemProcessor(PROF0);
    EXPECT_EQ(processor.GetDeviceId(""), UINT16_MAX);
}

TEST_F(NpuOpMemProcessorUTest, TestFormatDataShouldMarkReleaseAndConvertAddress)
{
    DataInventory::GetInstance().Reset();
    auto processor = NpuOpMemProcessor(PROF0);
    Analysis::Utils::ProfTimeRecord timeRecord(0, 0, 0);
    Analysis::Utils::SyscntConversionParams params(100.0, 0, 0);
    GeHashMap hashMap = {{"7891295173964629722", "npu_op"}};
    const FormatInputFormat oriData = {
        {"7891295173964629722", "20074680643584", -196608, 1000, 2973237, 262144, 623706112, "NPU:1"}};

    auto res = processor.FormatData(oriData, timeRecord, params, hashMap);
    ASSERT_EQ(res.size(), 1UL);
    // size 为负表示释放：取绝对值，type 标记为 release，算子名按 hash 替换
    EXPECT_EQ(res[0].type, Analysis::Application::Credential::IdPool::GetInstance().GetUint64Id("release"));
    EXPECT_EQ(res[0].size, 196608);
    EXPECT_EQ(res[0].addr, 20074680643584ULL);
    EXPECT_EQ(res[0].deviceId, 1);
    EXPECT_EQ(res[0].threadId, 2973237U);
    EXPECT_EQ(res[0].operatorName, "npu_op");
}

TEST_F(NpuOpMemProcessorUTest, TestFormatDataShouldKeepDefaultAddressAndMarkAllocate)
{
    DataInventory::GetInstance().Reset();
    auto processor = NpuOpMemProcessor(PROF0);
    Analysis::Utils::ProfTimeRecord timeRecord(0, 0, 0);
    Analysis::Utils::SyscntConversionParams params(100.0, 0, 0);
    GeHashMap emptyHashMap;
    const FormatInputFormat oriData = {
        {"7891295173964629722", "not_a_number", 0, 1000, 2973237, 262144, 623706112, "device:3"}};

    auto res = processor.FormatData(oriData, timeRecord, params, emptyHashMap);
    ASSERT_EQ(res.size(), 1UL);
    // size 非负（含 0）表示申请；addr 解析失败保留默认值 UINT64_MAX；未命中 hash 保留原算子名
    EXPECT_EQ(res[0].type, Analysis::Application::Credential::IdPool::GetInstance().GetUint64Id("allocate"));
    EXPECT_EQ(res[0].size, 0);
    EXPECT_EQ(res[0].addr, UINT64_MAX);
    EXPECT_EQ(res[0].deviceId, 3);
    EXPECT_EQ(res[0].operatorName, "7891295173964629722");
}
