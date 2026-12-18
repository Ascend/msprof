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

#ifndef MSPROF_ANALYSIS_HAL_PMU_H
#define MSPROF_ANALYSIS_HAL_PMU_H

#include <cstdint>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal.h"

namespace Analysis
{
namespace Domain
{
constexpr int DEFAULT_PMU_LENGTH = 8;
constexpr int V6_PMU_LENGTH = 10;
constexpr int DEFAULT_LENGTH = DEFAULT_PMU_LENGTH;
enum HalPmuType
{
    PMU = 0,
    BLOCK_PMU,
    INVALID_PMU = 2
};

struct HalPmu
{                                              // 主核context, 从核block
    AcceleratorType acceleratorType{INVALID};  // 加速器类型，即AIC、AIV、MIX_AIC、MIX_AIV
    uint64_t totalCycle = 0;
    std::vector<uint64_t> pmuList;
    uint64_t timeList[2] = {0};  // startTimestamp 和 endTimestamp

    uint8_t ovFlag = 0;
    uint16_t subBlockId = 0;
    uint16_t blockId = 0;
    uint8_t coreType = 0;  // mix时判断是aic还是aiv上报
    uint8_t coreId = 0;
    uint8_t mst = 0;  // mix时判断context pmu是否为主核
    uint8_t mix = 0;  // 上报flags bit1：该task是否为mix算子

    explicit HalPmu() : pmuList(DEFAULT_LENGTH) {}
};

struct HalPmuData
{
    HalUniData hd;
    HalPmuType type{INVALID_PMU};
    HalPmu pmu;
};

// ACC PMU 采样：由 device 侧落库（acc_pmu.db AccPmu）产出，同时作为数据中心交接的业务结构体，
// 供 export 侧 processor 免去「写完立即读回中间库」的 IO。
// 列顺序与 AccPmu 表一致：acc_id, read_bandwidth, write_bandwidth, read_ost, write_ost, timestamp。
// 字段宽度与读方 OriAccPmuData（五个 uint32_t）保持一致，保证交接数据与从中间库读回的行逐条相同。
struct AccPmuRow
{
    uint32_t accId;
    uint32_t readBandwidth;
    uint32_t writeBandwidth;
    uint32_t readOst;
    uint32_t writeOst;
    double timestamp;
};
}  // namespace Domain
}  // namespace Analysis

#endif  // MSPROF_ANALYSIS_HAL_PMU_H
