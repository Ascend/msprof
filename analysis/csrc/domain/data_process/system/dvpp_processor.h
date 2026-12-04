/* -------------------------------------------------------------------------
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This file is part of the MindStudio project.
 *
 * MindStudio is licensed under Mulan PSL v2.
 * You can use this software according to the terms and conditions of the Mulan PSL v2.
 * You may obtain a copy of Mulan PSL v2 at:
 *
 *    http://license.coscl.org.cn/MulanPSL2
 *
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
 * EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
 * MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
 * See the Mulan PSL v2 for more details.
 * -------------------------------------------------------------------------*/

#ifndef ANALYSIS_DOMAIN_DVPP_PROCESSOR_H
#define ANALYSIS_DOMAIN_DVPP_PROCESSOR_H

#include <string>

#include "analysis/csrc/domain/data_process/data_processor.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/dvpp_data.h"

namespace Analysis
{
namespace Domain
{
// Aggregates the parsed DVPP samples into the report rows used by the Summary CSV.
class DvppProcessor : public DataProcessor
{
   public:
    DvppProcessor() = default;
    explicit DvppProcessor(const std::string& profPaths);

   private:
    bool Process(DataInventory& dataInventory) override;
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_DVPP_PROCESSOR_H
