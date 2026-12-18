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

#include "analysis/csrc/application/timeline/device_tx_assembler.h"

#include "analysis/csrc/application/timeline/connection_id_pool.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/msprof_tx_host_data.h"

namespace Analysis
{
namespace Application
{
using namespace Analysis::Application;
using namespace Analysis::Infra;
using namespace Analysis::Utils;
using namespace Analysis::Common;

void DeviceTxTraceEvent::ProcessArgs(JsonWriter &ostream)
{
    ostream["Physic Stream Id"] << streamId_;
    ostream["Task Id"] << taskId_;
}

DeviceTxAssembler::DeviceTxAssembler()
    : StreamTitlesAssembler(PROCESS_MSPROFTX,
                            {{MSPROF_JSON_FILE, FileCategory::MSPROF}, {MSPROF_TX_FILE, FileCategory::MSPROF_TX}})
{
}

void DeviceTxAssembler::GenerateDeviceTxTrace(const std::vector<MsprofTxDeviceData> &txData,
                                              const std::string &profPath, const LayerInfo &layer,
                                              std::unordered_map<uint16_t, uint32_t> &pidMap)
{
    uint32_t formatPid;
    std::string traceName = NA;
    for (const auto &data : txData)
    {
        auto it = h2dMessage_.find(data.connectionId);
        if (it != h2dMessage_.end())
        {
            traceName = it->second;
        }
        formatPid = GetDevicePid(pidMap, data.deviceId, profPath, layer.sortIndex);
        auto tid = data.streamId;
        // 存储pid，tid组合的最小集
        RecordStreamLane({formatPid, tid}, {data.deviceId, data.streamId});
        std::shared_ptr<DeviceTxTraceEvent> event;
        MAKE_SHARED_RETURN_VOID(
            event, DeviceTxTraceEvent, formatPid, tid, static_cast<double>(data.duration) / Analysis::Common::NS_TO_US,
            DivideByPowersOfTenWithPrecision(data.timestamp), traceName, data.streamId, data.taskId);
        events_.push_back(event);
        GenerateTxConnectionTrace(data, formatPid);
    }
}

void DeviceTxAssembler::GenerateTxConnectionTrace(const MsprofTxDeviceData &data, uint32_t formatPid)
{
    auto connId = ConnectionIdPool::GetConnectionId(data.connectionId, ConnectionCategory::MSPROF_TX);
    auto name = MS_TX;
    name.append("_").append(connId);
    auto tid = data.streamId;
    std::shared_ptr<FlowEvent> end;
    MAKE_SHARED_RETURN_VOID(end, FlowEvent, formatPid, tid, DivideByPowersOfTenWithPrecision(data.timestamp), MS_TX,
                            connId, name, FLOW_END, FLOW_BP);
    events_.push_back(end);
}

uint8_t DeviceTxAssembler::AssembleData(const std::string &profPath)
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    auto deviceTxData = dataInventory.GetPtr<std::vector<MsprofTxDeviceData>>();
    if (deviceTxData == nullptr)
    {
        WARN("Can't get device_tx data from dataInventory");
        return DATA_NOT_EXIST;
    }
    auto txData = dataInventory.GetPtr<std::vector<MsprofTxHostData>>(Analysis::Common::HOST_ID);
    if (txData != nullptr)
    {
        for (const auto &data : *txData)
        {
            if (data.connectionId != DEFAULT_CONNECTION_ID_MSTX)
            {  // tx ex数据才会有connectionId
                h2dMessage_.emplace(data.connectionId, data.message);
            }
        }
    }
    ClearStreamLanes();
    std::unordered_map<uint16_t, uint32_t> devicePid;
    auto deviceLayer = GetLayerInfo(PROCESS_TASK);
    GenerateDeviceTxTrace(*deviceTxData, profPath, deviceLayer, devicePid);
    GenerateHWMetaData(devicePid, deviceLayer, events_);
    if (!WriteStreamTitles())
    {
        return ASSEMBLE_FAILED;
    }
    if (events_.empty())
    {
        ERROR("Can't Generate any device tx process data");
        return ASSEMBLE_FAILED;
    }
    return ASSEMBLE_SUCCESS;
}
}  // namespace Application
}  // namespace Analysis
