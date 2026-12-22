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

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "analysis/csrc/domain/data_process/data_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_dvpp_data.h"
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
    using DvppInventory = std::shared_ptr<const std::map<uint16_t, std::shared_ptr<const std::vector<HalDvppData>>>>;

    bool Process() override;
    // 数据中心路径：从预取的全量样本（GetAll）里按 deviceId 取该设备样本；未命中返回 nullptr。
    const std::vector<HalDvppData>* FindInventorySamples(uint16_t deviceId, const DvppInventory& all) const;
    // sqlite 路径（过渡期保留，后续清理时整组删除）：读 DvppOriginalData 表。
    std::vector<HalDvppData> LoadFromDb(const std::string& devicePath) const;
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_DVPP_PROCESSOR_H
