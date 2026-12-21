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
}

TEST_F(CCUAddInfoDBDumperUTest, ShouldPreserveRemoteRanksWhenPublishingWaitSignals)
{
    CCUInfoData data;
    data.waitSignalRecords.push_back({0, "11", "20", 0, 2, 1, 1, 8, 1, 39, 2, 210, 3, 4, 17});
    data.waitSignalRecords.push_back({0, "11", "20", 0, 2, 1, 1, 8, 1, 39, 2, 210, 3, 5, 0});
    CCUAddInfoDBDumper dumper(HOST_PATH, true);
    ASSERT_TRUE(dumper.DumpData(data));

    const auto rows = DataInventory::GetInstance().GetHostPtr<std::vector<CcuWaitSignalRow>>();
    ASSERT_NE(nullptr, rows);
    ASSERT_EQ(2U, rows->size());
    EXPECT_EQ(17U, rows->at(0).remoteRankId);
    EXPECT_EQ(0U, rows->at(1).remoteRankId);
}

TEST_F(CCUAddInfoDBDumperUTest, TestDumpEmptyDataShouldNotCreateDatabase)
{
    CCUInfoData data;
    CCUAddInfoDBDumper dumper(HOST_PATH);
    EXPECT_TRUE(dumper.DumpData(data));
    EXPECT_FALSE(File::Exist(DB_PATH));
}

TEST_F(CCUAddInfoDBDumperUTest, TestZeroRowSourceShouldCreateTableBeforeCompletionMarker)
{
    const std::string sourcePath = File::PathJoin({HOST_PATH, "ccu_task_source"});
    CCUInfoData data;
    data.taskSourceParsed = true;
    data.completedFiles.push_back(sourcePath);
    CCUAddInfoDBDumper dumper(HOST_PATH);

    ASSERT_TRUE(dumper.DumpData(data));
    DBRunner runner(DB_PATH);
    EXPECT_TRUE(runner.CheckTableExists("CCUTaskInfo"));
    EXPECT_TRUE(File::Exist(sourcePath + ".complete"));
}

TEST_F(CCUAddInfoDBDumperUTest, TestZeroRowRetryShouldRejectExistingRowsWithoutCreatingMarkers)
{
    CCUInfoData original;
    original.taskRecords.push_back({0, 1, "10", "20", 0, 2, 1, 7, 1, 2, 3});
    CCUAddInfoDBDumper dumper(HOST_PATH);
    ASSERT_TRUE(dumper.DumpData(original));

    const std::string sourcePath = File::PathJoin({HOST_PATH, "zero_row_source"});
    CCUInfoData retry;
    retry.taskSourceParsed = true;
    retry.completedFiles.push_back(sourcePath);
    EXPECT_FALSE(dumper.DumpData(retry));
    EXPECT_FALSE(File::Exist(sourcePath + ".complete"));
    DBRunner runner(DB_PATH);
    std::vector<std::tuple<uint64_t>> count;
    ASSERT_TRUE(runner.QueryData("SELECT COUNT(*) FROM CCUTaskInfo", count));
    ASSERT_EQ(1U, count.size());
    EXPECT_EQ(1U, std::get<0>(count[0]));
}

TEST_F(CCUAddInfoDBDumperUTest, TestCompletedSourceWithoutTableShouldFail)
{
    CCUInfoData data;
    data.taskSourceCompleted = true;
    CCUAddInfoDBDumper dumper(HOST_PATH);

    EXPECT_FALSE(dumper.DumpData(data));
    DBRunner runner(DB_PATH);
    EXPECT_FALSE(runner.CheckTableExists("CCUTaskInfo"));
}

TEST_F(CCUAddInfoDBDumperUTest, TestCompletedSourcePreflightShouldRunBeforeWrites)
{
    CCUInfoData data;
    data.taskRecords.push_back({0, 1, "10", "20", 0, 2, 1, 7, 1, 2, 3});
    data.groupSourceCompleted = true;
    CCUAddInfoDBDumper dumper(HOST_PATH);

    EXPECT_FALSE(dumper.DumpData(data));
    DBRunner runner(DB_PATH);
    EXPECT_FALSE(runner.CheckTableExists("CCUTaskInfo"));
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
