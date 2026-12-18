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

#ifndef ANALYSIS_INFRASTRUCTURE_CONTEXT_INCLUDE_CONTEXT_H
#define ANALYSIS_INFRASTRUCTURE_CONTEXT_INCLUDE_CONTEXT_H

#include <stdint.h>

#include <string>

#include "analysis/csrc/infrastructure/utils/common_constant.h"

namespace Analysis
{

namespace Infra
{

class Context
{
   public:
    // Getters for DeviceInfo elements
    virtual const std::string& GetDfxStopAtName() const
    {
        static std::string ins;
        return ins;
    }
    virtual uint32_t GetChipID() const { return {}; }

    /**
     * @brief 本 context 归属的设备号，用于数据中心按 deviceId 隔离数据
     * @note host 侧为 HOST_ID，设备侧为实际设备号；未设置时返回 INVALID_DEVICE_ID，
     *       调用方沿用缺省键，读写行为与按设备切分前一致。
     */
    virtual uint16_t GetDeviceId() const { return deviceId_; }
    void SetDeviceId(uint16_t deviceId) { deviceId_ = deviceId; }

    Context() = default;
    virtual ~Context() = default;

   private:
    uint16_t deviceId_{Common::INVALID_DEVICE_ID};
};

}  // namespace Infra

}  // namespace Analysis

#endif
