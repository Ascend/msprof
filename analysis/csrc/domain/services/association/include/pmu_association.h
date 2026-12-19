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

#include <cstddef>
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
// One execution after context PMU association. Only supply the slave paired with this execution.
struct EarlyStartTaskWindow
{
    EarlyStartTaskWindow(uint64_t taskUid, uint32_t taskStreamId, uint64_t mainStart, uint64_t mainEnd)
        : taskId(taskUid), streamId(taskStreamId), startTime(mainStart), mainEndTime(mainEnd), endTime(mainEnd)
    {
    }

    // MIX: a slave ending before the main starts cannot belong to this execution.
    EarlyStartTaskWindow(uint64_t taskUid, uint32_t taskStreamId, uint64_t mainStart, uint64_t mainEnd,
                         uint64_t slaveEnd);

    uint64_t taskId;       // A static graph reuses this UID across executions.
    uint32_t streamId;     // Host logical stream ID.
    uint64_t startTime;    // Main context PMU start.
    uint64_t mainEndTime;  // Upper bound for the current execution's corrected start.
    uint64_t endTime;      // Latest context PMU end used by the next execution.
};

// Reserved for the ChipV6_2 full C++ flow. As in Python, corrections are keyed by the original
// zero-based index in taskWindows. Executions absent from the result retain their own startTime.
std::unordered_map<std::size_t, uint64_t> CalcRealCoreTimeBeginForEarlyStart(
    const std::vector<EarlyStartTaskWindow>& taskWindows);

using namespace Analysis::Infra;
class PmuAssociation : public Process
{
   private:
    void SplitPmu(std::vector<HalPmuData>& pmuData);
    void MergeContextPmuToDeviceTask(std::vector<HalPmuData*>& pmuVec, std::vector<DeviceTask>& deviceVec,
                                     const DeviceContext& context, uint64_t& filterEnd);
    size_t MergeBlockPmuToDeviceTask(std::vector<HalPmuData*>& pmuData, DeviceTask& deviceTask,
                                     const DeviceContext& context, uint64_t& filterEnd);
    void AssociationByPmuType(std::map<TaskId, std::vector<DeviceTask>>& deviceTask, const DeviceContext& context);
    void CalculateContextPmu(HalPmuData& pmu, DeviceTask& task, const DeviceContext& context);
    void CalculateContextPmuV6(HalPmuData& pmu, DeviceTask& task, const DeviceContext& context);
    uint32_t ProcessEntry(const Infra::Context& context) override;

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
