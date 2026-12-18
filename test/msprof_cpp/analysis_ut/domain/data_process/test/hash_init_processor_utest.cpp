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
#include <utility>
#include <vector>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/data_process/ai_task/hash_init_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_host_hash.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"

using namespace Analysis::Domain;
using namespace Analysis::Utils;
using namespace Analysis::Common;
namespace
{
const int DEPTH = 0;
const std::string HASH_PATH = "./hash";
const std::string PROF_PATH = File::PathJoin({HASH_PATH, "PROF_0"});
const std::string DB_SUFFIX = "ge_hash.db";
const std::string LOGIC_DB_SUFFIX = "ge_logic_stream_info.db";
const std::string TABLE_NAME = "GeHashInfo";
const std::string LOGIC_TABLE_NAME = "GeLogicStreamInfo";
const std::string PROCESS_HASH = "Hash";

using GeHashFormat = std::vector<std::tuple<std::string, std::string>>;
using LogicStream = std::vector<std::tuple<uint32_t, uint32_t>>;

GeHashFormat DATA{
    {"7383439776149831", "Cast"}, {"247669290252505", "Add"}, {"8477521346829072275", "aclnnMul_MulAiCore_Mul"}};
LogicStream DATA_STREAM{{3, 2}, {4, 2}};
}  // namespace

class HashInitProcessorUTest : public testing::Test
{
   protected:
    virtual void SetUp()
    {
        DataInventory::GetInstance().Reset();

        if (File::Check(HASH_PATH))
        {
            File::RemoveDir(HASH_PATH, DEPTH);
        }
        EXPECT_TRUE(File::CreateDir(HASH_PATH));
        EXPECT_TRUE(File::CreateDir(PROF_PATH));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH, HOST})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH, HOST, SQLITE})));
        CreateHashData(File::PathJoin({PROF_PATH, HOST, SQLITE, DB_SUFFIX}), DATA);
        CreateLogicStream(File::PathJoin({PROF_PATH, HOST, SQLITE, LOGIC_DB_SUFFIX}), DATA_STREAM);
    }
    virtual void TearDown()
    {
        GlobalMockObject::verify();
        EXPECT_TRUE(File::RemoveDir(HASH_PATH, DEPTH));
    }

    static void CreateHashData(const std::string& dbPath, GeHashFormat& data)
    {
        std::shared_ptr<HashDB> database;
        MAKE_SHARED0_RETURN_VOID(database, HashDB);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dbPath);
        auto cols = database->GetTableCols(TABLE_NAME);
        dbRunner->CreateTable(TABLE_NAME, cols);
        dbRunner->InsertData(TABLE_NAME, data);
    }

    static void CreateLogicStream(const std::string& dbPath, LogicStream& data)
    {
        std::shared_ptr<GeLogicStreamDB> database;
        MAKE_SHARED0_RETURN_VOID(database, GeLogicStreamDB);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dbPath);
        auto cols = database->GetTableCols(LOGIC_TABLE_NAME);
        dbRunner->CreateTable(LOGIC_TABLE_NAME, cols);
        dbRunner->InsertData(LOGIC_TABLE_NAME, data);
    }
};

TEST_F(HashInitProcessorUTest, ShouldReturnTrueWhenProcessRunSuccess)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = HashInitProcessor(PROF_PATH);
    EXPECT_TRUE(processor.Run(PROCESS_HASH));
    auto res = dataInventory.GetPtr<GeHashMap>(HOST_ID);
    EXPECT_EQ(3ul, res->size());
    EXPECT_EQ(2ul, dataInventory.GetPtr<StreamMap>(HOST_ID)->size());
}

TEST_F(HashInitProcessorUTest, ShouldReturnFalseWhenSourceTableNotExists)
{
    auto dbPath = File::PathJoin({PROF_PATH, HOST, SQLITE, DB_SUFFIX});
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED0_NO_OPERATION(dbRunner, DBRunner, dbPath);
    dbRunner->DropTable(TABLE_NAME);
    auto logicPath = File::PathJoin({PROF_PATH, HOST, SQLITE, LOGIC_DB_SUFFIX});
    MAKE_SHARED0_NO_OPERATION(dbRunner, DBRunner, logicPath);
    dbRunner->DropTable(LOGIC_TABLE_NAME);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = HashInitProcessor(PROF_PATH);
    EXPECT_FALSE(processor.Run(PROCESS_HASH));
    auto res = dataInventory.GetPtr<GeHashMap>(HOST_ID);
    EXPECT_EQ(0ul, res->size());
    EXPECT_FALSE(dataInventory.GetPtr<StreamMap>(HOST_ID));
}

TEST_F(HashInitProcessorUTest, ShouldReturnFalseWhenFileOverMaxSize)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = HashInitProcessor(PROF_PATH);
    MOCKER_CPP(&Analysis::Utils::FileReader::Check).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESS_HASH));
    auto res = dataInventory.GetPtr<GeHashMap>(HOST_ID);
    EXPECT_EQ(0ul, res->size());
    EXPECT_FALSE(dataInventory.GetPtr<StreamMap>(HOST_ID));
}

TEST_F(HashInitProcessorUTest, ShouldReturnFalseWhenConstructDBRunnerFailed)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = HashInitProcessor(PROF_PATH);
    MOCKER_CPP(&DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.ProcessLogicStream());
    EXPECT_FALSE(processor.ProcessHashMap());
    MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();
}

// P0：数据中心已有 GeLogicStreamInfo / GeHashInfo 明细样本时，直接按样本聚合，不再读中间库。
// 注入的样本刻意与中间库内容不同（且含重复 physicStream / 重复 hashKey），
// 一旦样本路径没被走到而回退读库，断言必然不符。
TEST_F(HashInitProcessorUTest, AggregatesFromInventorySamplesWhenPresent)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    // 同一 physicStream 重复出现：先出现者生效（与读库路径语义一致）
    std::vector<HostGeLogicStreamRow> logicStreamSamples;
    logicStreamSamples.push_back(HostGeLogicStreamRow{1, 2});
    logicStreamSamples.push_back(HostGeLogicStreamRow{1, 3});
    logicStreamSamples.push_back(HostGeLogicStreamRow{4, 9});
    ASSERT_TRUE(dataInventory.Inject(
        std::make_shared<std::vector<HostGeLogicStreamRow>>(std::move(logicStreamSamples)), HOST_ID));
    // 同一 hashKey 重复出现：后出现者覆盖（与读库路径语义一致）
    std::vector<HostGeHashRow> hashSamples;
    hashSamples.push_back(HostGeHashRow{"11", "Add"});
    hashSamples.push_back(HostGeHashRow{"12", "Mul"});
    hashSamples.push_back(HostGeHashRow{"11", "Cast"});
    ASSERT_TRUE(
        dataInventory.Inject(std::make_shared<std::vector<HostGeHashRow>>(std::move(hashSamples)), HOST_ID));

    auto processor = HashInitProcessor(PROF_PATH);
    ASSERT_TRUE(processor.Run(PROCESS_HASH));

    auto streamMapPtr = dataInventory.GetPtr<StreamMap>(HOST_ID);
    ASSERT_NE(streamMapPtr, nullptr);
    EXPECT_EQ(streamMapPtr->size(), static_cast<size_t>(2));
    auto streamIt = streamMapPtr->find(1u);
    ASSERT_TRUE(streamIt != streamMapPtr->end());
    EXPECT_EQ(streamIt->second, 2u);  // 先出现者生效
    streamIt = streamMapPtr->find(4u);
    ASSERT_TRUE(streamIt != streamMapPtr->end());
    EXPECT_EQ(streamIt->second, 9u);
    // 中间库里的 physicStream=3 不应出现（说明没有回退读库）
    EXPECT_TRUE(streamMapPtr->find(3u) == streamMapPtr->end());

    auto hashMapPtr = dataInventory.GetPtr<GeHashMap>(HOST_ID);
    ASSERT_NE(hashMapPtr, nullptr);
    EXPECT_EQ(hashMapPtr->size(), static_cast<size_t>(2));
    auto hashIt = hashMapPtr->find("11");
    ASSERT_TRUE(hashIt != hashMapPtr->end());
    EXPECT_EQ(hashIt->second, "Cast");  // 后出现者覆盖
    hashIt = hashMapPtr->find("12");
    ASSERT_TRUE(hashIt != hashMapPtr->end());
    EXPECT_EQ(hashIt->second, "Mul");
}

// P1：同一批数据分别走「读中间库」与「用数据中心样本聚合」两条路径，两个聚合结果逐键相等
TEST_F(HashInitProcessorUTest, InventorySamplesMatchDbAggregation)
{
    // ① 读库路径：数据中心没有样本，回退读 ge_hash.db / ge_logic_stream_info.db
    DataInventory& dbInventory = DataInventory::GetInstance();
    dbInventory.Reset();
    auto dbProcessor = HashInitProcessor(PROF_PATH);
    ASSERT_TRUE(dbProcessor.Run(PROCESS_HASH));
    auto dbStreamMap = dbInventory.GetPtr<StreamMap>(HOST_ID);
    auto dbHashMap = dbInventory.GetPtr<GeHashMap>(HOST_ID);
    ASSERT_NE(dbStreamMap, nullptr);
    ASSERT_NE(dbHashMap, nullptr);
    EXPECT_EQ(dbStreamMap->size(), DATA_STREAM.size());
    EXPECT_EQ(dbHashMap->size(), DATA.size());

    // ② 样本路径：把同一批落库行按读方列序发布到数据中心
    std::vector<HostGeLogicStreamRow> logicStreamSamples;
    for (const auto& item : DATA_STREAM) {
        logicStreamSamples.push_back(HostGeLogicStreamRow{std::get<0>(item), std::get<1>(item)});
    }
    std::vector<HostGeHashRow> hashSamples;
    for (const auto& item : DATA) {
        hashSamples.push_back(HostGeHashRow{std::get<0>(item), std::get<1>(item)});
    }
    DataInventory& sampleInventory = DataInventory::GetInstance();
    sampleInventory.Reset();
    ASSERT_TRUE(sampleInventory.Inject(
        std::make_shared<std::vector<HostGeLogicStreamRow>>(std::move(logicStreamSamples)), HOST_ID));
    ASSERT_TRUE(
        sampleInventory.Inject(std::make_shared<std::vector<HostGeHashRow>>(std::move(hashSamples)), HOST_ID));
    auto sampleProcessor = HashInitProcessor(PROF_PATH);
    ASSERT_TRUE(sampleProcessor.Run(PROCESS_HASH));
    auto sampleStreamMap = sampleInventory.GetPtr<StreamMap>(HOST_ID);
    auto sampleHashMap = sampleInventory.GetPtr<GeHashMap>(HOST_ID);
    ASSERT_NE(sampleStreamMap, nullptr);
    ASSERT_NE(sampleHashMap, nullptr);

    // 逐键相等：两条路径的聚合结果必须完全一致
    ASSERT_EQ(dbStreamMap->size(), sampleStreamMap->size());
    for (const auto& item : *dbStreamMap) {
        auto it = sampleStreamMap->find(item.first);
        ASSERT_TRUE(it != sampleStreamMap->end());
        EXPECT_EQ(item.second, it->second);
    }
    ASSERT_EQ(dbHashMap->size(), sampleHashMap->size());
    for (const auto& item : *dbHashMap) {
        auto it = sampleHashMap->find(item.first);
        ASSERT_TRUE(it != sampleHashMap->end());
        EXPECT_EQ(item.second, it->second);
    }
}
