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

#ifndef ANALYSIS_DOMAIN_MODEL_NAME_PROCESSOR_H
#define ANALYSIS_DOMAIN_MODEL_NAME_PROCESSOR_H

#include "analysis/csrc/domain/data_process/data_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_host_ge.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/model_name_data.h"

namespace Analysis
{
namespace Domain
{
// 中间库行（读库 SQL 列序）：model_id, model_name
using OriModelNameDataFormat = std::vector<std::tuple<uint64_t, std::string>>;
class ModelNameProcessor : public DataProcessor
{
   public:
    ModelNameProcessor() = default;
    explicit ModelNameProcessor(const std::string &profPath);

   private:
    bool Process() override;
    // 数据中心路径：直接消费交接行（host 侧整表一份，键 HOST_ID）。
    bool ProcessFromInventory(const std::vector<HostGeModelNameRow> &rows);
    // 读库路径：独立实现，后续数据中心全覆盖后可直接删除本方法与 LoadData。
    bool ProcessFromSqlite();
    // 两条路径共用的格式化与落数收尾。
    bool FormatAndSave(const std::vector<HostGeModelNameRow> &rows);
    // 回退读库路径：行 tuple 平移为交接结构体
    std::vector<HostGeModelNameRow> LoadData(const DBInfo &modelNameDB, const std::string &dbPath);
    // 唯一的数据格式化入口：数据中心路径与读库回退路径都走这里
    std::vector<ModelName> FormatData(const std::vector<HostGeModelNameRow> &samples);
};
}  // namespace Domain
}  // namespace Analysis
#endif  // ANALYSIS_DOMAIN_MODEL_NAME_PROCESSOR_H
