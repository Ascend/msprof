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

#include "analysis/csrc/domain/services/persistence/host/dpu_hccl_track_dumper.h"

#include <utility>

#include "analysis/csrc/domain/services/parser/host/cann/hash_data.h"
#include "analysis/csrc/domain/services/persistence/host/number_mapping.h"
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "analysis/csrc/infrastructure/utils/common_constant.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
DpuHcclTrackDumper::DpuHcclTrackDumper(const std::string &hostPath)
    : BaseDumper<DpuHcclTrackDumper>(hostPath, "DPUHcclTrack")
{
    MAKE_SHARED0_NO_OPERATION(database_, DPUDB);
}

bool DpuHcclTrackDumper::DumpData(const std::vector<std::shared_ptr<ParserAdditionalInfo>> &records)
{
    std::vector<DpuHcclTrackRow> samples;
    const bool saved = BaseDumper<DpuHcclTrackDumper>::DumpData(records, &samples);
    if (!samples.empty())
    {
        if (!Infra::DataInventory::GetInstance().Inject(
                std::make_shared<std::vector<DpuHcclTrackRow>>(std::move(samples)), Common::HOST_ID))
        {
            ERROR("Inject DpuHcclTrackRow samples failed, host data");
        }
    }
    return saved;
}

DpuHcclTrackDbRows DpuHcclTrackDumper::GenerateData(const std::vector<std::shared_ptr<ParserAdditionalInfo>> &records,
                                                    std::vector<DpuHcclTrackRow> *samples)
{
    DpuHcclTrackDbRows rows;
    if (!Utils::Reserve(rows, records.size()))
    {
        ERROR("DpuHcclTrackDumper: Reserve data failed.");
        return rows;
    }
    const auto &hash = Host::Cann::HashData::GetInstance().GetAll();
    for (const auto &info : records)
    {
        if (!info)
        {
            continue;
        }
        const auto &data = info->dpuHcclInfo;
        const std::string itemName = (data.itemId == 0) ? "0" : Host::Cann::HashData::GetInstance().Get(data.itemId);
        const auto groupIt = hash.find(data.groupName);
        const std::string &groupName = (groupIt == hash.end()) ? Analysis::Common::NA : groupIt->second;
        rows.emplace_back(
            static_cast<uint32_t>(data.npuDeviceId),
            static_cast<uint32_t>(data.filed24 & DPU_HCCL_TRACK_DEVICE_ID_MASK), info->threadId, data.startTime,
            info->timeStamp, itemName, groupName, std::to_string(data.groupName), data.localRank, data.remoteRank,
            data.rankSize, std::to_string(data.srcAddr), std::to_string(data.dstAddr), data.dataSize,
            static_cast<uint32_t>(data.streamId), data.taskId, data.aicpuTaskId, static_cast<uint32_t>(data.planeId),
            NumberMapping::Get(NumberMapping::MappingType::HCCL_OP_TYPE, data.opType),
            NumberMapping::Get(NumberMapping::MappingType::HCCL_DATA_TYPE, data.dataType),
            NumberMapping::Get(NumberMapping::MappingType::HCCL_LINK_TYPE, data.linkType),
            NumberMapping::Get(NumberMapping::MappingType::HCCL_TRANSPORT_TYPE, data.transportType),
            NumberMapping::Get(NumberMapping::MappingType::HCCL_RDMA_TYPE, data.rdmaType),
            NumberMapping::Get(NumberMapping::MappingType::HCCL_ROLE_TYPE, data.role), std::to_string(data.cclTag),
            std::to_string(data.notifyId), std::to_string(data.workFlowMode), std::to_string(data.stage));
    }
    // 与落库行同源同量、零过滤：按读方 SQL 列序生成数据中心样本。
    // 落库行与建表列序一致，读方 SQL 取用前 23 列（跳过 role、ccl_tag）+ notify_id；
    // 中间库列均为 INTEGER/TEXT，读方窄类型（uint16）取用，这里做同样的截断。
    if (samples == nullptr)
    {
        return rows;
    }
    (*samples).reserve(rows.size());
    for (const auto &row : rows)
    {
        uint32_t npuDeviceId = 0;
        uint32_t dpuDeviceId = 0;
        uint32_t threadId = 0;
        uint64_t startTime = 0;
        uint64_t endTime = 0;
        std::string opName;
        std::string groupName;
        std::string groupNameId;
        uint32_t localRank = 0;
        uint32_t remoteRank = 0;
        uint32_t rankSize = 0;
        std::string srcAddr;
        std::string dstAddr;
        uint64_t dataSize = 0;
        uint32_t streamId = 0;
        uint32_t taskId = 0;
        uint32_t aicpuTaskId = 0;
        uint32_t planeId = 0;
        std::string opType;
        std::string dataType;
        std::string linkType;
        std::string transportType;
        std::string rdmaType;
        std::string notifyId;
        std::tie(npuDeviceId, dpuDeviceId, threadId, startTime, endTime, opName, groupName, groupNameId, localRank,
                 remoteRank, rankSize, srcAddr, dstAddr, dataSize, streamId, taskId, aicpuTaskId, planeId, opType,
                 dataType, linkType, transportType, rdmaType, std::ignore, std::ignore, notifyId, std::ignore,
                 std::ignore) = row;
        (*samples).push_back(DpuHcclTrackRow{static_cast<uint16_t>(npuDeviceId),
                                             static_cast<uint16_t>(dpuDeviceId),
                                             threadId,
                                             startTime,
                                             endTime,
                                             opName,
                                             groupName,
                                             groupNameId,
                                             static_cast<uint16_t>(localRank),
                                             static_cast<uint16_t>(remoteRank),
                                             rankSize,
                                             srcAddr,
                                             dstAddr,
                                             dataSize,
                                             streamId,
                                             taskId,
                                             aicpuTaskId,
                                             static_cast<uint16_t>(planeId),
                                             opType,
                                             dataType,
                                             linkType,
                                             transportType,
                                             rdmaType,
                                             notifyId});
    }
    return rows;
}
}  // namespace Domain
}  // namespace Analysis
