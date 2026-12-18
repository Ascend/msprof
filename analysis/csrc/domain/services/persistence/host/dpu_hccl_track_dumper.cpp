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
DpuHcclTrackDumper::DpuHcclTrackDumper(const std::string &hostPath, bool publishInventory)
    : BaseDumper<DpuHcclTrackDumper>(hostPath, "DPUHcclTrack"), publishInventory_(publishInventory)
{
    MAKE_SHARED0_NO_OPERATION(database_, DPUDB);
}

bool DpuHcclTrackDumper::DumpData(const std::vector<std::shared_ptr<ParserAdditionalInfo>> &records)
{
    pendingSamples_.clear();
    // 落库逻辑完全复用 BaseDumper::DumpData：建表/INSERT 语句与原有行为不变。
    if (!BaseDumper<DpuHcclTrackDumper>::DumpData(records))
    {
        pendingSamples_.clear();
        return false;
    }
    if (publishInventory_ && !pendingSamples_.empty())
    {
        // 发布失败只影响优化效果（读方回退读库），不影响落库结果。
        if (!Infra::DataInventory::GetInstance().Inject(
                std::make_shared<std::vector<DpuHcclTrackRow>>(std::move(pendingSamples_)), Common::HOST_ID))
        {
            ERROR("Inject DPUHcclTrack samples failed, host data");
        }
    }
    pendingSamples_.clear();
    return true;
}

DpuHcclTrackDbRows DpuHcclTrackDumper::GenerateData(const std::vector<std::shared_ptr<ParserAdditionalInfo>> &records)
{
    pendingSamples_.clear();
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
    pendingSamples_.reserve(rows.size());
    for (const auto &row : rows)
    {
        pendingSamples_.push_back(DpuHcclTrackRow{static_cast<uint16_t>(std::get<0>(row)),
                                                  static_cast<uint16_t>(std::get<1>(row)),
                                                  std::get<2>(row),
                                                  std::get<3>(row),
                                                  std::get<4>(row),
                                                  std::get<5>(row),
                                                  std::get<6>(row),
                                                  std::get<7>(row),
                                                  static_cast<uint16_t>(std::get<8>(row)),
                                                  static_cast<uint16_t>(std::get<9>(row)),
                                                  std::get<10>(row),
                                                  std::get<11>(row),
                                                  std::get<12>(row),
                                                  std::get<13>(row),
                                                  std::get<14>(row),
                                                  std::get<15>(row),
                                                  std::get<16>(row),
                                                  static_cast<uint16_t>(std::get<17>(row)),
                                                  std::get<18>(row),
                                                  std::get<19>(row),
                                                  std::get<20>(row),
                                                  std::get<21>(row),
                                                  std::get<22>(row),
                                                  std::get<25>(row)});
    }
    return rows;
}
}  // namespace Domain
}  // namespace Analysis
