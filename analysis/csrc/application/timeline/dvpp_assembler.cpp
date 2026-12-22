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

#include "analysis/csrc/application/timeline/dvpp_assembler.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_dvpp_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/dvpp_data.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/utils/common_constant.h"
#include "analysis/csrc/infrastructure/utils/time_utils.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Application
{
using namespace Analysis::Domain;
using namespace Analysis::Infra;
using namespace Analysis::Utils;
namespace
{
}  // namespace

DvppAssembler::DvppAssembler() : JsonAssembler(PROCESS_DVPP, {{MSPROF_JSON_FILE, FileCategory::MSPROF}}) {}

uint32_t DvppAssembler::GetDvppPid(uint32_t sortIndex, uint16_t deviceId, const std::string &processName)
{
    const auto layerInfo = GetLayerInfo(PROCESS_DVPP);
    // GetFormatPid packs deviceId into 5 bits, clamp it so an out-of-range id cannot corrupt the lane index.
    const auto packedDeviceId = static_cast<uint16_t>(deviceId < (1U << 5) ? deviceId : 0);
    const auto pid = GetFormatPid(++pidCounter_, sortIndex, packedDeviceId);
    std::shared_ptr<MetaDataNameEvent> processNameEvent;
    MAKE_SHARED_RETURN_VALUE(processNameEvent, MetaDataNameEvent, pid, pid, 0, META_DATA_PROCESS_NAME, processName);
    events_.push_back(processNameEvent);
    std::shared_ptr<MetaDataIndexEvent> processSortEvent;
    MAKE_SHARED_RETURN_VALUE(processSortEvent, MetaDataIndexEvent, pid, pid, 0, META_DATA_PROCESS_INDEX,
                             GetDisplaySortIndex(layerInfo));
    events_.push_back(processSortEvent);
    return pid;
}

uint8_t DvppAssembler::AssembleData(const std::string &profPath)
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    const auto allDvpp = dataInventory.GetAll<std::vector<HalDvppData>>();
    auto deviceList = File::GetFilesWithPrefix(profPath, Analysis::Common::DEVICE_PREFIX);
    const auto deviceId =
        deviceList.empty() ? Analysis::Common::DEFAULT_DEVICE_ID : GetDeviceIdByDevicePath(deviceList.front());
    uint64_t hostMonotonic = 0;
    uint64_t deviceMonotonic = 0;
    ProfTimeRecord timeRecord;
    auto &context = Environment::Context::GetInstance();
    const auto clockDeviceId = static_cast<uint16_t>(deviceId);
    const bool clockValid = context.GetProfTimeRecordInfo(timeRecord, profPath, clockDeviceId) &&
                            context.GetClockMonotonicRaw(hostMonotonic, true, clockDeviceId, profPath) &&
                            context.GetClockMonotonicRaw(deviceMonotonic, false, clockDeviceId, profPath);
    if (!clockValid)
    {
        WARN("DVPP clock info is invalid, time is not aligned with other lanes, device id is %.", clockDeviceId);
    }
    if (allDvpp == nullptr || allDvpp->empty())
    {
        return DATA_NOT_EXIST;
    }
    for (const auto &deviceSamples : *allDvpp)
    {
        if (deviceSamples.second == nullptr)
        {
            continue;
        }
        for (const auto &item : *deviceSamples.second)
        {
            const std::string engineName = GetDvppEngineTypeName(item.engineType);
            const std::string processName = Join("/", "DVPP", item.dvppId, engineName);
            auto pidItem = pidMap_.find(processName);
            if (pidItem == pidMap_.end())
            {
                pidMap_[processName] = GetDvppPid(sortIndex_++, static_cast<uint16_t>(deviceId), processName);
                pidItem = pidMap_.find(processName);
            }
            const auto pid = pidItem->second;
            const std::string seriesBase = "Engine_" + item.engineId;
            HPFloat deviceTime = GetTimeBySamplingTimestamp(item.timestamp * Analysis::Common::NANO_SECOND,
                                                            hostMonotonic, deviceMonotonic);
            const auto timestampNs = clockValid ? GetLocalTime(deviceTime, timeRecord).Uint64()
                                                : static_cast<uint64_t>(item.timestamp * Analysis::Common::NANO_SECOND);
            const auto timestampText = DivideByPowersOfTenWithPrecision(timestampNs);
            std::shared_ptr<CounterEvent> frameEvent;
            MAKE_SHARED_RETURN_VALUE(frameEvent, CounterEvent, DATA_NOT_EXIST, pid, DEFAULT_TID, timestampText,
                                     Join("/", seriesBase, "frame"));
            frameEvent->SetSeriesDValue("proc_time", item.procTime);
            frameEvent->SetSeriesDValue("last_time", item.lastTime);
            frameEvent->SetSeriesDValue("proc_frame", item.procFrame);
            frameEvent->SetSeriesDValue("last_frame", item.lastFrame);
            events_.push_back(frameEvent);
            std::shared_ptr<CounterEvent> utilizationEvent;
            MAKE_SHARED_RETURN_VALUE(utilizationEvent, CounterEvent, DATA_NOT_EXIST, pid, DEFAULT_TID, timestampText,
                                     Join("/", seriesBase, "utilization"));
            double procRatio = 0.0;
            double allRatio = 0.0;
            const int procResult = StrToPercentRatio(procRatio, item.procUtilization);
            const int allResult = StrToPercentRatio(allRatio, item.allUtilization);
            if (procResult != ANALYSIS_OK || allResult != ANALYSIS_OK)
            {
                WARN("Invalid DVPP utilization proc %, all %, engine id is %.", item.procUtilization,
                     item.allUtilization, item.engineId);
            }
            utilizationEvent->SetSeriesDValue("proc_utilization", procRatio);
            utilizationEvent->SetSeriesDValue("all_utilization", allRatio);
            events_.push_back(utilizationEvent);
        }
    }
    return ASSEMBLE_SUCCESS;
}
}  // namespace Application
}  // namespace Analysis
