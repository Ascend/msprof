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

#ifndef ANALYSIS_APPLICATION_CONNECTION_ID_POOL_H
#define ANALYSIS_APPLICATION_CONNECTION_ID_POOL_H

#include <cstdint>
#include <string>

#include "analysis/csrc/application/timeline/json_constant.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Application
{
enum class ConnectionCategory
{
    GENERAL,
    MSPROF_TX,
    // DPU 通信算子与通信小算子的连线：id 由 (opId, iterId, notifyId) 三段拼接，不走 connId 左移
    DPU_HCCL,
    INVALID = 3
};

class ConnectionIdPool
{
   public:
    // 按连线类别统一计算 flow id：
    // - GENERAL：connId 左移 CONN_OFFSET
    // - MSPROF_TX：原样输出 connId
    // - DPU_HCCL：(opId, iterId, notifyId) 三段拼接；connId 传通信大算子的 opId，iterId 为执行次序
    static std::string GetConnectionId(ConnectionCategory type, uint64_t connId, uint32_t iterId = 0,
                                       const std::string &notifyId = "")
    {
        switch (type)
        {
            case ConnectionCategory::GENERAL:
                return std::to_string(connId << CONN_OFFSET);
            case ConnectionCategory::DPU_HCCL:
                return std::to_string(static_cast<int64_t>(connId)) + "-" + std::to_string(iterId) + "-" + notifyId;
            case ConnectionCategory::MSPROF_TX:
            default:
                return std::to_string(connId);
        }
    }

    // notify id 仅在 (u16 上限, u32 上限] 内参与 DPU 连线
    static bool IsDpuNotifyIdInRange(const std::string &notifyId)
    {
        uint64_t value = 0;
        if (Analysis::Utils::StrToU64(value, notifyId) != ANALYSIS_OK)
        {
            return false;
        }
        return value > DPU_NOTIFY_ID_LOWER_BOUND && value <= DPU_NOTIFY_ID_UPPER_BOUND;
    }

   private:
    static const uint64_t DPU_NOTIFY_ID_LOWER_BOUND = 0xFFFF;
    static const uint64_t DPU_NOTIFY_ID_UPPER_BOUND = 0xFFFFFFFF;
};
}  // namespace Application
}  // namespace Analysis
#endif  // ANALYSIS_APPLICATION_CONNECTION_ID_POOL_H
