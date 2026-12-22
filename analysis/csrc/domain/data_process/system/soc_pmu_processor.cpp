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

#include "analysis/csrc/domain/data_process/system/soc_pmu_processor.h"

#include <string>

#include "analysis/csrc/domain/entities/hal/include/hal_soc_pmu.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

using namespace Analysis::Common;

namespace Analysis
{
namespace Domain
{
bool SocPmuProcessor::Process()
{
    DataInventory &inventory = DataInventory::GetInstance();

    std::vector<SocPmuSummaryData> all;
    for (const auto &devicePath : Utils::File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX))
    {
        SocPmuSummaryData result;
        result.deviceId = Utils::GetDeviceIdByDevicePath(devicePath);
        if (!ProcessSingleDevice(devicePath, result))
        {
            return false;
        }
        if (!result.rows.empty())
        {
            all.emplace_back(std::move(result));
        }
    }
    return SaveToDataInventory(std::move(all), PROCESSOR_NAME_SOC_PMU);
}

bool SocPmuProcessor::ProcessSingleDevice(const std::string &devicePath, SocPmuSummaryData &result)
{
    if (LoadFromInventory(devicePath, result))
    {
        return true;
    }
    return LoadFromDb(devicePath, result);
}

// 数据中心路径：从 inventory 的 SocPmuSummaryRow（按 deviceId）取数。
bool SocPmuProcessor::LoadFromInventory(const std::string &devicePath, SocPmuSummaryData &result)
{
    DataInventory &inventory = DataInventory::GetInstance();
    const auto inventoryRows = inventory.GetPtr<std::vector<SocPmuSummaryRow>>(result.deviceId);
    if (inventoryRows == nullptr)
    {
        return false;
    }
    TaskOpMap names;
    if (!LoadHostData::ReadTaskOpMapFromDB(profPath_, devicePath, result.deviceId, names))
    {
        return false;
    }
    SummaryRows rows;
    rows.reserve(inventoryRows->size());
    for (const auto &row : *inventoryRows)
    {
        rows.emplace_back(row.streamId, row.taskId, row.hitRate, row.missRate);
    }
    result.hasOpName = !names.empty();
    FormatSummaryRows(rows, names, result);
    return true;
}

// sqlite 路径（过渡期保留，后续清理时整组删除）。
bool SocPmuProcessor::LoadFromDb(const std::string &devicePath, SocPmuSummaryData &result)
{
    DBInfo db("soc_pmu.db", "SocPmuSummary");
    auto path = Utils::File::PathJoin({devicePath, SQLITE, db.dbName});
    if (!db.ConstructDBRunner(path))
    {
        return false;
    }
    const auto status = CheckPathAndTable(path, db, false);
    if (status != CHECK_SUCCESS)
    {
        return status == NOT_EXIST;
    }
    TaskOpMap names;
    if (!LoadHostData::ReadTaskOpMapFromDB(profPath_, devicePath, result.deviceId, names))
    {
        return false;
    }
    SummaryRows rows;
    // ORDER BY rowid keeps stored insertion order, matching the Python viewer's unsorted
    // table scan; it does not define a canonical business-key order across parser versions.
    if (!db.dbRunner->QueryData("SELECT stream_id, task_id, hit_rate, miss_rate FROM SocPmuSummary ORDER BY rowid",
                                rows))
    {
        return false;
    }
    result.hasOpName = !names.empty();
    FormatSummaryRows(rows, names, result);
    return true;
}

void SocPmuProcessor::FormatSummaryRows(const SummaryRows &rows, const TaskOpMap &names, SocPmuSummaryData &result)
{
    for (const auto &row : rows)
    {
        uint32_t streamId = 0;
        uint32_t taskId = 0;
        double hitRate = 0.0;
        double missRate = 0.0;
        std::tie(streamId, taskId, hitRate, missRate) = row;
        std::vector<std::string> values{std::to_string(streamId), std::to_string(taskId),
                                        Utils::DoubleToStr(hitRate, Utils::ACCURACY_SIX),
                                        Utils::DoubleToStr(missRate, Utils::ACCURACY_SIX)};
        if (result.hasOpName)
        {
            const auto found = names.find({taskId, streamId});
            values.emplace_back(found == names.end() ? NA : found->second);
        }
        result.rows.emplace_back(std::move(values));
    }
}
}  // namespace Domain
}  // namespace Analysis
