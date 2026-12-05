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

#ifndef MSPROF_ANALYSIS_DEVICE_TASK_H
#define MSPROF_ANALYSIS_DEVICE_TASK_H

#include <memory>

#include "analysis/csrc/domain/entities/hal/include/hal.h"
#include "analysis/csrc/domain/entities/hal/include/hal_log.h"
#include "analysis/csrc/domain/entities/pmu/include/pmu_info.h"

namespace Analysis
{
namespace Domain
{

struct DeviceTask
{
    HalLogType logType = INVALID_LOG;
    uint32_t taskType = 0;
    uint64_t taskStart = 0;
    uint64_t taskEnd = 0;
    uint64_t sysEndLogTime = 0;
    uint32_t blockNum = 0;
    uint32_t mixBlockNum = 0;
    AcceleratorType acceleratorType = INVALID;
    std::unique_ptr<PmuBaseInfo> pmuInfo = nullptr;

    DeviceTask() = default;
    ~DeviceTask() = default;
    DeviceTask(DeviceTask &&other) = default;
    DeviceTask &operator=(DeviceTask &&other) = default;

    // 深拷贝：pmuInfo 通过多态 Clone 复制，使 DeviceTask 可拷贝，
    // 从而需要修改时可以先取副本再改
    DeviceTask(const DeviceTask &other)
        : logType(other.logType),
          taskType(other.taskType),
          taskStart(other.taskStart),
          taskEnd(other.taskEnd),
          sysEndLogTime(other.sysEndLogTime),
          blockNum(other.blockNum),
          mixBlockNum(other.mixBlockNum),
          acceleratorType(other.acceleratorType),
          pmuInfo(other.pmuInfo == nullptr ? nullptr : other.pmuInfo->Clone())
    {
    }

    DeviceTask &operator=(const DeviceTask &other)
    {
        if (this == &other)
        {
            return *this;
        }
        logType = other.logType;
        taskType = other.taskType;
        taskStart = other.taskStart;
        taskEnd = other.taskEnd;
        sysEndLogTime = other.sysEndLogTime;
        blockNum = other.blockNum;
        mixBlockNum = other.mixBlockNum;
        acceleratorType = other.acceleratorType;
        pmuInfo = other.pmuInfo == nullptr ? nullptr : other.pmuInfo->Clone();
        return *this;
    }
};
}  // namespace Domain
}  // namespace Analysis
#endif  // MSPROF_ANALYSIS_DEVICE_TASK_H
