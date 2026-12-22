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

#include "analysis/csrc/domain/services/persistence/host/dpu_task_track_db_dumper.h"

#include <utility>

#include "analysis/csrc/domain/services/parser/host/cann/hash_data.h"
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"

namespace Analysis
{
namespace Domain
{

using HashData = Analysis::Domain::Host::Cann::HashData;
using namespace Analysis::Common;

DpuTaskTrackDBDumper::DpuTaskTrackDBDumper(const std::string &hostFilePath)
    : BaseDumper<DpuTaskTrackDBDumper>(hostFilePath, "DPUTaskTrack")
{
    MAKE_SHARED0_NO_OPERATION(database_, DPUDB);
}

bool DpuTaskTrackDBDumper::DumpData(const std::vector<std::shared_ptr<ParserCompactInfo>> &dpuTrackInfos)
{
    std::vector<DpuTaskTrackRow> samples;
    const bool saved = BaseDumper<DpuTaskTrackDBDumper>::DumpData(dpuTrackInfos, &samples);
    if (!samples.empty())
    {
        if (!Infra::DataInventory::GetInstance().Inject(
                std::make_shared<std::vector<DpuTaskTrackRow>>(std::move(samples)), Common::HOST_ID))
        {
            ERROR("Inject DpuTaskTrackRow samples failed, host data");
        }
    }
    return saved;
}

DpuTaskTrackData DpuTaskTrackDBDumper::GenerateData(const DpuTrackInfos &dpuTrackInfos,
                                                    std::vector<DpuTaskTrackRow> *samples)
{
    DpuTaskTrackData data;
    if (!Utils::Reserve(data, dpuTrackInfos.size()))
    {
        return data;
    }
    for (const auto &info : dpuTrackInfos)
    {
        uint32_t dpuDeviceId = info->data.dpuTrack.deviceId & DEVICE_ID_MASK;
        uint32_t threadId = info->threadId;
        uint64_t startTime = info->data.dpuTrack.startTime;
        uint64_t endTime = info->timeStamp;
        std::string taskType = AI_CPU;  // 先写死 之后统一全局常量
        uint32_t streamId = info->data.dpuTrack.streamId;
        uint32_t taskId = info->data.dpuTrack.taskId;
        uint64_t kernelKey = (static_cast<uint64_t>(info->data.dpuTrack.deviceId) << 32) | taskId;
        auto kernelIt = kernelNameMap_.find(kernelKey);
        std::string kernelName =
            (kernelIt != kernelNameMap_.end()) ? HashData::GetInstance().Get(kernelIt->second) : NA;

        data.emplace_back(dpuDeviceId, threadId, startTime, endTime, taskType, streamId, taskId, kernelName);
    }
    // 与落库行同源同量、零过滤：按读方 SQL 列序生成数据中心样本。
    // 中间库 dpu_device_id 为 INTEGER，读方按 uint16 取用，这里做同样的截断。
    if (samples == nullptr)
    {
        return data;
    }
    (*samples).reserve(data.size());
    for (const auto &row : data)
    {
        uint32_t dpuDeviceId = 0;
        uint32_t threadId = 0;
        uint64_t startTime = 0;
        uint64_t endTime = 0;
        std::string taskType;
        uint32_t streamId = 0;
        uint32_t taskId = 0;
        std::string kernelName;
        std::tie(dpuDeviceId, threadId, startTime, endTime, taskType, streamId, taskId, kernelName) = row;
        (*samples).push_back(DpuTaskTrackRow{static_cast<uint16_t>(dpuDeviceId), threadId, startTime, endTime, taskType,
                                             streamId, taskId, kernelName});
    }
    return data;
}

}  // namespace Domain
}  // namespace Analysis
