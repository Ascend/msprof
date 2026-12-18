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
#include <algorithm>
#include <set>
#include <vector>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/data_process/ai_task/compute_task_info_processor.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"
#include "reserve_mock_utils.h"

using namespace Analysis::Application;
using namespace Analysis::Utils;
using namespace Analysis::Domain;
using namespace Analysis::Test;
using HashMap = std::unordered_map<std::string, std::string>;
namespace
{
const int DEPTH = 0;
const std::string COMPUTE_TASK_PATH = "./compute_task_path";
const std::string HOST_SUFFIX = "host";
const std::string DB_SUFFIX = "ge_info.db";
const std::string SQLITE_SUFFIX = "sqlite";
const std::string PROF_PATH_A = File::PathJoin({COMPUTE_TASK_PATH, "PROF_000001_20231125090304037_02333394MBJNQLKJ"});
const std::string TABLE_NAME = "TaskInfo";

using GeInfoFormat = std::vector<
    std::tuple<uint32_t, std::string, int32_t, int32_t, uint32_t, uint32_t, std::string, std::string, std::string,
               int32_t, uint32_t, double, uint32_t, uint32_t, std::string, std::string, std::string, std::string,
               std::string, std::string, int32_t, uint32_t, std::string, std::string, std::string, std::string>>;

GeInfoFormat DATA_A{{4294967295,
                     "aclnnMm_MatMulCommon_MatMulV2",
                     2,
                     1,
                     20,
                     40,
                     "1",
                     "MIX_AIC",
                     "MatMulV2",
                     -1,
                     3391981,
                     453148218443103,
                     0,
                     3,
                     "FORMAT_ND;FORMAT_ND",
                     "FLOAT16;FLOAT16",
                     "\"10000,10000;10000,10000\"",
                     "FORMAT_ND",
                     "FLOAT16",
                     "\"1000,1000\"",
                     0,
                     0,
                     "NO",
                     "N/A",
                     "N/A",
                     "N/A"},
                    {4294967295,
                     "trans_TransData_0",
                     2,
                     2,
                     35,
                     0,
                     "1",
                     "AI_CORE",
                     "TransData",
                     -1,
                     250512,
                     569402956566,
                     0,
                     2,
                     "FORMAT_ND",
                     "FLOAT",
                     "\"3072,768\"",
                     "FRACTAL_NZ",
                     "FLOAT",
                     "\"48,192,16,16\"",
                     0,
                     4294967295,
                     "NO",
                     "N/A",
                     "N/A",
                     "N/A"}};
}  // namespace

class ComputeTaskInfoProcessorUTest : public testing::Test
{
   protected:
    static void SetUpTestCase()
    {
        if (File::Check(COMPUTE_TASK_PATH))
        {
            File::RemoveDir(COMPUTE_TASK_PATH, DEPTH);
        }
        EXPECT_TRUE(File::CreateDir(COMPUTE_TASK_PATH));
        EXPECT_TRUE(File::CreateDir(PROF_PATH_A));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_A, HOST_SUFFIX})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_A, HOST_SUFFIX, SQLITE_SUFFIX})));
        CreateTaskInfo(File::PathJoin({PROF_PATH_A, HOST_SUFFIX, SQLITE_SUFFIX, DB_SUFFIX}), DATA_A);
    }
    static void TearDownTestCase() { EXPECT_TRUE(File::RemoveDir(COMPUTE_TASK_PATH, DEPTH)); }
    virtual void TearDown() { GlobalMockObject::verify(); }
    static void CreateTaskInfo(const std::string &dbPath, GeInfoFormat data)
    {
        std::shared_ptr<GEInfoDB> database;
        MAKE_SHARED0_RETURN_VOID(database, GEInfoDB);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dbPath);
        auto cols = database->GetTableCols(TABLE_NAME);
        dbRunner->CreateTable(TABLE_NAME, cols);
        dbRunner->InsertData(TABLE_NAME, data);
    }
};

static void InitHashMap()
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    HashMap hashMap;
    hashMap.emplace("111", "TEST");
    std::shared_ptr<std::unordered_map<std::string, std::string>> res;
    MAKE_SHARED_RETURN_VOID(res, HashMap, std::move(hashMap));
    dataInventory.Inject(std::move(res), Analysis::Common::HOST_ID);
}

TEST_F(ComputeTaskInfoProcessorUTest, TestRunShouldReturnTrueWhenProcessorRunSuccess)
{
    DataInventory::GetInstance().Reset();
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    InitHashMap();
    auto processor = ComputeTaskInfoProcessor(PROF_PATH_A);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_COMPUTE_TASK_INFO));
}

TEST_F(ComputeTaskInfoProcessorUTest, TestRunShouldReturnFalseWhenSourceTableNotExist)
{
    DataInventory::GetInstance().Reset();
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    InitHashMap();
    auto processor = ComputeTaskInfoProcessor(PROF_PATH_A);
    MOCKER_CPP(&DBRunner::CheckTableExists).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_COMPUTE_TASK_INFO));
}

TEST_F(ComputeTaskInfoProcessorUTest, TestRunShouldReturnFalseWhenGeHashNotExists)
{
    DataInventory::GetInstance().Reset();
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = ComputeTaskInfoProcessor(PROF_PATH_A);
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_COMPUTE_TASK_INFO));
}

TEST_F(ComputeTaskInfoProcessorUTest, TestRunShouldReturnFalseWhenCheckPathFailed)
{
    DataInventory::GetInstance().Reset();
    auto processor = ComputeTaskInfoProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&Analysis::Utils::File::Check).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_COMPUTE_TASK_INFO));
    MOCKER_CPP(&Analysis::Utils::File::Check).reset();
}

TEST_F(ComputeTaskInfoProcessorUTest, TestRunShouldReturnFalseWhenProcessFailed)
{
    DataInventory::GetInstance().Reset();
    auto processor = ComputeTaskInfoProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_COMPUTE_TASK_INFO));
    MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();

    std::vector<HostGeTaskInfoRow> oriData;
    MOCKER_CPP(&ComputeTaskInfoProcessor::LoadData).stubs().will(returnValue(oriData));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_COMPUTE_TASK_INFO));
    MOCKER_CPP(&ComputeTaskInfoProcessor::LoadData).reset();

    MOCKER_CPP(&DataProcessor::SaveToDataInventory<TaskInfoData>).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_COMPUTE_TASK_INFO));
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<TaskInfoData>).reset();
}

TEST_F(ComputeTaskInfoProcessorUTest, TestProcessShouldReturnFalseWhenLoadDataFailed)
{
    DataInventory::GetInstance().Reset();
    auto processor = ComputeTaskInfoProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    StubReserveFailureForVector<std::vector<TaskInfoData>>();
    EXPECT_FALSE(processor.Process());
    ResetReserveFailureForVector<std::vector<TaskInfoData>>();

    DBInfo geInfoDB("ge_info.db", "TaskInfo");
    geInfoDB.dbRunner = nullptr;
    EXPECT_FALSE(processor.Process());
}

static const TaskInfoData *FindTaskInfoByOpName(const std::vector<TaskInfoData> &data, const std::string &opName)
{
    for (const auto &item : data)
    {
        if (item.opName == opName)
        {
            return &item;
        }
    }
    return nullptr;
}

TEST_F(ComputeTaskInfoProcessorUTest, TestRunShouldEscapeQuotesInShapeFields)
{
    DataInventory::GetInstance().Reset();
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    // 该 hashMap 的 key 与 DB 中的 hashid("N/A") 不匹配，用于隔离转义断言
    InitHashMap();
    auto processor = ComputeTaskInfoProcessor(PROF_PATH_A);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_COMPUTE_TASK_INFO));

    auto res = dataInventory.GetPtr<std::vector<TaskInfoData>>();
    ASSERT_NE(res, nullptr);
    ASSERT_EQ(DATA_A.size(), res->size());

    // escapeQuotes 规则：字段内每个 " 被替换为 """，因此 fixture 中带引号的 shapes 期望为三引号包裹
    const std::string tripleQuote(3, '"');
    const auto *matmul = FindTaskInfoByOpName(*res, "aclnnMm_MatMulCommon_MatMulV2");
    ASSERT_NE(matmul, nullptr);
    EXPECT_EQ(tripleQuote + "10000,10000;10000,10000" + tripleQuote, matmul->inputShapes);
    EXPECT_EQ(tripleQuote + "1000,1000" + tripleQuote, matmul->outputShapes);
    // fixture 中不带引号的字段保持原值，不被转义
    EXPECT_EQ("FORMAT_ND;FORMAT_ND", matmul->inputFormats);
    EXPECT_EQ("FLOAT16;FLOAT16", matmul->inputDataTypes);
    EXPECT_EQ("FORMAT_ND", matmul->outputFormats);
    EXPECT_EQ("FLOAT16", matmul->outputDataTypes);

    const auto *transData = FindTaskInfoByOpName(*res, "trans_TransData_0");
    ASSERT_NE(transData, nullptr);
    EXPECT_EQ(tripleQuote + "3072,768" + tripleQuote, transData->inputShapes);
    EXPECT_EQ(tripleQuote + "48,192,16,16" + tripleQuote, transData->outputShapes);
    EXPECT_EQ("FORMAT_ND", transData->inputFormats);
    EXPECT_EQ("FRACTAL_NZ", transData->outputFormats);
}

TEST_F(ComputeTaskInfoProcessorUTest, TestRunShouldFillHashIdWithoutOverwriteOpName)
{
    DataInventory::GetInstance().Reset();
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    HashMap hashMap;
    // DATA_A 两行数据的 hashid 列均为 "N/A"，构造命中场景
    hashMap.emplace("N/A", "TEST_HASH_ID");
    std::shared_ptr<HashMap> hashMapPtr;
    MAKE_SHARED_RETURN_VOID(hashMapPtr, HashMap, std::move(hashMap));
    ASSERT_TRUE(dataInventory.Inject(std::move(hashMapPtr), Analysis::Common::HOST_ID));

    auto processor = ComputeTaskInfoProcessor(PROF_PATH_A);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_COMPUTE_TASK_INFO));

    auto res = dataInventory.GetPtr<std::vector<TaskInfoData>>();
    ASSERT_NE(res, nullptr);
    ASSERT_EQ(DATA_A.size(), res->size());

    const auto *matmul = FindTaskInfoByOpName(*res, "aclnnMm_MatMulCommon_MatMulV2");
    ASSERT_NE(matmul, nullptr);
    // 命中 hashMap 时 hashId 被替换为映射值，且紧随其后的 data = info 只覆盖 shape 字段
    EXPECT_EQ("TEST_HASH_ID", matmul->hashId);
    EXPECT_EQ("aclnnMm_MatMulCommon_MatMulV2", matmul->opName);
    EXPECT_EQ(4294967295U, matmul->modelId);
    EXPECT_EQ(2U, matmul->streamId);
    EXPECT_EQ(1U, matmul->taskId);
    EXPECT_EQ(20U, matmul->blockNum);
    EXPECT_EQ(40U, matmul->mixBlockNum);
    EXPECT_EQ(0U, matmul->batchId);
    EXPECT_EQ(0, matmul->deviceId);
    EXPECT_EQ(0U, matmul->contextId);
    EXPECT_EQ("MIX_AIC", matmul->taskType);
    EXPECT_EQ("MatMulV2", matmul->opType);
    EXPECT_EQ("NO", matmul->opFlag);
    // op_state 为 "1" 时 SQL 中 case when 映射为 "dynamic"
    EXPECT_EQ("dynamic", matmul->opState);
    EXPECT_EQ("N/A", matmul->gridDim);
    EXPECT_EQ("N/A", matmul->blockDim);

    const auto *transData = FindTaskInfoByOpName(*res, "trans_TransData_0");
    ASSERT_NE(transData, nullptr);
    EXPECT_EQ("TEST_HASH_ID", transData->hashId);
    EXPECT_EQ("trans_TransData_0", transData->opName);
    EXPECT_EQ(4294967295U, transData->modelId);
    EXPECT_EQ(2U, transData->taskId);
    EXPECT_EQ(35U, transData->blockNum);
    EXPECT_EQ(0U, transData->mixBlockNum);
    EXPECT_EQ(0U, transData->batchId);
    EXPECT_EQ(4294967295U, transData->contextId);
    EXPECT_EQ("AI_CORE", transData->taskType);
    EXPECT_EQ("TransData", transData->opType);
    EXPECT_EQ("dynamic", transData->opState);
}
