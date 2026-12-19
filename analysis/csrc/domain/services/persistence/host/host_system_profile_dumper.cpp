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

#include "analysis/csrc/domain/services/persistence/host/host_system_profile_dumper.h"

#include "analysis/csrc/infrastructure/db/include/database.h"
#include "analysis/csrc/infrastructure/dfx/log.h"
#include "analysis/csrc/infrastructure/utils/common_constant.h"
#include "analysis/csrc/infrastructure/utils/file.h"

namespace Analysis
{
namespace Domain
{
namespace
{
const std::string TABLE_NETWORK_USAGE = "NetworkUsage";
const std::string TABLE_SYSCALL = "Syscall";
const std::string TABLE_CPU_FREQ = "CpuFreq";
}  // namespace

HostNetworkUsageDumper::HostNetworkUsageDumper(const std::string &hostPath)
    : BaseDumper<HostNetworkUsageDumper>(hostPath, TABLE_NETWORK_USAGE)
{
    MAKE_SHARED0_NO_OPERATION(database_, Infra::HostNetworkUsage);
}

HostNetworkUsageDumper::Rows HostNetworkUsageDumper::GenerateData(
    const std::vector<std::shared_ptr<HostNetworkUsageRaw>> &data)
{
    Rows rows;
    if (!Utils::Reserve(rows, data.size()))
    {
        return rows;
    }
    for (const auto &item : data)
    {
        if (item == nullptr)
        {
            continue;
        }
        rows.emplace_back(item->startTime, item->endTime, item->usage, item->speed);
    }
    return rows;
}

HostRuntimeApiDumper::HostRuntimeApiDumper(const std::string &hostPath)
    : BaseDumper<HostRuntimeApiDumper>(hostPath, TABLE_SYSCALL)
{
    MAKE_SHARED0_NO_OPERATION(database_, Infra::HostRuntimeApi);
}

HostRuntimeApiDumper::Rows HostRuntimeApiDumper::GenerateData(
    const std::vector<std::shared_ptr<HostRuntimeApiRaw>> &data)
{
    Rows rows;
    if (!Utils::Reserve(rows, data.size()))
    {
        return rows;
    }
    for (const auto &item : data)
    {
        if (item == nullptr)
        {
            continue;
        }
        rows.emplace_back(item->comm, item->pid, item->tid, item->name, item->startTime, item->duration, item->endTime,
                          item->transStart, item->transEnd);
    }
    return rows;
}
HostCpuFreqDumper::HostCpuFreqDumper(const std::string &hostPath)
    : BaseDumper<HostCpuFreqDumper>(hostPath, TABLE_CPU_FREQ)
{
    MAKE_SHARED0_NO_OPERATION(database_, Infra::HostCpuFreq);
}

HostCpuFreqDumper::Rows HostCpuFreqDumper::GenerateData(const Rows &data) { return data; }
}  // namespace Domain
}  // namespace Analysis
