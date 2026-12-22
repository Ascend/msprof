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

#include "analysis/csrc/domain/data_process/system/dvpp_processor.h"

#include <algorithm>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_dvpp_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/dvpp_data.h"
#include "analysis/csrc/domain/services/persistence/device/persistence_utils.h"
#include "analysis/csrc/infrastructure/utils/common_constant.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Utils;
namespace
{
using SampleRow = std::tuple<std::string, std::string, double, std::string, std::string, double, double, std::string,
                             double, double, std::string, double, double>;

struct DvppAccumulator
{
    double minAllTime = 0.0;
    double maxAllTime = 0.0;
    double minAllFrame = 0.0;
    double maxAllFrame = 0.0;
};

using ReportRow = std::tuple<std::string, std::string, std::string, std::string, double, double, std::string>;

// 读库回退得到的样本要回填交接层：下游 DvppAssembler / SaveDvppData 只认 GetAll<HalDvppData>()。
// ensure-once：该设备已有数据（DvppParser 已注入）时不覆盖，也视为成功。
bool PublishInventorySamples(uint16_t deviceId, const std::vector<HalDvppData> &samples)
{
    if (samples.empty())
    {
        return true;
    }
    DataInventory &inventory = DataInventory::GetInstance();
    auto data = std::make_shared<std::vector<HalDvppData>>(samples);
    if (inventory.Inject(std::move(data), deviceId))
    {
        return true;
    }
    if (inventory.GetPtr<std::vector<HalDvppData>>(deviceId) != nullptr)
    {
        return true;
    }
    return false;
}

bool PersistReportData(const std::string &devicePath, const std::vector<DvppReportData> &report)
{
    if (report.empty())
    {
        return true;
    }
    std::vector<ReportRow> rows;
    rows.reserve(report.size());
    for (const auto &item : report)
    {
        rows.emplace_back(std::make_tuple(item.dvppId, std::to_string(item.deviceId), item.engineType, item.engineId,
                                          item.allTime, item.allFrame, item.allUtilization));
    }
    DBInfo dbInfo("peripheral.db", "DvppReportData");
    auto dbPath = File::PathJoin({devicePath, Analysis::Common::SQLITE, dbInfo.dbName});
    MAKE_SHARED0_RETURN_VALUE(dbInfo.database, Infra::DvppDB, false);
    MAKE_SHARED_RETURN_VALUE(dbInfo.dbRunner, Infra::DBRunner, false, dbPath);
    return SaveData(rows, dbInfo, dbPath);
}

std::vector<HalDvppData> LoadDeviceSamples(const std::string &devicePath)
{
    std::vector<HalDvppData> samples;
    Analysis::Infra::DBInfo dbInfo("peripheral.db", "DvppOriginalData");
    auto dbPath = File::PathJoin({devicePath, Analysis::Common::SQLITE, dbInfo.dbName});
    if (!dbInfo.ConstructDBRunner(dbPath) || dbInfo.dbRunner == nullptr)
    {
        return samples;
    }
    if (!dbInfo.dbRunner->CheckTableExists(dbInfo.tableName))
    {
        return samples;
    }
    const std::string sql =
        "SELECT device_id, dvppid, timestamp, enginetype, engineid, alltime, allframe, allutilization, proctime, " +
        std::string("procframe, procutilization, lasttime, lastframe FROM DvppOriginalData;");
    std::vector<SampleRow> rows;
    if (!dbInfo.dbRunner->QueryData(sql, rows))
    {
        return samples;
    }
    samples.reserve(rows.size());
    for (const auto &row : rows)
    {
        HalDvppData data;
        // The stored device_id is text, every other column maps onto a member directly.
        std::string rowDeviceId;
        std::tie(rowDeviceId, data.dvppId, data.timestamp, data.engineType, data.engineId, data.allTime, data.allFrame,
                 data.allUtilization, data.procTime, data.procFrame, data.procUtilization, data.lastTime,
                 data.lastFrame) = row;
        uint16_t deviceId = 0;
        (void)StrToU16(deviceId, rowDeviceId);
        data.deviceId = deviceId;
        samples.emplace_back(std::move(data));
    }
    return samples;
}

std::vector<DvppReportData> BuildReportData(const std::vector<HalDvppData> &samples, uint16_t deviceId)
{
    std::vector<DvppReportData> rows;
    std::vector<DvppAccumulator> accumulators;
    std::map<std::tuple<std::string, std::string, std::string>, size_t> positions;
    for (const auto &item : samples)
    {
        const auto key = std::make_tuple(item.dvppId, item.engineType, item.engineId);
        const auto position = positions.find(key);
        if (position == positions.end())
        {
            DvppReportData row;
            row.dvppId = item.dvppId;
            row.deviceId = deviceId;
            row.engineType = item.engineType;
            row.engineId = item.engineId;
            row.allUtilization = Trim(Rstrip(item.allUtilization, "%"));
            rows.emplace_back(std::move(row));
            DvppAccumulator accumulator;
            accumulator.minAllTime = item.allTime;
            accumulator.maxAllTime = item.allTime;
            accumulator.minAllFrame = item.allFrame;
            accumulator.maxAllFrame = item.allFrame;
            accumulators.emplace_back(accumulator);
            positions.emplace(key, rows.size() - 1);
            continue;
        }
        auto &accumulator = accumulators[position->second];
        accumulator.minAllTime = std::min(accumulator.minAllTime, item.allTime);
        accumulator.maxAllTime = std::max(accumulator.maxAllTime, item.allTime);
        accumulator.minAllFrame = std::min(accumulator.minAllFrame, item.allFrame);
        accumulator.maxAllFrame = std::max(accumulator.maxAllFrame, item.allFrame);
        rows[position->second].allUtilization = Trim(Rstrip(item.allUtilization, "%"));
    }
    for (size_t index = 0; index < rows.size(); ++index)
    {
        rows[index].allTime = accumulators[index].maxAllTime - accumulators[index].minAllTime;
        rows[index].allFrame = accumulators[index].maxAllFrame - accumulators[index].minAllFrame;
    }
    return rows;
}
}  // namespace

DvppProcessor::DvppProcessor(const std::string &profPaths) : DataProcessor(profPaths) {}

bool DvppProcessor::Process()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    INFO("DvppProcessor Process, dir is %", profPath_);
    auto deviceList = File::GetFilesWithPrefix(profPath_, Analysis::Common::DEVICE_PREFIX);
    std::sort(deviceList.begin(), deviceList.end());
    // 数据中心路径：一次 GetAll，循环内按 deviceId 取该设备样本。
    const DvppInventory allSamples = dataInventory.GetAll<std::vector<HalDvppData>>();
    std::vector<DvppReportData> report;
    for (const auto &devicePath : deviceList)
    {
        const auto deviceId = GetDeviceIdByDevicePath(devicePath);
        if (deviceId == Analysis::Common::INVALID_DEVICE_ID)
        {
            continue;
        }
        const auto *deviceSamples = FindInventorySamples(deviceId, allSamples);
        std::vector<HalDvppData> dbSamples;
        if (deviceSamples == nullptr)
        {
            dbSamples = LoadFromDb(devicePath);
            deviceSamples = &dbSamples;
            if (!PublishInventorySamples(deviceId, dbSamples))
            {
                WARN("Publish DVPP inventory samples failed, device path is %.", devicePath);
            }
        }
        if (deviceSamples->empty())
        {
            continue;
        }
        auto deviceReport = BuildReportData(*deviceSamples, deviceId);
        if (!PersistReportData(devicePath, deviceReport))
        {
            WARN("Persist DVPP report data failed, device path is %.", devicePath);
        }
        report.insert(report.end(), deviceReport.begin(), deviceReport.end());
    }
    if (report.empty())
    {
        INFO("No DVPP data, device count is %.", deviceList.size());
        return true;
    }
    return SaveToDataInventory<DvppReportData>(std::move(report), PROCESSOR_NAME_DVPP);
}

const std::vector<HalDvppData> *DvppProcessor::FindInventorySamples(uint16_t deviceId, const DvppInventory &all) const
{
    if (all == nullptr)
    {
        return nullptr;
    }
    const auto it = all->find(deviceId);
    if (it == all->end() || it->second == nullptr)
    {
        return nullptr;
    }
    return it->second.get();
}

// sqlite 路径（过渡期保留，后续清理时整组删除）。
std::vector<HalDvppData> DvppProcessor::LoadFromDb(const std::string &devicePath) const
{
    return LoadDeviceSamples(devicePath);
}
}  // namespace Domain
}  // namespace Analysis
