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

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/data_process/ai_task/mc2_comm_info_processor.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"
#include "reserve_mock_utils.h"

using namespace Analysis::Domain;
using namespace Analysis::Utils;
using namespace Analysis::Common;
namespace
{
const int DEPTH = 0;
const std::string MC2_PATH = "./mc2";
const std::string PROF_PATH = File::PathJoin({MC2_PATH, "PROF_0"});
const std::string DB_SUFFIX = "mc2_comm_info.db";
const std::string TABLE_NAME = "Mc2CommInfo";

using Mc2Format = std::vector<std::tuple<std::string, uint64_t, uint16_t, uint16_t, uint16_t, std::string>>;

Mc2Format DATA{{"11810164099128512732", 16, 0, 0, 27, "50,51,52,53,54,55,56,57"},
               {"1715742220471189745", 8, 0, 0, 29, "70,71,72,73,74,75,76,77"}};
}  // namespace

class Mc2CommInfoProcessorUTest : public testing::Test
{
   protected:
    virtual void SetUp()
    {
        DataInventory::GetInstance().Reset();

        if (File::Check(MC2_PATH))
        {
            File::RemoveDir(MC2_PATH, DEPTH);
        }
        EXPECT_TRUE(File::CreateDir(MC2_PATH));
        EXPECT_TRUE(File::CreateDir(PROF_PATH));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH, HOST})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH, HOST, SQLITE})));
        InitData(File::PathJoin({PROF_PATH, HOST, SQLITE, DB_SUFFIX}), DATA);
    }
    virtual void TearDown()
    {
        GlobalMockObject::verify();
        EXPECT_TRUE(File::RemoveDir(MC2_PATH, DEPTH));
    }

    static void InitData(const std::string &path, Mc2Format &data)
    {
        std::shared_ptr<Mc2CommInfoDB> database;
        MAKE_SHARED0_RETURN_VOID(database, Mc2CommInfoDB);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, path);
        auto cols = database->GetTableCols(TABLE_NAME);
        dbRunner->CreateTable(TABLE_NAME, cols);
        dbRunner->InsertData(TABLE_NAME, data);
    }
};

TEST_F(Mc2CommInfoProcessorUTest, ShouldReturnTrueWhenProcessRunSuccess)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = Mc2CommInfoProcessor(PROF_PATH);
    EXPECT_TRUE(processor.Run(PROCESSOR_MC2_COMM_INFO));
    auto res = dataInventory.GetPtr<std::vector<MC2CommInfoData>>();
    EXPECT_EQ(2ul, res->size());
}

TEST_F(Mc2CommInfoProcessorUTest, ShouldReturnFalseWhenSourceTableNotExists)
{
    auto dbPath = File::PathJoin({PROF_PATH, HOST, SQLITE, DB_SUFFIX});
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED0_NO_OPERATION(dbRunner, DBRunner, dbPath);
    dbRunner->DropTable(TABLE_NAME);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = Mc2CommInfoProcessor(PROF_PATH);
    EXPECT_FALSE(processor.Run(PROCESSOR_MC2_COMM_INFO));
    EXPECT_FALSE(dataInventory.GetPtr<std::vector<MC2CommInfoData>>());
}

TEST_F(Mc2CommInfoProcessorUTest, GetDataShouldReturnFalseWhenDataReserveFail)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = Mc2CommInfoProcessor(PROF_PATH);
    Analysis::Test::StubReserveFailureForVector<std::vector<MC2CommInfoData>>();
    EXPECT_FALSE(processor.Run(PROCESSOR_MC2_COMM_INFO));
    Analysis::Test::ResetReserveFailureForVector<std::vector<MC2CommInfoData>>();
    EXPECT_FALSE(dataInventory.GetPtr<std::vector<MC2CommInfoData>>());
}

TEST_F(Mc2CommInfoProcessorUTest, TestrUNShouldReturnFalseWhenConstructDBRunnerFail)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = Mc2CommInfoProcessor(PROF_PATH);
    MOCKER_CPP(&DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_MC2_COMM_INFO));
    MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();
}

TEST_F(Mc2CommInfoProcessorUTest, TestRunShouldReturnFalseWhenSaveToDataInventoryFail)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = Mc2CommInfoProcessor(PROF_PATH);
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<MC2CommInfoData>).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_MC2_COMM_INFO));
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<MC2CommInfoData>).reset();
}

TEST_F(Mc2CommInfoProcessorUTest, ShouldPreserveUint32KfcStreamId)
{
    using WideMc2Format = std::vector<std::tuple<std::string, uint32_t, uint32_t, uint32_t, uint32_t, std::string>>;
    WideMc2Format wideData{{"99", 2, 0, 0, 70003, "70004,70005"}};
    DBRunner dbRunner(File::PathJoin({PROF_PATH, HOST, SQLITE, DB_SUFFIX}));
    ASSERT_TRUE(dbRunner.InsertData(TABLE_NAME, wideData));

    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto processor = Mc2CommInfoProcessor(PROF_PATH);
    ASSERT_TRUE(processor.Run(PROCESSOR_MC2_COMM_INFO));
    auto result = dataInventory.GetPtr<std::vector<MC2CommInfoData>>();
    ASSERT_TRUE(result);
    auto record = std::find_if(result->begin(), result->end(),
                               [](const MC2CommInfoData &item) { return item.aiCpuKfcStreamId == 70003; });
    EXPECT_NE(result->end(), record);
}

namespace
{
// 落库行 -> 数据中心交接结构体（读方 SELECT 只取 aicpu_kfc_stream_id, comm_stream_ids 两列）
std::vector<Mc2CommInfoRow> ToMc2Samples(const Mc2Format &rows)
{
    std::vector<Mc2CommInfoRow> samples;
    samples.reserve(rows.size());
    for (const auto &row : rows)
    {
        Mc2CommInfoRow sample;
        sample.aicpuKfcStreamId = std::get<4>(row);
        sample.commStreamIds = std::get<5>(row);
        samples.emplace_back(std::move(sample));
    }
    return samples;
}
}  // namespace

// P0：host 侧 Mc2CommInfo 表全表一份，数据中心按 HOST_ID 命中；命中路径与中间库回退路径输出须逐字段一致
TEST_F(Mc2CommInfoProcessorUTest, InventoryHitMatchesDbPath)
{
    const std::string profPath = File::PathJoin({MC2_PATH, "PROF_inventory_hit"});
    const std::string hostPath = File::PathJoin({profPath, HOST});
    const std::string sqlitePath = File::PathJoin({hostPath, SQLITE});
    const std::string dbPath = File::PathJoin({sqlitePath, DB_SUFFIX});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(hostPath));
    ASSERT_TRUE(File::CreateDir(sqlitePath));
    Mc2Format rows = DATA;
    InitData(dbPath, rows);

    // 1) 中间库回退路径基线
    auto dbProcessor = Mc2CommInfoProcessor(profPath);
    DataInventory& dbInventory = DataInventory::GetInstance();
    dbInventory.Reset();
    ASSERT_TRUE(dbProcessor.Run(PROCESSOR_MC2_COMM_INFO));
    const auto dbData = dbInventory.GetPtr<std::vector<MC2CommInfoData>>();
    ASSERT_NE(nullptr, dbData);
    // 先硬断言基线条数，避免「两条路径都为空」时比较失去意义
    ASSERT_EQ(DATA.size(), dbData->size());

    // 2) 数据中心命中路径：删掉中间库目录后注入与中间库完全同内容的样本
    ASSERT_TRUE(File::RemoveDir(sqlitePath, DEPTH));
    ASSERT_FALSE(File::Exist(dbPath));
    auto samples = std::make_shared<std::vector<Mc2CommInfoRow>>(ToMc2Samples(DATA));
    DataInventory& dcInventory = DataInventory::GetInstance();
    dcInventory.Reset();
    ASSERT_TRUE(dcInventory.Inject(std::move(samples), HOST_ID));
    auto dcProcessor = Mc2CommInfoProcessor(profPath);
    ASSERT_TRUE(dcProcessor.Run(PROCESSOR_MC2_COMM_INFO));
    const auto dcData = dcInventory.GetPtr<std::vector<MC2CommInfoData>>();
    ASSERT_NE(nullptr, dcData);

    ASSERT_EQ(dbData->size(), dcData->size());
    for (std::size_t i = 0; i < dbData->size(); ++i)
    {
        EXPECT_EQ(dbData->at(i).aiCpuKfcStreamId, dcData->at(i).aiCpuKfcStreamId);
        EXPECT_EQ(dbData->at(i).commStreamIds, dcData->at(i).commStreamIds);
    }
    EXPECT_TRUE(File::RemoveDir(profPath, DEPTH));
}

// P1：注入命中后即使中间库文件不存在，Run 仍应成功且输出非空（证明没有依赖 DB）
TEST_F(Mc2CommInfoProcessorUTest, InventoryHitOmitsDbRead)
{
    const std::string profPath = File::PathJoin({MC2_PATH, "PROF_inventory_hit_no_db"});
    ASSERT_TRUE(File::CreateDir(profPath));
    // 故意不建 host/sqlite/mc2_comm_info.db
    const std::string dbPath = File::PathJoin({profPath, HOST, SQLITE, DB_SUFFIX});
    ASSERT_FALSE(File::Exist(dbPath));

    auto samples = std::make_shared<std::vector<Mc2CommInfoRow>>(ToMc2Samples(DATA));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(inventory.Inject(std::move(samples), HOST_ID));

    auto processor = Mc2CommInfoProcessor(profPath);
    EXPECT_TRUE(processor.Run(PROCESSOR_MC2_COMM_INFO));
    const auto res = inventory.GetPtr<std::vector<MC2CommInfoData>>();
    ASSERT_NE(nullptr, res);
    EXPECT_EQ(DATA.size(), res->size());
    EXPECT_TRUE(File::RemoveDir(profPath, DEPTH));
}
