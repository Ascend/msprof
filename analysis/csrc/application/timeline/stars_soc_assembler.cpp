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

#include "analysis/csrc/application/timeline/stars_soc_assembler.h"

#include "analysis/csrc/domain/entities/viewer_data/system/include/soc_bandwidth_data.h"
#include "analysis/csrc/domain/services/environment/context.h"

namespace Analysis
{
namespace Application
{
using namespace Analysis::Domain::Environment;
using namespace Analysis::Application;
using namespace Analysis::Infra;
using namespace Analysis::Utils;
using namespace Analysis::Common;
namespace
{
const std::string L2_BUFFER_BW_LEVEL = "L2 Buffer Bw Level";
const std::string MATA_BW_LEVEL = "Mata Bw Level";
}  // namespace

StarsSocAssembler::StarsSocAssembler() : JsonAssembler(PROCESS_STARS_SOC, {{MSPROF_JSON_FILE, FileCategory::MSPROF}}) {}

void GenerateStarsSocTrace(const std::vector<SocBandwidthData> &socBandwidthData,
                           const std::unordered_map<uint16_t, uint32_t> &pidMap, JsonEventSink &res)
{
    std::shared_ptr<CounterEvent> event;
    std::string time;
    uint32_t pid;
    for (const auto &data : socBandwidthData)
    {
        time = DivideByPowersOfTenWithPrecision(data.timestamp);
        pid = pidMap.at(data.deviceId);
        MAKE_SHARED_RETURN_VOID(event, CounterEvent, pid, DEFAULT_TID, time, L2_BUFFER_BW_LEVEL);
        event->SetSeriesIValue(L2_BUFFER_BW_LEVEL, data.l2BufferBwLevel);
        res.push_back(event);
        MAKE_SHARED_RETURN_VOID(event, CounterEvent, pid, DEFAULT_TID, time, MATA_BW_LEVEL);
        event->SetSeriesIValue(MATA_BW_LEVEL, data.mataBwLevel);
        res.push_back(event);
    }
}

uint8_t StarsSocAssembler::AssembleData(const std::string &profPath)
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    auto socBandwidthData = dataInventory.GetPtr<std::vector<SocBandwidthData>>();
    if (socBandwidthData == nullptr)
    {
        WARN("Can't get socBandwidthData from dataInventory");
        return DATA_NOT_EXIST;
    }
    std::unordered_map<uint16_t, uint32_t> pidMap;
    auto layerInfo = GetLayerInfo(PROCESS_STARS_SOC);
    auto deviceList = File::GetFilesWithPrefix(profPath, DEVICE_PREFIX);
    for (const auto &devicePath : deviceList)
    {
        auto deviceId = GetDeviceIdByDevicePath(devicePath);
        auto pid = Context::GetInstance().GetPidFromInfoJson(deviceId, profPath);
        uint32_t formatPid = JsonAssembler::GetFormatPid(pid, layerInfo.sortIndex, deviceId);
        pidMap[deviceId] = formatPid;
    }
    GenerateHWMetaData(pidMap, layerInfo, events_);
    GenerateStarsSocTrace(*socBandwidthData, pidMap, events_);
    if (events_.empty())
    {
        ERROR("Can't Generate any Stars Soc process data");
        return ASSEMBLE_FAILED;
    }
    return ASSEMBLE_SUCCESS;
}
}  // namespace Application
}  // namespace Analysis
