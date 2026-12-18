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
#ifndef ANALYSIS_DOMAIN_LOAD_HOST_TASK_PROCESSOR_H
#define ANALYSIS_DOMAIN_LOAD_HOST_TASK_PROCESSOR_H

#include "analysis/csrc/domain/data_process/data_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_host_runtime.h"
#include "analysis/csrc/domain/services/device_context/load_host_data.h"

namespace Analysis
{
namespace Domain
{

class HostTaskProcessor : public DataProcessor
{
   public:
    HostTaskProcessor() = default;
    explicit HostTaskProcessor(const std::string& profPath);

   private:
    bool Process() override;
    // 数据中心路径：直接消费交接行（host 侧整表一份，键 HOST_ID）。
    bool ProcessFromInventory(const std::vector<HostRuntimeTaskRow>& rows);
    // 读库路径：独立实现，后续数据中心全覆盖后可直接删除本方法。
    bool ProcessFromSqlite();
    // 两条路径共用的落数收尾。
    bool FormatAndSave(TaskId2HostTask& hostRuntime);
    // 数据中心路径：交接样本按读库路径的同一规则聚合成 TaskId -> HostTask 映射
    static void FormatData(const std::vector<HostRuntimeTaskRow>& samples, TaskId2HostTask& hostRuntime);
    // 两条路径共同的收尾：按 map 顺序展开成输出行
    static void Flatten(const TaskId2HostTask& hostRuntime, std::vector<HostTask>& result);
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_LOAD_HOST_TASK_PROCESSOR_H
