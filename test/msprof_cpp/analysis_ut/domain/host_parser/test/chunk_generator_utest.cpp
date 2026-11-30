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

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "analysis/csrc/domain/services/parser/host/chunk_generator.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "gtest/gtest.h"

using namespace Analysis::Domain;
using namespace Analysis::Utils;

namespace
{
const std::string CG_DATA_DIR = "./chunk_generator_utest";
const uint32_t CG_CHUNK_SIZE = 256;
const std::vector<std::string> CG_FILE_PREFIX = {"unaging.additional.cg_utest.slice",
                                                 "aging.additional.cg_utest.slice"};

std::string MakeRecord(char value) { return std::string(CG_CHUNK_SIZE, value); }

void WriteFile(const std::string &dir, const std::string &fileName, const std::string &content)
{
    FileWriter writer(File::PathJoin({dir, fileName}), std::ios::out | std::ios::binary);
    writer.WriteText(content.data(), content.size());
}

std::vector<std::string> PopAll(ChunkGenerator &generator)
{
    std::vector<std::string> chunks;
    while (!generator.Empty())
    {
        std::unique_ptr<char[]> chunk(generator.Pop());
        EXPECT_NE(nullptr, chunk.get());
        if (chunk == nullptr)
        {
            break;
        }
        chunks.emplace_back(chunk.get(), CG_CHUNK_SIZE);
    }
    return chunks;
}

// TEXT lines have variable length and each chunk is NUL-terminated, so unlike BINARY they cannot
// be built from a fixed length.
std::vector<std::string> PopAllLines(ChunkGenerator &generator)
{
    std::vector<std::string> lines;
    while (!generator.Empty())
    {
        std::unique_ptr<char[]> line(generator.Pop());
        EXPECT_NE(nullptr, line.get());
        if (line == nullptr)
        {
            break;
        }
        lines.emplace_back(line.get());
    }
    return lines;
}
}  // namespace

class ChunkGeneratorUTest : public testing::Test
{
   protected:
    void SetUp() override
    {
        File::RemoveDir(CG_DATA_DIR, 0);
        ASSERT_TRUE(File::CreateDir(CG_DATA_DIR));
    }

    void TearDown() override { File::RemoveDir(CG_DATA_DIR, 0); }

    std::string CaseDir(const std::string &name)
    {
        auto dir = File::PathJoin({CG_DATA_DIR, name});
        EXPECT_TRUE(File::CreateDir(dir));
        return dir;
    }
};

TEST_F(ChunkGeneratorUTest, ThreeParamApiReadsAlignedSlicesInAgingOrder)
{
    auto dir = CaseDir("aligned");
    WriteFile(dir, "unaging.additional.cg_utest.slice_0", MakeRecord('A'));
    WriteFile(dir, "aging.additional.cg_utest.slice_1", MakeRecord('B'));

    ChunkGenerator generator(CG_CHUNK_SIZE, dir, CG_FILE_PREFIX);
    ASSERT_EQ(Analysis::ANALYSIS_OK, generator.ReadChunk());
    ASSERT_EQ(2U, generator.Size());
    const std::vector<std::string> expected = {MakeRecord('A'), MakeRecord('B')};
    EXPECT_EQ(expected, PopAll(generator));
}

TEST_F(ChunkGeneratorUTest, UnalignedFileSizeReturnsError)
{
    auto badDir = CaseDir("unaligned");
    WriteFile(badDir, "unaging.additional.cg_utest.slice_0", std::string(10, 'x') + MakeRecord('A'));
    ChunkGenerator badGenerator(CG_CHUNK_SIZE, badDir, CG_FILE_PREFIX);
    EXPECT_EQ(Analysis::ANALYSIS_ERROR, badGenerator.ReadChunk());
}

TEST_F(ChunkGeneratorUTest, EmptyDirAndZeroByteFileAreOk)
{
    auto emptyDir = CaseDir("empty");
    auto zeroDir = CaseDir("zero");
    WriteFile(zeroDir, "unaging.additional.cg_utest.slice_0", "");

    ChunkGenerator emptyGenerator(CG_CHUNK_SIZE, emptyDir, CG_FILE_PREFIX);
    EXPECT_EQ(Analysis::ANALYSIS_OK, emptyGenerator.ReadChunk());
    EXPECT_TRUE(emptyGenerator.Empty());

    ChunkGenerator zeroGenerator(CG_CHUNK_SIZE, zeroDir, CG_FILE_PREFIX);
    EXPECT_EQ(Analysis::ANALYSIS_OK, zeroGenerator.ReadChunk());
    EXPECT_TRUE(zeroGenerator.Empty());
}

TEST_F(ChunkGeneratorUTest, MultipleAlignedRecordsFromOneFile)
{
    auto dir = CaseDir("multi");
    WriteFile(dir, "unaging.additional.cg_utest.slice_0", MakeRecord('A') + MakeRecord('B'));
    ChunkGenerator generator(CG_CHUNK_SIZE, dir, CG_FILE_PREFIX);
    ASSERT_EQ(Analysis::ANALYSIS_OK, generator.ReadChunk());
    const std::vector<std::string> expected = {MakeRecord('A'), MakeRecord('B')};
    EXPECT_EQ(expected, PopAll(generator));
}

TEST_F(ChunkGeneratorUTest, TextModeSingleFileYieldsOneLinePerChunk)
{
    auto dir = CaseDir("text_lines");
    WriteFile(dir, "host_pmu_1.data", "alpha\nbeta\ngamma\n");

    ChunkGenerator generator(0, File::PathJoin({dir, "host_pmu_1.data"}), {}, ChunkMode::TEXT);
    ASSERT_EQ(Analysis::ANALYSIS_OK, generator.ReadChunk());
    // ReadChunk has already loaded every line, so Size is the remaining line count.
    ASSERT_EQ(3U, generator.Size());
    const std::vector<std::string> expected = {"alpha", "beta", "gamma"};
    EXPECT_EQ(expected, PopAllLines(generator));
    EXPECT_TRUE(generator.Empty());
    EXPECT_EQ(0U, generator.Size());
}

TEST_F(ChunkGeneratorUTest, TextModeEmptyFileYieldsNoLine)
{
    auto dir = CaseDir("text_empty");
    WriteFile(dir, "host_pmu_empty.data", "");

    ChunkGenerator generator(0, File::PathJoin({dir, "host_pmu_empty.data"}), {}, ChunkMode::TEXT);
    ASSERT_EQ(Analysis::ANALYSIS_OK, generator.ReadChunk());
    // An empty file contributes no line, so the generator stays empty and the caller decides
    // whether a file with no content is an error.
    EXPECT_TRUE(generator.Empty());
    EXPECT_EQ(0U, generator.Size());
    EXPECT_EQ(nullptr, generator.Pop());
}

TEST_F(ChunkGeneratorUTest, TextModeConcreteFileIgnoresPrefix)
{
    auto dir = CaseDir("text_file_prefix");
    WriteFile(dir, "host_pmu_1.data", "alpha\nbeta\n");

    // The path already names a concrete file, so the prefix does not narrow anything.
    ChunkGenerator generator(0, File::PathJoin({dir, "host_pmu_1.data"}),
                             std::vector<std::string>{"unrelated_prefix_"}, ChunkMode::TEXT);
    ASSERT_EQ(Analysis::ANALYSIS_OK, generator.ReadChunk());
    ASSERT_EQ(2U, generator.Size());
    const std::vector<std::string> expected = {"alpha", "beta"};
    EXPECT_EQ(expected, PopAllLines(generator));
}

TEST_F(ChunkGeneratorUTest, TextModeKeepsLastLineWithoutTrailingNewline)
{
    auto dir = CaseDir("text_tail");
    WriteFile(dir, "tail.data", "first\nsecond");

    ChunkGenerator generator(0, File::PathJoin({dir, "tail.data"}), {}, ChunkMode::TEXT);
    ASSERT_EQ(Analysis::ANALYSIS_OK, generator.ReadChunk());
    const std::vector<std::string> expected = {"first", "second"};
    EXPECT_EQ(expected, PopAllLines(generator));
}

TEST_F(ChunkGeneratorUTest, TextModeMissingFileIsSkipped)
{
    auto dir = CaseDir("text_missing");
    // Unreadable files are skipped rather than reported: an error would fail the whole batch, and
    // a retry would hit the same file again.
    ChunkGenerator generator(0, File::PathJoin({dir, "no_such_file.data"}), {}, ChunkMode::TEXT);
    EXPECT_EQ(Analysis::ANALYSIS_OK, generator.ReadChunk());
    EXPECT_TRUE(generator.Empty());
    EXPECT_EQ(0U, generator.Size());
    EXPECT_EQ(nullptr, generator.Pop());
}

TEST_F(ChunkGeneratorUTest, TextModeDirectoryApiExcludesCompletionMarkers)
{
    auto dir = CaseDir("text_dir");
    WriteFile(dir, "host_pmu_1.data", "alpha\nbeta\n");
    // The completion markers share the prefix with the data file and must not be read as data.
    WriteFile(dir, "host_pmu_1.data.done", "ignored\n");
    WriteFile(dir, "host_pmu_2.data.complete", "ignored\n");

    ChunkGenerator generator(0, dir, std::vector<std::string>{"host_pmu_"}, ChunkMode::TEXT);
    ASSERT_EQ(Analysis::ANALYSIS_OK, generator.ReadChunk());
    ASSERT_EQ(2U, generator.Size());
    const std::vector<std::string> expected = {"alpha", "beta"};
    EXPECT_EQ(expected, PopAllLines(generator));
}

TEST_F(ChunkGeneratorUTest, TextModeDirectoryApiConcatenatesAllFiles)
{
    auto dir = CaseDir("text_multi");
    WriteFile(dir, "unaging.text.cg_utest.slice_0", "a1\na2\n");
    WriteFile(dir, "aging.text.cg_utest.slice_1", "b1\n");

    const std::vector<std::string> prefix = {"unaging.text.cg_utest.slice", "aging.text.cg_utest.slice"};
    ChunkGenerator generator(0, dir, prefix, ChunkMode::TEXT);
    ASSERT_EQ(Analysis::ANALYSIS_OK, generator.ReadChunk());
    // The directory API walks multiple files and appends their lines into one buffer. The order
    // between files follows the existing aging/slice sort, so only the content set is checked here,
    // keeping the sorting rule out of this case.
    auto lines = PopAllLines(generator);
    std::sort(lines.begin(), lines.end());
    const std::vector<std::string> expected = {"a1", "a2", "b1"};
    EXPECT_EQ(expected, lines);
}

TEST_F(ChunkGeneratorUTest, ZeroChunkSizeReturnsError)
{
    auto dir = CaseDir("zero_chunk");
    WriteFile(dir, "unaging.additional.cg_utest.slice_0", MakeRecord('A'));

    ChunkGenerator generator(0, dir, CG_FILE_PREFIX);
    EXPECT_EQ(Analysis::ANALYSIS_ERROR, generator.ReadChunk());
}

TEST_F(ChunkGeneratorUTest, SingleArgConstructorProducesNothing)
{
    // The single-argument constructor is kept as existing API; with no file source it should
    // neither fail nor produce chunks.
    ChunkGenerator generator(CG_CHUNK_SIZE);
    EXPECT_EQ(Analysis::ANALYSIS_OK, generator.ReadChunk());
    EXPECT_TRUE(generator.Empty());
    EXPECT_EQ(0U, generator.Size());
    EXPECT_EQ(nullptr, generator.Pop());
}
