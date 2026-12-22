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

#ifndef ANALYSIS_HAL_SOC_PMU_H
#define ANALYSIS_HAL_SOC_PMU_H

#include <array>
#include <cstdint>

namespace Analysis
{
namespace Domain
{
constexpr uint32_t SOC_PMU_EVENT_SLOT_COUNT = 8;

// SocPmu 记录中 dataType 字段的取值，对应不同类型的数据；后续各自独立落盘，避免耦合。
enum SocPmuDataType : uint16_t
{
    SOC_PMU_DATA_HA = 1,         // HA 计数，供 L2Cache summary 计算使用
    SOC_PMU_DATA_SMMU = 2,       // SMMU 计数，落入 SocPmu / SocPmuSummary 表
    SOC_PMU_DATA_PAGE_FAULT = 4  // PageFault 计数，落入 PageFault 表
};

struct HalSocPmu
{
    uint32_t taskType = 0;
    uint32_t streamId = 0;
    uint32_t taskId = 0;
    uint16_t dataType = 0;
    std::array<uint64_t, SOC_PMU_EVENT_SLOT_COUNT> events{};
};

// SocPmuSummary 表的一行：由 SocPmuPersistence 计算落库，并同步发布到数据中心，
// 供 export 侧 SocPmuProcessor 免去「写完立即读回中间库」的 IO。
struct SocPmuSummaryRow
{
    uint32_t taskType = 0;
    uint32_t streamId = 0;
    uint32_t taskId = 0;
    double hitRate = 0.0;
    double missRate = 0.0;
};
}  // namespace Domain
}  // namespace Analysis

#endif
