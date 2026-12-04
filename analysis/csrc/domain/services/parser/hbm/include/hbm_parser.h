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

#ifndef ANALYSIS_DOMAIN_SERVICES_PARSER_HBM_HBM_PARSER_H
#define ANALYSIS_DOMAIN_SERVICES_PARSER_HBM_HBM_PARSER_H

#include "analysis/csrc/domain/entities/hal/include/hal_hbm.h"
#include "analysis/csrc/domain/services/parser/parser.h"
#include "analysis/csrc/infrastructure/resource/binary_struct_info.h"

namespace Analysis
{
namespace Domain
{
class HbmParser : public Parser
{
   private:
    uint32_t Prepare(const DeviceContext &deviceContext) override;
    std::vector<std::string> GetFilePattern() override;
    uint32_t GetTrunkSize() override;
    uint32_t ParseData(Infra::DataInventory &dataInventory, const Infra::Context &context) override;

    uint32_t recordSize_{Analysis::HBM_STRUCT_SIZE_V1};
    uint32_t parserItemType_{HBM_V1_ITEM_TYPE};
    std::vector<std::string> filePrefix_{"hbm.data."};
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_SERVICES_PARSER_HBM_HBM_PARSER_H
