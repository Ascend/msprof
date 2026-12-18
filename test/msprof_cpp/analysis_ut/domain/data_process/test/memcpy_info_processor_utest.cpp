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
#include "analysis/csrc/domain/data_process/ai_task/memcpy_info_processor.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"
#include "reserve_mock_utils.h"

using namespace Analysis::Application;
using namespace Analysis::Domain;
using namespace Analysis::Utils;
using namespace Analysis::Common;
namespace
{
const int DEPTH = 0;
const std::string MEMCPY_INFO_PATH = "./memcpy_info";
const std::string PROF_PATH = File::PathJoin({MEMCPY_INFO_PATH, "PROF_0"});
const std::string DB_SUFFIX = "runtime.db";
const std::string TABLE_NAME = "MemcpyInfo";
MemcpyInfoFormat DATA{{30, 0, 3, 4294967295, 0, 67108864, 0},
                      {30, 0, 4, 4294967295, 0, 16777216, 0},
                      {30, 0, 10, 4294967295, 0, 22282240, 0}};
}  // namespace

class MemcpyInfoProcessorUTest : public testing::Test
{
   protected:
    virtual void SetUp()
    {
        DataInventory::GetInstance().Reset();

        if (File::Check(MEMCPY_INFO_PATH))
        {
            File::RemoveDir(MEMCPY_INFO_PATH, DEPTH);
        }
        EXPECT_TRUE(File::CreateDir(MEMCPY_INFO_PATH));
        EXPECT_TRUE(File::CreateDir(PROF_PATH));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH, HOST})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH, HOST, SQLITE})));
        InitData(File::PathJoin({PROF_PATH, HOST, SQLITE, DB_SUFFIX}), DATA);
    }
    virtual void TearDown()
    {
        GlobalMockObject::verify();
        EXPECT_TRUE(File::RemoveDir(MEMCPY_INFO_PATH, DEPTH));
    }

    static void InitData(const std::string &path, MemcpyInfoFormat &data)
    {
        std::shared_ptr<RuntimeDB> database;
        MAKE_SHARED0_RETURN_VOID(database, RuntimeDB);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, path);
        auto cols = database->GetTableCols(TABLE_NAME);
        dbRunner->CreateTable(TABLE_NAME, cols);
        dbRunner->InsertData(TABLE_NAME, data);
    }
};

TEST_F(MemcpyInfoProcessorUTest, ShouldReturnTrueWhenProcessRunSuccess)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = MemcpyInfoProcessor(PROF_PATH);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_MEMCPY_INFO));
    auto res = dataInventory.GetPtr<std::vector<MemcpyInfoData>>();
    EXPECT_EQ(3ul, res->size());
}

// 不开--runtime-api开关的时候，没有这个表
TEST_F(MemcpyInfoProcessorUTest, ShouldReturnTrueWhenMemcpyInfoTableNotExists)
{
    auto dbPath = File::PathJoin({PROF_PATH, HOST, SQLITE, DB_SUFFIX});
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED0_NO_OPERATION(dbRunner, DBRunner, dbPath);
    dbRunner->DropTable(TABLE_NAME);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = MemcpyInfoProcessor(PROF_PATH);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_MEMCPY_INFO));
    EXPECT_FALSE(dataInventory.GetPtr<std::vector<MemcpyInfoData>>());
}

TEST_F(MemcpyInfoProcessorUTest, GetDataShouldReturnFalseWhenDataReserveFail)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = MemcpyInfoProcessor(PROF_PATH);
    Analysis::Test::StubReserveFailureForVector<std::vector<MemcpyInfoData>>();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_MEMCPY_INFO));
    Analysis::Test::ResetReserveFailureForVector<std::vector<MemcpyInfoData>>();
    EXPECT_FALSE(dataInventory.GetPtr<std::vector<MemcpyInfoData>>());
}

TEST_F(MemcpyInfoProcessorUTest, TestRunShouldReturnFalseWhenConstructDBRunnerFail)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = MemcpyInfoProcessor(PROF_PATH);
    MOCKER_CPP(&DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_MEMCPY_INFO));
    MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();
}

TEST_F(MemcpyInfoProcessorUTest, TestRunShouldReturnFalseWhenCheckPathAndTableFail)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = MemcpyInfoProcessor(PROF_PATH);
    MOCKER_CPP(&Analysis::Utils::File::Check).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_MEMCPY_INFO));
    MOCKER_CPP(&Analysis::Utils::File::Check).reset();
}

TEST_F(MemcpyInfoProcessorUTest, TestRunShouldReturnFalseWhenLoadDataFail)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = MemcpyInfoProcessor(PROF_PATH);
    MemcpyInfoFormat oriData;
    MOCKER_CPP(&MemcpyInfoProcessor::LoadData).stubs().will(returnValue(oriData));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_MEMCPY_INFO));
    MOCKER_CPP(&MemcpyInfoProcessor::LoadData).reset();
}

TEST_F(MemcpyInfoProcessorUTest, TestRunShouldReturnFalseWhenSaveToDataInventoryFail)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = MemcpyInfoProcessor(PROF_PATH);
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<MemcpyInfoData>).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_MEMCPY_INFO));
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<MemcpyInfoData>).reset();
}

namespace
{
// 落库行 -> 数据中心交接结构体（列序与读方 SELECT 一致，保证两条路径拿到完全相同的输入）
std::vector<MemcpyInfoRow> ToMemcpySamples(const MemcpyInfoFormat &rows)
{
    std::vector<MemcpyInfoRow> samples;
    samples.reserve(rows.size());
    for (const auto &row : rows)
    {
        MemcpyInfoRow sample;
        sample.streamId = std::get<0>(row);
        sample.batchId = std::get<1>(row);
        sample.taskId = std::get<2>(row);
        sample.contextId = std::get<3>(row);
        sample.deviceId = std::get<4>(row);
        sample.dataSize = std::get<5>(row);
        sample.memcpyDirection = std::get<6>(row);
        samples.emplace_back(std::move(sample));
    }
    return samples;
}
}  // namespace

// P0：host 侧 MemcpyInfo 表全表一份，数据中心按 HOST_ID 命中；命中路径与中间库回退路径输出须逐字段一致
TEST_F(MemcpyInfoProcessorUTest, InventoryHitMatchesDbPath)
{
    const std::string profPath = File::PathJoin({MEMCPY_INFO_PATH, "PROF_inventory_hit"});
    const std::string hostPath = File::PathJoin({profPath, HOST});
    const std::string sqlitePath = File::PathJoin({hostPath, SQLITE});
    const std::string dbPath = File::PathJoin({sqlitePath, DB_SUFFIX});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(hostPath));
    ASSERT_TRUE(File::CreateDir(sqlitePath));
    MemcpyInfoFormat rows = DATA;
    InitData(dbPath, rows);

    // 1) 中间库回退路径基线
    auto dbProcessor = MemcpyInfoProcessor(profPath);
    DataInventory& dbInventory = DataInventory::GetInstance();
    dbInventory.Reset();
    ASSERT_TRUE(dbProcessor.Run(PROCESSOR_NAME_MEMCPY_INFO));
    const auto dbData = dbInventory.GetPtr<std::vector<MemcpyInfoData>>();
    ASSERT_NE(nullptr, dbData);
    // 先硬断言基线条数，避免「两条路径都为空」时比较失去意义
    ASSERT_EQ(DATA.size(), dbData->size());

    // 2) 数据中心命中路径：删掉中间库目录后注入与中间库完全同内容的样本
    ASSERT_TRUE(File::RemoveDir(sqlitePath, DEPTH));
    ASSERT_FALSE(File::Exist(dbPath));
    auto samples = std::make_shared<std::vector<MemcpyInfoRow>>(ToMemcpySamples(DATA));
    DataInventory& dcInventory = DataInventory::GetInstance();
    dcInventory.Reset();
    ASSERT_TRUE(dcInventory.Inject(std::move(samples), HOST_ID));
    auto dcProcessor = MemcpyInfoProcessor(profPath);
    ASSERT_TRUE(dcProcessor.Run(PROCESSOR_NAME_MEMCPY_INFO));
    const auto dcData = dcInventory.GetPtr<std::vector<MemcpyInfoData>>();
    ASSERT_NE(nullptr, dcData);

    ASSERT_EQ(dbData->size(), dcData->size());
    for (std::size_t i = 0; i < dbData->size(); ++i)
    {
        const auto &expected = dbData->at(i);
        const auto &actual = dcData->at(i);
        EXPECT_EQ(expected.taskId.streamId, actual.taskId.streamId);
        EXPECT_EQ(expected.taskId.batchId, actual.taskId.batchId);
        EXPECT_EQ(expected.taskId.taskId, actual.taskId.taskId);
        EXPECT_EQ(expected.taskId.contextId, actual.taskId.contextId);
        EXPECT_EQ(expected.taskId.deviceId, actual.taskId.deviceId);
        EXPECT_EQ(expected.dataSize, actual.dataSize);
        EXPECT_EQ(expected.memcpyOperation, actual.memcpyOperation);
    }
    EXPECT_TRUE(File::RemoveDir(profPath, DEPTH));
}

// P1：注入命中后即使中间库文件不存在，Run 仍应成功且输出非空（证明没有依赖 DB）
TEST_F(MemcpyInfoProcessorUTest, InventoryHitOmitsDbRead)
{
    const std::string profPath = File::PathJoin({MEMCPY_INFO_PATH, "PROF_inventory_hit_no_db"});
    ASSERT_TRUE(File::CreateDir(profPath));
    // 故意不建 host/sqlite/runtime.db
    const std::string dbPath = File::PathJoin({profPath, HOST, SQLITE, DB_SUFFIX});
    ASSERT_FALSE(File::Exist(dbPath));

    auto samples = std::make_shared<std::vector<MemcpyInfoRow>>(ToMemcpySamples(DATA));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(inventory.Inject(std::move(samples), HOST_ID));

    auto processor = MemcpyInfoProcessor(profPath);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_MEMCPY_INFO));
    const auto res = inventory.GetPtr<std::vector<MemcpyInfoData>>();
    ASSERT_NE(nullptr, res);
    EXPECT_EQ(DATA.size(), res->size());
    EXPECT_TRUE(File::RemoveDir(profPath, DEPTH));
}
