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

#ifndef MSPROF_ANALYSIS_PMU_INFO_H
#define MSPROF_ANALYSIS_PMU_INFO_H

#include <cstdint>
#include <memory>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal.h"
#include "analysis/csrc/domain/entities/metric/include/metric.h"

namespace Analysis
{
namespace Domain
{

struct PmuBaseInfo
{
    AcceleratorType type = INVALID;
    // 关联的 context PMU 时间，由 context 侧 syscnt 换算后的 wall-clock 时间（ns）
    uint64_t timestamp = 0;
    virtual ~PmuBaseInfo() = default;
    // 多态深拷贝：供 DeviceTask 的拷贝构造/赋值使用
    virtual std::unique_ptr<PmuBaseInfo> Clone() const = 0;
};

struct PmuInfoSingleAccelerator : public PmuBaseInfo
{
    double totalTime = 0;
    uint64_t totalCycles = 0;
    std::vector<double> pmuResult;

    std::unique_ptr<PmuBaseInfo> Clone() const override
    {
        return std::unique_ptr<PmuBaseInfo>(new PmuInfoSingleAccelerator(*this));
    }
};

struct PmuInfoMixAccelerator : public PmuBaseInfo
{
    uint32_t totalBlockCount = 0;
    uint64_t mainTimestamp = 0;
    double aiCoreTime = 0;
    uint64_t aicTotalCycles = 0;
    double aivTime = 0;
    uint64_t aivTotalCycles = 0;
    std::vector<double> aicPmuResult;
    std::vector<double> aivPmuResult;

    std::unique_ptr<PmuBaseInfo> Clone() const override
    {
        return std::unique_ptr<PmuBaseInfo>(new PmuInfoMixAccelerator(*this));
    }
};
}  // namespace Domain
}  // namespace Analysis
#endif  // MSPROF_ANALYSIS_PMU_INFO_H
