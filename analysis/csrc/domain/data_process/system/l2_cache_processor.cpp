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

#include "analysis/csrc/domain/data_process/system/l2_cache_processor.h"

#include "analysis/csrc/domain/services/calculator/l2_cache/l2_cache_task_calculator.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

using namespace Analysis::Common;

namespace Analysis
{
namespace Domain
{
bool L2CacheProcessor::Process()
{
    DataInventory &inventory = DataInventory::GetInstance();

    std::vector<L2CacheSummaryData> all;
    for (const auto &devicePath : Utils::File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX))
    {
        L2CacheSummaryData result;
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
    return SaveToDataInventory(std::move(all), PROCESSOR_NAME_L2_CACHE);
}

bool L2CacheProcessor::ProcessSingleDevice(const std::string &devicePath, L2CacheSummaryData &result)
{
    if (LoadFromInventory(devicePath, result))
    {
        return true;
    }
    return LoadFromDb(devicePath, result);
}

// 数据中心路径：从 inventory 的 L2CacheSummaryRow（按 deviceId）取数。
bool L2CacheProcessor::LoadFromInventory(const std::string &devicePath, L2CacheSummaryData &result)
{
    DataInventory &inventory = DataInventory::GetInstance();
    const auto inventoryRows = inventory.GetPtr<std::vector<L2CacheSummaryRow>>(result.deviceId);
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
        rows.emplace_back(row.streamId, row.taskId, row.hitRate, row.victimRate);
    }
    result.hasOpName = !names.empty();
    FormatSummaryRows(rows, names, result);
    return true;
}

// sqlite 路径（过渡期保留，后续清理时整组删除）。
bool L2CacheProcessor::LoadFromDb(const std::string &devicePath, L2CacheSummaryData &result)
{
    DBInfo db("l2cache.db", "L2CacheSummary");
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
    if (!db.dbRunner->QueryData("SELECT stream_id, task_id, hit_rate, victim_rate FROM L2CacheSummary ORDER BY rowid",
                                rows))
    {
        return false;
    }
    result.hasOpName = !names.empty();
    FormatSummaryRows(rows, names, result);
    return true;
}

void L2CacheProcessor::FormatSummaryRows(const SummaryRows &rows, const TaskOpMap &names, L2CacheSummaryData &result)
{
    if (rows.empty())
    {
        return;
    }
    const auto chip = Environment::Context::GetInstance().GetPlatformVersion(result.deviceId, profPath_);
    const bool maskHitRate = Environment::Context::IsStarsChip(chip);
    for (const auto &row : rows)
    {
        uint32_t streamId = 0;
        uint32_t taskId = 0;
        double hitRate = 0.0;
        double victimRate = 0.0;
        std::tie(streamId, taskId, hitRate, victimRate) = row;
        std::vector<std::string> values{std::to_string(streamId), std::to_string(taskId),
                                        maskHitRate ? NA : Utils::DoubleToStr(hitRate, Utils::ACCURACY_SIX),
                                        Utils::DoubleToStr(victimRate, Utils::ACCURACY_SIX)};
        if (result.hasOpName)
        {
            const auto found = names.find({taskId, streamId});
            values.push_back(found == names.end() ? NA : found->second);
        }
        result.rows.emplace_back(std::move(values));
    }
}
}  // namespace Domain
}  // namespace Analysis
