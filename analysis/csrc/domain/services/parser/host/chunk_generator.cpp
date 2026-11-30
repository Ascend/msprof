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

#include "analysis/csrc/domain/services/parser/host/chunk_generator.h"

#include <algorithm>

#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/dfx/log.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Utils;

ChunkGenerator::ChunkGenerator(uint32_t chunkSize, const std::string &path, const std::vector<std::string> &filePrefix,
                               ChunkMode mode)
    : mode_(mode), chunkSize_(chunkSize)
{
    if (!path.empty() && File::Exist(path) && File::IsFile(path))
    {
        readFiles_.push_back(path);
        return;
    }
    auto files = File::GetOriginData(path, filePrefix, {"done", "complete"});
    files = File::SortFilesByAgingAndSliceNum(files);
    std::move(files.begin(), files.end(), back_inserter(readFiles_));
}

ChunkGenerator::~ChunkGenerator()
{
    readFiles_.clear();
    remainSize_ = 0;
    ss_.clear();
    ss_.str("");
}

int ChunkGenerator::ReadChunk()
{
    if (mode_ == ChunkMode::TEXT)
    {
        return ReadChunkText();
    }
    return ReadChunkBinary();
}

int ChunkGenerator::ReadChunkBinary()
{
    if (chunkSize_ <= 0)
    {
        ERROR("Chunk size is invalid");
        return ANALYSIS_ERROR;
    }
    while (!readFiles_.empty())
    {
        auto filePath = readFiles_.front();
        readFiles_.pop_front();
        FileReader fd(filePath, std::ios::in | std::ios::binary);
        if (fd.ReadBinary(ss_) != ANALYSIS_OK)
        {
            ERROR("The read chunk binary failed: %", filePath);
            return ANALYSIS_ERROR;
        }
        auto fileSize = File::Size(filePath);
        if (fileSize % static_cast<uint64_t>(chunkSize_) != 0)
        {
            ERROR("The read chunk file size is invalid: %", filePath);
            return ANALYSIS_ERROR;
        }
        remainSize_ += fileSize / static_cast<uint64_t>(chunkSize_);
    }
    return ANALYSIS_OK;
}

int ChunkGenerator::ReadChunkText()
{
    // TEXT loads every file up front; after that Pop reads only from memory, never from disk.
    while (!readFiles_.empty())
    {
        const std::string filePath = readFiles_.front();
        readFiles_.pop_front();
        std::vector<std::string> fileLines;
        FileReader fd(filePath);
        if (!fd.IsOpen() || fd.ReadText(fileLines) != ANALYSIS_OK)
        {
            // Skip unreadable files: returning an error would fail the whole batch, while keeping
            // the file would retry it repeatedly.
            ERROR("The read text file failed: %, skipped", filePath);
            continue;
        }
        // One instance serves one file, so the caller owns the chunk-to-file mapping and the lines
        // only need to be appended here. An empty file contributes no line; the caller decides
        // whether that is an error.
        std::move(fileLines.begin(), fileLines.end(), back_inserter(lines_));
    }
    return ANALYSIS_OK;
}

CHAR_PTR ChunkGenerator::Pop()
{
    if (mode_ == ChunkMode::TEXT)
    {
        return PopText();
    }
    return PopBinary();
}

CHAR_PTR ChunkGenerator::PopBinary()
{
    if (remainSize_ == 0)
    {
        WARN("Nothing remain to Pop.");
        return nullptr;
    }
    auto chunk = new (std::nothrow) char[chunkSize_];
    if (!chunk)
    {
        ERROR("New chunk failed.");
        return nullptr;
    }
    ss_.read(chunk, chunkSize_);
    --remainSize_;
    return chunk;
}

CHAR_PTR ChunkGenerator::PopText()
{
    if (lines_.empty())
    {
        return nullptr;
    }
    std::string line = std::move(lines_.front());
    lines_.pop_front();
    // A TEXT chunk is NUL-terminated, unlike the fixed-size BINARY chunk, so callers can treat it as
    // a C string.
    auto textChunk = new (std::nothrow) char[line.size() + 1];
    if (!textChunk)
    {
        ERROR("New chunk failed.");
        return nullptr;
    }
    std::copy(line.begin(), line.end(), textChunk);
    textChunk[line.size()] = '\0';
    return textChunk;
}

bool ChunkGenerator::Empty() const
{
    if (mode_ == ChunkMode::TEXT)
    {
        return lines_.empty();
    }
    return remainSize_ == 0;
}

size_t ChunkGenerator::Size() const
{
    if (mode_ == ChunkMode::TEXT)
    {
        // Every line is already loaded, so the remaining line count is the remaining chunk count.
        return lines_.size();
    }
    return remainSize_;
}
}  // namespace Domain
}  // namespace Analysis
