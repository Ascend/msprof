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

#include "analysis/csrc/domain/services/persistence/device/low_power_persistence.h"

#include <memory>
#include <tuple>
#include <utility>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_log.h"
#include "analysis/csrc/domain/services/parser/log/include/stars_soc_profile_parser.h"
#include "analysis/csrc/domain/services/persistence/device/persistence_utils.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/process/include/process.h"
#include "analysis/csrc/infrastructure/resource/chip_id.h"

namespace Analysis
{
namespace Domain
{
using namespace Infra;
using namespace Utils;
using namespace Analysis::Common;

namespace
{
constexpr size_t LOW_POWER_DATA0_SOFT_INDEX = 10;
constexpr uint32_t LOW_POWER_HIGH_16_SHIFT = 16;
constexpr double LOW_POWER_DATA0_SOFT_SCALE = 100.0;

double GetLowPowerSampleValue(const HalLowPowerData& data, size_t index, bool isChipV620)
{
    if (isChipV620 && index == LOW_POWER_DATA0_SOFT_INDEX)
    {
        const uint32_t combinedValue =
            (static_cast<uint32_t>(data.sampleData[LOW_POWER_DATA0_SOFT_INDEX]) << LOW_POWER_HIGH_16_SHIFT) |
            static_cast<uint32_t>(data.sampleData[LOW_POWER_DATA0_SOFT_INDEX + 1]);
        return static_cast<double>(combinedValue) / LOW_POWER_DATA0_SOFT_SCALE;
    }
    return static_cast<double>(data.sampleData[index]);
}

template <size_t... Index>
auto GenerateRow(const HalLowPowerData& data, double timestamp, bool isChipV620, IndexSequence<Index...>)
    -> decltype(std::make_tuple(timestamp, static_cast<int32_t>(data.dieId),
                                GetLowPowerSampleValue(data, Index, isChipV620)...))
{
    return std::make_tuple(timestamp, static_cast<int32_t>(data.dieId),
                           GetLowPowerSampleValue(data, Index, isChipV620)...);
}

using LowPowerDbRow = decltype(GenerateRow(std::declval<const HalLowPowerData&>(), std::declval<double>(), false,
                                           MakeIndexSequence<LOW_POWER_SAMPLE_COUNT>{}));
using ProcessedData = std::vector<LowPowerDbRow>;

LowPowerDbRow GenerateRow(const HalLowPowerData& data, double timestamp, bool isChipV620)
{
    return GenerateRow(data, timestamp, isChipV620, MakeIndexSequence<LOW_POWER_SAMPLE_COUNT>{});
}

bool GenerateLowPowerData(const std::vector<HalLogData>& source, const DeviceContext& context, ProcessedData& result)
{
    if (!Reserve(result, source.size()))
    {
        ERROR("Reserve for LowPower persistence data failed");
        return false;
    }
    const auto params = context.GetSyscntConversionParams();
    const bool isChipV620 = context.GetChipID() == CHIP_V6_2_0;
    for (const auto& item : source)
    {
        if (item.type != SOC_PROFILE_LOW_POWER)
        {
            continue;
        }
        const auto& lowPower = item.lowPower;
        result.emplace_back(GenerateRow(lowPower, GetTimeFromSyscnt(lowPower.sysCnt, params).Double(), isChipV620));
    }
    return true;
}
}  // namespace

uint32_t LowPowerPersistence::ProcessEntry(const Context& context)
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    const auto& deviceContext = static_cast<const DeviceContext&>(context);
    auto socProfileData = dataInventory.GetPtr<HalSocProfileData>(context.GetDeviceId());
    INFO("start c model lowpower data process");
    if (socProfileData == nullptr)
    {
        ERROR("There is no LowPower data to persist");
        return ANALYSIS_ERROR;
    }
    if (socProfileData->items.empty())
    {
        INFO("LowPower data is empty, no persistence is required");
        return ANALYSIS_OK;
    }

    ProcessedData data;
    if (!GenerateLowPowerData(socProfileData->items, deviceContext, data))
    {
        return ANALYSIS_ERROR;
    }
    if (data.empty())
    {
        INFO("No LowPower data remains after filtering, no persistence is required");
        return ANALYSIS_OK;
    }

    DBInfo lowPowerDB("lowpower.db", "LowPower");
    MAKE_SHARED0_RETURN_VALUE(lowPowerDB.database, LowPowerDB, ANALYSIS_ERROR);
    std::string dbPath = File::PathJoin({deviceContext.GetDeviceFilePath(), SQLITE, lowPowerDB.dbName});
    MAKE_SHARED_RETURN_VALUE(lowPowerDB.dbRunner, DBRunner, ANALYSIS_ERROR, dbPath);
    if (!SaveData(data, lowPowerDB, dbPath))
    {
        ERROR("Save LowPower data failed: %", dbPath);
        return ANALYSIS_ERROR;
    }
    // 落库行为不变；额外把同一份落库行发布到数据中心，供 export 侧 processor 免去写完立即读回的 IO。
    // 读方只取 (timestamp, die_id, data0_soft) 三列，timestamp 按读方 SQL 的整型取值口径换算（REAL 截断）。
    std::vector<LowPowerRow> samples;
    samples.reserve(data.size());
    for (const auto& row : data)
    {
        samples.push_back(LowPowerRow{static_cast<uint64_t>(std::get<0>(row)), std::get<1>(row),
                                      std::get<2 + LOW_POWER_DATA0_SOFT_INDEX>(row)});
    }
    if (!dataInventory.Inject(std::make_shared<std::vector<LowPowerRow>>(std::move(samples)), context.GetDeviceId()))
    {
        ERROR("Inject LowPower data failed, deviceId: %.", static_cast<uint32_t>(context.GetDeviceId()));
    }
    return ANALYSIS_OK;
}

}  // namespace Domain
}  // namespace Analysis
