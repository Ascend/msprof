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

#ifndef ANALYSIS_DOMAIN_API_PROCESSOR_H
#define ANALYSIS_DOMAIN_API_PROCESSOR_H

#include "analysis/csrc/domain/data_process/data_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_host_ge.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/api_data.h"

namespace Analysis
{
namespace Domain
{
// 中间库行（读库 SQL 列序）：struct_type, id, level, thread_id, item_id, start, end, connection_id, key
using OriApiDataFormat = std::vector<
    std::tuple<std::string, std::string, std::string, uint32_t, std::string, uint64_t, uint64_t, uint64_t, uint64_t>>;
class ApiProcessor : public DataProcessor
{
   public:
    ApiProcessor() = default;
    explicit ApiProcessor(const std::string &profPath);

   private:
    bool Process() override;
    // 数据中心路径：直接消费交接行（host 侧整表一份，键 HOST_ID）。
    bool ProcessFromInventory(const std::vector<HostApiEventRow> &rows);
    // 读库路径：独立实现，后续数据中心全覆盖后可直接删除本方法与 LoadData。
    bool ProcessFromSqlite();
    // 两条路径共用的格式化与落数收尾。
    bool FormatAndSave(const std::vector<HostApiEventRow> &rows);
    // 回退读库路径：行 tuple 平移为交接结构体
    std::vector<HostApiEventRow> LoadData(const DBInfo &apiDB, const std::string &dbPath);
    // 唯一的数据格式化入口：两条路径都走这里
    std::vector<ApiData> FormatData(const std::vector<HostApiEventRow> &samples, const Utils::ProfTimeRecord &record,
                                    const Utils::SyscntConversionParams &params);
};
}  // namespace Domain
}  // namespace Analysis
#endif  // ANALYSIS_DOMAIN_API_PROCESSOR_H
