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

#include "analysis/csrc/domain/data_process/ai_task/dpu_processor.h"

#include <algorithm>
#include <map>
#include <tuple>
#include <unordered_map>
#include <vector>

#include "analysis/csrc/application/timeline/connection_id_pool.h"
#include "analysis/csrc/domain/services/association/calculator/hccl/include/kfc_calculator.h"
#include "analysis/csrc/domain/services/environment/context.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Domain::Environment;
using namespace Analysis::Application;
using namespace Analysis::Utils;
using namespace Analysis::Common;

namespace
{
// 数据中心里本表的全量样本只按 host 全局键发布（host 侧写方没有 device 上下文，读方也是一次读全表）。
template <typename Row>
bool LoadHostRows(std::vector<Row> &rows)
{
    const DataInventory &dataInventory = DataInventory::GetInstance();
    const auto hostRows = dataInventory.GetHostPtr<std::vector<Row>>();
    if (hostRows == nullptr)
    {
        return false;
    }
    rows = *hostRows;
    return true;
}

using TaskOpKey = std::tuple<uint32_t, uint32_t, uint32_t>;
using AicpuOpIdIndex = std::map<uint16_t, std::map<uint32_t, int64_t>>;

AicpuOpIdIndex LoadAicpuOpIdIndex(const DataInventory &inventory);
std::vector<std::string> BuildDpuHcclFlow(const std::vector<DpuHcclTrackRow> &hcclTrackData,
                                          const AicpuOpIdIndex &aicpuOpIdIndex, const ProfTimeRecord &record,
                                          const SyscntConversionParams &params);
}  // namespace

DPUProcessor::DPUProcessor(const std::string &profPath) : DataProcessor(profPath) {}

bool DPUProcessor::Process()
{
    INFO("Start DPU Processor");
    ProfTimeRecord record;
    if (!Context::GetInstance().GetProfTimeRecordInfo(record, profPath_))
    {
        ERROR("GetProfTimeRecordInfo failed, profPath is %.", profPath_);
        return false;
    }
    SyscntConversionParams params;
    if (!Context::GetInstance().GetSyscntConversionParams(params, HOST_ID, profPath_))
    {
        ERROR("GetSyscntConversionParams failed, profPath is %.", profPath_);
        return false;
    }

    // 数据中心优先：写方（DpuTaskTrackDBDumper / DpuHcclTrackDumper）落库成功后发布了与落库行
    // 同源同量的全量样本；缺失的表再回退读中间库。
    std::vector<DpuTaskTrackRow> trackData;
    std::vector<DpuHcclTrackRow> hcclTrackData;
    if (!LoadHostRows(trackData))
    {
        trackData = ToTrackSamples(LoadTrackData());
    }
    if (!LoadHostRows(hcclTrackData))
    {
        hcclTrackData = ToHcclTrackSamples(LoadHcclTrackData());
    }

    if (trackData.empty() && hcclTrackData.empty())
    {
        WARN("No dpu data found.");
        return true;
    }

    std::vector<DPUData> dpuData;
    if (!Reserve(dpuData, trackData.size() + hcclTrackData.size()))
    {
        ERROR("Reserved for dpu track data failed, size is %", trackData.size() + hcclTrackData.size());
        return false;
    }

    // 连线起始端，通信小算子侧的结尾端在 HcclAssembler。
    // aicpu 任务 -> op_id 的关系按 Python HostToDevice 的 join 逻辑，用数据中心内存中的
    // 主流任务与 is_master 通信任务现算（不依赖 KFC 计算是否运行）；无 DPU 通信行时不做该索引构建。
    std::vector<std::string> flowIds;
    if (!hcclTrackData.empty())
    {
        flowIds = BuildDpuHcclFlow(hcclTrackData, LoadAicpuOpIdIndex(DataInventory::GetInstance()), record, params);
    }
    FormatHcclTrackData(hcclTrackData, dpuData, record, params, flowIds);
    FormatTrackData(trackData, dpuData, record, params);
    FilterDataByStartTime(dpuData, record.startTimeNs, PROCESSOR_NAME_DPU);

    if (!SaveToDataInventory<DPUData>(std::move(dpuData), PROCESSOR_NAME_DPU))
    {
        ERROR("Save dpu track data failed");
        return false;
    }
    INFO("End DPU Processor");
    return true;
}

DPUProcessor::TrackFormat DPUProcessor::LoadTrackData()
{
    TrackFormat oriData;
    DBInfo dpuDB("dpu.db", "DPUTaskTrack");
    std::string dbPath = Utils::File::PathJoin({profPath_, HOST, SQLITE, dpuDB.dbName});
    if (!dpuDB.ConstructDBRunner(dbPath))
    {
        return oriData;
    }

    auto status = CheckPathAndTable(dbPath, dpuDB, false);
    if (status != CHECK_SUCCESS)
    {
        return oriData;
    }

    std::string sql =
        "SELECT dpu_device_id, thread_id, start_time, end_time, task_type, stream_id, task_id, "
        "kernel_name FROM " +
        dpuDB.tableName;
    if (!dpuDB.dbRunner->QueryData(sql, oriData))
    {
        ERROR("Query dpu track data failed, db path is %.", dbPath);
        return oriData;
    }
    return oriData;
}

DPUProcessor::HcclTrackFormat DPUProcessor::LoadHcclTrackData()
{
    HcclTrackFormat oriData;
    DBInfo dpuDB("dpu.db", "DPUHcclTrack");
    std::string dbPath = Utils::File::PathJoin({profPath_, HOST, SQLITE, dpuDB.dbName});
    if (!dpuDB.ConstructDBRunner(dbPath))
    {
        return oriData;
    }

    auto status = CheckPathAndTable(dbPath, dpuDB, false);
    if (status != CHECK_SUCCESS)
    {
        return oriData;
    }

    std::string sql =
        "SELECT npu_device_id, dpu_device_id, thread_id, start_time, end_time, op_name, group_name, "
        "group_name_id, local_rank, remote_rank, rank_size, src_addr, dst_addr, "
        "data_size, stream_id, task_id, aicpu_task_id, plane_id, op_type, data_type, link_type, "
        "transport_type, rdma_type, notify_id FROM " +
        dpuDB.tableName;
    if (!dpuDB.dbRunner->QueryData(sql, oriData))
    {
        ERROR("Query dpu hccl track data failed, db path is %.", dbPath);
        return oriData;
    }
    return oriData;
}

std::vector<DpuTaskTrackRow> DPUProcessor::ToTrackSamples(const TrackFormat &oriData)
{
    std::vector<DpuTaskTrackRow> samples;
    samples.reserve(oriData.size());
    for (const auto &row : oriData)
    {
        // 与 SQL 读取的列序保持一致：
        // dpu_device_id, thread_id, start_time, end_time, task_type, stream_id, task_id, kernel_name
        DpuTaskTrackRow sample;
        std::tie(sample.dpuDeviceId, sample.threadId, sample.startTime, sample.endTime, sample.taskType,
                 sample.streamId, sample.taskId, sample.kernelName) = row;
        samples.push_back(sample);
    }
    return samples;
}

std::vector<DpuHcclTrackRow> DPUProcessor::ToHcclTrackSamples(const HcclTrackFormat &oriData)
{
    std::vector<DpuHcclTrackRow> samples;
    samples.reserve(oriData.size());
    for (const auto &row : oriData)
    {
        // 与 SQL 读取的列序保持一致（npu_device_id ... notify_id 共 24 列）
        samples.push_back(DpuHcclTrackRow{std::get<0>(row),  std::get<1>(row),  std::get<2>(row),  std::get<3>(row),
                                          std::get<4>(row),  std::get<5>(row),  std::get<6>(row),  std::get<7>(row),
                                          std::get<8>(row),  std::get<9>(row),  std::get<10>(row), std::get<11>(row),
                                          std::get<12>(row), std::get<13>(row), std::get<14>(row), std::get<15>(row),
                                          std::get<16>(row), std::get<17>(row), std::get<18>(row), std::get<19>(row),
                                          std::get<20>(row), std::get<21>(row), std::get<22>(row), std::get<23>(row)});
    }
    return samples;
}

void DPUProcessor::FormatTrackData(const std::vector<DpuTaskTrackRow> &oriData, std::vector<DPUData> &dpuData,
                                   const ProfTimeRecord &record, const SyscntConversionParams &params)
{
    for (const auto &sample : oriData)
    {
        DPUData data;
        data.dpuDeviceId = sample.dpuDeviceId;
        data.threadId = sample.threadId;
        data.timestamp = sample.startTime;
        data.endTime = sample.endTime;
        data.taskType = sample.taskType;
        data.streamId = sample.streamId;
        data.taskId = sample.taskId;
        data.opName = sample.kernelName;

        HPFloat startTimestamp = Utils::GetTimeFromHostCnt(data.timestamp, params);
        HPFloat endTimestamp = Utils::GetTimeFromHostCnt(data.endTime, params);

        data.timestamp = GetLocalTime(startTimestamp, record).Uint64();
        data.endTime = GetLocalTime(endTimestamp, record).Uint64();
        data.isHccl = false;

        dpuData.push_back(data);
    }
}

void DPUProcessor::FormatHcclTrackData(const std::vector<DpuHcclTrackRow> &oriData, std::vector<DPUData> &dpuData,
                                       const ProfTimeRecord &record, const SyscntConversionParams &params,
                                       const std::vector<std::string> &flowIds)
{
    for (size_t index = 0; index < oriData.size(); ++index)
    {
        const auto &sample = oriData[index];
        DPUData data;
        data.npuDeviceId = sample.npuDeviceId;
        data.dpuDeviceId = sample.dpuDeviceId;
        data.threadId = sample.threadId;
        data.timestamp = sample.startTime;
        data.endTime = sample.endTime;
        data.opName = sample.opName;
        data.groupName = sample.groupName;
        data.groupNameId = sample.groupNameId;
        data.localRank = sample.localRank;
        data.remoteRank = sample.remoteRank;
        data.rankSize = sample.rankSize;
        data.srcAddr = sample.srcAddr;
        data.dstAddr = sample.dstAddr;
        data.dataSize = sample.dataSize;
        data.streamId = sample.streamId;
        data.taskId = sample.taskId;
        data.aicpuTaskId = sample.aicpuTaskId;
        data.planeId = sample.planeId;
        data.opType = sample.opType;
        data.dataType = sample.dataType;
        data.linkType = sample.linkType;
        data.transportType = sample.transportType;
        data.rdmaType = sample.rdmaType;
        data.notifyId = sample.notifyId;
        // flow id 由 BuildDpuHcclFlow 按行下标生成，依赖库中原始起始时间，需在时间转换前设置
        if (index < flowIds.size())
        {
            data.flowId = flowIds[index];
        }

        HPFloat startTimestamp = Utils::GetTimeFromHostCnt(data.timestamp, params);
        HPFloat endTimestamp = Utils::GetTimeFromHostCnt(data.endTime, params);

        data.timestamp = GetLocalTime(startTimestamp, record).Uint64();
        data.endTime = GetLocalTime(endTimestamp, record).Uint64();
        data.isHccl = true;

        dpuData.push_back(data);
    }
}

namespace
{
// deviceId -> (stream_id, task_id, batch_id) -> op_id
using TaskOpIndex = std::map<uint16_t, std::map<TaskOpKey, int64_t>>;

void CollectMasterTaskOpIds(const std::vector<DeviceHcclTask> &tasks, std::map<TaskOpKey, int64_t> &taskOpIds)
{
    for (const auto &task : tasks)
    {
        if (task.isMaster != 0)
        {
            taskOpIds[TaskOpKey(task.streamId, task.taskId, task.batchId)] = task.opId;
        }
    }
}

void CollectMasterTaskOpIds(const std::vector<KfcTaskRecord> &tasks, std::map<TaskOpKey, int64_t> &taskOpIds)
{
    for (const auto &task : tasks)
    {
        if (task.isMaster != 0)
        {
            taskOpIds[TaskOpKey(task.streamId, task.taskId, task.batchId)] = task.opId;
        }
    }
}

// 从数据中心内存构建 aicpu 任务 -> op_id 关系：与 Python HostToDevice.load_aicpu_op_index 同源。
// 先取 is_master 通信任务（HCCL 与 KFC 两类）的 (stream_id, task_id, batch_id) -> op_id，
// 再与主流水任务关联到 aicpu 任务；同一 aicpu 任务关联多个 op 时取最小的 op_id。
// 只对主流水任务出现过的设备建索引，避免为无主流水任务的设备做无谓的遍历。
AicpuOpIdIndex LoadAicpuOpIdIndex(const DataInventory &inventory)
{
    AicpuOpIdIndex opIdIndex;
    const auto masterTasks = inventory.GetAll<std::vector<MasterStreamTaskData>>();
    if (masterTasks == nullptr)
    {
        return opIdIndex;
    }
    TaskOpIndex taskOpIds;
    const auto hcclTasks = inventory.GetAll<std::vector<DeviceHcclTask>>();
    if (hcclTasks != nullptr)
    {
        for (const auto &item : *hcclTasks)
        {
            if (item.second == nullptr || masterTasks->find(item.first) == masterTasks->end())
            {
                continue;
            }
            CollectMasterTaskOpIds(*item.second, taskOpIds[item.first]);
        }
    }
    const auto kfcTasks = inventory.GetAll<std::vector<KfcTaskRecord>>();
    if (kfcTasks != nullptr)
    {
        for (const auto &item : *kfcTasks)
        {
            if (item.second == nullptr || masterTasks->find(item.first) == masterTasks->end())
            {
                continue;
            }
            CollectMasterTaskOpIds(*item.second, taskOpIds[item.first]);
        }
    }
    for (const auto &item : *masterTasks)
    {
        if (item.second == nullptr)
        {
            continue;
        }
        const auto tasksIt = taskOpIds.find(item.first);
        if (tasksIt == taskOpIds.end())
        {
            continue;
        }
        auto &opIdMap = opIdIndex[item.first];
        for (const auto &master : *item.second)
        {
            const auto opIt = tasksIt->second.find(TaskOpKey(master.streamId, master.taskId, master.batchId));
            if (opIt == tasksIt->second.end())
            {
                continue;
            }
            // 与 Python 侧 sorted(op_ids)[0] 对齐：同一 aicpu 任务关联多个 op 时取最小的 op_id
            const auto mapped = opIdMap.find(master.aicpuTaskId);
            if (mapped == opIdMap.end() || opIt->second < mapped->second)
            {
                opIdMap[master.aicpuTaskId] = opIt->second;
            }
        }
    }
    return opIdIndex;
}

// 连线起始端 flow id。host 侧没有 iterId，用同一 (device, aicpu 任务, notifyId) 的出现次数代替，
// 次数与 iter_id 一样从 1 开始；按起始时间排序后逐行计数并按行下标回写，避免同一
// (device, aicpu 任务, startTime, notifyId) 的多行被合并。采集开始前已结束的 warmup 行不参与计数，
// 与 HcclCalculator::MergeHcclTaskData 的 warmup 口径一致（终点 iterId 也按该口径从 1 开始）。
// 该方式依赖两侧数据完整，中间丢数据时次数会错位，表现为连线断开或错配。
std::vector<std::string> BuildDpuHcclFlow(const std::vector<DpuHcclTrackRow> &hcclTrackData,
                                          const AicpuOpIdIndex &aicpuOpIdIndex, const ProfTimeRecord &record,
                                          const SyscntConversionParams &params)
{
    std::vector<std::string> flowIds(hcclTrackData.size());
    if (hcclTrackData.empty() || aicpuOpIdIndex.empty())
    {
        return flowIds;
    }
    std::vector<size_t> rowOrder;
    rowOrder.reserve(hcclTrackData.size());
    for (size_t index = 0; index < hcclTrackData.size(); ++index)
    {
        const DpuHcclTrackRow &row = hcclTrackData[index];
        if (!ConnectionIdPool::IsDpuNotifyIdInRange(row.notifyId))
        {
            continue;
        }
        const auto deviceIt = aicpuOpIdIndex.find(row.npuDeviceId);
        if (deviceIt == aicpuOpIdIndex.end() || deviceIt->second.find(row.aicpuTaskId) == deviceIt->second.end())
        {
            continue;
        }
        HPFloat endTimeRaw = Utils::GetTimeFromHostCnt(row.endTime, params);
        HPFloat endTime = GetLocalTime(endTimeRaw, record);
        if (endTime.Uint64() <= record.startTimeNs)
        {
            continue;
        }
        rowOrder.push_back(index);
    }
    std::stable_sort(rowOrder.begin(), rowOrder.end(), [&hcclTrackData](size_t left, size_t right)
                     { return hcclTrackData[left].startTime < hcclTrackData[right].startTime; });
    std::map<std::tuple<uint16_t, uint32_t, std::string>, uint32_t> countId;
    for (const size_t index : rowOrder)
    {
        const DpuHcclTrackRow &row = hcclTrackData[index];
        const int64_t opId = aicpuOpIdIndex.at(row.npuDeviceId).at(row.aicpuTaskId);
        const uint32_t current = ++countId[std::make_tuple(row.npuDeviceId, row.aicpuTaskId, row.notifyId)];
        flowIds[index] = ConnectionIdPool::GetConnectionId(ConnectionCategory::DPU_HCCL, static_cast<uint64_t>(opId),
                                                           current, row.notifyId);
    }
    return flowIds;
}
}  // namespace
}  // namespace Domain
}  // namespace Analysis
