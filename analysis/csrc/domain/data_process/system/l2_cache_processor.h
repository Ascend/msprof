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

#ifndef ANALYSIS_DOMAIN_L2_CACHE_PROCESSOR_H
#define ANALYSIS_DOMAIN_L2_CACHE_PROCESSOR_H

#include <tuple>

#include "analysis/csrc/domain/data_process/data_processor.h"
#include "analysis/csrc/domain/services/device_context/load_host_data.h"

namespace Analysis
{
namespace Domain
{
struct L2CacheSummaryData
{
    uint16_t deviceId;
    std::vector<std::vector<std::string>> rows;
    bool hasOpName = false;
};

class L2CacheProcessor : public DataProcessor
{
   public:
    explicit L2CacheProcessor(const std::string &path) : DataProcessor(path) {}

   private:
    using SummaryRows = std::vector<std::tuple<uint32_t, uint32_t, double, double>>;

    bool Process() override;
    bool ProcessSingleDevice(const std::string &devicePath, L2CacheSummaryData &result);
    // 数据中心路径：命中（有该设备数据）返回 true 并填好 result。
    bool LoadFromInventory(const std::string &devicePath, L2CacheSummaryData &result);
    // sqlite 路径（过渡期保留，后续清理时整组删除）。
    bool LoadFromDb(const std::string &devicePath, L2CacheSummaryData &result);
    void FormatSummaryRows(const SummaryRows &rows, const TaskOpMap &names, L2CacheSummaryData &result);
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_L2_CACHE_PROCESSOR_H
