/* -------------------------------------------------------------------------
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This file is part of the MindStudio project.
 *
 * MindStudio is licensed under Mulan PSL v2.
 * You can use this software according to the terms and conditions of the Mulan PSL v2.
 * You may obtain a copy of Mulan PSL v2 at:
 *
 *    http://license.coscl.org.cn/MulanPSL2
 *
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
 * EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
 * MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
 * See the Mulan PSL v2 for more details.
 * -------------------------------------------------------------------------*/

#include "analysis/csrc/domain/services/persistence/device/dvpp_persistence.h"

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_dvpp_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/dvpp_data.h"
#include "analysis/csrc/domain/services/device_context/device_context.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/domain/services/parser/dvpp/include/dvpp_parser.h"
#include "analysis/csrc/domain/services/persistence/device/persistence_utils.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/resource/chip_id.h"
#include "analysis/csrc/infrastructure/utils/file.h"

namespace Analysis
{
namespace Domain
{
namespace
{
using DvppOriginalRow = std::tuple<std::string, uint32_t, double, std::string, std::string, std::string, double, double,
                                   std::string, double, double, std::string, double, double>;
using DvppReportRow = std::tuple<std::string, std::string, std::string, std::string, double, double, std::string>;
using DvppTreeRow = std::tuple<uint16_t, uint16_t, uint16_t>;

bool HasDvppId(uint32_t chipId)
{
    return chipId == CHIP_V2_1_0 || chipId == CHIP_V1_1_1 || chipId == CHIP_V1_1_2 || chipId == CHIP_V1_1_3 ||
           chipId == CHIP_V4_1_0 || chipId == CHIP_V6_1_0 || chipId == CHIP_V6_1_1 || chipId == CHIP_V6_2_0;
}

DvppOriginalRow MakeOriginalRow(const std::string &deviceId, const HalDvppData &item)
{
    return std::make_tuple(deviceId, item.replayId, item.timestamp, item.dvppId, item.engineType, item.engineId,
                           item.allTime, item.allFrame, item.allUtilization, item.procTime, item.procFrame,
                           item.procUtilization, item.lastTime, item.lastFrame);
}

std::vector<DvppTreeRow> MakeTreeRows(const std::vector<HalDvppData> &raw, uint16_t deviceId)
{
    std::set<std::pair<uint16_t, std::pair<uint16_t, uint16_t>>> keys;
    std::vector<DvppTreeRow> rows;
    for (const auto &item : raw)
    {
        uint16_t engineType = 0;
        uint16_t engineId = 0;
        if (Utils::StrToU16(engineType, item.engineType) != ANALYSIS_OK ||
            Utils::StrToU16(engineId, item.engineId) != ANALYSIS_OK)
        {
            continue;
        }
        if (!keys.insert(std::make_pair(deviceId, std::make_pair(engineType, engineId))).second)
        {
            continue;
        }
        rows.emplace_back(std::make_tuple(deviceId, engineType, engineId));
    }
    return rows;
}
}  // namespace

uint32_t DvppPersistence::ProcessEntry(const Infra::Context &context)
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    const auto data = dataInventory.GetPtr<std::vector<HalDvppData>>(context.GetDeviceId());
    if (data == nullptr)
    {
        ERROR("DVPP raw data is null.");
        return ANALYSIS_ERROR;
    }
    if (data->empty())
    {
        return ANALYSIS_OK;
    }
    const auto &deviceContext = static_cast<const DeviceContext &>(context);
    DeviceInfo deviceInfo{};
    deviceContext.Getter(deviceInfo);
    const std::string deviceId = std::to_string(deviceInfo.deviceId);
    const auto chipId = static_cast<uint16_t>(deviceInfo.chipID);
    const bool hasDvppId = HasDvppId(chipId);

    std::string dbPath = Utils::File::PathJoin({deviceContext.GetDeviceFilePath(), "sqlite", "peripheral.db"});

    std::vector<DvppOriginalRow> originalRows;
    originalRows.reserve(data->size());
    for (const auto &item : *data)
    {
        originalRows.emplace_back(MakeOriginalRow(deviceId, item));
    }
    DBInfo originalInfo("peripheral.db", "DvppOriginalData");
    MAKE_SHARED0_RETURN_VALUE(originalInfo.database, Infra::DvppDB, ANALYSIS_ERROR);
    MAKE_SHARED_RETURN_VALUE(originalInfo.dbRunner, Infra::DBRunner, ANALYSIS_ERROR, dbPath);
    if (!SaveData(originalRows, originalInfo, dbPath))
    {
        ERROR("Persist DVPP original data failed.");
        return ANALYSIS_ERROR;
    }

    const auto treeRows = MakeTreeRows(*data, static_cast<uint16_t>(deviceInfo.deviceId));
    if (!hasDvppId && !treeRows.empty())
    {
        DBInfo treeInfo("peripheral.db", "DvppTreeData");
        MAKE_SHARED0_RETURN_VALUE(treeInfo.database, Infra::DvppDB, ANALYSIS_ERROR);
        MAKE_SHARED_RETURN_VALUE(treeInfo.dbRunner, Infra::DBRunner, ANALYSIS_ERROR, dbPath);
        if (!SaveData(treeRows, treeInfo, dbPath))
        {
            ERROR("Persist DVPP tree data failed.");
            return ANALYSIS_ERROR;
        }
    }

    return ANALYSIS_OK;
}
}  // namespace Domain
}  // namespace Analysis
