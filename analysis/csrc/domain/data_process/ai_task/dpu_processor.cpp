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

#include "analysis/csrc/domain/services/environment/context.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Domain::Environment;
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

    FormatHcclTrackData(hcclTrackData, dpuData, record, params);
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
                                       const ProfTimeRecord &record, const SyscntConversionParams &params)
{
    for (const auto &sample : oriData)
    {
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

        HPFloat startTimestamp = Utils::GetTimeFromHostCnt(data.timestamp, params);
        HPFloat endTimestamp = Utils::GetTimeFromHostCnt(data.endTime, params);

        data.timestamp = GetLocalTime(startTimestamp, record).Uint64();
        data.endTime = GetLocalTime(endTimestamp, record).Uint64();
        data.isHccl = true;

        dpuData.push_back(data);
    }
}
}  // namespace Domain
}  // namespace Analysis
