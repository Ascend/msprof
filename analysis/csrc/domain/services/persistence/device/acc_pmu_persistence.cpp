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

#include "analysis/csrc/domain/services/persistence/device/acc_pmu_persistence.h"

#include <algorithm>
#include <memory>
#include <tuple>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_log.h"
#include "analysis/csrc/domain/entities/hal/include/hal_pmu.h"
#include "analysis/csrc/domain/services/parser/log/include/stars_soc_parser.h"
#include "analysis/csrc/domain/services/parser/log/include/stars_soc_profile_parser.h"
#include "analysis/csrc/domain/services/persistence/device/persistence_utils.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/process/include/process.h"
#include "analysis/csrc/infrastructure/resource/chip_id.h"

namespace Analysis
{
namespace Domain
{
using namespace Utils;
using namespace Analysis::Common;

namespace
{
const int READ = 0;
const int WRITE = 1;
// acc_id, read_bandwidth, write_bandwidth, read_ost, write_ost, timestamp
using ProcessedDataFormat = std::vector<std::tuple<uint32_t, uint64_t, uint64_t, uint64_t, uint64_t, double>>;

ProcessedDataFormat GenerateAccPmuData(const std::vector<HalLogData>& logData, const DeviceContext& context)
{
    auto params = context.GetSyscntConversionParams();
    ProcessedDataFormat processedData;
    for (const auto& data : logData)
    {
        if (data.type != ACC_PMU)
        {
            continue;
        }
        auto hfFloatTime = GetTimeFromSyscnt(data.accPmu.timestamp, params);
        processedData.emplace_back(data.accPmu.accId, data.accPmu.bandwidth[READ], data.accPmu.bandwidth[WRITE],
                                   data.accPmu.ost[READ], data.accPmu.ost[WRITE], hfFloatTime.Double());
    }
    return processedData;
}

// 数据中心交接结构体：列值按读方（acc_pmu_processor 的 OriAccPmuData，五个 uint32_t）取值，
// 与从中间库读回的结果一致（SQLite 存 64 位整数，读方按 uint32_t 截断）。
// AccPmu 表的读方按 timestamp ASC, acc_id ASC 读取，交接数据预先排成同一顺序，
// 保证 export 侧直接消费数据中心数据与读中间库得到的行序一致。
std::vector<AccPmuRow> ToSamples(const ProcessedDataFormat& rows)
{
    std::vector<AccPmuRow> samples;
    samples.reserve(rows.size());
    for (const auto& row : rows)
    {
        samples.push_back({std::get<0>(row), static_cast<uint32_t>(std::get<1>(row)),
                           static_cast<uint32_t>(std::get<2>(row)), static_cast<uint32_t>(std::get<3>(row)),
                           static_cast<uint32_t>(std::get<4>(row)), std::get<5>(row)});
    }
    std::stable_sort(samples.begin(), samples.end(), [](const AccPmuRow& left, const AccPmuRow& right)
                     { return std::tie(left.timestamp, left.accId) < std::tie(right.timestamp, right.accId); });
    return samples;
}
}  // namespace

uint32_t AccPmuPersistence::ProcessEntry(const Context& context)
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    const DeviceContext& deviceContext = static_cast<const DeviceContext&>(context);
    // ACC_PMU 同时注册于 LOG_PARSER 与 SOC_PROFILE_PARSER，分别落 std::vector<HalLogData> 与 HalSocProfileData，
    // 两路数据都需要持久化到 acc_pmu.db 的 AccPmu 表。
    auto taskLog = dataInventory.GetPtr<std::vector<HalLogData>>(context.GetDeviceId());
    auto socProfile = dataInventory.GetPtr<HalSocProfileData>(context.GetDeviceId());
    if (!taskLog && !socProfile)
    {
        ERROR("acc pmu data is null.");
        return ANALYSIS_ERROR;
    }

    ProcessedDataFormat data;
    if (taskLog)
    {
        data = GenerateAccPmuData(*taskLog, deviceContext);
    }
    if (socProfile)
    {
        auto profileData = GenerateAccPmuData(socProfile->items, deviceContext);
        data.insert(data.end(), profileData.begin(), profileData.end());
    }
    if (data.empty())
    {
        INFO("There is no acc pmu data don't need to persistence!");
        return ANALYSIS_OK;
    }

    DBInfo accPmuDB("acc_pmu.db", "AccPmu");
    MAKE_SHARED0_RETURN_VALUE(accPmuDB.database, AccPmuDB, ANALYSIS_ERROR);
    std::string dbPath = Utils::File::PathJoin({deviceContext.GetDeviceFilePath(), SQLITE, accPmuDB.dbName});
    INFO("Start to process %.", dbPath);
    MAKE_SHARED_RETURN_VALUE(accPmuDB.dbRunner, DBRunner, ANALYSIS_ERROR, dbPath);
    auto res = SaveData(data, accPmuDB, dbPath);
    if (res)
    {
        INFO("Process % done!", accPmuDB.tableName);
        // 落库行为不变；额外把计算结果发布到数据中心，供 export 侧 processor 免去中间库 IO。
        if (!dataInventory.Inject(std::make_shared<std::vector<AccPmuRow>>(ToSamples(data)), context.GetDeviceId()))
        {
            ERROR("Inject acc pmu data failed, deviceId: %.", context.GetDeviceId());
        }
        return ANALYSIS_OK;
    }
    ERROR("Save % data failed: %", accPmuDB.tableName, dbPath);
    return ANALYSIS_ERROR;
}
}  // namespace Domain
}  // namespace Analysis
