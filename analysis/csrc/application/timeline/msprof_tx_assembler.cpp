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

#include "analysis/csrc/application/timeline/msprof_tx_assembler.h"

#include "analysis/csrc/application/timeline/connection_id_pool.h"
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
// Resource timestamps are absolute nanoseconds from the runtime, not host cycle counts.
class ResourceNameEvent : public DurationEvent
{
   public:
    ResourceNameEvent(uint32_t pid, const MstxResourceMark& mark)
        : DurationEvent(pid, mark.tid, 0, DivideByPowersOfTenWithPrecision(mark.timestamp),
                        "MSTX " + mark.type + ": " + mark.name),
          mark_(mark)
    {
    }

   private:
    void ProcessArgs(JsonWriter& ostream) override
    {
        ostream["event_type"] << std::string("resource_name");
        ostream["resource_type"] << mark_.type;
        ostream["resource_id"] << mark_.identifier;
        ostream["domain_hash"] << mark_.domainHash;
        ostream["resource_name"] << mark_.name;
    }

    MstxResourceMark mark_;
};
}  // namespace

std::string GetEventTypeStr(uint16_t eventType)
{
    for (const auto& node : MSTX_EVENT_TYPE_TABLE)
    {
        if (node.second == eventType)
        {
            return node.first;
        }
    }
    return "";
}

void MsprofTxTraceEvent::ProcessArgs(JsonWriter& ostream)
{
    ostream["Category"] << std::to_string(category_);
    ostream["Payload_type"] << payloadType_;
    ostream["Payload_value"] << payloadValue_;
    ostream["Message_type"] << messageType_;
    ostream["event_type"] << eventType_;
}

void MsprofTxExTraceEvent::ProcessArgs(JsonWriter& ostream)
{
    ostream["event_type"] << eventType_;
    ostream["domain"] << domain_;
}

MsprofTxAssembler::MsprofTxAssembler()
    : JsonAssembler(PROCESS_MSPROFTX,
                    {{MSPROF_JSON_FILE, FileCategory::MSPROF}, {MSPROF_TX_FILE, FileCategory::MSPROF_TX}})
{
}

void MsprofTxAssembler::GenerateTxExConnectionTrace(const MsprofTxHostData& data, uint32_t pid)
{
    auto connId = ConnectionIdPool::GetConnectionId(data.connectionId, ConnectionCategory::MSPROF_TX);
    auto name = MS_TX;
    name.append("_").append(connId);
    std::shared_ptr<FlowEvent> start;
    MAKE_SHARED_RETURN_VOID(start, FlowEvent, pid, data.tid, DivideByPowersOfTenWithPrecision(data.timestamp), MS_TX,
                            connId, name, FLOW_START);
    events_.push_back(start);
}

void MsprofTxAssembler::GenerateTxTrace(const std::vector<MsprofTxHostData>& txData, uint32_t pid)
{
    auto& tids = threadIds_[pid];
    for (const auto& data : txData)
    {
        const auto eventTypeStr = GetEventTypeStr(data.eventType);
        tids.insert(data.tid);
        if (data.connectionId == DEFAULT_CONNECTION_ID_MSTX)
        {  // tx数据没有connectionId
            std::shared_ptr<MsprofTxTraceEvent> tx;
            MAKE_SHARED_RETURN_VOID(tx, MsprofTxTraceEvent, pid, data.tid,
                                    static_cast<double>(data.end - data.timestamp) / Analysis::Common::NS_TO_US,
                                    DivideByPowersOfTenWithPrecision(data.timestamp), data.message, data.category,
                                    data.payloadType, data.messageType, data.payloadValue, eventTypeStr);
            events_.push_back(tx);
        }
        else
        {  // tx ex数据有markId字段可以作为connectionId
            std::shared_ptr<MsprofTxExTraceEvent> txEx;
            MAKE_SHARED_RETURN_VOID(txEx, MsprofTxExTraceEvent, pid, data.tid,
                                    static_cast<double>(data.end - data.timestamp) / Analysis::Common::NS_TO_US,
                                    DivideByPowersOfTenWithPrecision(data.timestamp), data.message, eventTypeStr,
                                    data.domain);
            events_.push_back(txEx);
            GenerateTxExConnectionTrace(data, pid);
        }
    }
}

void MsprofTxAssembler::GenerateHMetaDataEvent(const LayerInfo& layer, uint32_t pid, const std::set<uint32_t>& tids,
                                               const MstxResourceNameData* names)
{
    std::shared_ptr<MetaDataNameEvent> processName;
    MAKE_SHARED_RETURN_VOID(processName, MetaDataNameEvent, pid, DEFAULT_TID, META_DATA_PROCESS_NAME, layer.component);
    events_.push_back(processName);
    std::shared_ptr<MetaDataLabelEvent> processLabel;
    MAKE_SHARED_RETURN_VOID(processLabel, MetaDataLabelEvent, pid, DEFAULT_TID, META_DATA_PROCESS_LABEL,
                            GetLayerInfoLabelWithDeviceId(layer.label, pid));
    events_.push_back(processLabel);
    std::shared_ptr<MetaDataIndexEvent> proIndex;
    MAKE_SHARED_RETURN_VOID(proIndex, MetaDataIndexEvent, pid, DEFAULT_TID, META_DATA_PROCESS_INDEX, layer.sortIndex);
    events_.push_back(proIndex);
    for (const auto tid : tids)
    {
        const auto* name = names ? names->FindThreadName(pid >> HIGH_BIT_OFFSET, tid) : nullptr;
        const auto label = name ? *name : "Thread " + std::to_string(tid);
        std::shared_ptr<MetaDataNameEvent> threadName;
        MAKE_SHARED_RETURN_VOID(threadName, MetaDataNameEvent, pid, tid, META_DATA_THREAD_NAME, label);
        events_.push_back(threadName);
        std::shared_ptr<MetaDataIndexEvent> threadIndex;
        MAKE_SHARED_RETURN_VOID(threadIndex, MetaDataIndexEvent, pid, tid, META_DATA_THREAD_INDEX, tid);
        events_.push_back(threadIndex);
    }
}

uint8_t MsprofTxAssembler::AssembleData(const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    auto txData = dataInventory.GetPtr<std::vector<MsprofTxHostData>>(Analysis::Common::HOST_ID);
    const auto names = dataInventory.GetPtr<MstxResourceNameData>();
    const bool hasTx = txData && !txData->empty();
    const bool hasMarks = names && !names->Marks().empty();
    if (!hasTx && !hasMarks)
    {
        return DATA_NOT_EXIST;
    }
    auto hostLayer = GetLayerInfo(PROCESS_MSPROFTX);
    hostLayer.component = Context::GetInstance().GetPidNameFromInfoJson(HOST_ID, profPath);
    threadIds_.clear();
    if (hasTx)
    {
        const auto pid = Context::GetInstance().GetPidFromInfoJson(HOST_ID, profPath);
        GenerateTxTrace(*txData, GetFormatPid(pid, hostLayer.sortIndex));
    }
    if (hasMarks)
    {
        for (const auto& mark : names->Marks())
        {
            const auto pid = GetFormatPid(mark.pid, hostLayer.sortIndex);
            threadIds_[pid].insert(mark.tid);
            std::shared_ptr<ResourceNameEvent> event;
            MAKE_SHARED_RETURN_VALUE(event, ResourceNameEvent, ASSEMBLE_FAILED, pid, mark);
            events_.push_back(event);
        }
    }
    for (const auto& process : threadIds_)
    {
        GenerateHMetaDataEvent(hostLayer, process.first, process.second, names.get());
    }
    if (events_.empty())
    {
        ERROR("Can't Generate any msprof tx process data");
        return ASSEMBLE_FAILED;
    }
    return ASSEMBLE_SUCCESS;
}
}  // namespace Application
}  // namespace Analysis
