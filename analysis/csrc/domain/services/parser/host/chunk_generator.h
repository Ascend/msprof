/* -------------------------------------------------------------------------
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
 * -------------------------------------------------------------------------*/

#ifndef ANALYSIS_PARSER_CHUNK_GENERATOR_H
#define ANALYSIS_PARSER_CHUNK_GENERATOR_H

#include <deque>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
enum class ChunkMode
{
    BINARY = 0,  // fixed-size binary records, one record per chunk of chunkSize_ bytes
    TEXT = 1,    // text lines, one line per chunk
};

// Generates data chunks for a parser.
// It provides the following:
// 1. Resolves the files to read from the file name prefixes and suffixes
// 2. ReadChunk: loads data; BINARY stores it into std::stringstream, TEXT loads all lines at once
// 3. Pop: BINARY yields one record of chunkSize_ bytes, TEXT yields one line
class ChunkGenerator
{
   public:
    explicit ChunkGenerator(uint32_t chunkSize) : chunkSize_(chunkSize) {}
    // A non-empty prefix enumerates the directory. An empty prefix means the caller already resolved
    // the source to a single file, so the path is taken as that file.
    ChunkGenerator(uint32_t chunkSize, const std::string &path, const std::vector<std::string> &filePrefix = {},
                   ChunkMode mode = ChunkMode::BINARY);
    virtual ~ChunkGenerator();

    int ReadChunk();
    Utils::CHAR_PTR Pop();
    bool Empty() const;
    size_t Size() const;

   private:
    // Fills the buffer from every file as fixed-size binary records, counting chunkSize_ bytes per chunk.
    int ReadChunkBinary();
    // Fills the line buffer from every file, one line per chunk.
    int ReadChunkText();
    // Takes one fixed-size record out of the binary buffer.
    Utils::CHAR_PTR PopBinary();
    // Takes one NUL-terminated line out of the text buffer.
    Utils::CHAR_PTR PopText();

    std::stringstream ss_;
    std::deque<std::string> readFiles_;
    ChunkMode mode_ = ChunkMode::BINARY;  // keeps the original binary chunking by default
    std::streamsize chunkSize_ = 0;       // one data chunk bytes, used by BINARY only
    size_t remainSize_ = 0;               // remain chunk number in ss_
    std::deque<std::string> lines_;       // pending text lines, loaded once by ReadChunk in TEXT mode
};  // class ChunkGenerator
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_PARSER_CHUNK_GENERATOR_H
