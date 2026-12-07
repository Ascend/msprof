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

#ifndef ANALYSIS_DOMAIN_SERVICES_ASSOCIATION_PMU_ASSOCIATION_H
#define ANALYSIS_DOMAIN_SERVICES_ASSOCIATION_PMU_ASSOCIATION_H

#include <cstdint>
#include <map>
#include <set>
#include <unordered_map>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/device_task.h"
#include "analysis/csrc/domain/entities/hal/include/hal_pmu.h"
#include "analysis/csrc/domain/services/association/calculator/include/metric_calculator_factory.h"
#include "analysis/csrc/infrastructure/process/include/process.h"
#include "analysis/csrc/infrastructure/utils/time_utils.h"

namespace Analysis
{
namespace Domain
{
// One task of the device side, endTime is the latest end time of all its context pmu records.
struct EarlyStartTaskWindow
{
    EarlyStartTaskWindow() = default;
    EarlyStartTaskWindow(uint64_t taskKey, uint32_t taskStreamId, uint64_t taskStartTime, uint64_t taskEndTime)
        : key(taskKey), streamId(taskStreamId), startTime(taskStartTime), endTime(taskEndTime)
    {
    }

    uint64_t key{0};        // caller defined identity of the task, used as the key of the result
    uint32_t streamId{0};   // host logic stream id
    uint64_t startTime{0};  // context pmu start time, may be earlier than the real core begin
    uint64_t endTime{0};    // context pmu end time
};

// ChipV6_2 early start: a task may be scheduled while the previous task in the same stream is still
// running, so its context pmu start time is earlier than the moment it really starts on the core.
// The core part of a task really begins when the core part of the previous task in the same stream ends,
// that is realBegin = max(startTime, latest context pmu end time of the previous task).
// Only the tasks that really started early are returned, the others keep their own start time.
// The same rule is implemented in python as get_real_core_time_begin_for_early_start, keep them in sync.
// Reserved for the ChipV6_2 full C++ flow: call it after the pmu association when that flow is enabled.
std::unordered_map<uint64_t, uint64_t> CalcRealCoreTimeBeginForEarlyStart(
    const std::vector<EarlyStartTaskWindow>& taskWindows);

using namespace Analysis::Infra;
class PmuAssociation : public Process
{
   private:
    void SplitPmu(std::vector<HalPmuData>& pmuData);
    void MergeContextPmuToDeviceTask(std::vector<HalPmuData*>& pmuVec, std::vector<DeviceTask>& deviceVec,
                                     DataInventory& dataInventory, const DeviceContext& context, uint64_t& filterEnd);
    size_t MergeBlockPmuToDeviceTask(std::vector<HalPmuData*>& pmuData, DeviceTask& deviceTask,
                                     DataInventory& dataInventory, const DeviceContext& context, uint64_t& filterEnd);
    void AssociationByPmuType(std::map<TaskId, std::vector<DeviceTask>>& deviceTask, DataInventory& dataInventory,
                              const DeviceContext& context);
    void CalculateContextPmu(HalPmuData& pmu, DeviceTask& task, DataInventory& dataInventory,
                             const DeviceContext& context);
    void CalculateContextPmuV6(HalPmuData& pmu, DeviceTask& task, DataInventory& dataInventory,
                               const DeviceContext& context);
    uint32_t ProcessEntry(Infra::DataInventory& dataInventory, const Infra::Context& context) override;

   private:
    std::map<TaskId, std::vector<HalPmuData*>> contextPmuTask_;
    std::map<TaskId, std::vector<HalPmuData*>> blockPmuTask_;
    std::unique_ptr<MetricCalculator> aicCalculator_;
    std::unique_ptr<MetricCalculator> aivCalculator_;
    // context侧 syscnt 转 wall-clock 的换算参数，ProcessEntry 中按 deviceContext 计算一次
    Analysis::Utils::SyscntConversionParams syscntParams_;
};
}  // namespace Domain
}  // namespace Analysis
#endif  // ANALYSIS_DOMAIN_SERVICES_ASSOCIATION_PMU_ASSOCIATION_H
