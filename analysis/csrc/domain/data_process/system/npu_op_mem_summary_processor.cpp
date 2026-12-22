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
 * -------------------------------------------------------------------------*/

#include "analysis/csrc/domain/data_process/system/npu_op_mem_summary_processor.h"

#include "analysis/csrc/domain/entities/hal/include/hal_host_runtime.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Common;

namespace
{
uint16_t GetDeviceId(const std::string &deviceType)
{
    const auto separator = deviceType.find(':');
    if (separator != std::string::npos)
    {
        uint16_t deviceId;
        if (StrToU16(deviceId, deviceType.substr(separator + 1)) == ANALYSIS_OK)
        {
            return deviceId;
        }
    }
    WARN("Failed to parse device ID from device type: %.", deviceType);
    return UINT16_MAX;
}
}  // namespace

NpuOpMemSummaryProcessor::NpuOpMemSummaryProcessor(const std::string &profPath) : DataProcessor(profPath) {}

NpuOpMemSummaryProcessor::OriDataFormat NpuOpMemSummaryProcessor::LoadData(const DBInfo &npuOpMemDB)
{
    OriDataFormat oriData;
    std::string sql{
        "SELECT name, size, allocation_time, duration, allocation_total_allocated, "
        "allocation_total_reserved, release_total_allocated, release_total_reserved, device_type FROM " +
        npuOpMemDB.tableName};
    if (!npuOpMemDB.dbRunner->QueryData(sql, oriData))
    {
        ERROR("Failed to obtain data from the % table.", npuOpMemDB.tableName);
    }
    return oriData;
}

std::vector<NpuOpMemSummaryData> NpuOpMemSummaryProcessor::FormatData(const OriDataFormat &oriData,
                                                                      const Utils::ProfTimeRecord &timeRecord,
                                                                      const Utils::SyscntConversionParams &params) const
{
    std::vector<NpuOpMemSummaryData> formatData;
    if (!Reserve(formatData, oriData.size()))
    {
        ERROR("Reserve for NpuOpMem summary data failed, profPath is %.", profPath_);
        return formatData;
    }
    for (auto &row : oriData)
    {
        NpuOpMemSummaryData data;
        double allocationTime = 0.0;
        double duration = 0.0;
        std::tie(data.name, data.size, allocationTime, duration, data.allocationTotalAllocated,
                 data.allocationTotalReserved, data.releaseTotalAllocated, data.releaseTotalReserved, data.deviceType) =
            row;
        data.deviceId = GetDeviceId(data.deviceType);
        HPFloat allocationTimestamp{GetTimeFromSyscnt(static_cast<uint64_t>(allocationTime), params)};
        data.allocationTime = GetLocalTime(allocationTimestamp, timeRecord).Uint64();
        data.duration = GetDurTimeFromSyscnt(static_cast<uint64_t>(duration), params).Uint64();
        formatData.push_back(std::move(data));
    }
    return formatData;
}

// 数据中心路径：直接取 host 侧发布的 NpuOpMemLifecycleRow 样本。
bool NpuOpMemSummaryProcessor::LoadFromInventory(OriDataFormat &oriData) const
{
    DataInventory &dataInventory = DataInventory::GetInstance();
    const auto inventoryRows = dataInventory.GetHostPtr<std::vector<NpuOpMemLifecycleRow>>();
    if (inventoryRows == nullptr)
    {
        return false;
    }
    oriData.reserve(inventoryRows->size());
    for (const auto &row : *inventoryRows)
    {
        oriData.emplace_back(row.name, row.size, static_cast<double>(row.allocationTime),
                             static_cast<double>(row.duration), row.allocationTotalAllocated,
                             row.allocationTotalReserved, row.releaseTotalAllocated, row.releaseTotalReserved,
                             row.deviceType);
    }
    return true;
}

// sqlite 路径（过渡期保留，后续清理时整组删除）。
bool NpuOpMemSummaryProcessor::LoadFromDb(std::string dbPath, OriDataFormat &oriData) const
{
    DBInfo npuOpMemDB("task_memory.db", "NpuOpMem");
    if (!npuOpMemDB.ConstructDBRunner(dbPath) || npuOpMemDB.dbRunner == nullptr)
    {
        ERROR("Create % connection failed.", dbPath);
        return false;
    }
    // 并不是所有场景都有算子内存数据，缺失时跳过导出。
    auto status = CheckPathAndTable(dbPath, npuOpMemDB, false);
    if (status != CHECK_SUCCESS)
    {
        return status == NOT_EXIST;
    }
    oriData = LoadData(npuOpMemDB);
    return true;
}

bool NpuOpMemSummaryProcessor::Process()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    Utils::ProfTimeRecord timeRecord;
    Utils::SyscntConversionParams params;
    std::string dbPath = Utils::File::PathJoin({profPath_, HOST, SQLITE, "task_memory.db"});
    OriDataFormat oriData;
    if (!LoadFromInventory(oriData) && !LoadFromDb(dbPath, oriData))
    {
        return false;
    }
    if (oriData.empty())
    {
        WARN("No NpuOpMem data in %.", dbPath);
        return true;
    }
    if (!Context::GetInstance().GetSyscntConversionParams(params, HOST_ID, profPath_))
    {
        ERROR("GetSyscntConversionParams failed, profPath is %.", profPath_);
        return false;
    }
    if (!Context::GetInstance().GetProfTimeRecordInfo(timeRecord, profPath_))
    {
        ERROR("Failed to obtain the time in start_info and end_info.");
        return false;
    }
    std::vector<NpuOpMemSummaryData> processedData = FormatData(oriData, timeRecord, params);
    if (processedData.empty())
    {
        ERROR("Format NpuOpMem summary data failed, profPath is %.", profPath_);
        return false;
    }
    if (!SaveToDataInventory<NpuOpMemSummaryData>(std::move(processedData), PROCESSOR_NAME_NPU_OP_MEM_SUMMARY))
    {
        ERROR("Save NpuOpMem summary data to DataInventory failed, profPath is %.", profPath_);
        return false;
    }
    return true;
}

}  // namespace Domain
}  // namespace Analysis
