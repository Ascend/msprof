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

#ifndef MSPROF_ANALYSIS_HAL_CCU_H
#define MSPROF_ANALYSIS_HAL_CCU_H

#include <cstdint>
#include <string>

namespace Analysis
{
namespace Domain
{
// CCU 中间库交接结构体：由落库方「同一批行」发布到数据中心，供 export 侧 processor 免去
// 「写完立即读回中间库」的 IO。字段序与读方 SQL 的 SELECT 列序严格一致（C++11：不写默认成员
// 初始化，保持聚合初始化）。
//
// ccu.db OriginMission，读方 SQL（ccu_mission_processor.cpp LoadMissionAndChannel）列序：
//   stream_id, task_id, lp_instr_id, setckebit_instr_id,
//   CASE WHEN setckebit_start_time <> 0 THEN setckebit_start_time ELSE lp_start_time END AS start_time,
//   CASE WHEN setckebit_start_time <> 0 THEN rel_end_time ELSE lp_end_time END AS end_time,
//   CASE WHEN setckebit_start_time <> 0 THEN 'Wait' ELSE 'LoopGroup' END AS time_type
// WHERE setckebit_start_time <> 0 OR lp_start_time <> 0
// startTime/endTime/timeType 是 SQL 的 CASE 派生列，落库方按同样的语义在 C++ 侧派生后发布。
struct CcuMissionRow
{
    uint32_t streamId;
    uint32_t taskId;
    uint16_t lpInstrId;
    uint16_t setckeBitInstrId;
    uint64_t startTime;
    uint64_t endTime;
    std::string timeType;
};

// ccu.db OriginChannel，读方 SQL（ccu_mission_processor.cpp LoadMissionAndChannel）列序：
//   channel_id, timestamp, max_bw, min_bw, avg_bw ... WHERE timestamp <> 0
struct CcuChannelRow
{
    uint16_t channelId;
    uint64_t timestamp;
    uint64_t maxBw;
    uint64_t minBw;
    uint64_t avgBw;
};

// ccu.db OriginChannelV62，读方 SQL（ccu_data_processor.cpp LoadChannelV62Data）列序：
//   channel_id, timestamp, avg_delay, max_delay, die_id ... WHERE timestamp <> '0'
struct CcuChannelV62Row
{
    uint16_t channelId;
    uint16_t dieId;
    uint32_t avgDelay;
    uint32_t maxDelay;
    uint64_t syscnt;
};

// ccu_add_info.db CCUWaitSignalInfo，读方 SQL（ccu_data_processor.cpp LoadHostAddInfo）列序：
//   stream_id, task_id, instr_id, die_id, mask, channel_id, remote_rank_id
// host 侧数据整个 profile 只有一份，数据中心键固定为 Common::HOST_ID。
struct CcuWaitSignalRow
{
    uint32_t streamId;
    uint32_t taskId;
    uint16_t instrId;
    uint16_t dieId;
    uint32_t mask;
    uint16_t channelId;
    uint32_t remoteRankId;
};

// ccu_add_info.db CCUGroupInfo，读方 SQL（ccu_mission_processor.cpp LoadHostAddInfo）列序：
//   stream_id, task_id, instr_id, die_id, CAST(reduce_op_type AS TEXT), CAST(input_data_type AS TEXT),
//   CAST(output_data_type AS TEXT), data_size
// host 侧数据整个 profile 只有一份，数据中心键固定为 Common::HOST_ID。
struct CcuGroupInfoRow
{
    uint32_t streamId;
    uint32_t taskId;
    uint16_t instrId;
    uint16_t dieId;
    std::string reduceOpType;
    std::string inputDataType;
    std::string outputDataType;
    uint64_t dataSize;
};
}  // namespace Domain
}  // namespace Analysis

#endif  // MSPROF_ANALYSIS_HAL_CCU_H
