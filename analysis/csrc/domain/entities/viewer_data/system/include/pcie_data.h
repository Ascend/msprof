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
#ifndef ANALYSIS_DOMAIN_PCIE_DATA_H
#define ANALYSIS_DOMAIN_PCIE_DATA_H

#include "analysis/csrc/domain/entities/viewer_data/basic_data.h"

namespace Analysis
{
namespace Domain
{
struct BandwidthData
{
    // 无数据时默认值设置为0
    // A uint32_t B/us sample needs 64 bits after conversion to B/s.
    uint64_t min = 0;
    uint64_t max = 0;
    uint64_t avg = 0;
};

struct PCIeData : public BasicData
{
    uint16_t deviceId = UINT16_MAX;
    BandwidthData txPost;
    BandwidthData txNonpost;
    BandwidthData txCpl;
    BandwidthData txNonpostLatency;
    BandwidthData rxPost;
    BandwidthData rxNonpost;
    BandwidthData rxCpl;
};

// Summary averages can be fractional; Timeline keeps its existing integer representation.
struct PCIeSummaryMetric
{
    double min = 0;
    double max = 0;
    double avg = 0;
};

struct PCIeSummaryData
{
    uint16_t deviceId = UINT16_MAX;
    PCIeSummaryMetric txPost;
    PCIeSummaryMetric txNonpost;
    PCIeSummaryMetric txCpl;
    PCIeSummaryMetric txNonpostLatency;
    PCIeSummaryMetric rxPost;
    PCIeSummaryMetric rxNonpost;
    PCIeSummaryMetric rxCpl;
};
}  // namespace Domain
}  // namespace Analysis
#endif  // ANALYSIS_DOMAIN_PCIE_DATA_H
