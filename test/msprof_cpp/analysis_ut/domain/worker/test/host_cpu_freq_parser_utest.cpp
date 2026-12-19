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

#include <string>
#include <tuple>
#include <vector>

#include "analysis/csrc/domain/services/parser/host/system/host_cpu_freq_parser.h"
#include "analysis/csrc/domain/services/persistence/host/host_system_profile_dumper.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "gtest/gtest.h"

using namespace Analysis::Domain;
using namespace Analysis::Infra;
using namespace Analysis::Utils;

namespace
{
const std::string TEST_ROOT = "./host_cpu_freq_parser_utest";
const std::string DATA_DIR = "data";

void WriteTextFile(const std::string &path, const std::string &content)
{
    FileWriter writer(path);
    ASSERT_TRUE(writer.IsOpen());
    writer.WriteText(content);
}
}  // namespace

class HostCpuFreqParserUTest : public testing::Test
{
   protected:
    void SetUp() override
    {
        if (File::Exist(TEST_ROOT))
        {
            ASSERT_TRUE(File::RemoveDir(TEST_ROOT, 0));
        }
        ASSERT_TRUE(File::CreateDir(TEST_ROOT));
        ASSERT_TRUE(File::CreateDir(File::PathJoin({TEST_ROOT, DATA_DIR})));
        ASSERT_TRUE(File::CreateDir(File::PathJoin({TEST_ROOT, "sqlite"})));
    }

    void TearDown() override
    {
        if (File::Exist(TEST_ROOT))
        {
            ASSERT_TRUE(File::RemoveDir(TEST_ROOT, 0));
        }
    }
};

TEST_F(HostCpuFreqParserUTest, ParsesSlicesInNumericOrderAndCarriesTimestamp)
{
    const auto dataDir = File::PathJoin({TEST_ROOT, DATA_DIR});
    WriteTextFile(File::PathJoin({dataDir, "host_cpu_freq.data.slice_2"}), "time 200\ncpu2 2000\n");
    // slice_10 has no time line; it must inherit the timestamp of slice_2, which requires numeric ordering.
    WriteTextFile(File::PathJoin({dataDir, "host_cpu_freq.data.slice_10"}), "cpu10 1000\n");

    HostCpuFreqParser parser(TEST_ROOT);
    auto rows = parser.ParseData();
    ASSERT_NE(parser.GetStatus(), ParserStatus::ERROR);
    ASSERT_EQ(2U, rows.size());
    EXPECT_EQ(200U, std::get<0>(rows[0]));
    EXPECT_EQ("cpu2", std::get<1>(rows[0]));
    EXPECT_DOUBLE_EQ(2000.0, std::get<2>(rows[0]));
    EXPECT_EQ(200U, std::get<0>(rows[1]));
    EXPECT_EQ("cpu10", std::get<1>(rows[1]));
    EXPECT_DOUBLE_EQ(1000.0, std::get<2>(rows[1]));

    // A repeated ParseData must start from a clean timestamp state.
    auto again = parser.ParseData();
    ASSERT_EQ(rows.size(), again.size());
    for (size_t i = 0; i < rows.size(); ++i)
    {
        EXPECT_EQ(rows[i], again[i]);
    }
}

TEST_F(HostCpuFreqParserUTest, DumperPersistsParsedRows)
{
    const auto dataDir = File::PathJoin({TEST_ROOT, DATA_DIR});
    WriteTextFile(File::PathJoin({dataDir, "host_cpu_freq.data.slice_0"}), "time 300\ncpu0 3000\n");

    HostCpuFreqParser parser(TEST_ROOT);
    auto rows = parser.ParseData();
    ASSERT_NE(parser.GetStatus(), ParserStatus::ERROR);
    ASSERT_EQ(1U, rows.size());

    HostCpuFreqDumper dumper(TEST_ROOT);
    ASSERT_TRUE(dumper.DumpData(rows));

    const auto dbPath = File::PathJoin({TEST_ROOT, "sqlite", "host_cpu_freq.db"});
    DBRunner runner(dbPath);
    std::vector<std::tuple<uint64_t, std::string, double>> dbRows;
    ASSERT_TRUE(runner.QueryData("SELECT timestamp, cpu_no, freq FROM CpuFreq", dbRows));
    ASSERT_EQ(1U, dbRows.size());
    EXPECT_EQ(300U, std::get<0>(dbRows[0]));
    EXPECT_EQ("cpu0", std::get<1>(dbRows[0]));
    EXPECT_DOUBLE_EQ(3000.0, std::get<2>(dbRows[0]));
}
