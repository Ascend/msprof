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

#ifndef ANALYSIS_DOMAIN_SERVICES_PARSER_HOST_PARSER_STATUS_H
#define ANALYSIS_DOMAIN_SERVICES_PARSER_HOST_PARSER_STATUS_H

#include <string>
#include <utility>

namespace Analysis
{
namespace Domain
{
enum class ParserStatus
{
    SUCCESS,
    NOT_EXIST,
    SKIP_FILE,
    ERROR,
};

// State shared by the binary and text parser bases: where the parser reads, how it reports, and its last error.
class ParserState
{
   public:
    ParserState() = default;
    ParserState(std::string path, std::string parserName) : path_(std::move(path)), parserName_(std::move(parserName))
    {
    }
    virtual ~ParserState() = default;

    ParserStatus GetStatus() const { return status_; }
    const std::string &GetError() const { return errorMsg_; }

   protected:
    std::string path_;
    std::string parserName_;
    std::string errorMsg_;
    ParserStatus status_ = ParserStatus::NOT_EXIST;
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_SERVICES_PARSER_HOST_PARSER_STATUS_H
