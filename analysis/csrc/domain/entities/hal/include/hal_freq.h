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

#ifndef MSPROF_ANALYSIS_HAL_FREQ_H
#define MSPROF_ANALYSIS_HAL_FREQ_H

#include "analysis/csrc/domain/entities/hal/include/hal.h"

namespace Analysis
{
namespace Domain
{
constexpr uint32_t FREQ_LPM_DATA_COUNT = 55;

struct HalFreqLpmData
{
    uint64_t sysCnt = 0;
    uint32_t freq = 0;
};

// FreqParse 表落库行：FreqPersistence 把 HalFreqLpmData 转成 (syscnt, freq) 写入 freq.db，
// 同一份行同时作为数据中心交接的业务结构体，供 export 侧 processor 免去「写完立即读回中间库」的 IO。
// freq 按落库值以 double 保存，与 processor 读库时的列类型一致，两条路径逐值相同。
// C++11 下不加默认成员初始化，保持聚合类型，便于聚合初始化构造。
struct FreqRow
{
    uint64_t sysCnt;
    double freq;
};

// FreqParse 表的第二类写方：LpmInfoPersistence 在 910B 上补充的 AIC 频率同样落进 FreqParse。
// DataInventory 的 (type, deviceId) 只允许一个生产者，因此用独立类型区分；
// 读方把两类数据都取出并按 deviceId 合并，保证任一写方的数据都不丢。
struct FreqLpmRow
{
    uint64_t sysCnt;
    double freq;
};

// 用于接收二进制转换后数据, 需要在parser中过滤有效数据
struct HalFreqData
{
    uint64_t count;
    HalFreqLpmData freqLpmDataS[FREQ_LPM_DATA_COUNT];
};
}  // namespace Domain
}  // namespace Analysis

#endif  // MSPROF_ANALYSIS_HAL_FREQ_H
