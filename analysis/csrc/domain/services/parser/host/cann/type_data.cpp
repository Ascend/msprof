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

#include "type_data.h"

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
using namespace Utils;
namespace
{
const std::unordered_map<uint64_t, std::string> whiteTypeData{{27, "DYNAMIC_ENABLE"}, {28, "DYNAMIC_DISABLE"}};
}

bool TypeData::Load(const std::string &path)
{
    auto files = File::GetOriginData(path, filePrefix_, fileFilter_);
    if (files.empty())
    {
        WARN("No type data found.");
        return false;
    }
    return ReadFiles(files);
}

std::string TypeData::Get(uint16_t level, uint64_t type)
{
    if (typeData_.find(level) == typeData_.end())
    {
        ERROR("Failed to found str for level: %", level);
        return std::to_string(type);
    }
    if (typeData_[level].find(type) == typeData_[level].end())
    {
        auto it = whiteTypeData.find(type);
        if (it != whiteTypeData.end())
        {
            return it->second;
        }
        ERROR("Failed to found str for type: %", type);
        return std::to_string(type);
    }
    return typeData_[level][type];
}

std::unordered_map<uint16_t, std::unordered_map<uint64_t, std::string>> &TypeData::GetAll() { return typeData_; }

class TypeInfoTextParser final : public LineTextParser<TypeData>
{
   public:
    TypeInfoTextParser(const std::vector<std::string> &files, TypeData &data)
        : LineTextParser("TypeInfoTextParser", files), data_(data)
    {
    }

   protected:
    void BeginFile(const std::string &path) override { pending_.clear(); }

    ParserStatus ParseLine(const std::string &line, size_t lineNo, TypeData &output) override
    {
        const int expectTokenSize = 2;
        const int expectInnerTokenSize = 2;
        const auto tokens = Utils::Split(line, ":", 1);
        if (tokens.size() != expectTokenSize)
        {
            ERROR("Found illegal type line: %", line);
            return ParserStatus::SUCCESS;
        }
        const auto typeTokens = Utils::Split(tokens[0], "_");
        if (typeTokens.size() != expectInnerTokenSize)
        {
            ERROR("Found illegal type key: %", tokens[0]);
            return ParserStatus::SUCCESS;
        }
        uint16_t level = 0;
        uint64_t type = 0;
        if (Utils::StrToU16(level, typeTokens[0]) != ANALYSIS_OK)
        {
            ERROR("Convert str % to uint16 error", typeTokens[0]);
            return ParserStatus::SUCCESS;
        }
        if (Utils::StrToU64(type, typeTokens[1]) != ANALYSIS_OK)
        {
            ERROR("Convert str % to uint64 error", typeTokens[1]);
            return ParserStatus::SUCCESS;
        }
        const bool duplicateInFile =
            pending_.find(level) != pending_.end() && pending_[level].find(type) != pending_[level].end();
        const bool duplicateInData = data_.typeData_.find(level) != data_.typeData_.end() &&
                                     data_.typeData_[level].find(type) != data_.typeData_[level].end();
        if (duplicateInFile || duplicateInData)
        {
            WARN("Duplicate type found level: %, type: %", level, type);
        }
        pending_[level][type] = tokens[1];
        return ParserStatus::SUCCESS;
    }

    ParserStatus EndFile(const std::string &path, size_t lineCount, TypeData &output) override
    {
        data_.Merge(pending_);
        pending_.clear();
        return ParserStatus::SUCCESS;
    }

   private:
    TypeData &data_;
    std::unordered_map<uint16_t, std::unordered_map<uint64_t, std::string>> pending_;
};

void TypeData::Merge(const std::unordered_map<uint16_t, std::unordered_map<uint64_t, std::string>> &entries)
{
    for (const auto &levelEntry : entries)
    {
        for (const auto &typeEntry : levelEntry.second)
        {
            typeData_[levelEntry.first][typeEntry.first] = typeEntry.second;
        }
    }
}

bool TypeData::ReadFiles(const std::vector<std::string> &files)
{
    TypeInfoTextParser parser(files, *this);
    return parser.Run(*this) != ParserStatus::ERROR;
}

void TypeData::Clear() const { typeData_.clear(); }
}  // namespace Cann
}  // namespace Host
}  // namespace Domain
}  // namespace Analysis
