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

#ifndef MSPROF_ANALYSIS_HAL_HCCL_H
#define MSPROF_ANALYSIS_HAL_HCCL_H

#include <cstdint>
#include <string>

namespace Analysis
{
namespace Domain
{
// hccl_single_device.db HCCLOpSingleDevice 的业务结构体：由 device 侧落库产出，同时作为数据中心交接数据，
// 供 export 侧 processor 免去「写完立即读回中间库」的 IO。
// 字段序与读方 SELECT 列序一致：
// connection_id, op_name, relay, retry, data_type, alg_type, count, group_name, op_type,
// model_id, rank_size, start, end, iter_id。
// 末尾 source 仅 KfcOP 表有该列；HCCL 表无 source 列，注入时固定为 HCCL(0)。
struct HcclOpRow
{
    int64_t connectionId;
    std::string opName;
    int32_t relay;
    int32_t retry;
    std::string dataType;
    std::string algType;
    uint64_t count;
    std::string groupName;
    std::string opType;
    uint32_t modelId;
    int64_t rankSize;
    double start;
    double end;
    uint32_t iterId;
    int32_t source;
};

// hccl_single_device.db HCCLTaskSingleDevice 的业务结构体：语义同 HcclOpRow。
// 字段序与读方 SELECT 列序一致：
// model_id, hccl_name, group_name, plane_id, stream_id, task_id, local_rank, remote_rank, transport_type,
// size, data_type, link_type, context_id, notify_id, batch_id, rdma_type, timestamp, duration, op_id,
// bandwidth, is_master, iter_id。
// 末尾 source 仅 KfcTask 表有该列；HCCL 表无 source 列，注入时固定为 HCCL(0)。
struct HcclTaskRow
{
    uint32_t modelId;
    std::string hcclName;
    std::string groupName;
    int32_t planeId;
    uint32_t streamId;
    uint32_t taskId;
    int64_t localRank;
    int64_t remoteRank;
    std::string transportType;
    uint64_t size;
    std::string dataType;
    std::string linkType;
    uint32_t contextId;
    std::string notifyId;
    uint32_t batchId;
    std::string rdmaType;
    double timestamp;
    double duration;
    int64_t opId;
    double bandwidth;
    uint16_t isMaster;
    uint32_t iterId;
    int32_t source;
};
}  // namespace Domain
}  // namespace Analysis

#endif  // MSPROF_ANALYSIS_HAL_HCCL_H
