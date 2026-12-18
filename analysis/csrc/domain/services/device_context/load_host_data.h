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
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/ascend_obj.h"
#include "analysis/csrc/domain/valueobject/include/task_id.h"
#include "analysis/csrc/infrastructure/process/include/process.h"
#include "analysis/csrc/infrastructure/process/include/topo_graph.h"

namespace Analysis
{
namespace Domain
{

using TaskId2HostTask = std::map<TaskId, std::vector<HostTask>>;
// {taskId, streamId} -> opName，供 system 侧 summary（如 l2_cache / soc_pmu）关联 op 名
using TaskOpMap = std::map<std::pair<uint32_t, uint32_t>, std::string>;

// host 数据装载目标：描述当前设备目录、芯片与设备号，用于按设备读取 host 库并注册到对应 deviceId 键。
struct HostDataTarget
{
    std::string devicePath;
    uint32_t chipId = 0;
    // host 库中的 device_id 列取值，用于 SQL 过滤
    uint16_t sqlDeviceId = 0;
    // 数据中心键。生产环境两者相同；单测等场景下 info.json 未加载时按缺省键存取。
    uint16_t inventoryKey = Common::INVALID_DEVICE_ID;
};

class LoadHostData : public Infra::Process
{
   public:
    LoadHostData() = default;
    explicit LoadHostData(std::shared_ptr<Application::TopoOnceGate> gate) : gate_(std::move(gate)) {}

    static bool ReadHostRuntimeFromDB(std::string& profPath, TaskId2HostTask& hostRuntime,
                                      const std::vector<std::string>& deviceIds);
    static bool ReadTaskOpMapFromDB(const std::string& profPath, const std::string& devicePath, uint16_t deviceId,
                                    TaskOpMap& names);

   private:
    uint32_t ProcessEntry(const Infra::Context& deviceContext) override;
    // 按单台设备读取 host 库中的设备级数据（HostTask/HCCL/AicpuKernel/GE TaskInfo）
    uint32_t LoadDeviceHostData(const HostDataTarget& target) const;
    // 读取整个 profile 只有一份的 host 全局数据（GeHashMap/Mc2CommInfo），经装载门只执行一次
    uint32_t LoadGlobalHostData(const HostDataTarget& target) const;

    std::shared_ptr<Application::TopoOnceGate> gate_;
};
}  // namespace Domain
}  // namespace Analysis
#endif  // MSPROF_ANALYSIS_LOAD_HOST_DATA_H
