/*
 * -------------------------------------------------------------------------
 * This file is part of the MindStudio project.
 * Copyright (c) 2025 Huawei Technologies Co.,Ltd.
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

#ifndef ANALYSIS_DOMAIN_SERVICES_PARSER_HOST_TEXT_BASE_PARSER_H
#define ANALYSIS_DOMAIN_SERVICES_PARSER_HOST_TEXT_BASE_PARSER_H

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "analysis/csrc/domain/services/parser/host/chunk_generator.h"
#include "analysis/csrc/domain/services/parser/host/parser_status.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/dfx/log.h"
#include "analysis/csrc/infrastructure/utils/file.h"

namespace Analysis
{
namespace Domain
{
// 文件级基类：按 order 遍历文件，负责打开/读取策略；每个文件以“该文件的行集合”交给子类。
template <typename Output>
class TextBaseParser : public ParserState
{
   public:
    TextBaseParser() = default;
    ~TextBaseParser() override = default;

    // Files are either supplied directly or injected as a directory + prefix filters.
    explicit TextBaseParser(std::string parserName, std::vector<std::string> files)
        : ParserState(std::string(), std::move(parserName)), files_(std::move(files))
    {
    }

    TextBaseParser(std::string parserName, std::string sourceDir, std::vector<std::string> prefixes,
                   std::vector<std::string> suffixFilters = {},
                   std::function<void(std::vector<std::string> &)> sorter = {})
        : ParserState(sourceDir, std::move(parserName)),
          sourceDir_(std::move(sourceDir)),
          prefixes_(std::move(prefixes)),
          suffixFilters_(std::move(suffixFilters)),
          sorter_(std::move(sorter))
    {
    }

    ParserStatus Run(Output &output)
    {
        if (files_.empty() && !sourceDir_.empty())
        {
            files_ = Utils::File::GetOriginData(sourceDir_, prefixes_, suffixFilters_);
            if (sorter_)
            {
                sorter_(files_);
            }
        }
        return RunFiles(output);
    }

   protected:
    // Basic flow only: iterate the resolved files and aggregate the per-file result.
    ParserStatus RunFiles(Output &output)
    {
        if (files_.empty())
        {
            return ParserStatus::NOT_EXIST;
        }
        bool accepted = false;
        for (const auto &path : files_)
        {
            const auto result = ProcessFile(path, output);
            if (result == ParserStatus::ERROR)
            {
                return ParserStatus::ERROR;
            }
            if (result == ParserStatus::SUCCESS)
            {
                accepted = true;
            }
        }
        return accepted ? ParserStatus::SUCCESS : ParserStatus::NOT_EXIST;
    }

    virtual ParserStatus ProcessFile(const std::string &path, Output &output) = 0;

   private:
    std::vector<std::string> files_;
    std::string sourceDir_;
    std::vector<std::string> prefixes_;
    std::vector<std::string> suffixFilters_;
    std::function<void(std::vector<std::string> &)> sorter_;
};

// File-level convenience base: subclasses implement ParseFile(lines) directly.
template <typename Output>
class FileTextParser : public TextBaseParser<Output>
{
   public:
    FileTextParser() = default;
    explicit FileTextParser(std::string parserName, std::vector<std::string> files)
        : TextBaseParser<Output>(std::move(parserName), std::move(files))
    {
    }
    FileTextParser(std::string parserName, std::string sourceDir, std::vector<std::string> prefixes,
                   std::vector<std::string> suffixFilters = {},
                   std::function<void(std::vector<std::string> &)> sorter = {})
        : TextBaseParser<Output>(std::move(parserName), std::move(sourceDir), std::move(prefixes),
                                 std::move(suffixFilters), std::move(sorter))
    {
    }

   protected:
    // File-level: ChunkGenerator supplies this file's lines, then ParseFile decodes them.
    ParserStatus ProcessFile(const std::string &path, Output &output) override
    {
        if (!Utils::File::Check(path) || !Utils::File::Exist(path) || !Utils::File::IsFile(path))
        {
            ERROR("Open text file failed: %.", path);
            return ParserStatus::ERROR;
        }
        ChunkGenerator producer(0, path, {}, ChunkMode::TEXT);
        if (producer.ReadChunk() != ANALYSIS_OK)
        {
            ERROR("Read text file failed: %.", path);
            return ParserStatus::ERROR;
        }
        const size_t lineCount = producer.Size();
        std::vector<std::string> lines;
        while (true)
        {
            auto *line = producer.Pop();
            if (line == nullptr)
            {
                break;
            }
            std::unique_ptr<char[]> guard(line);
            lines.emplace_back(guard.get());
        }
        // ChunkGenerator skips an unreadable text file and returns OK; a non-empty file with no line
        // is therefore an I/O failure, not an empty file.
        Utils::FileMetadata metadata;
        if (lineCount == 0 && Utils::File::GetMetadata(path, metadata) && metadata.size > 0)
        {
            ERROR("Read text file failed: %.", path);
            return ParserStatus::ERROR;
        }
        BeginFile(path);
        const auto result = ParseFile(path, lines, output);
        if (result != ParserStatus::SUCCESS)
        {
            return result;
        }
        return EndFile(path, lines.size(), output);
    }

    virtual ParserStatus ParseFile(const std::string &path, const std::vector<std::string> &lines, Output &output) = 0;

    virtual void BeginFile(const std::string &path) {}

    virtual ParserStatus EndFile(const std::string &path, size_t lineCount, Output &output)
    {
        return ParserStatus::SUCCESS;
    }
};

// Line-level base: the file loop is implemented here, subclasses only decode one line.
template <typename Output>
class LineTextParser : public FileTextParser<Output>
{
   public:
    using FileTextParser<Output>::FileTextParser;

   protected:
    ParserStatus ParseFile(const std::string &path, const std::vector<std::string> &lines, Output &output) override
    {
        for (size_t index = 0; index < lines.size(); ++index)
        {
            const auto result = ParseLine(lines[index], index + 1, output);
            if (result != ParserStatus::SUCCESS)
            {
                return result;
            }
        }
        return ParserStatus::SUCCESS;
    }

    virtual ParserStatus ParseLine(const std::string &line, size_t lineNo, Output &output) = 0;
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_SERVICES_PARSER_HOST_TEXT_BASE_PARSER_H
