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

#ifndef ANALYSIS_SOC_PMU_PARSER_H
#define ANALYSIS_SOC_PMU_PARSER_H

#include "analysis/csrc/domain/services/parser/parser.h"

namespace Analysis
{
namespace Domain
{
class SocPmuParser final : public Parser
{
   private:
    std::vector<std::string> GetFilePattern() override { return {"socpmu.data"}; }
    uint32_t GetTrunkSize() override { return 80; }
    uint64_t GetReadOffset(uint64_t, uint32_t) const override { return 0; }
    uint32_t ParseData(Infra::DataInventory &inventory, const Infra::Context &context) override;
};
}  // namespace Domain
}  // namespace Analysis

#endif
