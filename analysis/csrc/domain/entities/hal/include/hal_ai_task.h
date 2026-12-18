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

#ifndef MSPROF_ANALYSIS_HAL_AI_TASK_H
#define MSPROF_ANALYSIS_HAL_AI_TASK_H

#include <cstdint>
#include <string>

namespace Analysis
{
namespace Domain
{
// AscendTask 表（ascend_task.db AscendTask）交接结构体：由 device 侧落库
// （AscendTaskPersistence）产出，同时作为数据中心交接的业务结构体，
// 供 export 侧 TaskProcessor 免去「写完立即读回中间库」的 IO。
// 字段顺序与 TaskProcessor 读库 SQL 的列序一致（落库列序与读库列序不同，这里按读库列序组织）：
// start_time, duration, model_id, index_id, stream_id, task_id, context_id, batch_id,
// connection_id, host_task_type, device_task_type, write_latency
// connectionId 落库列为 INTEGER（写方为 int64），读方按 uint64 读取，-1 与 UINT64_MAX 等价。
// C++11 下不加默认成员初始化，保持聚合类型，便于聚合初始化构造。
struct AscendTaskRow
{
    double startTime;
    double duration;
    uint32_t modelId;
    int32_t indexId;
    uint32_t streamId;
    uint32_t taskId;
    uint32_t contextId;
    uint32_t batchId;
    uint64_t connectionId;
    std::string hostTaskType;
    std::string deviceTaskType;
    double writeLatency;
};

// KfcCommTurn 表（kfc_info.db KfcCommTurn）交接结构体：由 device 侧落库（AicpuPersistence）
// 产出，同时作为数据中心交接的业务结构体，供 export 侧 KfcTaskProcessor 免去中间库 IO。
// 字段顺序与落库列序 / 读库 SQL 列序一致。
// 注意：device_id 列落库的是上报的 rankId（底层感知不到真实 deviceId），读方读库时用真实
// deviceId 覆盖该列，故读方从数据中心取用时也必须用设备号覆盖本字段。
// C++11 下不加默认成员初始化，保持聚合类型，便于聚合初始化构造。
struct KfcCommTurnRow
{
    uint16_t deviceId;
    uint32_t streamId;
    uint32_t taskId;
    uint16_t commTurn;
    uint16_t currentTurn;
    uint64_t serverStartTime;
    uint64_t waitMsgStartTime;
    uint64_t kfcAlgExeStartTime;
    uint64_t sendTaskStartTime;
    uint64_t sendSqeFinishTime;
    uint64_t rtsqExeEndTime;
    uint64_t serverEndTime;
};

// KfcComputeTurn 表（kfc_info.db KfcComputeTurn）交接结构体：由 device 侧落库（AicpuPersistence）
// 产出，同时作为数据中心交接的业务结构体，供 export 侧 KfcTaskProcessor 免去中间库 IO。
// 字段顺序与落库列序 / 读库 SQL 列序一致。device_id 读入后不参与输出（输出 deviceId 由设备路径决定），
// 这里保留 uint16_t 与读库 tuple 的读取宽度一致。
// C++11 下不加默认成员初始化，保持聚合类型，便于聚合初始化构造。
struct KfcComputeTurnRow
{
    uint16_t deviceId;
    uint32_t streamId;
    uint32_t taskId;
    uint16_t computeTurn;
    uint16_t currentTurn;
    uint64_t waitComputeStartTime;
    uint64_t computeStartTime;
    uint64_t computeExeEndTime;
};

// KfcTask 表交接结构体：由 device 侧落库（DeviceHcclPersistence::SaveKfcTaskData）产出，
// 同时作为数据中心交接的业务结构体，供 export 侧 CommunicationInfoProcessor 免去中间库 IO。
// 落库行为不变，本结构体只是同一份 KfcTaskRecord 的另一种组织方式。
// 字段顺序与读方 SELECT 列序一致（注意与落库列序不同，这里按读库列序组织）：
// model_id, hccl_name, group_name, plane_id, stream_id, task_id, local_rank, remote_rank, transport_type,
// size, data_type, link_type, context_id, notify_id, batch_id, rdma_type, timestamp, duration, op_id,
// bandwidth, is_master, iter_id, source
// 各字段宽度与读方 tuple（HcclTaskFormat）逐列一致；source 为 HcclType 的 int32 值（HCCL / MC2）。
// C++11 下不加默认成员初始化，保持聚合类型，便于聚合初始化构造。
struct KfcTaskRow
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

// KfcOP 表交接结构体：由 device 侧落库（DeviceHcclPersistence::SaveKfcOpData）产出，语义同 KfcTaskRow。
// 字段顺序与读方 SELECT 列序一致（与落库列序不同）：
// connection_id, op_name, relay, retry, data_type, alg_type, count, group_name, op_type,
// model_id, rank_size, start, end, iter_id, source
// 各字段宽度与读方 tuple（HcclOpFormat）逐列一致。
// C++11 下不加默认成员初始化，保持聚合类型，便于聚合初始化构造。
struct KfcOpRow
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
}  // namespace Domain
}  // namespace Analysis

#endif  // MSPROF_ANALYSIS_HAL_AI_TASK_H
