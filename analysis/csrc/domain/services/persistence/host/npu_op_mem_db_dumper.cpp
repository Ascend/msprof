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

NpuOpMemRawDBDumper::NpuOpMemRawDBDumper(const std::string &hostFilePath, bool publishInventory)
    : BaseDumper<NpuOpMemRawDBDumper>(hostFilePath, "NpuOpMemRaw"), publishInventory_(publishInventory)
{
    MAKE_SHARED0_NO_OPERATION(database_, Infra::TaskMemoryDB);
}

bool NpuOpMemRawDBDumper::DumpData(const std::vector<std::shared_ptr<ParserAdditionalInfo>> &rawData)
{
    pendingSamples_.clear();
    // 落库逻辑完全复用 BaseDumper::DumpData：建表/INSERT 语句与原有行为不变。
    if (!BaseDumper<NpuOpMemRawDBDumper>::DumpData(rawData))
    {
        pendingSamples_.clear();
        return false;
    }
    if (publishInventory_ && !pendingSamples_.empty())
    {
        // 发布失败只影响优化效果（读方回退读库），不影响落库结果。
        if (!Infra::DataInventory::GetInstance().Inject(
                std::make_shared<std::vector<NpuOpMemRawRow>>(std::move(pendingSamples_)), Common::HOST_ID))
        {
            ERROR("Inject NpuOpMemRaw samples failed, host data");
        }
    }
    pendingSamples_.clear();
    return true;
}

NpuOpMemRawDBData NpuOpMemRawDBDumper::GenerateData(const std::vector<std::shared_ptr<ParserAdditionalInfo>> &rawData)
{
    pendingSamples_.clear();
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
    pendingSamples_.reserve(data.size());
    for (const auto &row : data)
    {
        pendingSamples_.push_back(NpuOpMemRawRow{std::get<0>(row), std::get<1>(row), std::get<2>(row),
                                                 static_cast<double>(std::get<3>(row)), std::get<4>(row),
                                                 std::get<5>(row), std::get<6>(row), std::get<9>(row)});
    }
    return data;
}

NpuOpMemRecordDBDumper::NpuOpMemRecordDBDumper(const std::string &hostFilePath)
    : BaseDumper<NpuOpMemRecordDBDumper>(hostFilePath, "NpuOpMemRec")
{
    MAKE_SHARED0_NO_OPERATION(database_, Infra::TaskMemoryDB);
}

NpuOpMemRecordDBData NpuOpMemRecordDBDumper::GenerateData(const std::vector<Host::NpuOpMemRecordData> &recordData)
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
    return data;
}

NpuOpMemLifecycleDBDumper::NpuOpMemLifecycleDBDumper(const std::string &hostFilePath)
    : BaseDumper<NpuOpMemLifecycleDBDumper>(hostFilePath, "NpuOpMem")
{
    MAKE_SHARED0_NO_OPERATION(database_, Infra::TaskMemoryDB);
}

NpuOpMemLifecycleDBData NpuOpMemLifecycleDBDumper::GenerateData(
    const std::vector<Host::NpuOpMemLifecycleData> &lifecycleData)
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
    return data;
}

}  // namespace Domain
}  // namespace Analysis
