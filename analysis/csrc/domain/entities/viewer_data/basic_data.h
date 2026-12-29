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

#ifndef ANALYSIS_DOMAIN_BASIC_DATA_H
#define ANALYSIS_DOMAIN_BASIC_DATA_H

#include <cstdint>
#include <string>

namespace Analysis
{
namespace Domain
{
struct BasicData
{
    uint64_t timestamp = UINT64_MAX;  // 通常意义指代数据的开始时间 ns

   public:
    BasicData() = default;
    BasicData(uint64_t timestamp) : timestamp(timestamp) {}
};
// 带连线标识的视图数据：flowId 为空表示不设置连线头/尾。
// 仅需要输出 flow 事件（如 DPU 通信算子、通信小算子）的数据类型继承它；
// 不放进 BasicData，避免给所有视图数据（事件量很大）都增加 string 成员开销。
struct FlowData : public BasicData
{
    std::string flowId;
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_BASIC_DATA_H
