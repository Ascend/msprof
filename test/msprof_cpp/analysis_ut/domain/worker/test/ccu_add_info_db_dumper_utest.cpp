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

#include "gtest/gtest.h"

#include <limits>
#include <string>
#include <tuple>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_ccu.h"
#include "analysis/csrc/domain/services/persistence/ccu_db_writer.h"
#include "analysis/csrc/domain/services/persistence/host/ccu_add_info_db_dumper.h"
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/utils/file.h"

using namespace Analysis::Domain;
using namespace Analysis::Domain::Host::Cann;
using namespace Analysis::Infra;
using namespace Analysis::Utils;

namespace
{
const std::string HOST_PATH = "./ccu_add_info_dumper_utest";
const std::string DB_PATH = "./ccu_add_info_dumper_utest/sqlite/ccu_add_info.db";
}  // namespace

class CCUAddInfoDBDumperUTest : public testing::Test
{
   protected:
    void SetUp() override
    {
        DataInventory::GetInstance().Reset();
        if (File::Exist(HOST_PATH))
        {
            ASSERT_TRUE(File::RemoveDir(HOST_PATH, 0));
        }
        ASSERT_TRUE(File::CreateDir(HOST_PATH));
    }

    void TearDown() override
    {
        DataInventory::GetInstance().Reset();
        ASSERT_TRUE(File::RemoveDir(HOST_PATH, 0));
    }
};

TEST_F(CCUAddInfoDBDumperUTest, TestDumpDataShouldCreatePythonCompatibleTables)
{
    CCUInfoData data;
    data.taskRecords.push_back({0, 1, "10", "20", 0, 2, 1, 7, 1, 2, 3});
    data.waitSignalRecords.push_back({0, "11", "20", 0, 2, 1, 1, 8, 1, 39, 2, 210, 3, 4, 5});
    data.groupRecords.push_back({0, "12", "20", 0, 2, 1, 1, 9, 1, 119, 2,
                                 "SUM", "INT32", "INT32", 8192, 4, 5});
    data.groupRecords.push_back({0, "13", "20", 0, 2, 1, 1, 10, 1, 120, 2,
                                 "13", "13", "13", 4096, 6, 7});

    CCUAddInfoDBDumper dumper(HOST_PATH);
    ASSERT_TRUE(dumper.DumpData(data));

    DBRunner runner(DB_PATH);
    std::vector<std::tuple<uint32_t, uint32_t, std::string, std::string, uint32_t, uint32_t, uint32_t,
                           uint32_t, uint32_t, uint32_t, uint32_t>> taskRows;
    ASSERT_TRUE(runner.QueryData("SELECT * FROM CCUTaskInfo ORDER BY rowid", taskRows));
    ASSERT_EQ(1U, taskRows.size());
    EXPECT_EQ("10", std::get<2>(taskRows[0]));
    EXPECT_EQ(7U, std::get<7>(taskRows[0]));
    EXPECT_EQ(3U, std::get<10>(taskRows[0]));

    std::vector<std::tuple<uint32_t, std::string, std::string, uint32_t, uint32_t, uint32_t, uint32_t,
                           uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                           uint32_t>> waitRows;
    ASSERT_TRUE(runner.QueryData("SELECT * FROM CCUWaitSignalInfo ORDER BY rowid", waitRows));
    ASSERT_EQ(1U, waitRows.size());
    EXPECT_EQ(210U, std::get<11>(waitRows[0]));
    EXPECT_EQ(4U, std::get<13>(waitRows[0]));
    EXPECT_EQ(5U, std::get<14>(waitRows[0]));

    std::vector<std::tuple<std::string, std::string, std::string>> enumStorageTypes;
    ASSERT_TRUE(runner.QueryData(
        "SELECT typeof(reduce_op_type), typeof(input_data_type), typeof(output_data_type) "
        "FROM CCUGroupInfo ORDER BY rowid",
        enumStorageTypes));
    ASSERT_EQ(2U, enumStorageTypes.size());
    EXPECT_EQ("text", std::get<0>(enumStorageTypes[0]));
    EXPECT_EQ("text", std::get<1>(enumStorageTypes[0]));
    EXPECT_EQ("text", std::get<2>(enumStorageTypes[0]));
    EXPECT_EQ("integer", std::get<0>(enumStorageTypes[1]));
    EXPECT_EQ("integer", std::get<1>(enumStorageTypes[1]));
    EXPECT_EQ("integer", std::get<2>(enumStorageTypes[1]));

    const auto groups = DataInventory::GetInstance().GetHostPtr<std::vector<CcuGroupInfoRow>>();
    ASSERT_NE(nullptr, groups);
    ASSERT_EQ(2U, groups->size());
    EXPECT_EQ(8192U, groups->front().dataSize);
    EXPECT_EQ(4096U, groups->back().dataSize);
}

TEST_F(CCUAddInfoDBDumperUTest, ShouldPreserveRemoteRanksWhenPublishingWaitSignals)
{
    CCUInfoData data;
    data.waitSignalRecords.push_back({0, "11", "20", 0, 2, 1, 1, 8, 1, 39, 2, 210, 3, 4, 17});
    data.waitSignalRecords.push_back({0, "11", "20", 0, 2, 1, 1, 8, 1, 39, 2, 210, 3, 5, 0});
    CCUAddInfoDBDumper dumper(HOST_PATH);
    ASSERT_TRUE(dumper.DumpData(data));

    const auto rows = DataInventory::GetInstance().GetHostPtr<std::vector<CcuWaitSignalRow>>();
    ASSERT_NE(nullptr, rows);
    ASSERT_EQ(2U, rows->size());
    EXPECT_EQ(17U, rows->at(0).remoteRankId);
    EXPECT_EQ(0U, rows->at(1).remoteRankId);

    std::vector<std::tuple<uint32_t>> ranks;
    ASSERT_TRUE(DBRunner(DB_PATH).QueryData("SELECT remote_rank_id FROM CCUWaitSignalInfo ORDER BY rowid", ranks));
    ASSERT_EQ(2U, ranks.size());
    EXPECT_EQ(17U, std::get<0>(ranks.front()));
    EXPECT_EQ(0U, std::get<0>(ranks.back()));
}

TEST_F(CCUAddInfoDBDumperUTest, TestDumpEmptyDataShouldNotCreateDatabase)
{
    CCUInfoData data;
    CCUAddInfoDBDumper dumper(HOST_PATH);
    EXPECT_TRUE(dumper.DumpData(data));
    EXPECT_FALSE(File::Exist(DB_PATH));
}

TEST_F(CCUAddInfoDBDumperUTest, TestZeroRowSourceShouldCreateEmptyTable)
{
    CCUInfoData data;
    data.taskSourceParsed = true;
    ASSERT_TRUE(CCUAddInfoDBDumper(HOST_PATH).DumpData(data));
    DBRunner runner(DB_PATH);
    std::vector<std::tuple<uint32_t>> rows;
    ASSERT_TRUE(runner.QueryData("SELECT task_id FROM CCUTaskInfo", rows));
    EXPECT_TRUE(rows.empty());
    EXPECT_FALSE(runner.CheckTableExists("CCUWaitSignalInfo"));
    EXPECT_FALSE(runner.CheckTableExists("CCUGroupInfo"));
}

TEST_F(CCUAddInfoDBDumperUTest, RepeatedDumpRejectsExistingWaitTableAndPreservesOriginalRank)
{
    CCUInfoData data;
    data.waitSignalRecords.push_back({0, "11", "20", 0, 2, 1, 1, 8, 1, 39, 2, 210, 3, 4, 17});
    CCUAddInfoDBDumper dumper(HOST_PATH);
    ASSERT_TRUE(dumper.DumpData(data));

    DataInventory::GetInstance().Reset();
    data.taskRecords.push_back({0, 1, "10", "20", 0, 2, 1, 7, 1, 2, 3});
    data.waitSignalRecords[0].remoteRankId = 0;
    EXPECT_FALSE(dumper.DumpData(data));

    DBRunner runner(DB_PATH);
    EXPECT_FALSE(runner.CheckTableExists("CCUTaskInfo"));
    std::vector<std::tuple<uint32_t>> rows;
    ASSERT_TRUE(runner.QueryData("SELECT remote_rank_id FROM CCUWaitSignalInfo", rows));
    ASSERT_EQ(1U, rows.size());
    EXPECT_EQ(17U, std::get<0>(rows[0]));
    EXPECT_EQ(nullptr, DataInventory::GetInstance().GetHostPtr<std::vector<CcuWaitSignalRow>>());
}

TEST_F(CCUAddInfoDBDumperUTest, GroupCreationFailureLeavesNoPartialTablesOrPublishedSamples)
{
    CCUInfoData data;
    data.taskRecords.push_back({0, 1, "10", "20", 0, 2, 1, 7, 1, 2, 3});
    data.waitSignalRecords.push_back({0, "11", "20", 0, 2, 1, 1, 8, 1, 39, 2, 210, 3, 4, 17});
    data.groupRecords.push_back({0, "12", "20", 0, 2, 1, 1, 9, 1, 119, 2, "SUM", "INT32", "INT32", 8192, 4, 5});
    ASSERT_TRUE(File::CreateDir(File::PathJoin({HOST_PATH, "sqlite"})));
    DBRunner runner(DB_PATH);
    // A view conflicts with the last table name but is not a business table.
    ASSERT_TRUE(runner.UpdateData("CREATE VIEW CCUGroupInfo AS SELECT 1 AS task_id"));
    EXPECT_FALSE(CCUAddInfoDBDumper(HOST_PATH).DumpData(data));

    std::vector<std::tuple<std::string>> tables;
    ASSERT_TRUE(runner.QueryData("SELECT name FROM sqlite_master WHERE type='table'", tables));
    EXPECT_TRUE(tables.empty());
    const auto& inventory = DataInventory::GetInstance();
    EXPECT_EQ(nullptr, inventory.GetHostPtr<std::vector<CcuWaitSignalRow>>());
    EXPECT_EQ(nullptr, inventory.GetHostPtr<std::vector<CcuGroupInfoRow>>());
}

TEST_F(CCUAddInfoDBDumperUTest, InsertFailureRemovesOnlyTablesCreatedForCurrentImport)
{
    ASSERT_TRUE(File::CreateDir(File::PathJoin({HOST_PATH, "sqlite"})));
    DBRunner runner(DB_PATH);
    ASSERT_TRUE(runner.CreateTable("Previous", {{"id", "INTEGER"}}));
    const std::vector<std::tuple<uint32_t>> rows = {{1U}, {1U}};
    CcuDbWriter writer(DB_PATH);
    ASSERT_TRUE(writer.Save("First", {{"id", "INTEGER"}}, rows));
    EXPECT_FALSE(writer.Save("Second", {{"id", "INTEGER", true}}, rows));

    std::vector<std::tuple<std::string>> tables;
    ASSERT_TRUE(runner.QueryData("SELECT name FROM sqlite_master WHERE type='table'", tables));
    ASSERT_EQ(1U, tables.size());
    EXPECT_EQ("Previous", std::get<0>(tables.front()));
}

TEST_F(CCUAddInfoDBDumperUTest, TestIntegerOverflowPreflightShouldRunBeforeWrites)
{
    CCUInfoData data;
    data.taskRecords.push_back({0, 1, "10", "20", 0, 2, 1, 7, 1, 2, 3});
    data.groupRecords.push_back({0, "12", "20", 0, 2, 1, 1, 9, 1, 119, 2, "SUM", "INT32", "INT32",
                                 static_cast<uint64_t>(std::numeric_limits<int64_t>::max()) + 1, 4, 5});
    CCUAddInfoDBDumper dumper(HOST_PATH);

    EXPECT_FALSE(dumper.DumpData(data));
    DBRunner runner(DB_PATH);
    EXPECT_FALSE(runner.CheckTableExists("CCUTaskInfo"));
    EXPECT_FALSE(runner.CheckTableExists("CCUGroupInfo"));
}
