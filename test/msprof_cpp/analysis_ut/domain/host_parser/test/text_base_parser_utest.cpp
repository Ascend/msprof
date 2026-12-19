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

#include <unistd.h>

#include <algorithm>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "analysis/csrc/domain/services/parser/host/text_base_parser.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "gtest/gtest.h"

using namespace Analysis::Domain;
using namespace Analysis::Utils;

namespace
{
const std::string TEST_ROOT = "./text_base_parser_utest";

void WriteTextFile(const std::string &path, const std::string &content)
{
    FileWriter writer(path);
    ASSERT_TRUE(writer.IsOpen());
    writer.WriteText(content);
}

class TestLineParser final : public LineTextParser<std::vector<std::string>>
{
   public:
    TestLineParser(std::string parserName, std::vector<std::string> files, bool skipOnLine = false)
        : LineTextParser(std::move(parserName), std::move(files)), skipOnLine_(skipOnLine)
    {
    }

    TestLineParser(std::string parserName, std::string sourceDir, std::vector<std::string> prefixes,
                   std::vector<std::string> suffixFilters, std::function<void(std::vector<std::string> &)> sorter)
        : LineTextParser(std::move(parserName), std::move(sourceDir), std::move(prefixes), std::move(suffixFilters),
                         std::move(sorter))
    {
    }

    std::vector<std::string> events;
    size_t lastLineCount = 0;
    bool endFileCalled = false;

   protected:
    void BeginFile(const std::string &path) override { events.emplace_back("begin:" + File::BaseName(path)); }

    ParserStatus ParseLine(const std::string &line, size_t lineNo, std::vector<std::string> &output) override
    {
        events.emplace_back("line:" + line);
        if (skipOnLine_)
        {
            return ParserStatus::SKIP_FILE;
        }
        output.push_back(line);
        return ParserStatus::SUCCESS;
    }

    ParserStatus EndFile(const std::string &path, size_t lineCount, std::vector<std::string> &output) override
    {
        endFileCalled = true;
        lastLineCount = lineCount;
        events.emplace_back("end:" + std::to_string(lineCount));
        return ParserStatus::SUCCESS;
    }

   private:
    bool skipOnLine_ = false;
};
}  // namespace

class TextBaseParserUTest : public testing::Test
{
   protected:
    void SetUp() override
    {
        if (File::Exist(TEST_ROOT))
        {
            ASSERT_TRUE(File::RemoveDir(TEST_ROOT, 0));
        }
        ASSERT_TRUE(File::CreateDir(TEST_ROOT));
    }

    void TearDown() override
    {
        if (File::Exist(TEST_ROOT))
        {
            ASSERT_TRUE(File::RemoveDir(TEST_ROOT, 0));
        }
    }
};

TEST_F(TextBaseParserUTest, RunsExplicitFilesWithFileHooks)
{
    const std::string first = File::PathJoin({TEST_ROOT, "a.txt"});
    const std::string second = File::PathJoin({TEST_ROOT, "b.txt"});
    WriteTextFile(first, "alpha\n");
    WriteTextFile(second, "beta\n");

    TestLineParser parser("TestLineParser", {first, second});
    std::vector<std::string> output;
    EXPECT_EQ(ParserStatus::SUCCESS, parser.Run(output));
    EXPECT_EQ((std::vector<std::string>{"alpha", "beta"}), output);
    EXPECT_EQ((std::vector<std::string>{"begin:a.txt", "line:alpha", "end:1", "begin:b.txt", "line:beta", "end:1"}),
              parser.events);
    EXPECT_TRUE(parser.endFileCalled);
    EXPECT_EQ(1U, parser.lastLineCount);
}

TEST_F(TextBaseParserUTest, EmptyFileIsAccepted)
{
    const std::string empty = File::PathJoin({TEST_ROOT, "empty.txt"});
    WriteTextFile(empty, "");

    TestLineParser parser("TestLineParser", {empty});
    std::vector<std::string> output;
    EXPECT_EQ(ParserStatus::SUCCESS, parser.Run(output));
    EXPECT_TRUE(output.empty());
    EXPECT_TRUE(parser.endFileCalled);
    EXPECT_EQ(0U, parser.lastLineCount);
}

TEST_F(TextBaseParserUTest, MissingExplicitFileReturnsError)
{
    const std::string missing = File::PathJoin({TEST_ROOT, "missing.txt"});

    TestLineParser parser("TestLineParser", {missing});
    std::vector<std::string> output;
    EXPECT_EQ(ParserStatus::ERROR, parser.Run(output));
    EXPECT_TRUE(output.empty());
    EXPECT_FALSE(parser.endFileCalled);
}

TEST_F(TextBaseParserUTest, SymlinkToEmptyFileIsAccepted)
{
    const std::string empty = File::PathJoin({TEST_ROOT, "empty.txt"});
    const std::string link = File::PathJoin({TEST_ROOT, "empty_link.txt"});
    WriteTextFile(empty, "");
    ASSERT_EQ(0, symlink("empty.txt", link.c_str()));

    TestLineParser parser("TestLineParser", {link});
    std::vector<std::string> output;
    EXPECT_EQ(ParserStatus::SUCCESS, parser.Run(output));
    EXPECT_TRUE(output.empty());
    EXPECT_TRUE(parser.endFileCalled);
    EXPECT_EQ(0U, parser.lastLineCount);
}

TEST_F(TextBaseParserUTest, SkippedFileDoesNotCallEndFileAndAllSkippedIsNotExist)
{
    const std::string file = File::PathJoin({TEST_ROOT, "skip.txt"});
    WriteTextFile(file, "line\n");

    TestLineParser parser("TestLineParser", {file}, true);
    std::vector<std::string> output;
    EXPECT_EQ(ParserStatus::NOT_EXIST, parser.Run(output));
    EXPECT_TRUE(output.empty());
    EXPECT_FALSE(parser.endFileCalled);
}

TEST_F(TextBaseParserUTest, SourceDirectoryAppliesPrefixSuffixAndSorter)
{
    const std::string source = File::PathJoin({TEST_ROOT, "source"});
    ASSERT_TRUE(File::CreateDir(source));
    WriteTextFile(File::PathJoin({source, "data_1.txt"}), "one\n");
    WriteTextFile(File::PathJoin({source, "data_2.txt"}), "two\n");
    WriteTextFile(File::PathJoin({source, "data_3.done"}), "ignored\n");
    WriteTextFile(File::PathJoin({source, "other.txt"}), "ignored\n");

    TestLineParser parser("TestLineParser", source, {"data"}, {"done"}, [](std::vector<std::string> &files)
                          { std::sort(files.begin(), files.end(), std::greater<std::string>()); });
    std::vector<std::string> output;
    EXPECT_EQ(ParserStatus::SUCCESS, parser.Run(output));
    EXPECT_EQ((std::vector<std::string>{"two", "one"}), output);
}
