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

#ifndef ANALYSIS_DOMAIN_HOST_SYSTEM_PROFILE_DATA_H
#define ANALYSIS_DOMAIN_HOST_SYSTEM_PROFILE_DATA_H

#include <cstdint>
#include <string>

namespace Analysis
{
namespace Domain
{
struct HostNetworkUsageRaw
{
    double startTime = 0.0;
    double endTime = 0.0;
    double usage = 0.0;
    double speed = 0.0;
};

struct HostRuntimeApiRaw
{
    std::string comm;
    uint64_t pid = 0;
    uint64_t tid = 0;
    std::string name;
    double startTime = 0.0;
    double duration = 0.0;
    double endTime = 0.0;
    double transStart = 0.0;
    double transEnd = 0.0;
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_HOST_SYSTEM_PROFILE_DATA_H
