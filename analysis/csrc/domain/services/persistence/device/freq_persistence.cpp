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

#include "analysis/csrc/domain/services/persistence/device/freq_persistence.h"

#include <memory>
#include <tuple>
#include <utility>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_freq.h"
#include "analysis/csrc/domain/services/persistence/device/persistence_utils.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/process/include/process.h"
#include "analysis/csrc/infrastructure/resource/chip_id.h"

namespace Analysis
{
namespace Domain
{
using namespace Utils;
using ProcessedDataFormat = std::vector<std::tuple<uint64_t, uint32_t>>;
ProcessedDataFormat GenerateFreqData(const std::vector<HalFreqLpmData>& freqData)
{
    ProcessedDataFormat processedData;
    for (auto& data : freqData)
    {
        processedData.emplace_back(data.sysCnt, data.freq);
    }
    return processedData;
}

using namespace Utils;
using namespace Analysis::Common;

uint32_t FreqPersistence::ProcessEntry(const Context& context)
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    const DeviceContext& deviceContext = static_cast<const DeviceContext&>(context);
    auto freqData = dataInventory.GetPtr<std::vector<HalFreqLpmData>>(context.GetDeviceId());
    if (freqData == nullptr)
    {
        ERROR("There is no freq data, don't need to persistence");
        return ANALYSIS_ERROR;
    }
    auto data = GenerateFreqData(*freqData);
    if (data.empty())
    {
        INFO("The freq is default data no need to persistence!");
        return ANALYSIS_OK;
    }
    DBInfo freqDB("freq.db", "FreqParse");
    MAKE_SHARED0_RETURN_VALUE(freqDB.database, FreqDB, ANALYSIS_ERROR);
    std::string dbPath = Utils::File::PathJoin({deviceContext.GetDeviceFilePath(), SQLITE, freqDB.dbName});
    INFO("Start to process %.", dbPath);
    MAKE_SHARED_RETURN_VALUE(freqDB.dbRunner, DBRunner, ANALYSIS_ERROR, dbPath);
    auto res = SaveData(data, freqDB, dbPath);
    if (!res)
    {
        ERROR("Save % data failed: %", freqDB.tableName, dbPath);
        return ANALYSIS_ERROR;
    }
    // 落库行不变；把同一份 FreqParse 行发布到数据中心，供 export 侧 processor 免去写完立即读回的 IO。
    std::vector<FreqRow> samples;
    samples.reserve(data.size());
    for (const auto& row : data)
    {
        samples.push_back(FreqRow{std::get<0>(row), static_cast<double>(std::get<1>(row))});
    }
    if (!dataInventory.Inject(std::make_shared<std::vector<FreqRow>>(std::move(samples)), context.GetDeviceId()))
    {
        ERROR("Inject FreqParse data failed, deviceId: %.", static_cast<uint32_t>(context.GetDeviceId()));
    }
    INFO("Process % done!", freqDB.tableName);
    return ANALYSIS_OK;
}
}  // namespace Domain
}  // namespace Analysis
