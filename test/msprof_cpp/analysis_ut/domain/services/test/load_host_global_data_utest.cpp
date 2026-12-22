/* -------------------------------------------------------------------------
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This file is part of the MindStudio project.
 *
 * MindStudio is licensed under Mulan PSL v2.
 * You can use this software according to the terms and conditions of the Mulan PSL v2.
 * You may obtain a copy of Mulan PSL v2 at:
 *
 *    http://license.coscl.org.cn/MulanPSL2
 *
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
 * EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
 * MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
 * See the Mulan PSL v2 for more details.
 * -------------------------------------------------------------------------*/

#include <cstdint>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_host_hash.h"
#include "analysis/csrc/domain/entities/hccl/include/kfc_task.h"
#include "analysis/csrc/domain/services/device_context/load_host_global_data.h"
#include "analysis/csrc/infrastructure/context/include/context.h"
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "analysis/csrc/infrastructure/db/include/database.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "gtest/gtest.h"

using namespace Analysis;
using namespace Analysis::Domain;
using namespace Analysis::Infra;
using namespace Analysis::Utils;

namespace
{
const std::string ROOT = "./load_host_global_data_utest";
const std::string SQLITE_DIR = ROOT + "/host/sqlite";

std::string DbPath(const std::string &name) { return SQLITE_DIR + "/" + name; }

bool CreateHashTable(const std::vector<std::tuple<std::string, std::string>> &rows)
{
    DBRunner db(DbPath("ge_hash.db"));
    if (!db.CreateTable("GeHashInfo", {{"hash_key", SQL_TEXT_TYPE}, {"hash_value", SQL_TEXT_TYPE}}))
    {
        return false;
    }
    return rows.empty() || db.InsertData("GeHashInfo", rows);
}

bool CreateStreamTable(const std::vector<std::tuple<uint32_t, uint32_t>> &rows)
{
    DBRunner db(DbPath("ge_logic_stream_info.db"));
    if (!db.CreateTable("GeLogicStreamInfo",
                        {{"physic_stream", SQL_INTEGER_TYPE}, {"logic_stream", SQL_INTEGER_TYPE}}))
    {
        return false;
    }
    return rows.empty() || db.InsertData("GeLogicStreamInfo", rows);
}

bool CreateMc2Table(const std::vector<std::tuple<std::string, int64_t, uint32_t, std::string>> &rows)
{
    DBRunner db(DbPath("mc2_comm_info.db"));
    if (!db.CreateTable("Mc2CommInfo", {{"group_name", SQL_TEXT_TYPE},
                                        {"rank_size", SQL_INTEGER_TYPE},
                                        {"aicpu_kfc_stream_id", SQL_INTEGER_TYPE},
                                        {"comm_stream_ids", SQL_TEXT_TYPE}}))
    {
        return false;
    }
    return rows.empty() || db.InsertData("Mc2CommInfo", rows);
}

class LoadHostGlobalDataUTest : public testing::Test
{
   protected:
    void SetUp() override
    {
        DataInventory::GetInstance().Reset();
        if (File::Check(ROOT))
        {
            File::RemoveDir(ROOT, 0);
        }
        ASSERT_TRUE(File::CreateDir(ROOT));
        ASSERT_TRUE(File::CreateDir(ROOT + "/host"));
        ASSERT_TRUE(File::CreateDir(SQLITE_DIR));
    }

    void TearDown() override
    {
        DataInventory::GetInstance().Reset();
        EXPECT_TRUE(File::RemoveDir(ROOT, 0));
    }

    static uint32_t RunLoader()
    {
        LoadHostGlobalData loader(ROOT);
        Infra::Context context;
        return loader.Run(context);
    }
};
}  // namespace

TEST_F(LoadHostGlobalDataUTest, LoadsAllHostGlobalDataFromDb)
{
    ASSERT_TRUE(CreateHashTable({{"k1", "v1"}, {"k2", "v2"}}));
    ASSERT_TRUE(CreateStreamTable({{11, 40}, {12, 41}}));
    ASSERT_TRUE(CreateMc2Table({{"g1", 8, 7, "1,2"}}));

    EXPECT_EQ(RunLoader(), ANALYSIS_OK);

    DataInventory &inventory = DataInventory::GetInstance();
    const auto hashMap = inventory.GetPtr<GeHashMap>(Common::HOST_ID);
    ASSERT_NE(hashMap, nullptr);
    EXPECT_EQ(hashMap->size(), 2U);
    EXPECT_EQ(hashMap->at("k1"), "v1");
    EXPECT_EQ(hashMap->at("k2"), "v2");

    const auto streamMap = inventory.GetPtr<StreamMap>(Common::HOST_ID);
    ASSERT_NE(streamMap, nullptr);
    ASSERT_EQ(streamMap->size(), 2U);
    EXPECT_EQ(streamMap->at(11), 40U);
    EXPECT_EQ(streamMap->at(12), 41U);

    const auto commInfos = inventory.GetPtr<std::vector<Mc2CommInfo>>(Common::HOST_ID);
    ASSERT_NE(commInfos, nullptr);
    ASSERT_EQ(commInfos->size(), 1U);
    EXPECT_EQ(commInfos->front().groupName, "g1");
    EXPECT_EQ(commInfos->front().rankSize, 8);
    EXPECT_EQ(commInfos->front().aicpuKfcStreamId, 7U);
    EXPECT_EQ(commInfos->front().commStreamIds, (std::vector<uint32_t>{1U, 2U}));
}

TEST_F(LoadHostGlobalDataUTest, MissingDbInjectsEmptyHostDataAndReturnsOk)
{
    EXPECT_EQ(RunLoader(), ANALYSIS_OK);

    DataInventory &inventory = DataInventory::GetInstance();
    const auto hashMap = inventory.GetPtr<GeHashMap>(Common::HOST_ID);
    ASSERT_NE(hashMap, nullptr);
    EXPECT_TRUE(hashMap->empty());
    const auto streamMap = inventory.GetPtr<StreamMap>(Common::HOST_ID);
    ASSERT_NE(streamMap, nullptr);
    EXPECT_TRUE(streamMap->empty());
    const auto commInfos = inventory.GetPtr<std::vector<Mc2CommInfo>>(Common::HOST_ID);
    ASSERT_NE(commInfos, nullptr);
    EXPECT_TRUE(commInfos->empty());
}

TEST_F(LoadHostGlobalDataUTest, KeepsAlreadyRegisteredDataAndSkipsDb)
{
    // DB 内容与已注册的不同：若 loader 覆盖/重读，断言能发现。
    ASSERT_TRUE(CreateHashTable({{"from_db", "v"}}));
    ASSERT_TRUE(CreateStreamTable({{99, 100}}));
    ASSERT_TRUE(CreateMc2Table({{"from_db", 1, 2, "9"}}));

    DataInventory &inventory = DataInventory::GetInstance();
    auto hashMap = std::make_shared<GeHashMap>();
    (*hashMap)["existing"] = "v";
    ASSERT_TRUE(inventory.Inject(std::move(hashMap), Common::HOST_ID));
    auto streamMap = std::make_shared<StreamMap>();
    (*streamMap)[1] = 2;
    ASSERT_TRUE(inventory.Inject(std::move(streamMap), Common::HOST_ID));

    EXPECT_EQ(RunLoader(), ANALYSIS_OK);

    const auto storedHash = inventory.GetPtr<GeHashMap>(Common::HOST_ID);
    ASSERT_NE(storedHash, nullptr);
    EXPECT_EQ(storedHash->size(), 1U);
    EXPECT_EQ(storedHash->at("existing"), "v");
    const auto storedStream = inventory.GetPtr<StreamMap>(Common::HOST_ID);
    ASSERT_NE(storedStream, nullptr);
    EXPECT_EQ(storedStream->at(1), 2U);
    EXPECT_EQ(storedStream->count(99), 0U);
    // Mc2CommInfo 未注册 → 仍应从 DB 读入；上面两类保持已注册的值不变。
    const auto commInfos = inventory.GetPtr<std::vector<Mc2CommInfo>>(Common::HOST_ID);
    ASSERT_NE(commInfos, nullptr);
    ASSERT_EQ(commInfos->size(), 1U);
    EXPECT_EQ(commInfos->front().groupName, "from_db");
}

TEST_F(LoadHostGlobalDataUTest, RepeatedRunIsIdempotent)
{
    ASSERT_TRUE(CreateHashTable({{"k1", "v1"}}));
    ASSERT_TRUE(CreateStreamTable({{11, 40}}));
    ASSERT_TRUE(CreateMc2Table({{"g1", 8, 7, "1,2"}}));

    EXPECT_EQ(RunLoader(), ANALYSIS_OK);
    EXPECT_EQ(RunLoader(), ANALYSIS_OK);

    DataInventory &inventory = DataInventory::GetInstance();
    const auto hashMap = inventory.GetPtr<GeHashMap>(Common::HOST_ID);
    ASSERT_NE(hashMap, nullptr);
    EXPECT_EQ(hashMap->size(), 1U);
    EXPECT_EQ(hashMap->at("k1"), "v1");
    const auto streamMap = inventory.GetPtr<StreamMap>(Common::HOST_ID);
    ASSERT_NE(streamMap, nullptr);
    EXPECT_EQ(streamMap->size(), 1U);
    EXPECT_EQ(streamMap->at(11), 40U);
    const auto commInfos = inventory.GetPtr<std::vector<Mc2CommInfo>>(Common::HOST_ID);
    ASSERT_NE(commInfos, nullptr);
    EXPECT_EQ(commInfos->size(), 1U);
}

TEST_F(LoadHostGlobalDataUTest, DuplicateLogicStreamRowsKeepFirstOccurrence)
{
    ASSERT_TRUE(CreateStreamTable({{11, 40}, {11, 41}}));

    EXPECT_EQ(RunLoader(), ANALYSIS_OK);

    const auto streamMap = DataInventory::GetInstance().GetPtr<StreamMap>(Common::HOST_ID);
    ASSERT_NE(streamMap, nullptr);
    ASSERT_EQ(streamMap->size(), 1U);
    EXPECT_EQ(streamMap->at(11), 40U);
}
