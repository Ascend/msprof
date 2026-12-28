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

#ifndef MSPROF_ANALYSIS_HAL_HOST_RUNTIME_H
#define MSPROF_ANALYSIS_HAL_HOST_RUNTIME_H

#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

namespace Analysis
{
namespace Domain
{
// host runtime / DPU 侧中间表的交接结构体：由 host 落库方在 INSERT 成功后按「同一批行、零过滤」
// 发布到数据中心（键为 Common::HOST_ID），供 export 侧 processor 免去「写完立即读回中间库」。
// 字段序与读方 SQL 的列序严格一致，字段类型与读方 QueryData 的 tuple 类型一致
// （中间库列为 INTEGER，窄类型与读库后的隐式截断保持一致）。

// msproftx.db. The parser, SQL INSERT and SELECT share the same column order.
// MsprofTx: pid, tid, category, event_type, payload_type, payload_value, start_time, end_time, message_type, message.
using OriMsprofTxHostData = std::vector<
    std::tuple<uint32_t, uint32_t, uint32_t, std::string, int32_t, uint64_t, uint64_t, uint64_t, int32_t, std::string>>;
// MsprofTxEx: pid, tid, event_type, start_time, end_time, mark_id, domain, message.
using OriMsprofTxExHostData =
    std::vector<std::tuple<uint32_t, uint32_t, std::string, uint64_t, uint64_t, uint64_t, std::string, std::string>>;

constexpr int MSTX_STREAM_RESOURCE = 3;

struct MstxResourceRow
{
    uint32_t pid;
    uint32_t tid;
    uint32_t resourceType;
    uint32_t identifierKind;
    std::string resourceId;
    std::string domainHash;
    std::string name;
    uint64_t timestamp;
    int64_t deviceId;
    int64_t streamId;
};

struct MsprofTxHostRows
{
    OriMsprofTxHostData marks;
    OriMsprofTxExHostData extended;
    std::vector<MstxResourceRow> resources;

    bool Empty() const { return marks.empty() && extended.empty() && resources.empty(); }
};

// runtime.db MemcpyInfo，读方 SQL：
// SELECT stream_id, batch_id, task_id, context_id, device_id, data_size, memcpy_direction FROM MemcpyInfo
struct MemcpyInfoRow
{
    uint32_t streamId;
    uint32_t batchId;
    uint32_t taskId;
    uint32_t contextId;
    uint16_t deviceId;
    int64_t dataSize;
    uint16_t memcpyDirection;
};

// mc2_comm_info.db Mc2CommInfo，读方 SQL：
// SELECT aicpu_kfc_stream_id, comm_stream_ids FROM Mc2CommInfo
struct Mc2CommInfoRow
{
    uint32_t aicpuKfcStreamId;
    std::string commStreamIds;
};

// dpu.db DPUTaskTrack，读方 SQL：
// SELECT dpu_device_id, thread_id, start_time, end_time, task_type, stream_id, task_id, kernel_name FROM DPUTaskTrack
struct DpuTaskTrackRow
{
    uint16_t dpuDeviceId;
    uint32_t threadId;
    uint64_t startTime;
    uint64_t endTime;
    std::string taskType;
    uint32_t streamId;
    uint32_t taskId;
    std::string kernelName;
};

// dpu.db DPUHcclTrack，读方 SQL：
// SELECT npu_device_id, dpu_device_id, thread_id, start_time, end_time, op_name, group_name, group_name_id,
// local_rank, remote_rank, rank_size, src_addr, dst_addr, data_size, stream_id, task_id, aicpu_task_id,
// plane_id, op_type, data_type, link_type, transport_type, rdma_type, notify_id FROM DPUHcclTrack
// 注意：中间库建表列序中前 23 列之后还有 role、ccl_tag，然后才是 notify_id；读方只按列名取
// notify_id，因此落库方从行内第 25 列取该值（本结构体字段序仍与读方 SQL 列序一致）。
struct DpuHcclTrackRow
{
    uint16_t npuDeviceId;
    uint16_t dpuDeviceId;
    uint32_t threadId;
    uint64_t startTime;
    uint64_t endTime;
    std::string opName;
    std::string groupName;
    std::string groupNameId;
    uint16_t localRank;
    uint16_t remoteRank;
    uint32_t rankSize;
    std::string srcAddr;
    std::string dstAddr;
    uint64_t dataSize;
    uint32_t streamId;
    uint32_t taskId;
    uint32_t aicpuTaskId;
    uint16_t planeId;
    std::string opType;
    std::string dataType;
    std::string linkType;
    std::string transportType;
    std::string rdmaType;
    std::string notifyId;
};

// task_memory.db NpuOpMemRaw，读方 SQL：
// SELECT operator, addr, size, timestamp, thread_id, total_allocate_memory, total_reserve_memory,
// device_type FROM NpuOpMemRaw
struct NpuOpMemRawRow
{
    std::string operatorName;
    std::string addr;
    int64_t size;
    double timestamp;
    uint32_t threadId;
    uint64_t totalAllocateMemory;
    uint64_t totalReserveMemory;
    std::string deviceType;
};

// task_memory.db NpuOpMem，读方 SQL：
// SELECT name, size, allocation_time, duration, allocation_total_allocated, allocation_total_reserved,
//        release_total_allocated, release_total_reserved, device_type FROM NpuOpMem
// 与 NpuOpMemRawRow 同构：只发布读方 SQL 需要的列（跳过 operator_id / release_time 等未读列）。
struct NpuOpMemLifecycleRow
{
    std::string name;
    int64_t size;
    uint64_t allocationTime;
    int64_t duration;
    uint64_t allocationTotalAllocated;
    uint64_t allocationTotalReserved;
    uint64_t releaseTotalAllocated;
    uint64_t releaseTotalReserved;
    std::string deviceType;
};

// task_memory.db NpuOpMemRec，读方 SQL：
// SELECT component, timestamp, total_allocate_memory, total_reserve_memory, device_type FROM NpuOpMemRec
struct NpuOpMemRecordRow
{
    std::string component;
    uint64_t timestamp;
    uint64_t totalAllocateMemory;
    uint64_t totalReserveMemory;
    std::string deviceType;
};

// runtime.db HostTask 表，读方（HostTaskProcessor 经 LoadHostData::ReadHostRuntimeFromDB）SQL：
// SELECT stream_id, request_id, batch_id, task_id, context_ids, model_id, task_type, kernel_name,
// connection_id, device_id FROM HostTask
// 落库列序与读库列序不同（落库为 model_id, request_id, stream_id, task_id, context_ids, batch_id,
// task_type, kernel_name, device_id, timestamp, connection_id, thread_id），写方按列名取值。
// 注意：context_ids 在中间库是文本列，读方取其文本后再由 C++ 转 uint32，所以这里保留文本。
struct HostRuntimeTaskRow
{
    uint32_t streamId;
    int32_t requestId;
    uint32_t batchId;
    uint32_t taskId;
    std::string contextIds;
    uint64_t modelId;
    std::string taskType;
    std::string kernelName;
    int64_t connectionId;
    uint16_t deviceId;
};
}  // namespace Domain
}  // namespace Analysis

#endif  // MSPROF_ANALYSIS_HAL_HOST_RUNTIME_H
