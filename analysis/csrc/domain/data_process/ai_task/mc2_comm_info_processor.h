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

#ifndef ANALYSIS_DOMAIN_MC2_COMM_INFO_PROCESSOR_H
#define ANALYSIS_DOMAIN_MC2_COMM_INFO_PROCESSOR_H

#include "analysis/csrc/domain/data_process/data_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_host_runtime.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/mc2_comm_info_data.h"

namespace Analysis
{
namespace Domain
{
// "aicpu_kfc_stream_id", "comm_stream_ids"
using OriMc2InfoData = std::vector<std::tuple<uint32_t, std::string>>;

class Mc2CommInfoProcessor : public DataProcessor
{
   public:
    Mc2CommInfoProcessor() = default;
    explicit Mc2CommInfoProcessor(const std::string &profPath);

   private:
    bool Process() override;
    static OriMc2InfoData LoadOriData(const DBInfo &mc2DB, const std::string &dbPath);
    // 中间库行 -> 数据中心交接结构体（列序与 SQL 一致），供回退路径复用同一个 FormatData。
    static std::vector<Mc2CommInfoRow> ToSamples(const OriMc2InfoData &oriData);
    static std::vector<MC2CommInfoData> FormatData(const std::vector<Mc2CommInfoRow> &oriData);
};
}  // namespace Domain
}  // namespace Analysis
#endif  // ANALYSIS_DOMAIN_MC2_COMM_INFO_PROCESSOR_H
