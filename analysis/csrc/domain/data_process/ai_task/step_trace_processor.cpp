/*
 * -------------------------------------------------------------------------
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
 * -------------------------------------------------------------------------
 */

#include "analysis/csrc/domain/data_process/ai_task/step_trace_processor.h"

#include <set>
#include <string>
#include <utility>
#include <vector>

#include "analysis/csrc/domain/services/environment/context.h"

using namespace Analysis::Common;

namespace Analysis
{
namespace Domain
{

StepTraceProcessor::StepTraceProcessor(const std::string &profPath) : DataProcessor(profPath) {}

bool StepTraceProcessor::PrepareDeviceParams(uint16_t deviceId, LocaltimeContext &allParams,
                                             SyscntConversionParams &params)
{
    allParams.deviceId = deviceId;
    if (!Context::GetInstance().GetProfTimeRecordInfo(allParams.timeRecord, profPath_, deviceId))
    {
        ERROR("GetProfTimeRecordInfo failed, profPath is %, device id is %.", profPath_, deviceId);
        return false;
    }
    if (!Context::GetInstance().GetSyscntConversionParams(params, deviceId, profPath_))
    {
        ERROR("GetSyscntConversionParams failed, profPath is %.", profPath_);
        return false;
    }
    return true;
}

std::vector<TrainTraceData> StepTraceProcessor::FormatData(const std::vector<TraceTrainingRow> &samples,
                                                           const LocaltimeContext &allParams,
                                                           const SyscntConversionParams &params, bool &errFlag)
{
    std::vector<TrainTraceData> processedData;
    if (!Utils::Reserve(processedData, samples.size()))
    {
        ERROR("Reserve for Training trace data failed.");
        errFlag = true;
        return processedData;
    }
    TrainTraceData tmp;
    tmp.deviceId = allParams.deviceId;
    for (const auto &sample : samples)
    {
        tmp.modelId = sample.modelId;
        tmp.indexId = sample.indexId;
        tmp.fpStart = sample.fpStart;
        tmp.bpEnd = sample.bpEnd;
        tmp.iterEnd = sample.iterEnd;
        tmp.iterTime = sample.iterTime;
        tmp.fpBpTime = sample.fpBpTime;
        tmp.gradRefreshBound = sample.gradRefreshBound;
        tmp.dataAugBound = sample.dataAugBound;
        if (tmp.fpStart != 0)
        {
            HPFloat fp = GetTimeFromSyscnt(tmp.fpStart, params);
            tmp.fpStart = GetLocalTime(fp, allParams.timeRecord).Uint64();
        }
        if (tmp.bpEnd != 0)
        {
            HPFloat bp = GetTimeFromSyscnt(tmp.bpEnd, params);
            tmp.bpEnd = GetLocalTime(bp, allParams.timeRecord).Uint64();
        }
        HPFloat iterEnd = GetTimeFromSyscnt(tmp.iterEnd, params);
        tmp.iterEnd = GetLocalTime(iterEnd, allParams.timeRecord).Uint64();
        tmp.iterTime = GetDurTimeFromSyscnt(tmp.iterTime, params).Uint64();
        tmp.fpBpTime = GetDurTimeFromSyscnt(tmp.fpBpTime, params).Uint64();
        tmp.gradRefreshBound = GetDurTimeFromSyscnt(tmp.gradRefreshBound, params).Uint64();
        tmp.dataAugBound = GetDurTimeFromSyscnt(tmp.dataAugBound, params).Uint64();
        tmp.timestamp = (tmp.iterEnd >= tmp.iterTime) ? (tmp.iterEnd - tmp.iterTime) : 0;
        processedData.push_back(tmp);
    }
    return processedData;
}

std::vector<GetNextData> StepTraceProcessor::FormatData(const std::vector<TraceGetNextRow> &samples,
                                                        const LocaltimeContext &allParams,
                                                        const SyscntConversionParams &params, bool &errFlag)
{
    std::vector<GetNextData> processedData;
    if (!Utils::Reserve(processedData, samples.size()))
    {
        ERROR("Reserve for GetNext data failed.");
        errFlag = true;
        return processedData;
    }
    GetNextData tmp;
    tmp.deviceId = allParams.deviceId;
    for (const auto &sample : samples)
    {
        tmp.modelId = sample.modelId;
        tmp.indexId = sample.indexId;
        tmp.timestamp = sample.startTime;
        tmp.end = sample.endTime;
        HPFloat start = GetTimeFromSyscnt(tmp.timestamp, params);
        tmp.timestamp = GetLocalTime(start, allParams.timeRecord).Uint64();
        HPFloat end = GetTimeFromSyscnt(tmp.end, params);
        tmp.end = GetLocalTime(end, allParams.timeRecord).Uint64();
        processedData.push_back(tmp);
    }
    return processedData;
}

std::vector<AllReduceData> StepTraceProcessor::FormatData(const std::vector<TraceAllReduceRow> &samples,
                                                          const LocaltimeContext &allParams,
                                                          const SyscntConversionParams &params, bool &errFlag)
{
    std::vector<AllReduceData> processedData;
    if (!Utils::Reserve(processedData, samples.size()))
    {
        ERROR("Reserve for AllReduce data failed.");
        errFlag = true;
        return processedData;
    }
    AllReduceData tmp;
    tmp.deviceId = allParams.deviceId;
    for (const auto &sample : samples)
    {
        tmp.modelId = sample.modelId;
        tmp.indexId = sample.indexId;
        tmp.iterEnd = sample.iterEnd;
        tmp.timestamp = sample.start;
        tmp.end = sample.end;
        HPFloat iterEnd = GetTimeFromSyscnt(tmp.iterEnd, params);
        tmp.iterEnd = GetLocalTime(iterEnd, allParams.timeRecord).Uint64();
        HPFloat start = GetTimeFromSyscnt(tmp.timestamp, params);
        tmp.timestamp = GetLocalTime(start, allParams.timeRecord).Uint64();
        HPFloat end = GetTimeFromSyscnt(tmp.end, params);
        tmp.end = GetLocalTime(end, allParams.timeRecord).Uint64();
        processedData.push_back(tmp);
    }
    return processedData;
}

bool StepTraceProcessor::ProcessTrainingTraceTable(const std::string &devPath, LocaltimeContext &allParams,
                                                   const SyscntConversionParams &params,
                                                   std::vector<TrainTraceData> &res)
{
    DBInfo dbInfo("trace.db", "training_trace");
    std::string dbPath = Utils::File::PathJoin({devPath, Common::SQLITE, dbInfo.dbName});
    if (!dbInfo.ConstructDBRunner(dbPath) || dbInfo.dbRunner == nullptr)
    {
        return false;
    }
    // trace.db 的 training_trace/get_next/all_reduce 由现场数据决定，未必同时存在，
    // 缺表按无数据处理（WARN 后跳过），不阻断导出流程；db 损坏等真实异常仍返回失败。
    auto status = CheckPathAndTable(dbPath, dbInfo, false);
    if (status == CHECK_FAILED)
    {
        return false;
    }
    else if (status == NOT_EXIST)
    {
        return true;
    }
    OriTrace oriData;
    const std::string sql{
        "SELECT model_id, iteration_id, FP_start, BP_end, iteration_end, iteration_time, fp_bp_time,"
        " grad_refresh_bound, data_aug_bound FROM " +
        dbInfo.tableName};
    if (!dbInfo.dbRunner->QueryData(sql, oriData))
    {
        ERROR("Failed to obtain data from the % table.", dbInfo.tableName);
        return false;
    }
    // 中间库行 -> 交接结构体（列序与 SQL 一致），随后与数据中心路径共用同一个 FormatData
    std::vector<TraceTrainingRow> samples;
    if (!Utils::Reserve(samples, oriData.size()))
    {
        return false;
    }
    for (const auto &row : oriData)
    {
        TraceTrainingRow sample;
        std::tie(sample.modelId, sample.indexId, sample.fpStart, sample.bpEnd, sample.iterEnd, sample.iterTime,
                 sample.fpBpTime, sample.gradRefreshBound, sample.dataAugBound) = row;
        samples.push_back(sample);
    }
    bool errFlag = false;
    auto processedData = FormatData(samples, allParams, params, errFlag);
    if (errFlag)
    {
        ERROR("% data format failed!", dbInfo.tableName);
        return false;
    }
    if (processedData.empty())
    {
        WARN("%, has no data", dbInfo.tableName);
        return true;
    }
    FilterDataByStartTime(processedData, allParams.timeRecord.startTimeNs, PROCESSOR_NAME_STEP_TRACE);
    res.insert(res.end(), processedData.begin(), processedData.end());
    return true;
}

bool StepTraceProcessor::ProcessGetNextTable(const std::string &devPath, LocaltimeContext &allParams,
                                             const SyscntConversionParams &params, std::vector<GetNextData> &res)
{
    DBInfo dbInfo("trace.db", "get_next");
    std::string dbPath = Utils::File::PathJoin({devPath, Common::SQLITE, dbInfo.dbName});
    if (!dbInfo.ConstructDBRunner(dbPath) || dbInfo.dbRunner == nullptr)
    {
        return false;
    }
    auto status = CheckPathAndTable(dbPath, dbInfo, false);
    if (status == CHECK_FAILED)
    {
        return false;
    }
    else if (status == NOT_EXIST)
    {
        return true;
    }
    OriGetNext oriData;
    const std::string sql{"SELECT model_id, index_id, start_time, end_time FROM " + dbInfo.tableName};
    if (!dbInfo.dbRunner->QueryData(sql, oriData))
    {
        ERROR("Failed to obtain data from the % table.", dbInfo.tableName);
        return false;
    }
    std::vector<TraceGetNextRow> samples;
    if (!Utils::Reserve(samples, oriData.size()))
    {
        return false;
    }
    for (const auto &row : oriData)
    {
        TraceGetNextRow sample;
        std::tie(sample.modelId, sample.indexId, sample.startTime, sample.endTime) = row;
        samples.push_back(sample);
    }
    bool errFlag = false;
    auto processedData = FormatData(samples, allParams, params, errFlag);
    if (errFlag)
    {
        ERROR("% data format failed!", dbInfo.tableName);
        return false;
    }
    if (processedData.empty())
    {
        WARN("%, has no data", dbInfo.tableName);
        return true;
    }
    FilterDataByStartTime(processedData, allParams.timeRecord.startTimeNs, PROCESSOR_NAME_STEP_TRACE);
    res.insert(res.end(), processedData.begin(), processedData.end());
    return true;
}

bool StepTraceProcessor::ProcessAllReduceTable(const std::string &devPath, LocaltimeContext &allParams,
                                               const SyscntConversionParams &params, std::vector<AllReduceData> &res)
{
    DBInfo dbInfo("trace.db", "all_reduce");
    std::string dbPath = Utils::File::PathJoin({devPath, Common::SQLITE, dbInfo.dbName});
    if (!dbInfo.ConstructDBRunner(dbPath) || dbInfo.dbRunner == nullptr)
    {
        return false;
    }
    auto status = CheckPathAndTable(dbPath, dbInfo, false);
    if (status == CHECK_FAILED)
    {
        return false;
    }
    else if (status == NOT_EXIST)
    {
        return true;
    }
    OriAllReduce oriData;
    const std::string sql{"SELECT model_id, index_id, iteration_end, start, end FROM " + dbInfo.tableName};
    if (!dbInfo.dbRunner->QueryData(sql, oriData))
    {
        ERROR("Failed to obtain data from the % table.", dbInfo.tableName);
        return false;
    }
    std::vector<TraceAllReduceRow> samples;
    if (!Utils::Reserve(samples, oriData.size()))
    {
        return false;
    }
    for (const auto &row : oriData)
    {
        TraceAllReduceRow sample;
        std::tie(sample.modelId, sample.indexId, sample.iterEnd, sample.start, sample.end) = row;
        samples.push_back(sample);
    }
    bool errFlag = false;
    auto processedData = FormatData(samples, allParams, params, errFlag);
    if (errFlag)
    {
        ERROR("% data format failed!", dbInfo.tableName);
        return false;
    }
    if (processedData.empty())
    {
        WARN("%, has no data", dbInfo.tableName);
        return true;
    }
    FilterDataByStartTime(processedData, allParams.timeRecord.startTimeNs, PROCESSOR_NAME_STEP_TRACE);
    res.insert(res.end(), processedData.begin(), processedData.end());
    return true;
}

bool StepTraceProcessor::Process()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    bool flag = true;
    std::vector<TrainTraceData> resTrace;
    std::vector<GetNextData> resNext;
    std::vector<AllReduceData> resAllReduce;
    // 数据中心已持有 trace.db 的中间结果时一次性取出全部设备（不再按 deviceId 逐个查中间库），
    // 逐设备只做 syscnt 换算与格式化；数据中心没有该表数据的设备再回退读中间库。
    // 三张表在现场数据里可能各自缺失，故按表分别记录已由数据中心服务的设备。
    std::set<uint16_t> servedTraceIds;
    std::set<uint16_t> servedNextIds;
    std::set<uint16_t> servedReduceIds;
    const auto traceSamples = dataInventory.GetAll<std::vector<TraceTrainingRow>>();
    if (traceSamples != nullptr)
    {
        for (const auto &item : *traceSamples)
        {
            if (item.second == nullptr || item.second->empty())
            {
                continue;
            }
            servedTraceIds.insert(item.first);
            LocaltimeContext allParams;
            SyscntConversionParams params;
            if (!PrepareDeviceParams(item.first, allParams, params))
            {
                flag = false;
                continue;
            }
            bool errFlag = false;
            auto processedData = FormatData(*item.second, allParams, params, errFlag);
            if (errFlag)
            {
                ERROR("training_trace data format failed, device id is %.", item.first);
                flag = false;
                continue;
            }
            FilterDataByStartTime(processedData, allParams.timeRecord.startTimeNs, PROCESSOR_NAME_STEP_TRACE);
            resTrace.insert(resTrace.end(), processedData.begin(), processedData.end());
        }
    }
    const auto nextSamples = dataInventory.GetAll<std::vector<TraceGetNextRow>>();
    if (nextSamples != nullptr)
    {
        for (const auto &item : *nextSamples)
        {
            if (item.second == nullptr || item.second->empty())
            {
                continue;
            }
            servedNextIds.insert(item.first);
            LocaltimeContext allParams;
            SyscntConversionParams params;
            if (!PrepareDeviceParams(item.first, allParams, params))
            {
                flag = false;
                continue;
            }
            bool errFlag = false;
            auto processedData = FormatData(*item.second, allParams, params, errFlag);
            if (errFlag)
            {
                ERROR("get_next data format failed, device id is %.", item.first);
                flag = false;
                continue;
            }
            FilterDataByStartTime(processedData, allParams.timeRecord.startTimeNs, PROCESSOR_NAME_STEP_TRACE);
            resNext.insert(resNext.end(), processedData.begin(), processedData.end());
        }
    }
    const auto reduceSamples = dataInventory.GetAll<std::vector<TraceAllReduceRow>>();
    if (reduceSamples != nullptr)
    {
        for (const auto &item : *reduceSamples)
        {
            if (item.second == nullptr || item.second->empty())
            {
                continue;
            }
            servedReduceIds.insert(item.first);
            LocaltimeContext allParams;
            SyscntConversionParams params;
            if (!PrepareDeviceParams(item.first, allParams, params))
            {
                flag = false;
                continue;
            }
            bool errFlag = false;
            auto processedData = FormatData(*item.second, allParams, params, errFlag);
            if (errFlag)
            {
                ERROR("all_reduce data format failed, device id is %.", item.first);
                flag = false;
                continue;
            }
            FilterDataByStartTime(processedData, allParams.timeRecord.startTimeNs, PROCESSOR_NAME_STEP_TRACE);
            resAllReduce.insert(resAllReduce.end(), processedData.begin(), processedData.end());
        }
    }
    auto deviceList = Utils::File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX);
    for (const auto &devPath : deviceList)
    {
        const uint16_t deviceId = GetDeviceIdByDevicePath(devPath);
        if (deviceId == INVALID_DEVICE_ID)
        {
            ERROR("the invalid deviceId cannot to be identified.");
            flag = false;
            continue;
        }
        LocaltimeContext allParams;
        SyscntConversionParams params;
        if (!PrepareDeviceParams(deviceId, allParams, params))
        {
            flag = false;
            continue;
        }
        // 该设备的对应表数据已由数据中心提供时不再读中间库，避免同一份数据被消费两次。
        if (servedTraceIds.count(deviceId) == 0)
        {
            flag = ProcessTrainingTraceTable(devPath, allParams, params, resTrace) && flag;
        }
        if (servedNextIds.count(deviceId) == 0)
        {
            flag = ProcessGetNextTable(devPath, allParams, params, resNext) && flag;
        }
        if (servedReduceIds.count(deviceId) == 0)
        {
            flag = ProcessAllReduceTable(devPath, allParams, params, resAllReduce) && flag;
        }
    }
    if (!SaveStepTraceData(resTrace, resNext, resAllReduce))
    {
        ERROR("Save data failed, %.", PROCESSOR_NAME_STEP_TRACE);
        flag = false;
    }
    return flag;
}

bool StepTraceProcessor::SaveStepTraceData(std::vector<TrainTraceData> &trace, std::vector<GetNextData> &next,
                                           std::vector<AllReduceData> &reduce)
{
    auto traceFlag = SaveToDataInventory<TrainTraceData>(std::move(trace), PROCESSOR_NAME_STEP_TRACE);
    auto nextFlag = SaveToDataInventory<GetNextData>(std::move(next), PROCESSOR_NAME_STEP_TRACE);
    auto reduceFlag = SaveToDataInventory<AllReduceData>(std::move(reduce), PROCESSOR_NAME_STEP_TRACE);
    return traceFlag && nextFlag && reduceFlag;
}
}  // namespace Domain
}  // namespace Analysis
