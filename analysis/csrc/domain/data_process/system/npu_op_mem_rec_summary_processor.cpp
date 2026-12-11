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

#include "analysis/csrc/domain/data_process/system/npu_op_mem_rec_summary_processor.h"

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

NpuOpMemRecSummaryProcessor::NpuOpMemRecSummaryProcessor(const std::string &profPath) : DataProcessor(profPath) {}

NpuOpMemRecSummaryProcessor::OriDataFormat NpuOpMemRecSummaryProcessor::LoadData(const DBInfo &npuOpMemRecDB)
{
    OriDataFormat oriData;
    std::string sql{"SELECT component, timestamp, total_allocate_memory, total_reserve_memory, device_type FROM " +
                    npuOpMemRecDB.tableName};
    if (!npuOpMemRecDB.dbRunner->QueryData(sql, oriData))
    {
        ERROR("Failed to obtain data from the % table.", npuOpMemRecDB.tableName);
    }
    return oriData;
}

std::vector<NpuOpMemRecSummaryData> NpuOpMemRecSummaryProcessor::FormatData(
    const OriDataFormat &oriData, const Utils::ProfTimeRecord &timeRecord,
    const Utils::SyscntConversionParams &params) const
{
    std::vector<NpuOpMemRecSummaryData> formatData;
    if (!Reserve(formatData, oriData.size()))
    {
        ERROR("Reserve for NpuOpMemRec summary data failed, profPath is %.", profPath_);
        return formatData;
    }
    for (auto &row : oriData)
    {
        NpuOpMemRecSummaryData data;
        double timestamp = 0.0;
        std::tie(data.component, timestamp, data.totalAllocateMemory, data.totalReserveMemory, data.deviceType) = row;
        data.deviceId = GetDeviceId(data.deviceType);
        HPFloat localTimestamp{GetTimeFromSyscnt(static_cast<uint64_t>(timestamp), params)};
        data.timestamp = GetLocalTime(localTimestamp, timeRecord).Uint64();
        formatData.push_back(std::move(data));
    }
    return formatData;
}

bool NpuOpMemRecSummaryProcessor::Process(DataInventory &dataInventory)
{
    Utils::ProfTimeRecord timeRecord;
    Utils::SyscntConversionParams params;
    DBInfo npuOpMemRecDB("task_memory.db", "NpuOpMemRec");
    std::string dbPath = Utils::File::PathJoin({profPath_, HOST, SQLITE, npuOpMemRecDB.dbName});
    if (!npuOpMemRecDB.ConstructDBRunner(dbPath) || npuOpMemRecDB.dbRunner == nullptr)
    {
        ERROR("Create % connection failed.", dbPath);
        return false;
    }
    // 并不是所有场景都有算子内存记录数据，缺失时跳过导出。
    auto status = CheckPathAndTable(dbPath, npuOpMemRecDB, false);
    if (status != CHECK_SUCCESS)
    {
        return status == NOT_EXIST;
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
    auto oriData = LoadData(npuOpMemRecDB);
    if (oriData.empty())
    {
        WARN("No NpuOpMemRec data in %.", dbPath);
        return true;
    }
    std::vector<NpuOpMemRecSummaryData> processedData = FormatData(oriData, timeRecord, params);
    if (processedData.empty())
    {
        ERROR("Format NpuOpMemRec summary data failed, profPath is %.", profPath_);
        return false;
    }
    if (!SaveToDataInventory<NpuOpMemRecSummaryData>(std::move(processedData), dataInventory,
                                                     PROCESSOR_NAME_NPU_OP_MEM_REC_SUMMARY))
    {
        ERROR("Save NpuOpMemRec summary data to DataInventory failed, profPath is %.", profPath_);
        return false;
    }
    return true;
}

}  // namespace Domain
}  // namespace Analysis
