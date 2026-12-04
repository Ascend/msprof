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

#ifndef MSPROF_ANALYSIS_LOAD_HOST_DATA_H
#define MSPROF_ANALYSIS_LOAD_HOST_DATA_H

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/ascend_obj.h"
#include "analysis/csrc/domain/valueobject/include/task_id.h"
#include "analysis/csrc/infrastructure/process/include/process.h"

namespace Analysis
{
namespace Domain
{

using TaskId2HostTask = std::map<TaskId, std::vector<HostTask>>;
// {taskId, streamId} -> opName，供 system 侧 summary（如 l2_cache / soc_pmu）关联 op 名
using TaskOpMap = std::map<std::pair<uint32_t, uint32_t>, std::string>;

class LoadHostData : public Infra::Process
{
   public:
    static bool ReadHostRuntimeFromDB(std::string& profPath, TaskId2HostTask& hostRuntime,
                                      const std::vector<std::string>& deviceIds);
    static bool ReadTaskOpMapFromDB(const std::string& profPath, const std::string& devicePath, uint16_t deviceId,
                                    TaskOpMap& names);

   private:
    uint32_t ProcessEntry(Infra::DataInventory& dataInventory, const Infra::Context& deviceContext) override;
};
}  // namespace Domain
}  // namespace Analysis
#endif  // MSPROF_ANALYSIS_LOAD_HOST_DATA_H
