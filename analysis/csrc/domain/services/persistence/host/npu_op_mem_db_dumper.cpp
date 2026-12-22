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

#include "analysis/csrc/domain/services/persistence/host/npu_op_mem_db_dumper.h"

#include <utility>

#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "analysis/csrc/infrastructure/dfx/log.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{

NpuOpMemRawDBDumper::NpuOpMemRawDBDumper(const std::string &hostFilePath)
    : BaseDumper<NpuOpMemRawDBDumper>(hostFilePath, "NpuOpMemRaw")
{
    MAKE_SHARED0_NO_OPERATION(database_, Infra::TaskMemoryDB);
}

bool NpuOpMemRawDBDumper::DumpData(const std::vector<std::shared_ptr<ParserAdditionalInfo>> &rawData)
{
    std::vector<NpuOpMemRawRow> samples;
    const bool saved = BaseDumper<NpuOpMemRawDBDumper>::DumpData(rawData, &samples);
    if (!samples.empty())
    {
        if (!Infra::DataInventory::GetInstance().Inject(
                std::make_shared<std::vector<NpuOpMemRawRow>>(std::move(samples)), Common::HOST_ID))
        {
            ERROR("Inject NpuOpMemRawRow samples failed, host data");
        }
    }
    return saved;
}

NpuOpMemRawDBData NpuOpMemRawDBDumper::GenerateData(const std::vector<std::shared_ptr<ParserAdditionalInfo>> &rawData,
                                                    std::vector<NpuOpMemRawRow> *samples)
{
    NpuOpMemRawDBData data;
    if (!Utils::Reserve(data, rawData.size()))
    {
        ERROR("NpuOpMemRawDBDumper: Reserve data failed.");
        return data;
    }
    for (const auto &item : rawData)
    {
        if (!item)
        {
            ERROR("NpuOpMemRawDBDumper: Raw data is null.");
            return {};
        }
        const auto &memoryInfo = item->memoryInfo;
        data.emplace_back(std::to_string(memoryInfo.nodeId), std::to_string(memoryInfo.addr), memoryInfo.size,
                          item->timeStamp, item->threadId, memoryInfo.totalAllocateMemory,
                          memoryInfo.totalReserveMemory, static_cast<uint32_t>(item->level), item->type,
                          "NPU:" + std::to_string(memoryInfo.deviceId));
    }
    // 与落库行同源同量、零过滤：按读方 SQL 列序生成数据中心样本。
    // 读方 SQL 取用 operator、addr、size、timestamp、thread_id、total_allocate_memory、
    // total_reserve_memory、device_type，跳过中间库的 level、type 两列；timestamp 在中间库为 NUMERIC，
    // 读方按 double 取用，这里做同样的转换。
    if (samples == nullptr)
    {
        return data;
    }
    (*samples).reserve(data.size());
    for (const auto &row : data)
    {
        std::string operatorName;
        std::string addr;
        int64_t size = 0;
        uint64_t timestamp = 0;
        uint32_t threadId = 0;
        uint64_t totalAllocateMemory = 0;
        uint64_t totalReserveMemory = 0;
        uint32_t level = 0;
        uint32_t type = 0;
        std::string deviceType;
        std::tie(operatorName, addr, size, timestamp, threadId, totalAllocateMemory, totalReserveMemory, level, type,
                 deviceType) = row;
        (*samples).push_back(NpuOpMemRawRow{operatorName, addr, size, static_cast<double>(timestamp), threadId,
                                            totalAllocateMemory, totalReserveMemory, deviceType});
    }
    return data;
}

NpuOpMemRecordDBDumper::NpuOpMemRecordDBDumper(const std::string &hostFilePath)
    : BaseDumper<NpuOpMemRecordDBDumper>(hostFilePath, "NpuOpMemRec")
{
    MAKE_SHARED0_NO_OPERATION(database_, Infra::TaskMemoryDB);
}

bool NpuOpMemRecordDBDumper::DumpData(const std::vector<Host::NpuOpMemRecordData> &recordData)
{
    std::vector<NpuOpMemRecordRow> samples;
    const bool saved = BaseDumper<NpuOpMemRecordDBDumper>::DumpData(recordData, &samples);
    if (!samples.empty())
    {
        if (!Infra::DataInventory::GetInstance().Inject(
                std::make_shared<std::vector<NpuOpMemRecordRow>>(std::move(samples)), Common::HOST_ID))
        {
            ERROR("Inject NpuOpMemRecordRow samples failed, host data");
        }
    }
    return saved;
}

NpuOpMemRecordDBData NpuOpMemRecordDBDumper::GenerateData(const std::vector<Host::NpuOpMemRecordData> &recordData,
                                                          std::vector<NpuOpMemRecordRow> *samples)
{
    NpuOpMemRecordDBData data;
    if (!Utils::Reserve(data, recordData.size()))
    {
        ERROR("NpuOpMemRecordDBDumper: Reserve data failed.");
        return data;
    }
    for (const auto &item : recordData)
    {
        data.emplace_back(item.component, item.timestamp, item.totalReserveMemory, item.totalAllocateMemory,
                          item.deviceType);
    }
    // 与落库行同源同量：按读方 SQL 列序生成数据中心样本（读方按列名取，与落库列序无关）。
    if (samples == nullptr)
    {
        return data;
    }
    (*samples).reserve(recordData.size());
    for (const auto &item : recordData)
    {
        (*samples).push_back(NpuOpMemRecordRow{item.component, item.timestamp, item.totalAllocateMemory,
                                               item.totalReserveMemory, item.deviceType});
    }
    return data;
}

NpuOpMemLifecycleDBDumper::NpuOpMemLifecycleDBDumper(const std::string &hostFilePath)
    : BaseDumper<NpuOpMemLifecycleDBDumper>(hostFilePath, "NpuOpMem")
{
    MAKE_SHARED0_NO_OPERATION(database_, Infra::TaskMemoryDB);
}

bool NpuOpMemLifecycleDBDumper::DumpData(const std::vector<Host::NpuOpMemLifecycleData> &lifecycleData)
{
    std::vector<NpuOpMemLifecycleRow> samples;
    const bool saved = BaseDumper<NpuOpMemLifecycleDBDumper>::DumpData(lifecycleData, &samples);
    if (!samples.empty())
    {
        if (!Infra::DataInventory::GetInstance().Inject(
                std::make_shared<std::vector<NpuOpMemLifecycleRow>>(std::move(samples)), Common::HOST_ID))
        {
            ERROR("Inject NpuOpMemLifecycleRow samples failed, host data");
        }
    }
    return saved;
}

NpuOpMemLifecycleDBData NpuOpMemLifecycleDBDumper::GenerateData(
    const std::vector<Host::NpuOpMemLifecycleData> &lifecycleData, std::vector<NpuOpMemLifecycleRow> *samples)
{
    NpuOpMemLifecycleDBData data;
    if (!Utils::Reserve(data, lifecycleData.size()))
    {
        ERROR("NpuOpMemLifecycleDBDumper: Reserve data failed.");
        return data;
    }
    for (const auto &item : lifecycleData)
    {
        data.emplace_back(std::to_string(item.operatorId), item.size, item.allocationTime, item.releaseTime,
                          item.duration, item.allocationTotalAllocated, item.allocationTotalReserved,
                          item.releaseTotalAllocated, item.releaseTotalReserved, item.deviceType, item.name);
    }
    // 与落库行同源同量：按读方 SQL 列序生成数据中心样本（跳过读方不取的 operator_id / release_time）。
    if (samples == nullptr)
    {
        return data;
    }
    (*samples).reserve(lifecycleData.size());
    for (const auto &item : lifecycleData)
    {
        (*samples).push_back(NpuOpMemLifecycleRow{
            item.name, item.size, item.allocationTime, item.duration, item.allocationTotalAllocated,
            item.allocationTotalReserved, item.releaseTotalAllocated, item.releaseTotalReserved, item.deviceType});
    }
    return data;
}

}  // namespace Domain
}  // namespace Analysis
