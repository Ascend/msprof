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

#ifndef ANALYSIS_DOMAIN_SERVICES_DEVICE_CONTEXT_LOAD_HOST_GLOBAL_DATA_H
#define ANALYSIS_DOMAIN_SERVICES_DEVICE_CONTEXT_LOAD_HOST_GLOBAL_DATA_H

#include <cstdint>
#include <string>

#include "analysis/csrc/domain/entities/hal/include/hal_host_hash.h"
#include "analysis/csrc/infrastructure/process/include/process.h"

namespace Analysis
{
namespace Domain
{
// host 全局数据（GeHashMap / StreamMap / Mc2CommInfo）的加载节点（HOST_PROCESSING 阶段）。
// 上游 host dumper 已发布到数据中心时直接沿用；未命中时才读 host sqlite 并注册。
// 正常流程里本节点只执行一次；但单设备入口（DeviceContextEntry）会为每台设备在线程池里
// 并发跑一张设备图，而本节点是设备图的依赖，会被每张图各调度一次 —— 所以注册做 ensure-once：
// 已注册直接成功；Inject 失败但数据已存在（被别的图抢先注册）也算成功。
class LoadHostGlobalData : public Infra::Process
{
   public:
    explicit LoadHostGlobalData(const std::string& profPath) : profPath_(profPath) {}

   private:
    uint32_t ProcessEntry(const Infra::Context& context) override;
    uint32_t EnsureGeHashMap();
    uint32_t EnsureStreamMap();
    uint32_t EnsureMc2CommInfo();

    std::string profPath_;
};
}  // namespace Domain
}  // namespace Analysis

#endif
