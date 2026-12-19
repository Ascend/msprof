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

#include "hash_data.h"

#include "analysis/csrc/domain/services/parser/host/text_base_parser.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/dfx/log.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
namespace Host
{
namespace Cann
{

using namespace Analysis::Utils;

bool Cann::HashData::Load(const std::string &path)
{
    auto files = File::GetOriginData(path, filePrefix_, fileFilter_);
    if (files.empty())
    {
        WARN("No hash data found.");
        return false;
    }
    return ReadFiles(files);
}

std::string HashData::Get(uint64_t hash)
{
    if (hashData_.find(hash) != hashData_.end())
    {
        return hashData_[hash];
    }
    ERROR("Failed to found str for hash: %", hash);
    return std::to_string(hash);
}

std::unordered_map<uint64_t, std::string> &HashData::GetAll() { return hashData_; }

class HashTextParser final : public LineTextParser<HashData>
{
   public:
    HashTextParser(const std::vector<std::string> &files, HashData &data)
        : LineTextParser("HashTextParser", files), data_(data)
    {
    }

   protected:
    void BeginFile(const std::string &path) override { pending_.clear(); }

    ParserStatus ParseLine(const std::string &line, size_t lineNo, HashData &output) override
    {
        const int expectTokenSize = 2;
        const auto tokens = Utils::Split(line, ":", 1);
        if (tokens.size() != expectTokenSize)
        {
            ERROR("Found illegal hash line: %", line);
            return ParserStatus::SUCCESS;
        }
        uint64_t key = 0;
        if (Utils::StrToU64(key, tokens[0]) != ANALYSIS_OK)
        {
            ERROR("Convert str % to uint64 error", tokens[0]);
            return ParserStatus::SUCCESS;
        }
        if (pending_.find(key) != pending_.end() || data_.hashData_.find(key) != data_.hashData_.end())
        {
            WARN("Duplicate hash found key: %", key);
        }
        pending_[key] = tokens[1];
        return ParserStatus::SUCCESS;
    }

    ParserStatus EndFile(const std::string &path, size_t lineCount, HashData &output) override
    {
        data_.Merge(pending_);
        pending_.clear();
        return ParserStatus::SUCCESS;
    }

   private:
    HashData &data_;
    std::unordered_map<uint64_t, std::string> pending_;
};

void HashData::Merge(const std::unordered_map<uint64_t, std::string> &entries)
{
    for (const auto &entry : entries)
    {
        hashData_[entry.first] = entry.second;
    }
}

bool HashData::ReadFiles(const std::vector<std::string> &files)
{
    HashTextParser parser(files, *this);
    return parser.Run(*this) != ParserStatus::ERROR;
}

void HashData::Clear() const { hashData_.clear(); }
}  // namespace Cann
}  // namespace Host
}  // namespace Domain
}  // namespace Analysis
