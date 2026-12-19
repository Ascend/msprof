/*
 * -------------------------------------------------------------------------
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
 * -------------------------------------------------------------------------
 */

#ifndef ANALYSIS_PERSISTENCE_HOST_HOST_SYSTEM_PROFILE_DUMPER_H
#define ANALYSIS_PERSISTENCE_HOST_HOST_SYSTEM_PROFILE_DUMPER_H

#include <cstdint>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include "analysis/csrc/domain/entities/viewer_data/system/include/host_system_profile_data.h"
#include "analysis/csrc/domain/services/persistence/host/base_dumper.h"

namespace Analysis
{
namespace Domain
{
// host 系统采样数据（网络用量、OS Runtime 调用）落盘到 host/sqlite 下的中间库，
// 表结构与 python 侧 host_network_usage.db / host_runtime_api.db 一致，
// 保证后续 C++ 处理器与既有 python 视图都能直接复用。
class HostNetworkUsageDumper final : public BaseDumper<HostNetworkUsageDumper>
{
   public:
    using Rows = std::vector<std::tuple<double, double, double, double>>;
    explicit HostNetworkUsageDumper(const std::string &hostPath);
    Rows GenerateData(const std::vector<std::shared_ptr<HostNetworkUsageRaw>> &data);
};

class HostRuntimeApiDumper final : public BaseDumper<HostRuntimeApiDumper>
{
   public:
    using Rows =
        std::vector<std::tuple<std::string, uint64_t, uint64_t, std::string, double, double, double, double, double>>;
    explicit HostRuntimeApiDumper(const std::string &hostPath);
    Rows GenerateData(const std::vector<std::shared_ptr<HostRuntimeApiRaw>> &data);
};

class HostCpuFreqDumper final : public BaseDumper<HostCpuFreqDumper>
{
   public:
    using Rows = std::vector<std::tuple<uint64_t, std::string, double>>;
    explicit HostCpuFreqDumper(const std::string &hostPath);
    Rows GenerateData(const Rows &data);
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_PERSISTENCE_HOST_HOST_SYSTEM_PROFILE_DUMPER_H
