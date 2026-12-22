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

#include "analysis/csrc/domain/data_process/ai_task/hccl_statistic_processor.h"

#include <algorithm>
#include <cmath>

#include "analysis/csrc/domain/services/association/calculator/hccl/include/hccl_calculator.h"
#include "analysis/csrc/domain/services/association/calculator/hccl/include/kfc_calculator.h"
#include "analysis/csrc/domain/services/environment/context.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Common;

const std::string HCCL_OP_REPORT_TABLE = "HcclOpReport";
const std::string KFC_OP_REPORT_TABLE = "KfcOpReport";
const std::string HCCL_STATISTIC_DB_NAME = "hccl_single_device.db";

namespace
{
template <typename Stat>
void AppendStatisticRows(OriHcclDataFormat& rows, const std::vector<Stat>& stats)
{
    rows.reserve(rows.size() + stats.size());
    for (const auto& stat : stats)
    {
        rows.emplace_back(stat.opType, std::to_string(stat.count), stat.totalTime / 1000.0, stat.min / 1000.0,
                          stat.avg / 1000.0, stat.max / 1000.0);
    }
}

// 数据中心路径：从预取的 inventory 全量统计行里按 deviceId 取（缺失或空返回 false，调用方回退 sqlite 路径）。
template <typename Stat, typename AllStats>
bool AppendStatisticsForDevice(OriHcclDataFormat& rows, uint16_t deviceId, const AllStats& all)
{
    if (all == nullptr)
    {
        return false;
    }
    const auto it = all->find(deviceId);
    if (it == all->end() || it->second == nullptr || it->second->empty())
    {
        return false;
    }
    AppendStatisticRows(rows, *it->second);
    return true;
}
}  // namespace

HcclStatisticProcessor::HcclStatisticProcessor(const std::string& profPaths) : DataProcessor(profPaths) {}
// sqlite 路径：单张报表（HcclOpReport / KfcOpReport）回退读库。
OriHcclDataFormat HcclStatisticProcessor::LoadData(const DBInfo& dbInfo, const std::string& dbPath)
{
    OriHcclDataFormat oriData;
    if (dbInfo.dbRunner == nullptr)
    {
        ERROR("Create % connection failed.", dbPath);
        return oriData;
    }
    std::string sql{
        "SELECT op_type, occurrences, round(total_time/1000.0, 3), round(min/1000.0, 3), "
        "round(avg/1000.0, 3), round(max/1000.0, 3) FROM " +
        dbInfo.tableName};
    if (!dbInfo.dbRunner->QueryData(sql, oriData))
    {
        ERROR("Failed to obtain data from the % table.", dbInfo.tableName);
    }
    return oriData;
}

OriHcclDataFormat HcclStatisticProcessor::LoadReportData(const std::string& devicePath, const std::string& tableName,
                                                         bool& flag)
{
    OriHcclDataFormat oriData;
    DBInfo dbInfo(HCCL_STATISTIC_DB_NAME, tableName);
    std::string dbPath = File::PathJoin({devicePath, SQLITE, dbInfo.dbName});
    if (!dbInfo.ConstructDBRunner(dbPath))
    {
        ERROR("Construct % table failed.", tableName);
        flag = false;
        return oriData;
    }
    auto status = CheckPathAndTable(dbPath, dbInfo, false);
    if (status != CHECK_SUCCESS)
    {
        if (status == CHECK_FAILED)
        {
            flag = false;
        }
        return oriData;
    }
    return LoadData(dbInfo, dbPath);
}

std::vector<HcclStatisticData> HcclStatisticProcessor::FormatData(const OriHcclDataFormat& oriData,
                                                                  const uint16_t deviceId)
{
    std::vector<HcclStatisticData> processedData;
    if (!Reserve(processedData, oriData.size()))
    {
        ERROR("Reserve for Hccl Statistic data failed.");
        return processedData;
    }
    double totalTimeSum = 0.0;
    for (const auto& row : oriData)
    {
        totalTimeSum += std::get<2>(row);
    }
    for (const auto& row : oriData)
    {
        HcclStatisticData data;
        data.deviceId = deviceId;
        std::tie(data.opType, data.count, data.totalTime, data.min, data.avg, data.max) = row;
        double ratio = totalTimeSum > 0.0 ? data.totalTime * 100.0 / totalTimeSum : 0.0;
        data.ratio = std::round(ratio * 1000.0) / 1000.0;
        processedData.push_back(data);
    }
    std::sort(processedData.begin(), processedData.end(),
              [](const HcclStatisticData& left, const HcclStatisticData& right)
              { return left.totalTime > right.totalTime; });
    return processedData;
}

bool HcclStatisticProcessor::Process()
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    if (Context::GetInstance().IsLevel0(profPath_))
    {
        return true;
    }
    bool flag = true;
    std::vector<HcclStatisticData> res;
    // 预取一次，避免在设备循环里每个设备都整表加锁复制。
    const auto hcclAll = dataInventory.GetAll<std::vector<HcclStatistics>>();
    const auto kfcAll = dataInventory.GetAll<std::vector<KfcOpStatistics>>();
    auto deviceList = File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX);
    for (const auto& devicePath : deviceList)
    {
        auto deviceId = Utils::GetDeviceIdByDevicePath(devicePath);
        if (deviceId == INVALID_DEVICE_ID)
        {
            ERROR("the invalid deviceId cannot to be identified.");
            return false;
        }
        OriHcclDataFormat oriData;
        // HcclStatistics 与 KfcOpStatistics 是两份独立数据（HcclCalculator 总会注入，KfcCalculator 上游缺失时不注入），
        // 因此按类型分别判断是否回退读库，不能把两者当成一个整体。
        if (!AppendStatisticsForDevice<HcclStatistics>(oriData, deviceId, hcclAll))
        {
            auto hcclData = LoadReportData(devicePath, HCCL_OP_REPORT_TABLE, flag);
            oriData.insert(oriData.end(), hcclData.begin(), hcclData.end());
        }
        if (!AppendStatisticsForDevice<KfcOpStatistics>(oriData, deviceId, kfcAll))
        {
            auto kfcData = LoadReportData(devicePath, KFC_OP_REPORT_TABLE, flag);
            oriData.insert(oriData.end(), kfcData.begin(), kfcData.end());
        }
        if (oriData.empty())
        {
            INFO("Hccl Statistics original data is empty, skip this device. DBPath is %", devicePath);
            continue;
        }
        auto formatData = FormatData(oriData, deviceId);
        if (formatData.empty())
        {
            ERROR("Hccl Statistics data format failed, DBPath is %", devicePath);
            flag = false;
            continue;
        }
        res.insert(res.end(), formatData.begin(), formatData.end());
    }
    if (!SaveToDataInventory<HcclStatisticData>(std::move(res), PROCESSOR_NAME_COMM_STATISTIC))
    {
        ERROR("Save data failed, %.", PROCESSOR_NAME_COMM_STATISTIC);
        flag = false;
    }
    return flag;
}

}  // namespace Domain
}  // namespace Analysis
