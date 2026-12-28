/* -------------------------------------------------------------------------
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
 * -------------------------------------------------------------------------*/

#ifndef ANALYSIS_PARSER_HOST_CANN_MSPROFTX_PARSER_H
#define ANALYSIS_PARSER_HOST_CANN_MSPROFTX_PARSER_H

#include <string>
#include <unordered_map>

#include "analysis/csrc/domain/entities/hal/include/hal_host_runtime.h"

namespace Analysis
{
namespace Domain
{
namespace Host
{
namespace Cann
{
class MsprofTxParser final
{
   public:
    explicit MsprofTxParser(const std::string &dataPath) : dataPath_(dataPath) {}
    bool Parse(const std::unordered_map<uint64_t, std::string> &hashes, MsprofTxHostRows &rows) const;

   private:
    std::string dataPath_;
};
}  // namespace Cann
}  // namespace Host
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_PARSER_HOST_CANN_MSPROFTX_PARSER_H
