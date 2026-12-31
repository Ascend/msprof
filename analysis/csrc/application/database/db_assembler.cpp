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

#include "analysis/csrc/application/database/db_assembler.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "analysis/csrc/application/credential/id_pool.h"
#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/application/include/finish_done_writer.h"
#include "analysis/csrc/application/include/report_map.h"
#include "analysis/csrc/domain/data_process/data_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_dvpp_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/api_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/ascend_task_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/ccu_mission_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/communication_info_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/dpu_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/mc2_comm_info_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/memcpy_info_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/msprof_tx_host_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/task_info_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/unified_pmu_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/acc_pmu_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/ddr_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/dvpp_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/ftrace_generic_event_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/hbm_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/hccs_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/host_platform_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/host_usage_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/llc_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/low_power_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/netdev_stats_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/npu_mem_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/npu_module_mem_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/npu_op_mem_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/overlap_analysis_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/pcie_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/pmu_counter_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/qos_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/sio_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/soc_bandwidth_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/sys_io_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/ub_data.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/dump_tools/json_tool/include/json_writer.h"
#include "analysis/csrc/infrastructure/process/include/topo_callback_process.h"

namespace Analysis
{
namespace Application
{
using namespace Analysis::Domain;
using namespace Analysis::Utils;
using namespace Analysis::Domain::Environment;
using IdPool = Analysis::Application::Credential::IdPool;
using namespace Analysis::Common;
using namespace Analysis::Infra;

namespace
{
const std::vector<std::string> TASK_INDEX_COL_NAMES = {"startNs", "globalTaskId"};
const std::vector<std::string> COMM_TASK_INDEX_COLS = {"globalTaskId"};
using CommScheduleDataFormat = std::vector<std::tuple<uint64_t, uint64_t, uint64_t, uint64_t>>;
using ComputeTaskInfoFormat =
    std::vector<std::tuple<uint64_t, uint64_t, uint32_t, uint32_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
                           uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t>>;
// 大算子数据
// opName, start, end, connectionId, group_name, opId, relay, retry, data_type, alg_type, count, op_type, deviceId,
// rank_size
using CommunicationOpDataFormat =
    std::vector<std::tuple<uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, int64_t, int32_t, int32_t, uint64_t,
                           uint64_t, uint64_t, uint64_t, uint16_t, int64_t>>;
// 小算子数据
// timestampNs, name, globalTaskId, taskType, planeId, groupName, notifyId, rdmaType, srcRank, dstRank, transportType,
// size, dataType, linkType, opId, isMaster, bandwidth
using CommunicationTaskDataFormat =
    std::vector<std::tuple<uint64_t, uint64_t, uint64_t, uint64_t, uint32_t, uint64_t, uint64_t, uint64_t, int64_t,
                           int64_t, uint64_t, uint64_t, uint64_t, uint64_t, int64_t, uint16_t, double>>;

enum class DevType
{
    NPU,
    CPU,
    DPU,
};

struct ComputeTaskInfoData
{
    uint64_t opName;
    uint64_t globalTaskId;
    uint64_t taskType;
    uint64_t opType;
    uint64_t inputFormats;
    uint64_t inputDataTypes;
    uint64_t inputShapes;
    uint64_t outputFormats;
    uint64_t outputDataTypes;
    uint64_t outputShapes;
    uint64_t hashId;  // 对应attrInfo
    uint64_t opState;
    uint64_t hf32Eligible;  // opFlag
    uint64_t gridDim;
    uint64_t blockDim;
};

std::string ReplaceQuotes(const std::string& input)
{
    std::string res = input;
    std::string::size_type pos = 0;
    while ((pos = res.find(CSV_OPERATOR, pos)) != std::string::npos)
    {
        res.replace(pos, CSV_OPERATOR.length(), SINGLE_OPERATOR);
        pos += SINGLE_OPERATOR.length();
    }
    return res;
}

void ProcessShapeInfo(ComputeTaskInfoData& taskInfoData, const TaskInfoData& item)
{
    std::string inputFormats = ReplaceQuotes(item.inputFormats);
    std::string inputDataTypes = ReplaceQuotes(item.inputDataTypes);
    std::string inputShapes = ReplaceQuotes(item.inputShapes);
    std::string outputFormats = ReplaceQuotes(item.outputFormats);
    std::string outputDataTypes = ReplaceQuotes(item.outputDataTypes);
    std::string outputShapes = ReplaceQuotes(item.outputShapes);

    taskInfoData.inputFormats = IdPool::GetInstance().GetUint64Id(inputFormats);
    taskInfoData.inputDataTypes = IdPool::GetInstance().GetUint64Id(inputDataTypes);
    taskInfoData.inputShapes = IdPool::GetInstance().GetUint64Id(inputShapes);
    taskInfoData.outputFormats = IdPool::GetInstance().GetUint64Id(outputFormats);
    taskInfoData.outputDataTypes = IdPool::GetInstance().GetUint64Id(outputDataTypes);
    taskInfoData.outputShapes = IdPool::GetInstance().GetUint64Id(outputShapes);
}

bool CreateTableIndex(const std::string& tableName, const std::string& indexName, const DBInfo& msprofDB,
                      const std::vector<std::string>& colNames)
{
    INFO("Processor CreateTableIndex, table is % , indexName is %.", tableName, indexName);
    if (msprofDB.dbRunner == nullptr)
    {
        ERROR("Report db runner is nullptr.");
        return false;
    }
    if (!DeliverableConsumer::Instance().CreateIndex(msprofDB.dbRunner->GetPath(), tableName, indexName, colNames))
    {
        ERROR("Create table index failed, table is % , indexName is %.", tableName, indexName);
        return false;
    }
    return true;
}

bool SaveApiData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    uint32_t pid = Environment::Context::GetInstance().GetPidFromInfoJson(HOST_ID, profPath);
    auto apiData = dataInventory.GetPtr<std::vector<ApiData>>(Analysis::Common::HOST_ID);
    if (apiData == nullptr)
    {
        WARN("Api data not exist.");
        return true;
    }
    std::vector<std::tuple<uint64_t, uint64_t, uint16_t, uint64_t, uint64_t, uint64_t>> res;
    if (!Reserve(res, apiData->size()))
    {
        ERROR("Reserved for api data failed.");
        return false;
    }
    for (const auto& item : *apiData)
    {
        uint64_t name = IdPool::GetInstance().GetUint64Id(item.apiName);
        uint64_t globalTid = Utils::Contact(pid, item.threadId);
        res.emplace_back(item.timestamp, item.end, item.level, globalTid, item.connectionId, name);
    }
    return SaveData(res, TABLE_NAME_CANN_API, msprofDB);
}

bool SaveMemcpyInfoData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    auto memcpyInfoData = dataInventory.GetPtr<std::vector<MemcpyInfoData>>();
    if (memcpyInfoData == nullptr)
    {
        WARN("MemcpyInfo data not exist.");
        return true;
    }
    std::vector<std::tuple<uint64_t, uint64_t, uint16_t>> res;
    if (!Reserve(res, memcpyInfoData->size()))
    {
        ERROR("Reserved for memcpyInfo data failed.");
        return false;
    }
    for (const auto& item : *memcpyInfoData)
    {
        uint64_t globalTaskId = IdPool::GetInstance().GetId(
            std::make_tuple(item.taskId.deviceId, item.taskId.streamId, item.taskId.taskId, item.taskId.contextId,
                            item.taskId.batchId, static_cast<uint32_t>(DevType::NPU)));
        res.emplace_back(globalTaskId, item.dataSize, item.memcpyOperation);
    }
    return SaveData(res, TABLE_NAME_MEMCPY_INFO, msprofDB);
}

template <typename T>
size_t ConvertOpData(CommunicationOpDataFormat& processedOpData, const std::vector<T>& opData)
{
    size_t skipped = 0;
    for (const T& item : opData)
    {
        // connectionId < 0（-1）为无效值：这类记录会共用同一 opId（COMMUNICATION_OP 主键），
        // 写入时触发主键冲突导致整批插入失败，因此落库前跳过。
        if (item.connectionId < 0)
        {
            ++skipped;
            continue;
        }
        uint64_t groupName = IdPool::GetInstance().GetUint64Id(item.groupName);
        uint64_t opName = IdPool::GetInstance().GetUint64Id(item.opName);
        uint64_t algType = IdPool::GetInstance().GetUint64Id(item.algType);
        uint64_t opType = IdPool::GetInstance().GetUint64Id(item.opType);
        uint64_t dataType =
            DataProcessor::GetEnumTypeValue(item.dataType, NAME_STR(HCCL_DATA_TYPE_TABLE), HCCL_DATA_TYPE_TABLE);
        uint32_t assocId =
            IdPool::GetInstance().GetUint32Id(std::to_string(item.connectionId) + "_" + std::to_string(item.iterId));
        processedOpData.emplace_back(opName, item.timestamp, item.end, item.connectionId, groupName, assocId,
                                     item.relay, item.retry, dataType, algType, item.count, opType, item.deviceId,
                                     item.rankSize);
    }
    return skipped;
}

bool SaveCommOpData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    auto opData = dataInventory.GetPtr<std::vector<CommunicationOpData>>();
    if (opData == nullptr)
    {
        WARN("Communication op data not exist.");
        return true;
    }
    CommunicationOpDataFormat processedOpData;
    if (!Reserve(processedOpData, opData->size()))
    {
        ERROR("Reserved for communication op data failed.");
        return false;
    }
    const size_t skipped = ConvertOpData<CommunicationOpData>(processedOpData, *opData);
    if (skipped > 0)
    {
        ERROR("Skip % communication op record(s) with invalid connectionId when saving %.", skipped,
              TABLE_NAME_COMMUNICATION_OP);
    }
    return SaveData(processedOpData, TABLE_NAME_COMMUNICATION_OP, msprofDB);
}

template <typename T>
void ConvertTaskData(CommunicationTaskDataFormat& processedTaskData, const std::vector<T>& taskData)
{
    uint64_t notifyId;
    for (const T& item : taskData)
    {
        uint64_t groupName = IdPool::GetInstance().GetUint64Id(item.groupName);
        uint64_t opName = IdPool::GetInstance().GetUint64Id(item.hcclName);
        uint64_t taskType = IdPool::GetInstance().GetUint64Id(item.taskType);
        uint64_t globalTaskId =
            IdPool::GetInstance().GetId(std::make_tuple(item.deviceId, item.streamId, item.taskId, item.contextId,
                                                        item.batchId, static_cast<uint32_t>(DevType::NPU)));
        if (!IsNumber(item.notifyId) || StrToU64(notifyId, item.notifyId) != ANALYSIS_OK)
        {
            notifyId = UINT64_MAX;  // UINT64_MAX在db的INTEGER字段中为 -1
        }
        uint64_t rdmaType =
            DataProcessor::GetEnumTypeValue(item.rdmaType, NAME_STR(HCCL_RDMA_TYPE_TABLE), HCCL_RDMA_TYPE_TABLE);
        uint64_t transportType = DataProcessor::GetEnumTypeValue(
            item.transportType, NAME_STR(HCCL_TRANSPORT_TYPE_TABLE), HCCL_TRANSPORT_TYPE_TABLE);
        uint64_t dataType =
            DataProcessor::GetEnumTypeValue(item.dataType, NAME_STR(HCCL_DATA_TYPE_TABLE), HCCL_DATA_TYPE_TABLE);
        uint64_t linkType =
            DataProcessor::GetEnumTypeValue(item.linkType, NAME_STR(HCCL_LINK_TYPE_TABLE), HCCL_LINK_TYPE_TABLE);
        uint32_t assocId =
            IdPool::GetInstance().GetUint32Id(std::to_string(item.opId) + "_" + std::to_string(item.iterId));
        processedTaskData.emplace_back(item.timestamp, opName, globalTaskId, taskType, item.planeId, groupName,
                                       notifyId, rdmaType, item.srcRank, item.dstRank, transportType, item.size,
                                       dataType, linkType, assocId, item.isMaster,
                                       item.bandwidth * Common::COMM_BYTES_PER_GB);  // GB/s -> B/s，通信类按1000
    }
}

bool SaveCommTaskData(DBInfo& msprofDB, const std::string& profPath)
{
    // level0 只有大算子数据，无消费方读取小算子明细，不生成 COMMUNICATION_TASK_INFO 表。
    if (Environment::Context::GetInstance().IsLevel0(profPath))
    {
        return true;
    }
    DataInventory& dataInventory = DataInventory::GetInstance();
    auto taskData = dataInventory.GetPtr<std::vector<CommunicationTaskData>>();
    if (taskData == nullptr)
    {
        WARN("Communication task data not exist.");
        return true;
    }
    CommunicationTaskDataFormat processedTaskData;
    if (!Reserve(processedTaskData, taskData->size()))
    {
        ERROR("Reserved for communication task failed.");
        return false;
    }
    ConvertTaskData<CommunicationTaskData>(processedTaskData, *taskData);
    return SaveData(processedTaskData, TABLE_NAME_COMMUNICATION_TASK_INFO, msprofDB) &&
           CreateTableIndex(TABLE_NAME_COMMUNICATION_TASK_INFO, COMM_INDEX_NAME, msprofDB, COMM_TASK_INDEX_COLS);
}

bool SaveCommunicationData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    bool saveFlag = SaveCommOpData(msprofDB, profPath);
    saveFlag = SaveCommTaskData(msprofDB, profPath) && saveFlag;
    return saveFlag;
}

bool SaveAccPmuData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    // accId, readBwLevel, writeBwLevel, readOstLevel, writeOstLevel, timestampNs, deviceId
    using AccPmuDataFormat =
        std::vector<std::tuple<uint16_t, uint32_t, uint32_t, uint32_t, uint32_t, uint64_t, uint16_t>>;
    auto accPmuData = dataInventory.GetPtr<std::vector<AccPmuData>>();
    if (accPmuData == nullptr)
    {
        WARN("Acc pmu data not exist.");
        return true;
    }
    AccPmuDataFormat res;
    if (!Reserve(res, accPmuData->size()))
    {
        ERROR("Reserved for acc pmu data failed.");
        return false;
    }
    for (const auto& item : *accPmuData)
    {
        res.emplace_back(item.accId, item.readBwLevel, item.writeBwLevel, item.readOstLevel, item.writeOstLevel,
                         item.timestamp, item.deviceId);
    }
    return SaveData(res, TABLE_NAME_ACC_PMU, msprofDB);
}

bool SaveAicoreFreqData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    // deviceId, timestampNs, freq
    using AicoreFreqDataFormat = std::vector<std::tuple<uint16_t, uint64_t, double, int32_t>>;
    auto aicoreFreqData = dataInventory.GetPtr<std::vector<LowPowerData>>();
    if (aicoreFreqData == nullptr)
    {
        WARN("Aicore freq data not exist.");
        return true;
    }
    AicoreFreqDataFormat res;
    if (!Reserve(res, aicoreFreqData->size()))
    {
        ERROR("Reserved for aicore freq data failed.");
        return false;
    }
    const static std::set<int32_t> dDieId{-1, 0, 1};
    for (const auto& item : *aicoreFreqData)
    {
        if (dDieId.find(item.dieId) != dDieId.end())
        {
            res.emplace_back(item.deviceId, item.timestamp, item.freq, item.dieId);
        }
    }
    return SaveData(res, TABLE_NAME_AICORE_FREQ, msprofDB);
}

bool SaveDDRData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    // deviceId, timestamp, read, write
    using DDRDataFormat = std::vector<std::tuple<uint16_t, uint64_t, uint64_t, uint64_t>>;
    auto ddrData = dataInventory.GetPtr<std::vector<DDRData>>();
    if (ddrData == nullptr)
    {
        WARN("DDR data not exist.");
        return true;
    }
    DDRDataFormat res;
    if (!Reserve(res, ddrData->size()))
    {
        ERROR("Reserved for DDR data failed.");
        return false;
    }
    for (const auto& item : *ddrData)
    {
        res.emplace_back(item.deviceId, item.timestamp, static_cast<uint64_t>(item.fluxRead),
                         static_cast<uint64_t>(item.fluxWrite));
    }
    return SaveData(res, TABLE_NAME_DDR, msprofDB);
}

bool SaveSingleEnumData(const std::string& tableName, DBInfo& msprofDB)
{
    // 枚举值, 枚举名
    using EnumDataFormat = std::vector<std::tuple<uint16_t, std::string>>;
    auto table = ENUM_TABLE.find(tableName);
    // Process内保证不出现表外的表名,省去end判定
    EnumDataFormat enumData;
    if (!Utils::Reserve(enumData, table->second.size()))
    {
        ERROR("Reserve for % data failed.", tableName);
        return false;
    }
    for (const auto& record : table->second)
    {
        enumData.emplace_back(record.second, record.first);
    }
    return SaveData(enumData, tableName, msprofDB);
}

bool SaveEnumData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    INFO("EnumProcessor Process.");
    bool flag = true;
    for (const auto& tableInfo : ENUM_TABLE)
    {
        flag = SaveSingleEnumData(tableInfo.first, msprofDB) && flag;
    }
    return flag;
}

bool SaveHbmData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    // deviceId, timestamp, bandwidth, hbmId, type
    using HbmDataFormat = std::vector<std::tuple<uint16_t, uint64_t, uint64_t, uint8_t, uint64_t>>;
    auto hbmData = dataInventory.GetPtr<std::vector<HbmData>>();
    if (hbmData == nullptr)
    {
        WARN("HBM data not exist.");
        return true;
    }
    HbmDataFormat res;
    if (!Reserve(res, hbmData->size()))
    {
        ERROR("Reserved for HBM data failed.");
        return false;
    }
    for (const auto& item : *hbmData)
    {
        uint64_t type = IdPool::GetInstance().GetUint64Id(item.eventType);
        uint64_t bandwidth = static_cast<uint64_t>(item.bandWidth * BYTE_SIZE * BYTE_SIZE);  // bandwidth MB/s -> B/s
        res.emplace_back(item.deviceId, item.timestamp, bandwidth, item.hbmId, type);
    }
    return SaveData(res, TABLE_NAME_HBM, msprofDB);
}

bool SaveHccsData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    // deviceId, timestampNs, txThroughput, rxThroughput
    using HccsDataFormat = std::vector<std::tuple<uint16_t, uint64_t, uint64_t, uint64_t>>;
    auto hccsData = dataInventory.GetPtr<std::vector<HccsData>>();
    if (hccsData == nullptr)
    {
        WARN("HCCS data not exist.");
        return true;
    }
    HccsDataFormat res;
    if (!Reserve(res, hccsData->size()))
    {
        ERROR("Reserved for HCCS data failed.");
        return false;
    }
    for (const auto& item : *hccsData)
    {
        uint64_t txThroughput =
            static_cast<uint64_t>(item.txThroughput * Common::COMM_BYTES_PER_MB);  // 通信类 MB/s -> B/s
        uint64_t rxThroughput =
            static_cast<uint64_t>(item.rxThroughput * Common::COMM_BYTES_PER_MB);  // 通信类 MB/s -> B/s
        res.emplace_back(item.deviceId, item.timestamp, txThroughput, rxThroughput);
    }
    return SaveData(res, TABLE_NAME_HCCS, msprofDB);
}

bool SaveNetDevStatsData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    // deviceId, timestampNs, macTxPfcPkt, macRxPfcPkt, macTxByte, macTxBandwidth,
    // macRxByte, macRxBandwidth, macTxBadByte, macRxBadByte, roceTxPkt, roceRxPkt, roceTxErrPkt, roceRxErrPkt,
    // roceTxCnpPkt, roceRxCnpPkt, roceNewPktRty, nicTxByte, nicTxBandwidth, nicRxByte, nicRxBandwidth
    using NetDevStatsEventDataFormat =
        std::vector<std::tuple<uint16_t, uint64_t, uint64_t, uint64_t, uint64_t, double, uint64_t, double, uint64_t,
                               uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
                               double, uint64_t, double>>;
    auto netDevStatsEventData = dataInventory.GetPtr<std::vector<NetDevStatsEventData>>();
    if (netDevStatsEventData == nullptr)
    {
        WARN("NetDevStats data not exist.");
        return true;
    }
    NetDevStatsEventDataFormat res;
    if (!Reserve(res, netDevStatsEventData->size()))
    {
        ERROR("Reserved for NetDevStats data failed.");
        return false;
    }
    for (const auto& item : *netDevStatsEventData)
    {
        res.emplace_back(item.deviceId, item.timestamp, item.macTxPfcPkt, item.macRxPfcPkt, item.macTxByte,
                         item.macTxBandwidth, item.macRxByte, item.macRxBandwidth, item.macTxBadByte, item.macRxBadByte,
                         item.roceTxPkt, item.roceRxPkt, item.roceTxErrPkt, item.roceRxErrPkt, item.roceTxCnpPkt,
                         item.roceRxCnpPkt, item.roceNewPktRty, item.nicTxByte, item.nicTxBandwidth, item.nicRxByte,
                         item.nicRxBandwidth);
    }
    return SaveData(res, TABLE_NAME_NETDEV_STATS, msprofDB);
}

bool SaveHostInfoData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    if (profPath.empty())
    {
        ERROR("Prof path is empty.");
        return false;
    }
    // hostuid, hostname
    using HostInfoDataFormat = std::vector<std::tuple<std::string, std::string>>;
    HostInfoDataFormat hostInfoData;
    std::string hostUid = Environment::Context::GetInstance().GetHostUid(HOST_ID, profPath);
    std::string hostName = Environment::Context::GetInstance().GetHostName(HOST_ID, profPath);
    hostInfoData.emplace_back(hostUid, hostName);
    return SaveData(hostInfoData, TABLE_NAME_HOST_INFO, msprofDB);
}

bool SaveLlcData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    // deviceId, llcID, timestamp, hitRate, throughput, mode
    using LlcDataFormat = std::vector<std::tuple<uint16_t, uint32_t, uint64_t, double, uint64_t, uint64_t>>;
    auto llcData = dataInventory.GetPtr<std::vector<LLcData>>();
    if (llcData == nullptr)
    {
        WARN("LLC data not exist.");
        return true;
    }
    LlcDataFormat res;
    if (!Reserve(res, llcData->size()))
    {
        ERROR("Reserved for LLC data failed.");
        return false;
    }
    for (const auto& item : *llcData)
    {
        uint64_t throughput = static_cast<uint64_t>(item.throughput * BYTE_SIZE * BYTE_SIZE);
        uint64_t mode = IdPool::GetInstance().GetUint64Id(item.mode);
        res.emplace_back(item.deviceId, item.llcID, item.timestamp, item.hitRate, throughput, mode);
    }
    return SaveData(res, TABLE_NAME_LLC, msprofDB);
}

bool SaveMetaData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    using DataFormat = std::vector<std::tuple<std::string, std::string>>;
    DataFormat metaData;
    if (!Utils::Reserve(metaData, META_DATA.size()))
    {
        ERROR("Reserve for meta data failed.");
        return false;
    }
    for (const auto& record : META_DATA)
    {
        metaData.emplace_back(record.first, record.second);
    }
    return SaveData(metaData, TABLE_NAME_META_DATA, msprofDB);
}

bool SaveMsprofTxData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    // startNs, endNs, eventType, rangeId, category, message, globalTid, endGlobalTid, domainId, connectionId
    using MsprofTxDataFormat = std::vector<
        std::tuple<uint64_t, uint64_t, uint16_t, uint32_t, uint32_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t>>;
    auto msprofTxData = dataInventory.GetPtr<std::vector<MsprofTxHostData>>(Analysis::Common::HOST_ID);
    if (msprofTxData == nullptr)
    {
        WARN("MsprofTx data not exist.");
        return true;
    }
    MsprofTxDataFormat res;
    if (!Reserve(res, msprofTxData->size()))
    {
        ERROR("Reserved for MsprofTx data failed.");
        return false;
    }
    uint32_t pid = Environment::Context::GetInstance().GetPidFromInfoJson(HOST_ID, profPath);
    for (const auto& item : *msprofTxData)
    {
        uint64_t message = IdPool::GetInstance().GetUint64Id(item.message);
        uint64_t domain = IdPool::GetInstance().GetUint64Id(item.domain);
        uint64_t globalTid = Utils::Contact(pid, item.tid);
        res.emplace_back(item.timestamp, item.end, item.eventType, UINT32_MAX, item.category, message, globalTid,
                         globalTid, domain, item.connectionId);
    }
    return SaveData(res, TABLE_NAME_MSTX, msprofDB);
}

void UpdateNpuData(const std::string& profPath, const std::string& deviceDir,
                   std::vector<std::tuple<int16_t, std::string>>& npuInfoData,
                   std::vector<std::tuple<int16_t, int16_t>>& rankDeviceMapData)
{
    uint16_t deviceId = Utils::GetDeviceIdByDevicePath(deviceDir);
    uint16_t chip = Environment::Context::GetInstance().GetPlatformVersion(deviceId, profPath);
    INFO("Chip type key: % in %", chip, deviceDir);
    auto it = CHIP_TABLE.find(chip);
    std::string chipName = (it == CHIP_TABLE.end()) ? UNKNOWN : it->second;
    npuInfoData.emplace_back(static_cast<int16_t>(deviceId), chipName);
    rankDeviceMapData.emplace_back(-1, static_cast<int16_t>(deviceId));
}

bool SaveNpuData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    if (profPath.empty())
    {
        ERROR("Prof path is empty.");
        return false;
    }

    auto deviceDirs = Utils::File::GetFilesWithPrefix(profPath, DEVICE_PREFIX);
    // device_id, npu_name
    using NpuInfoDataFormat = std::vector<std::tuple<int16_t, std::string>>;
    NpuInfoDataFormat npuInfoData;
    // rank_id, device_id
    using RankDeviceMapDataFormat = std::vector<std::tuple<int16_t, int16_t>>;
    RankDeviceMapDataFormat rankDeviceMapData;

    for (const auto& deviceDir : deviceDirs)
    {
        UpdateNpuData(profPath, deviceDir, npuInfoData, rankDeviceMapData);
    }
    if (deviceDirs.empty())
    {
        WARN("No device info in %, will save default data.", profPath);
        npuInfoData.emplace_back(-1, UNKNOWN);
        rankDeviceMapData.emplace_back(-1, -1);
    }
    return SaveData(npuInfoData, TABLE_NAME_NPU_INFO, msprofDB) &&
           SaveData(rankDeviceMapData, TABLE_NAME_RANK_DEVICE_MAP, msprofDB);
}

bool SaveNpuMemData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    // type, ddr, hbm, timestamp, deviceId
    using NpuMemDataFormat = std::vector<std::tuple<uint64_t, uint64_t, uint64_t, uint64_t, uint16_t>>;
    auto npuMemData = dataInventory.GetPtr<std::vector<NpuMemData>>();
    if (npuMemData == nullptr)
    {
        WARN("NpuMem data not exist.");
        return true;
    }
    NpuMemDataFormat res;
    if (!Reserve(res, npuMemData->size()))
    {
        ERROR("Reserved for NpuMem data failed.");
        return false;
    }
    const std::string app = "app";
    const uint64_t appIndex = 0;
    const std::string device = "device";
    const uint64_t deviceIndex = 1;
    uint64_t stringAppId = IdPool::GetInstance().GetUint64Id(app);
    uint64_t stringDeviceId = IdPool::GetInstance().GetUint64Id(device);
    for (const auto& item : *npuMemData)
    {
        uint64_t type = UINT64_MAX;
        if (StrToU64(type, item.event) == ANALYSIS_ERROR)
        {
            ERROR("Converting string(event: %) to integer failed, deviceId is: %.", item.event, item.deviceId);
        }
        if (type == appIndex)
        {
            type = stringAppId;
        }
        else if (type == deviceIndex)
        {
            type = stringDeviceId;
        }
        res.emplace_back(type, item.ddr, item.hbm, item.timestamp, item.deviceId);
    }
    return SaveData(res, TABLE_NAME_NPU_MEM, msprofDB);
}

bool SaveNpuOpMemData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    // operatorName, addr, type, size, timestamp, globalTid, totalAllocate, totalReserve,  component, deviceId
    using NpuOpMemDataFormat = std::vector<
        std::tuple<uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint16_t>>;
    auto npuOpMemData = dataInventory.GetPtr<std::vector<NpuOpMemData>>();
    if (npuOpMemData == nullptr)
    {
        WARN("NpuOpMem data not exist.");
        return true;
    }
    NpuOpMemDataFormat res;
    if (!Reserve(res, npuOpMemData->size()))
    {
        ERROR("Reserved for NpuOpMem data failed.");
        return false;
    }
    uint64_t stringGeId = IdPool::GetInstance().GetUint64Id("GE");
    uint32_t pid = Environment::Context::GetInstance().GetPidFromInfoJson(HOST_ID, profPath);
    uint64_t operatorNameId;
    uint64_t globalTid;
    for (const auto& item : *npuOpMemData)
    {
        operatorNameId = IdPool::GetInstance().GetUint64Id(item.operatorName);
        globalTid = Utils::Contact(pid, item.threadId);
        res.emplace_back(operatorNameId, item.addr, item.type, item.size, item.timestamp, globalTid,
                         item.totalAllocateMemory, item.totalReserveMemory, stringGeId, item.deviceId);
    }
    return SaveData(res, TABLE_NAME_NPU_OP_MEM, msprofDB);
}

bool SaveNpuModuleMemData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    // module_id, timestamp, totalReserved, deviceId
    using NpuModuleMemDataFormat = std::vector<std::tuple<uint32_t, uint64_t, uint64_t, uint16_t>>;
    auto npuModuleMemData = dataInventory.GetPtr<std::vector<NpuModuleMemData>>();
    if (npuModuleMemData == nullptr)
    {
        WARN("NpuModuleMem data not exist.");
        return true;
    }
    NpuModuleMemDataFormat res;
    if (!Reserve(res, npuModuleMemData->size()))
    {
        ERROR("Reserved for NpuModuleMem data failed.");
        return false;
    }
    for (const auto& item : *npuModuleMemData)
    {
        res.emplace_back(item.moduleId, item.timestamp, item.totalReserved, item.deviceId);
    }
    return SaveData(res, TABLE_NAME_NPU_MODULE_MEM, msprofDB);
}

bool SavePCIeData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    // deviceId, timestampNs, txPostMin, txPostMax, txPostAvg, txNonpostMin, txNonpostMax, txNonpostAvg,
    // txCplMin, txCplMax, txCplAvg, txNonpostLatencyMin, txNonpostLatencyMax, txNonpostLatencyAvg,
    // rxPostMin, rxPostMax, rxPostAvg, rxNonpostMin, rxNonpostMax, rxNonpostAvg, rxCplMin, rxCplMax, rxCplAvg
    using PCIeDataFormat =
        std::vector<std::tuple<uint16_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
                               uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
                               uint64_t, uint64_t, uint64_t, uint64_t, uint64_t>>;
    auto pcieMemData = dataInventory.GetPtr<std::vector<PCIeData>>();
    if (pcieMemData == nullptr)
    {
        WARN("PCIe data not exist.");
        return true;
    }
    PCIeDataFormat res;
    if (!Reserve(res, pcieMemData->size()))
    {
        ERROR("Reserved for PCIe data failed.");
        return false;
    }
    for (const auto& item : *pcieMemData)
    {
        res.emplace_back(item.deviceId, item.timestamp, item.txPost.min, item.txPost.max, item.txPost.avg,
                         item.txNonpost.min, item.txNonpost.max, item.txNonpost.avg, item.txCpl.min, item.txCpl.max,
                         item.txCpl.avg, item.txNonpostLatency.min, item.txNonpostLatency.max,
                         item.txNonpostLatency.avg, item.rxPost.min, item.rxPost.max, item.rxPost.avg,
                         item.rxNonpost.min, item.rxNonpost.max, item.rxNonpost.avg, item.rxCpl.min, item.rxCpl.max,
                         item.rxCpl.avg);
    }
    return SaveData(res, TABLE_NAME_PCIE, msprofDB);
}

bool SaveDvppData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    // device_id, timestamp, dvppid, enginetype, engineid, proctime, lasttime, procframe, lastframe,
    // procutilization, allutilization
    using DvppDataFormat = std::vector<
        std::tuple<uint16_t, double, uint16_t, uint16_t, uint16_t, double, double, double, double, double, double>>;
    (void)profPath;
    const auto dvppAll = dataInventory.GetAll<std::vector<HalDvppData>>();
    if (dvppAll == nullptr)
    {
        WARN("DVPP data not exist.");
        return true;
    }
    size_t total = 0;
    for (const auto& entry : *dvppAll)
    {
        total += entry.second == nullptr ? 0 : entry.second->size();
    }
    DvppDataFormat res;
    if (!Reserve(res, total))
    {
        ERROR("Reserve for DVPP data failed.");
        return false;
    }
    for (const auto& entry : *dvppAll)
    {
        if (entry.second == nullptr)
        {
            continue;
        }
        for (const auto& item : *entry.second)
        {
            uint16_t dvppId = 0;
            uint16_t engineType = 0;
            uint16_t engineId = 0;
            (void)Utils::StrToU16(dvppId, item.dvppId);
            (void)Utils::StrToU16(engineType, item.engineType);
            (void)Utils::StrToU16(engineId, item.engineId);
            double procUtilization = 0.0;
            double allUtilization = 0.0;
            (void)StrToPercentRatio(procUtilization, item.procUtilization);
            (void)StrToPercentRatio(allUtilization, item.allUtilization);
            res.emplace_back(static_cast<uint16_t>(item.deviceId), item.timestamp, dvppId, engineType, engineId,
                             item.procTime, item.lastTime, item.procFrame, item.lastFrame, procUtilization,
                             allUtilization);
        }
    }
    return SaveData(res, TABLE_NAME_DVPP, msprofDB);
}
bool SaveSessionTimeInfoData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    // startTime, endTime
    using TimeDataFormat = std::vector<std::tuple<uint64_t, uint64_t>>;
    Utils::ProfTimeRecord tempRecord;
    if (!Environment::Context::GetInstance().GetProfTimeRecordInfo(tempRecord, profPath))
    {
        ERROR("GetProfTimeRecordInfo failed, profPath is %.", profPath);
        return false;
    }
    TimeDataFormat timeInfoData = {std::make_tuple(tempRecord.startTimeNs, tempRecord.endTimeNs)};
    return SaveData(timeInfoData, TABLE_NAME_SESSION_TIME_INFO, msprofDB);
}

bool SaveSocData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    // l2_buffer_bw_level, mata_bw_level, timestamp, deviceId
    using SocDataFormat = std::vector<std::tuple<uint32_t, uint32_t, uint64_t, uint16_t>>;
    auto socMemData = dataInventory.GetPtr<std::vector<SocBandwidthData>>();
    if (socMemData == nullptr)
    {
        WARN("Soc data not exist.");
        return true;
    }
    SocDataFormat res;
    if (!Reserve(res, socMemData->size()))
    {
        ERROR("Reserved for Soc data failed.");
        return false;
    }
    for (const auto& item : *socMemData)
    {
        res.emplace_back(item.l2BufferBwLevel, item.mataBwLevel, item.timestamp, item.deviceId);
    }
    return SaveData(res, TABLE_NAME_SOC, msprofDB);
}

bool SaveComputeTaskInfo(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    auto computeTaskInfo = dataInventory.GetPtr<std::vector<TaskInfoData>>();
    auto kfcStream = dataInventory.GetPtr<std::vector<MC2CommInfoData>>();
    if (computeTaskInfo == nullptr)
    {
        WARN("ComputeTaskInfo data not exist.");
        return true;
    }
    ComputeTaskInfoFormat res;
    CommScheduleDataFormat scheduleData;
    if (!Reserve(res, std::min(computeTaskInfo->size(), DB_INSERT_BATCH)))
    {
        ERROR("Reserved for ComputeTaskInfo data failed.");
        return false;
    }
    ComputeTaskInfoData taskInfoData{};
    for (const auto& item : *computeTaskInfo)
    {
        taskInfoData.opName = IdPool::GetInstance().GetUint64Id(item.opName);
        taskInfoData.globalTaskId =
            IdPool::GetInstance().GetId(std::make_tuple(item.deviceId, item.streamId, item.taskId, item.contextId,
                                                        item.batchId, static_cast<uint32_t>(DevType::NPU)));
        taskInfoData.taskType = IdPool::GetInstance().GetUint64Id(item.taskType);
        taskInfoData.opType = IdPool::GetInstance().GetUint64Id(item.opType);
        if ((kfcStream && std::find_if(kfcStream->begin(), kfcStream->end(), [item](const MC2CommInfoData& mc)
                                       { return mc.aiCpuKfcStreamId == item.streamId; }) != kfcStream->end()) ||
            Utils::EndsWith(item.opName, AICPU_KERNEL))
        {
            scheduleData.emplace_back(taskInfoData.opName, taskInfoData.globalTaskId, taskInfoData.taskType,
                                      taskInfoData.opType);
            if (scheduleData.size() >= DB_INSERT_BATCH)
            {
                if (!SaveData(scheduleData, TABLE_NAME_COMMUNICATION_SCHEDULE_TASK_INFO, msprofDB))
                {
                    return false;
                }
                scheduleData.clear();
            }
            continue;
        }
        ProcessShapeInfo(taskInfoData, item);
        taskInfoData.hashId = IdPool::GetInstance().GetUint64Id(item.hashId);
        taskInfoData.opState = IdPool::GetInstance().GetUint64Id(item.opState);
        taskInfoData.hf32Eligible = IdPool::GetInstance().GetUint64Id(item.opFlag);
        taskInfoData.gridDim = IdPool::GetInstance().GetUint64Id(item.gridDim);
        taskInfoData.blockDim = IdPool::GetInstance().GetUint64Id(item.blockDim);
        res.emplace_back(taskInfoData.opName, taskInfoData.globalTaskId, item.blockNum, item.mixBlockNum,
                         taskInfoData.taskType, taskInfoData.opType, taskInfoData.inputFormats,
                         taskInfoData.inputDataTypes, taskInfoData.inputShapes, taskInfoData.outputFormats,
                         taskInfoData.outputDataTypes, taskInfoData.outputShapes, taskInfoData.hashId,
                         taskInfoData.opState, taskInfoData.hf32Eligible, taskInfoData.gridDim, taskInfoData.blockDim);
        if (res.size() >= DB_INSERT_BATCH)
        {
            if (!SaveData(res, TABLE_NAME_COMPUTE_TASK_INFO, msprofDB))
            {
                return false;
            }
            res.clear();
        }
    }
    bool flag = true;
    if (!res.empty())
    {
        flag = SaveData(res, TABLE_NAME_COMPUTE_TASK_INFO, msprofDB);
    }
    if (!scheduleData.empty())
    {
        flag = SaveData(scheduleData, TABLE_NAME_COMMUNICATION_SCHEDULE_TASK_INFO, msprofDB) && flag;
    }
    return flag;
}

bool SaveAscendTaskData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    // start, end, deviceId, connectionId, globalTaskId, globalPid, taskType, contextId, streamId, taskId,
    // modelId
    using ascendTaskDataFormat = std::vector<std::tuple<uint64_t, uint64_t, uint32_t, int64_t, uint64_t, uint32_t,
                                                        uint32_t, uint32_t, uint32_t, uint32_t, uint32_t>>;
    auto ascendTaskData = dataInventory.GetPtr<std::vector<AscendTaskData>>();
    auto deviceTxData = dataInventory.GetPtr<std::vector<MsprofTxDeviceData>>();
    if (ascendTaskData == nullptr && deviceTxData == nullptr)
    {
        WARN("AscendTaskData data and device tx data not exist.");
        return true;
    }
    ascendTaskDataFormat res;
    const size_t dataSize =
        (ascendTaskData != nullptr ? ascendTaskData->size() : 0) + (deviceTxData != nullptr ? deviceTxData->size() : 0);
    if (!Reserve(res, std::min(dataSize, DB_INSERT_BATCH)))
    {
        ERROR("Reserved for AscendTaskData data failed.");
        return false;
    }
    uint64_t globalTaskId;
    uint32_t globalPid = Environment::Context::GetInstance().GetPidFromInfoJson(HOST_ID, profPath);
    uint64_t taskType;
    bool inserted = false;
    auto flush = [&res, &msprofDB, &inserted]() -> bool
    {
        if (res.empty())
        {
            return true;
        }
        if (!SaveData(res, TABLE_NAME_TASK, msprofDB))
        {
            return false;
        }
        res.clear();
        inserted = true;
        return true;
    };
    if (ascendTaskData != nullptr)
    {
        for (const auto& item : *ascendTaskData)
        {
            globalTaskId =
                IdPool::GetInstance().GetId(std::make_tuple(item.deviceId, item.streamId, item.taskId, item.contextId,
                                                            item.batchId, static_cast<uint32_t>(DevType::NPU)));
            taskType = IdPool::GetInstance().GetUint64Id(item.taskType);
            res.emplace_back(item.timestamp, item.end, item.deviceId, item.connectionId, globalTaskId, globalPid,
                             taskType, item.contextId, item.streamId, item.taskId, item.modelId);
            if (res.size() >= DB_INSERT_BATCH && !flush())
            {
                return false;
            }
        }
    }
    if (deviceTxData != nullptr)
    {
        for (const auto& txData : *deviceTxData)
        {
            globalTaskId = IdPool ::GetInstance().GetId(std::make_tuple(txData.deviceId, txData.streamId, txData.taskId,
                                                                        UINT32_MAX, txData.connectionId,
                                                                        static_cast<uint32_t>(DevType::NPU)));
            taskType = IdPool::GetInstance().GetUint64Id(txData.taskType);
            res.emplace_back(txData.timestamp, txData.timestamp + static_cast<uint64_t>(txData.duration),
                             txData.deviceId, txData.connectionId, globalTaskId, globalPid, taskType, UINT32_MAX,
                             txData.streamId, txData.taskId, txData.modelId);
            if (res.size() >= DB_INSERT_BATCH && !flush())
            {
                return false;
            }
        }
    }
    if (!flush())
    {
        return false;
    }
    if (!inserted)
    {
        // No rows at all: the table was never created, so there is nothing to index and nothing to
        // report. An empty table is not an export failure.
        WARN("No ascend task data, skip table % and its index.", TABLE_NAME_TASK);
        return true;
    }
    return CreateTableIndex(TABLE_NAME_TASK, TASK_INDEX_NAME, msprofDB, TASK_INDEX_COL_NAMES);
}

bool SaveStringIdsData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    using OriDataFormat = std::unordered_map<std::string, uint64_t>;
    using ProcessedDataFormat = std::vector<std::tuple<uint64_t, std::string>>;
    auto& idPool = IdPool::GetInstance();
    OriDataFormat oriData = idPool.GetAllUint64Ids();
    if (oriData.empty())
    {
        WARN("No StringIds data.");
        return true;
    }
    ProcessedDataFormat res;
    if (!Utils::Reserve(res, oriData.size()))
    {
        ERROR("Reserve for stringIds data failed.");
        return false;
    }
    for (const auto& pair : oriData)
    {
        res.emplace_back(pair.second, pair.first);
    }
    return SaveData(res, TABLE_NAME_STRING_IDS, msprofDB);
}

template <typename T>
bool SaveSysIOData(DBInfo& msprofDB, const std::string& tableName)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    // deviceId, timestamp, bandwidth, rxPacketRate, rxByteRate, rxPackets, rxBytes, rxErrors, rxDropped
    // txPacketRate, txByteRate, txPackets, txBytes, txErrors, txDropped, funcId
    using SysIODataFormat =
        std::vector<std::tuple<uint16_t, uint64_t, uint64_t, double, double, uint64_t, uint64_t, uint64_t, uint64_t,
                               double, double, uint64_t, uint64_t, uint64_t, uint64_t, uint16_t>>;
    auto sysIOMemData = dataInventory.GetPtr<std::vector<T>>();
    if (sysIOMemData == nullptr)
    {
        WARN("SysIO % data not exist.", tableName);
        return true;
    }
    SysIODataFormat res;
    // sysIOMemData不为nullptr时，一定有一个元素
    auto sysIOOriginalData = sysIOMemData->back().sysIOOriginalData;
    if (sysIOOriginalData.empty())
    {
        WARN("SysIO % data not exist.", tableName);
        return true;
    }
    if (!Reserve(res, sysIOOriginalData.size()))
    {
        ERROR("Reserved for SysIO % data failed.", tableName);
        return false;
    }
    for (const auto& item : sysIOOriginalData)
    {
        res.emplace_back(item.deviceId, item.timestamp,
                         item.bandwidth,  // 已在 SysIOProcessor 中转为 B/s，此处原样落盘
                         item.rxPacketRate, item.rxByteRate, item.rxPackets, item.rxBytes, item.rxErrors,
                         item.rxDropped, item.txPacketRate, item.txByteRate, item.txPackets, item.txBytes,
                         item.txErrors, item.txDropped, item.funcId);
    }
    return SaveData(res, tableName, msprofDB);
}

bool SaveNicData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    return SaveSysIOData<NicOriginalData>(msprofDB, TABLE_NAME_NIC);
}

bool SaveRoCEData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    return SaveSysIOData<RoceOriginalData>(msprofDB, TABLE_NAME_ROCE);
}

bool SaveTaskPmuData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    // UnifiedTaskPMU deviceId, streamId, taskId, subtaskId, batchId, header, value, timestamp
    // ProcessedTaskFormat timestampNs, globalTaskId, header(uint64id), value
    using PTFormat = std::vector<std::tuple<uint64_t, uint64_t, uint64_t, double>>;
    PTFormat res;
    auto unifiedTaskPmuData = dataInventory.GetPtr<std::vector<UnifiedTaskPmu>>();
    if (unifiedTaskPmuData == nullptr)
    {
        WARN("unifiedTaskPmuData data not exist.");
        return true;
    }

    if (!Reserve(res, unifiedTaskPmuData->size()))
    {
        ERROR("Reserved for unifiedTaskPmuData data failed.");
        return false;
    }
    for (const auto& item : *unifiedTaskPmuData)
    {
        uint64_t globalTaskId = IdPool::GetInstance().GetId(
            std::make_tuple(static_cast<uint16_t>(item.deviceId), item.streamId, item.taskId, item.subtaskId,
                            item.batchId, static_cast<uint32_t>(DevType::NPU)));
        res.emplace_back(item.timestamp, globalTaskId, IdPool::GetInstance().GetUint64Id(item.header), item.value);
    }
    return SaveData(res, TABLE_NAME_TASK_PMU_INFO, msprofDB);
}

bool SaveSamplePmuTimelineData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    // deviceId, timestamp, totalCycle, usage, freq, coreId, coreType
    using PSTFormat = std::vector<std::tuple<uint16_t, uint64_t, uint64_t, double, double, uint16_t, uint64_t>>;
    PSTFormat res;
    auto unifiedSamplePmuTimelineData = dataInventory.GetPtr<std::vector<UnifiedSampleTimelinePmu>>();
    if (unifiedSamplePmuTimelineData == nullptr)
    {
        WARN("UnifiedSampleTimelinePmu data not exist.");
        return true;
    }

    if (!Reserve(res, unifiedSamplePmuTimelineData->size()))
    {
        ERROR("Reserved for UnifiedSampleTimelinePmu data failed.");
        return false;
    }

    for (const auto& item : *unifiedSamplePmuTimelineData)
    {
        res.emplace_back(item.deviceId, item.timestamp, item.totalCycle, item.usage, item.freq, item.coreId,
                         item.coreType);
    }
    return SaveData(res, TABLE_NAME_SAMPLE_PMU_TIMELINE, msprofDB);
}

bool SaveSamplePmuSummaryData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    // Processed Sample Summary Format
    // deviceId, metric, value, coreId, coreType
    using PSSFormat = std::vector<std::tuple<uint16_t, uint64_t, double, uint16_t, uint64_t>>;
    PSSFormat res;
    auto unifiedSamplePmuSummaryData = dataInventory.GetPtr<std::vector<UnifiedSampleSummaryPmu>>();
    if (unifiedSamplePmuSummaryData == nullptr)
    {
        WARN("UnifiedSampleSummaryPmu data not exist.");
        return true;
    }

    if (!Reserve(res, unifiedSamplePmuSummaryData->size()))
    {
        ERROR("Reserved for UnifiedSampleSummaryPmu data failed.");
        return false;
    }
    // deviceId, metric, value, coreId, coreType
    for (const auto& item : *unifiedSamplePmuSummaryData)
    {
        res.emplace_back(item.deviceId, IdPool::GetInstance().GetUint64Id(item.metric), item.value, item.coreId,
                         item.coreType);
    }
    return SaveData(res, TABLE_NAME_SAMPLE_PMU_SUMMARY, msprofDB);
}

bool SaveCpuUsageData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    auto cpuData = dataInventory.GetPtr<std::vector<CpuUsageData>>(Analysis::Common::HOST_ID);
    if (cpuData == nullptr)
    {
        WARN("Cpu usage data not exist.");
        return true;
    }
    std::vector<std::tuple<uint64_t, uint64_t, double>> res;
    if (!Reserve(res, cpuData->size()))
    {
        ERROR("Reserved for cpu usage data failed.");
        return false;
    }
    const std::string avgStr = "Avg";
    std::unordered_map<std::string, uint64_t> cpuIds;
    std::set<std::string> invalidIds{avgStr};

    for (const auto& item : *cpuData)
    {
        if (invalidIds.find(item.cpuNo) != invalidIds.end() || cpuIds.find(item.cpuNo) != cpuIds.end())
        {
            continue;
        }
        uint64_t cpuId;
        if (StrToU64(cpuId, item.cpuNo) == ANALYSIS_OK)
        {
            cpuIds[item.cpuNo] = cpuId;
        }
        else
        {
            invalidIds.insert(item.cpuNo);
        }
    }
    for (const auto& item : *cpuData)
    {
        if (invalidIds.find(item.cpuNo) != invalidIds.end())
        {
            continue;
        }
        res.emplace_back(item.timestamp, cpuIds[item.cpuNo], item.usage);
    }
    return SaveData(res, TABLE_NAME_CPU_USAGE, msprofDB);
}

bool SaveHostCpuFreqData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    (void)profPath;
    auto cpuFreqData = dataInventory.GetPtr<std::vector<CpuFreqData>>(Analysis::Common::HOST_ID);
    if (cpuFreqData == nullptr)
    {
        WARN("Host cpu freq data not exist.");
        return true;
    }
    std::vector<std::tuple<uint64_t, uint64_t, double>> res;
    if (!Reserve(res, cpuFreqData->size()))
    {
        ERROR("Reserved for cpu freq data failed.");
        return false;
    }
    for (const auto& item : *cpuFreqData)
    {
        uint64_t cpuId;
        if (StrToU64(cpuId, item.cpuNo) != ANALYSIS_OK)
        {
            ERROR("Invalid cpu freq cpu id found after processor filtering, cpu_no is %.", item.cpuNo);
            continue;
        }
        res.emplace_back(item.timestamp, cpuId, item.freq);
    }
    return SaveData(res, TABLE_NAME_CPU_FREQ, msprofDB);
}

bool SaveHostMemUsageData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    auto memData = dataInventory.GetPtr<std::vector<MemUsageData>>(Analysis::Common::HOST_ID);
    if (memData == nullptr)
    {
        WARN("Host mem usage data not exist.");
        return true;
    }
    std::vector<std::tuple<uint64_t, double>> res;
    if (!Reserve(res, memData->size()))
    {
        ERROR("Reserved for mem usage data failed.");
        return false;
    }
    for (const auto& item : *memData)
    {
        res.emplace_back(item.timestamp, item.usage);
    }
    return SaveData(res, TABLE_NAME_HOST_MEM_USAGE, msprofDB);
}

bool SaveHostDiskUsageData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    auto diskData = dataInventory.GetPtr<std::vector<DiskUsageData>>(Analysis::Common::HOST_ID);
    if (diskData == nullptr)
    {
        WARN("Host disk usage data not exist.");
        return true;
    }
    std::vector<std::tuple<uint64_t, double, double, double>> res;
    if (!Reserve(res, diskData->size()))
    {
        ERROR("Reserved for disk usage data failed.");
        return false;
    }
    for (const auto& item : *diskData)
    {
        res.emplace_back(item.timestamp, item.readRate * BYTE_SIZE, item.writeRate * BYTE_SIZE,  // KB/s -> B/s
                         item.usage);
    }
    return SaveData(res, TABLE_NAME_HOST_DISK_USAGE, msprofDB);
}

bool SaveHostNetworkUsageData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    auto networkData = dataInventory.GetPtr<std::vector<NetWorkUsageData>>(Analysis::Common::HOST_ID);
    if (networkData == nullptr)
    {
        WARN("Host network usage data not exist.");
        return true;
    }
    std::vector<std::tuple<uint64_t, double, double>> res;
    if (!Reserve(res, networkData->size()))
    {
        ERROR("Reserved for network usage data failed.");
        return false;
    }
    for (const auto& item : *networkData)
    {
        res.emplace_back(item.timestamp, item.usage, item.speed * BYTE_SIZE);  // KB/s -> B/s
    }
    return SaveData(res, TABLE_NAME_HOST_NETWORK_USAGE, msprofDB);
}

bool SaveOSRuntimeApiData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    auto runtimeApiData = dataInventory.GetPtr<std::vector<OSRuntimeApiData>>(Analysis::Common::HOST_ID);
    if (runtimeApiData == nullptr)
    {
        WARN("OS runtime api data not exist.");
        return true;
    }
    std::vector<std::tuple<uint64_t, uint64_t, uint64_t, uint64_t>> res;
    if (!Reserve(res, runtimeApiData->size()))
    {
        ERROR("Reserved for runtime api data failed.");
        return false;
    }
    for (const auto& item : *runtimeApiData)
    {
        res.emplace_back(IdPool::GetInstance().GetUint64Id(item.name), Contact(item.pid, item.tid), item.timestamp,
                         item.endTime);
    }
    return SaveData(res, TABLE_NAME_OSRT_API, msprofDB);
}

bool SaveOverlapAnalysisData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    auto overlapData = dataInventory.GetPtr<std::vector<OverlapAnalysisData>>();
    if (overlapData == nullptr || overlapData->empty())
    {
        WARN("Overlap analysis data not exist.");
        return true;
    }
    std::vector<std::tuple<uint64_t, uint16_t, uint64_t, uint64_t, uint16_t>> res;
    if (!Reserve(res, overlapData->size()))
    {
        ERROR("Reserved for overlap analysis data failed.");
        return false;
    }
    uint64_t id = 0;
    for (const auto& item : *overlapData)
    {
        res.emplace_back(id++, item.deviceId, item.timestamp, item.timestamp + item.duration,
                         static_cast<uint16_t>(item.type));
    }
    return SaveData(res, TABLE_NAME_OVERLAP_ANALYSIS, msprofDB);
}

bool SaveQosData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    const std::string QOS = "QoS ";
    auto qosData = dataInventory.GetPtr<std::vector<QosData>>();
    if (qosData == nullptr)
    {
        WARN("QOS data not exist.");
        return true;
    }
    std::vector<std::tuple<uint64_t, uint64_t, uint64_t, uint64_t, int32_t>> res;
    if (!Reserve(res, qosData->size()))
    {
        ERROR("Reserved for QOS data failed.");
        return false;
    }

    std::unordered_map<uint16_t, std::vector<uint64_t>> qosEventsMap;
    auto deviceList = File::GetFilesWithPrefix(profPath, DEVICE_PREFIX);
    for (const auto& devicePath : deviceList)
    {
        auto deviceId = GetDeviceIdByDevicePath(devicePath);
        auto qosEvents = Environment::Context::GetInstance().GetQosEvents(deviceId, profPath);
        std::vector<uint64_t> qosEventsIds;
        for (const auto& event : qosEvents)
        {
            qosEventsIds.push_back(IdPool::GetInstance().GetUint64Id(QOS + event));
        }
        qosEventsMap[deviceId] = qosEventsIds;
    }

    for (const auto& data : *qosData)
    {
        auto it = qosEventsMap.find(data.deviceId);
        if (it == qosEventsMap.end())
        {
            continue;
        }
        std::vector<uint64_t> bandwidth{data.bw1, data.bw2, data.bw3, data.bw4, data.bw5,
                                        data.bw6, data.bw7, data.bw8, data.bw9, data.bw10};
        for (size_t i = 0; i < it->second.size(); i++)
        {
            res.emplace_back(data.deviceId, it->second[i], bandwidth[i] * Common::COMM_BYTES_PER_MB, data.timestamp,
                             data.dieId);
        }
    }
    return SaveData(res, TABLE_NAME_QOS, msprofDB);
}

bool SaveDPUData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    auto dpuData = dataInventory.GetPtr<std::vector<DPUData>>();
    if (dpuData == nullptr || dpuData->empty())
    {
        WARN("Can't get dpuData from dataInventory");
        return true;
    }

    using DPUTaskFormat = std::vector<
        std::tuple<uint16_t, uint64_t, uint64_t, uint64_t, uint64_t, uint32_t, uint32_t, uint64_t, uint64_t>>;

    DPUTaskFormat res;
    if (!Reserve(res, dpuData->size()))
    {
        ERROR("Reserved for DPU task data failed.");
        return false;
    }

    uint32_t pid = Environment::Context::GetInstance().GetPidFromInfoJson(HOST_ID, profPath);
    for (const auto& data : *dpuData)
    {
        uint64_t globalTaskId = IdPool::GetInstance().GetId(std::make_tuple(
            data.dpuDeviceId, data.streamId, data.taskId, UINT32_MAX, UINT32_MAX, static_cast<uint32_t>(DevType::DPU)));

        uint64_t opNameId = IdPool::GetInstance().GetUint64Id(data.opName);

        Infra::JsonWriter jsonWriter;
        jsonWriter.StartArray();
        jsonWriter["Thread Id"] << data.threadId;
        jsonWriter["Physic Stream Id"] << data.streamId;
        jsonWriter["Task Id"] << data.taskId;

        if (!data.isHccl)
        {
            jsonWriter["Task Type"] << data.taskType;
        }
        else
        {
            double bandwidth = 0;
            double dur = static_cast<double>(data.endTime - data.timestamp) / 1000.0;
            if (dur > 0 && data.dataSize <= INT64_MAX)
            {
                constexpr double MICRO_SECOND = 1000000.0;
                // 字段名为 Bandwidth(B/s)：字节/秒，不涉及 GB 进制换算
                bandwidth = data.dataSize / (dur / MICRO_SECOND);
            }

            jsonWriter["OP Type"] << data.opType;
            jsonWriter["AI CPU Device Id"] << data.npuDeviceId;
            jsonWriter["AI CPU Task Id"] << data.aicpuTaskId;
            jsonWriter["Group Name"] << (data.groupName + "(" + data.groupNameId + ")");
            jsonWriter["Plane Id"] << data.planeId;
            jsonWriter["Notify Id"] << data.notifyId;
            jsonWriter["Rank Size"] << data.rankSize;
            jsonWriter["Src Rank"] << data.localRank;
            jsonWriter["Dst Rank"] << data.remoteRank;
            jsonWriter["Transport Type"] << data.transportType;
            jsonWriter["Size(Byte)"] << data.dataSize;
            jsonWriter["Bandwidth(B/s)"] << bandwidth;
            jsonWriter["Data Type"] << data.dataType;
            jsonWriter["Link Type"] << data.linkType;
            jsonWriter["Rdma Type"] << data.rdmaType;
        }

        jsonWriter.EndArray();
        std::string args = jsonWriter.GetString();
        uint64_t argsId = IdPool::GetInstance().GetUint64Id(args);
        res.emplace_back(data.dpuDeviceId, Utils::Contact(pid, data.threadId), data.timestamp, data.endTime,
                         globalTaskId, data.streamId, data.taskId, opNameId, argsId);
    }

    return SaveData(res, TABLE_NAME_DPU_TASK, msprofDB);
}

bool SaveSIOData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    auto sioData = dataInventory.GetPtr<std::vector<SioData>>();
    if (sioData == nullptr || sioData->empty())
    {
        WARN("SIO data not exist.");
        return true;
    }

    using SioDataFormat = std::vector<
        std::tuple<uint16_t, uint64_t, uint64_t, double, double, double, double, double, double, double, double>>;

    SioDataFormat res;
    if (!Reserve(res, sioData->size()))
    {
        ERROR("Reserved for SIO data failed.");
        return false;
    }

    for (const auto& data : *sioData)
    {
        uint64_t nameId = IdPool::GetInstance().GetUint64Id(data.name);
        res.emplace_back(
            data.deviceId, nameId, data.timestamp, data.reqRxBandwidth * Common::COMM_BYTES_PER_MB,
            data.rspRxBandwidth * Common::COMM_BYTES_PER_MB, data.snpRxBandwidth * Common::COMM_BYTES_PER_MB,
            data.datRxBandwidth * Common::COMM_BYTES_PER_MB, data.reqTxBandwidth * Common::COMM_BYTES_PER_MB,
            data.rspTxBandwidth * Common::COMM_BYTES_PER_MB, data.snpTxBandwidth * Common::COMM_BYTES_PER_MB,
            data.datTxBandwidth * Common::COMM_BYTES_PER_MB);
    }

    return SaveData(res, TABLE_NAME_SIO, msprofDB);
}

bool SaveUBData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    auto ubData = dataInventory.GetPtr<std::vector<UbData>>();
    if (ubData == nullptr || ubData->empty())
    {
        WARN("UB data not exist.");
        return true;
    }

    using UbDataFormat = std::vector<std::tuple<uint16_t, uint16_t, uint64_t, uint64_t, uint64_t>>;

    UbDataFormat res;
    if (!Reserve(res, ubData->size()))
    {
        ERROR("Reserved for UB data failed.");
        return false;
    }

    for (const auto& data : *ubData)
    {
        // 通信类：udmaRxBind/udmaTxBind 单位为 MB/s，需转 B/s
        res.emplace_back(data.deviceId, data.portId, data.timestamp, data.udmaRxBind * Common::COMM_BYTES_PER_MB,
                         data.udmaTxBind * Common::COMM_BYTES_PER_MB);
    }

    return SaveData(res, TABLE_NAME_UB, msprofDB);
}

bool SaveCCUData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    auto ccuData = dataInventory.GetPtr<std::vector<CCUMissionTimelineData>>();
    if (ccuData == nullptr || ccuData->empty())
    {
        WARN("CCU mission data not exist.");
        return true;
    }

    using CCUDataFormat = std::vector<std::tuple<uint16_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t>>;

    CCUDataFormat res;
    if (!Reserve(res, ccuData->size()))
    {
        ERROR("Reserved for CCU data failed.");
        return false;
    }

    for (const auto& data : *ccuData)
    {
        uint64_t globalTaskId = IdPool::GetInstance().GetId(std::make_tuple(
            data.deviceId, data.streamId, data.taskId, UINT32_MAX, UINT32_MAX, static_cast<uint32_t>(DevType::NPU)));

        uint64_t nameId = IdPool::GetInstance().GetUint64Id(data.timeType);
        uint64_t startNs = data.timestamp;
        uint64_t endNs = data.timestamp + static_cast<uint64_t>(data.duration);

        Infra::JsonWriter jsonWriter;
        jsonWriter.StartArray();
        jsonWriter["Physic Stream Id"] << data.streamId;
        jsonWriter["Task Id"] << data.taskId;
        if (data.timeType == CCU_TIME_TYPE_WAIT)
        {
            jsonWriter["Notify Instruction ID"] << data.instructionId;
            data.WriteNotifyRankIds(jsonWriter);
        }
        else
        {
            jsonWriter["Instruction ID"] << data.instructionId;
        }

        if (data.hasDieId)
        {
            jsonWriter["Die Id"] << data.dieId;
        }

        if (data.hasDataSize)
        {
            jsonWriter["Data Size"] << data.dataSize;
        }

        if (data.hasBandwidth)
        {
            jsonWriter["Bandwidth (B/s)"] << data.bandwidth * Common::COMM_BYTES_PER_MB;  // 通信类 MB/s -> B/s
        }

        if (data.hasReduceInfo)
        {
            jsonWriter["Reduce Op Type"] << data.reduceOpType;
            jsonWriter["Input Data Type"] << data.inputDataType;
            jsonWriter["Output Data Type"] << data.outputDataType;
        }

        if (data.hasMask)
        {
            jsonWriter["Mask"] << data.mask;
        }

        if (data.hasDelayChannel)
        {
            jsonWriter["Maximum Delay Channel"] << data.maxDelayChannel;
            jsonWriter["Maximum Channel Delay"] << data.maxChannelDelay;
        }
        jsonWriter.EndArray();

        std::string args = jsonWriter.GetString();
        uint64_t argsId = IdPool::GetInstance().GetUint64Id(args);

        res.emplace_back(data.deviceId, globalTaskId, nameId, startNs, endNs, argsId);
    }

    return SaveData(res, TABLE_NAME_CCU, msprofDB);
}

bool SaveHostPlatformData(DBInfo& msprofDB, const std::string&)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    const auto hierarchies = dataInventory.GetPtr<std::vector<NumaLevelsHierarchyData>>(Analysis::Common::HOST_ID);
    const auto numaMetrics = dataInventory.GetPtr<std::vector<NumaMetricsData>>(Analysis::Common::HOST_ID);
    const auto scalingValues = dataInventory.GetPtr<std::vector<NumaScalingValuesData>>(Analysis::Common::HOST_ID);
    const auto titlesNames = dataInventory.GetPtr<std::vector<NumaTitlesNamesData>>(Analysis::Common::HOST_ID);
    const auto threads = dataInventory.GetPtr<std::vector<HostCoreThreadData>>(Analysis::Common::HOST_ID);
    const auto processes = dataInventory.GetPtr<std::vector<HostCoreProcessData>>(Analysis::Common::HOST_ID);
    const auto metricDescs = dataInventory.GetPtr<std::vector<HostCoreMetricDescData>>(Analysis::Common::HOST_ID);
    const auto metrics = dataInventory.GetPtr<std::vector<HostCoreMetricData>>(Analysis::Common::HOST_ID);
    if (hierarchies != nullptr && !hierarchies->empty())
    {
        std::vector<std::tuple<uint64_t, uint64_t, uint64_t, uint64_t>> data;
        for (const auto& item : *hierarchies)
            data.emplace_back(item.id, item.title0_id, item.title1_id, item.title2_id);
        if (!SaveData(data, TABLE_NAME_NUMA_LEVELS_HIERARCHY_NAMES, msprofDB))
        {
            return false;
        }
    }
    if (numaMetrics != nullptr && !numaMetrics->empty())
    {
        std::vector<std::tuple<uint64_t, uint64_t, double, uint64_t>> data;
        for (const auto& item : *numaMetrics) data.emplace_back(item.id, item.ts, item.value, item.levels_id);
        if (!SaveData(data, TABLE_NAME_NUMA_METRICS, msprofDB))
        {
            return false;
        }
    }
    if (scalingValues != nullptr && !scalingValues->empty())
    {
        std::vector<std::tuple<uint64_t, uint64_t, double>> data;
        for (const auto& item : *scalingValues) data.emplace_back(item.id, item.level_id, item.max_value);
        if (!SaveData(data, TABLE_NAME_NUMA_SCALING_VALUES, msprofDB))
        {
            return false;
        }
    }
    if (titlesNames != nullptr && !titlesNames->empty())
    {
        std::vector<std::tuple<uint64_t, std::string, std::string, uint64_t, std::string, uint64_t>> data;
        for (const auto& item : *titlesNames)
            data.emplace_back(item.id, item.name, item.description, item.summary_flag, item.measurement_unit,
                              item.unique_id);
        if (!SaveData(data, TABLE_NAME_NUMA_TITLES_NAMES, msprofDB))
        {
            return false;
        }
    }
    if (threads != nullptr && !threads->empty())
    {
        std::vector<std::tuple<int64_t, int64_t, std::string, int64_t, int64_t, int64_t, int64_t>> data;
        for (const auto& item : *threads)
        {
            data.emplace_back(item.id, item.tid, item.name, item.processId, item.parentId, item.startTs, item.endTs);
        }
        if (!SaveData(data, TABLE_NAME_HOST_CORE_THREAD, msprofDB))
        {
            return false;
        }
    }
    if (processes != nullptr && !processes->empty())
    {
        std::vector<std::tuple<int64_t, int64_t, std::string, int64_t, int64_t>> data;
        for (const auto& item : *processes) data.emplace_back(item.id, item.pid, item.name, item.startTs, item.endTs);
        if (!SaveData(data, TABLE_NAME_HOST_CORE_PROCESS, msprofDB))
        {
            return false;
        }
    }
    if (metricDescs != nullptr && !metricDescs->empty())
    {
        std::vector<std::tuple<int64_t, std::string, std::string, std::string>> data;
        for (const auto& item : *metricDescs)
            data.emplace_back(item.id, item.name, item.description, item.measurementUnit);
        if (!SaveData(data, TABLE_NAME_HOST_CORE_METRIC_DESC, msprofDB))
        {
            return false;
        }
    }
    if (metrics != nullptr && !metrics->empty())
    {
        std::vector<std::tuple<int64_t, int64_t, double, int64_t, int64_t, int64_t>> data;
        for (const auto& item : *metrics)
            data.emplace_back(item.id, item.timestamp, item.value, item.descId, item.tidId, item.cpuId);
        if (!SaveData(data, TABLE_NAME_HOST_CORE_METRIC, msprofDB))
        {
            return false;
        }
    }
    return true;
}

bool SaveFtraceMarker(const std::string& key, DBInfo& msprofDB)
{
    const std::vector<std::tuple<std::string, std::string>> rows{{key, FTRACE_META_COMPLETE_VALUE}};
    return SaveData(rows, TABLE_NAME_META_DATA, msprofDB);
}

bool SaveFtraceGenericEventData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    (void)profPath;
    auto bundles = dataInventory.GetPtr<std::vector<GenericEventBundle>>();
    if (msprofDB.dbRunner == nullptr || msprofDB.database == nullptr ||
        !DeliverableConsumer::Instance().RunDb(
            msprofDB.dbRunner->GetPath(),
            [&](DBRunner& runner)
            {
                return runner.CreateTable(TABLE_NAME_META_DATA,
                                          msprofDB.database->GetTableCols(TABLE_NAME_META_DATA)) &&
                       runner.DeleteData(std::string("DELETE FROM ") + TABLE_NAME_META_DATA + " WHERE name IN ('" +
                                         FTRACE_META_PRESENT_KEY + "', '" + FTRACE_META_COMPLETE_KEY + "')");
            }))
    {
        ERROR("Failed to clear ftrace metadata markers.");
        return false;
    }
    if (bundles == nullptr || bundles->empty())
    {
        return true;
    }
    if (bundles->size() != 1)
    {
        ERROR("Expected one ftrace dataset, got %.", bundles->size());
        return false;
    }
    if (!SaveFtraceMarker(FTRACE_META_PRESENT_KEY, msprofDB))
    {
        return false;
    }
    const auto& bundle = bundles->front();
    const auto rejectedEvents =
        static_cast<size_t>(std::count_if(bundle.events.begin(), bundle.events.end(), [](const GenericEventData& event)
                                          { return (event.flags & FTRACE_EVENT_FLAG_FIELD_FAILED) != 0; }));
    if (rejectedEvents > 0)
    {
        WARN("Skip % ftrace events with field decode failures during DB export.", rejectedEvents);
    }
    if (rejectedEvents == bundle.events.size())
    {
        return true;
    }

    constexpr uint64_t TIME_SOURCE_SESSION_NS = 3;
    constexpr uint64_t SOURCE_GROUP_FTRACE = 1;
    auto& idPool = IdPool::GetInstance();
    // These enums include a display label in addition to the name.
    const std::vector<std::tuple<uint64_t, std::string, std::string>> sourceEnums = {
        {0, "NotSpecified", "Not Specified"},
        {1, "ClockMonotonicRaw", "Clock Monotonic Raw"},
        {2, "CntVct", "Counter-Timer Virtual Count Register"},
        {TIME_SOURCE_SESSION_NS, "SessionNs", "Session Nanoseconds"}};
    const std::vector<std::tuple<uint64_t, std::string, std::string>> groupEnums = {
        {0, "Unknown", "Unknown"}, {SOURCE_GROUP_FTRACE, "FTrace", "FTrace"}};
    const std::vector<std::tuple<uint64_t, std::string, std::string>> fieldTypeEnums = {
        {0, "Signed", "Signed integer"},
        {1, "Unsigned", "Unsigned integer"},
        {2, "Float", "Float"},
        {3, "Double", "Double"},
        {4, "String", "String"}};
    if (!SaveData(sourceEnums, TABLE_NAME_ENUM_GENERIC_EVENT_SOURCE, msprofDB) ||
        !SaveData(groupEnums, TABLE_NAME_ENUM_GENERIC_EVENT_GROUP, msprofDB) ||
        !SaveData(fieldTypeEnums, TABLE_NAME_ENUM_GENERIC_EVENT_FIELD_TYPE, msprofDB))
    {
        ERROR("Save ftrace generic event enums failed.");
        return false;
    }

    // GENERIC_EVENT_SOURCES: one row per ftrace subsystem.
    std::vector<std::tuple<uint64_t, uint64_t, uint64_t, uint64_t, std::string>> sources;
    std::unordered_map<std::string, uint64_t> sourceIds;
    for (const auto& type : bundle.meta.types)
    {
        const auto result = sourceIds.emplace(type.system, 0);
        if (result.second)
        {
            const auto id = idPool.GetUint64Id(type.system);
            result.first->second = id;
            sources.emplace_back(id, id, TIME_SOURCE_SESSION_NS, SOURCE_GROUP_FTRACE, "{}");
        }
    }
    if (!SaveData(sources, TABLE_NAME_GENERIC_EVENT_SOURCES, msprofDB))
    {
        ERROR("Save ftrace generic event sources failed.");
        return false;
    }

    // GENERIC_EVENT_TYPES + GENERIC_EVENT_TYPE_FIELDS
    std::vector<std::tuple<uint64_t, uint64_t, uint64_t, std::string, std::string>> types;
    std::vector<std::tuple<uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, std::string, std::string>>
        typeFields;
    for (const auto& type : bundle.meta.types)
    {
        JsonWriter extra;
        extra.StartObject();
        extra["kernelId"] << type.kernelId;
        extra["formatHash"] << type.formatHash;
        extra.EndObject();
        types.emplace_back(type.typeId, sourceIds.at(type.system), idPool.GetUint64Id(type.name), type.formatText,
                           extra.GetString());
        uint64_t fieldIdx = 0;
        for (const auto& field : type.fields)
        {
            // Field type selects the value column, including String (4) for strId.
            const auto fieldType = static_cast<uint64_t>(field.kind);
            typeFields.emplace_back(type.typeId, fieldIdx, idPool.GetUint64Id(field.name),
                                    static_cast<uint64_t>(field.offset), static_cast<uint64_t>(field.size), fieldType,
                                    field.name + "=", std::string(" "));
            fieldIdx++;
        }
    }
    if (!SaveData(types, TABLE_NAME_GENERIC_EVENT_TYPES, msprofDB))
    {
        ERROR("Save ftrace generic event types failed.");
        return false;
    }
    if (!typeFields.empty() && !SaveData(typeFields, TABLE_NAME_GENERIC_EVENT_TYPE_FIELDS, msprofDB))
    {
        ERROR("Save ftrace generic event type fields failed.");
        return false;
    }

    // GENERIC_EVENTS + GENERIC_EVENT_DATA
    std::vector<std::tuple<uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t>> events;
    using EventValueRow = std::tuple<uint64_t, uint64_t, int64_t, uint64_t, double, double, uint64_t>;
    std::vector<EventValueRow> eventData;
    events.reserve(bundle.events.size() - rejectedEvents);
    eventData.reserve((bundle.events.size() - rejectedEvents) * 4);
    uint64_t eventId = 0;
    for (const auto& event : bundle.events)
    {
        if ((event.flags & FTRACE_EVENT_FLAG_FIELD_FAILED) != 0)
        {
            continue;
        }
        eventId++;
        events.emplace_back(eventId, event.rawTimestamp, event.timestamp, event.typeId, event.globalTid,
                            static_cast<uint64_t>(event.cpuId));
        for (const auto& value : event.values)
        {
            int64_t intVal = 0;
            uint64_t uintVal = 0;
            double floatVal = 0.0;
            double doubleVal = 0.0;
            uint64_t strId = 0;
            switch (value.kind)
            {
                case GenericFieldKind::INT_VALUE:
                    intVal = value.intVal;
                    break;
                case GenericFieldKind::UINT_VALUE:
                    uintVal = value.uintVal;
                    break;
                case GenericFieldKind::FLOAT_VALUE:
                    floatVal = value.realVal;
                    break;
                case GenericFieldKind::DOUBLE_VALUE:
                    doubleVal = value.realVal;
                    break;
                case GenericFieldKind::STRING_VALUE:
                    strId = idPool.GetUint64Id(value.strVal);
                    break;
            }
            eventData.emplace_back(eventId, static_cast<uint64_t>(value.fieldIdx), intVal, uintVal, floatVal, doubleVal,
                                   strId);
        }
    }
    if (!SaveData(events, TABLE_NAME_GENERIC_EVENTS, msprofDB))
    {
        ERROR("Save ftrace generic events failed.");
        return false;
    }
    if (!eventData.empty() && !SaveData(eventData, TABLE_NAME_GENERIC_EVENT_DATA, msprofDB))
    {
        ERROR("Save ftrace generic event data failed.");
        return false;
    }
    if (!CreateTableIndex(TABLE_NAME_GENERIC_EVENTS, "GenericEventTsIndex", msprofDB, {"timestamp"}) ||
        !CreateTableIndex(TABLE_NAME_GENERIC_EVENTS, "GenericEventTypeIndex", msprofDB, {"typeId", "timestamp"}) ||
        !CreateTableIndex(TABLE_NAME_GENERIC_EVENTS, "GenericEventTidIndex", msprofDB, {"globalTid", "timestamp"}) ||
        !CreateTableIndex(TABLE_NAME_GENERIC_EVENTS, "GenericEventCpuIndex", msprofDB, {"cpuId", "timestamp"}))
    {
        return false;
    }

    // SQLite uses unique indexes to enforce the two composite keys. GENERIC_EVENT_DATA is only queried by
    // (genericEventId, fieldIdx), so the unique index below already covers every lookup; a second plain index
    // on the same columns would only duplicate that B-tree (~0.8 GB at 60M rows) without serving any query.
    const auto createUniqueIndex = [&](const std::string& table, const std::string& name, const std::string& columns)
    {
        if (!DeliverableConsumer::Instance().RunDb(msprofDB.dbRunner->GetPath(),
                                                   [&](DBRunner& runner) {
                                                       return runner.UpdateData("CREATE UNIQUE INDEX IF NOT EXISTS " +
                                                                                name + " ON " + table + " (" + columns +
                                                                                ")");
                                                   }))
        {
            ERROR("Create unique index failed, table is %, index is %.", table, name);
            return false;
        }
        return true;
    };
    if (!createUniqueIndex(TABLE_NAME_GENERIC_EVENT_TYPE_FIELDS, "UxGenericEventTypeFields", "typeId, fieldIdx") ||
        !createUniqueIndex(TABLE_NAME_GENERIC_EVENT_DATA, "UxGenericEventData", "genericEventId, fieldIdx"))
    {
        return false;
    }

    return dataInventory.Inject(std::make_shared<FtraceTablesSaved>());
}

// Host CPU PMU counters: an event dictionary, one row per counter per file, and the samples.
bool SaveHostPmuCounterData(DBInfo& msprofDB, const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    (void)profPath;
    auto bundles = dataInventory.GetPtr<std::vector<PmuCounterBundle>>(Analysis::Common::HOST_ID);
    if (msprofDB.dbRunner == nullptr || msprofDB.database == nullptr)
    {
        ERROR("Host PMU saver got an uninitialised database.");
        return false;
    }
    if (bundles == nullptr || bundles->empty())
    {
        return true;
    }

    std::vector<std::tuple<uint64_t, std::string, uint64_t, std::string>> events;
    std::map<std::pair<std::string, uint64_t>, uint64_t> eventIds;
    std::vector<std::tuple<uint64_t, uint64_t, int64_t, int64_t, uint64_t>> counters;
    std::vector<std::tuple<uint64_t, uint64_t, double, uint64_t, uint64_t, uint64_t, uint64_t>> samples;
    size_t totalCounters = 0;
    size_t totalSamples = 0;
    for (const auto& bundle : *bundles)
    {
        totalCounters += bundle.counters.size();
        totalSamples += bundle.counters.size() * bundle.samples.size();
    }
    counters.reserve(totalCounters);
    samples.reserve(totalSamples);
    uint64_t counterId = 0;
    for (const auto& bundle : *bundles)
    {
        for (size_t i = 0; i < bundle.counters.size(); ++i)
        {
            ++counterId;
            const auto& def = bundle.counters[i];
            // Deduplicate by (name, source): the same event appears once per core, and two events
            // with the same name but a different source are genuinely different counters.
            const auto key = std::make_pair(def.name, static_cast<uint64_t>(def.source));
            auto eventIt = eventIds.find(key);
            if (eventIt == eventIds.end())
            {
                const uint64_t eventId = static_cast<uint64_t>(events.size()) + 1;
                events.emplace_back(eventId, def.name, static_cast<uint64_t>(def.source), def.unit);
                eventIt = eventIds.emplace(key, eventId).first;
            }
            counters.emplace_back(counterId, eventIt->second, bundle.pid, bundle.cpu, bundle.intervalNs);
            for (const auto& sample : bundle.samples)
            {
                // A counter missing from this row (short vector) is unknown, same as nan.
                const bool present = i < sample.values.size();
                const double value = present ? sample.values[i] : std::numeric_limits<double>::quiet_NaN();
                const bool valid = present && std::isfinite(value);
                const bool hasRaw = i < sample.rawValues.size();
                const uint64_t rawValue = hasRaw ? sample.rawValues[i] : static_cast<uint64_t>(valid ? value : 0.0);
                const uint64_t timeEnabled = (i < sample.timeEnabled.size()) ? sample.timeEnabled[i] : 0;
                const uint64_t timeRunning = (i < sample.timeRunning.size()) ? sample.timeRunning[i] : 0;
                samples.emplace_back(counterId, sample.timestampNs, valid ? value : 0.0, valid ? 1ULL : 0ULL,
                                     valid ? rawValue : 0ULL, valid ? timeEnabled : 0ULL, valid ? timeRunning : 0ULL);
            }
        }
    }

    if (!SaveData(events, TABLE_NAME_HOST_PMU_EVENTS, msprofDB))
    {
        ERROR("Save host PMU events failed.");
        return false;
    }
    if (!SaveData(counters, TABLE_NAME_HOST_PMU_COUNTER_INFO, msprofDB))
    {
        ERROR("Save host PMU counters failed.");
        return false;
    }
    if (samples.empty())
    {
        WARN("Host PMU counter samples are empty, skip % table.", TABLE_NAME_HOST_PMU_COUNTER_DATA);
        return true;
    }
    if (!SaveData(samples, TABLE_NAME_HOST_PMU_COUNTER_DATA, msprofDB))
    {
        ERROR("Save host PMU counter samples failed.");
        return false;
    }
    if (!CreateTableIndex(TABLE_NAME_HOST_PMU_COUNTER_DATA, "HostPmuCounterDataTsIndex", msprofDB,
                          {"counterId", "timestamp"}))
    {
        return false;
    }
    return true;
}

const std::unordered_map<std::string, DBSaveDataFunc> DATA_SAVER = {
    {PROCESSOR_NAME_API, SaveApiData},
    {PROCESSOR_NAME_COMMUNICATION, SaveCommunicationData},
    {PROCESSOR_NAME_ACC_PMU, SaveAccPmuData},
    {PROCESSOR_NAME_AICORE_FREQ, SaveAicoreFreqData},
    {PROCESSOR_NAME_DDR, SaveDDRData},
    {PROCESSOR_NAME_ENUM, SaveEnumData},
    {PROCESSOR_NAME_HBM, SaveHbmData},
    {PROCESSOR_NAME_HOST_INFO, SaveHostInfoData},
    {PROCESSOR_NAME_HOST_PLATFORM, SaveHostPlatformData},
    {PROCESSOR_NAME_HCCS, SaveHccsData},
    {PROCESSOR_NAME_NETDEV_STATS, SaveNetDevStatsData},
    {PROCESSOR_NAME_LLC, SaveLlcData},
    {PROCESSOR_NAME_META_DATA, SaveMetaData},
    {PROCESSOR_NAME_MSTX, SaveMsprofTxData},
    {PROCESSOR_NAME_NPU_INFO, SaveNpuData},
    {PROCESSOR_NAME_NPU_MEM, SaveNpuMemData},
    {PROCESSOR_NAME_NPU_OP_MEM, SaveNpuOpMemData},
    {PROCESSOR_NAME_NPU_MODULE_MEM, SaveNpuModuleMemData},
    {PROCESSOR_NAME_PCIE, SavePCIeData},
    {PROCESSOR_NAME_DVPP, SaveDvppData},
    {PROCESSOR_NAME_SESSION_TIME_INFO, SaveSessionTimeInfoData},
    {PROCESSOR_NAME_SOC, SaveSocData},
    {PROCESSOR_NAME_NIC, SaveNicData},
    {PROCESSOR_NAME_ROCE, SaveRoCEData},
    {PROCESSOR_NAME_DPU, SaveDPUData},
    {PROCESSOR_NAME_SIO, SaveSIOData},
    {PROCESSOR_NAME_UB, SaveUBData},
    {PROCESSOR_NAME_TASK, SaveAscendTaskData},
    {PROCESSOR_NAME_COMPUTE_TASK_INFO, SaveComputeTaskInfo},
    {PROCESSOR_NAME_MEMCPY_INFO, SaveMemcpyInfoData},
    {PROCESSOR_NAME_TASK_PMU_INFO, SaveTaskPmuData},
    {PROCESSOR_NAME_SAMPLE_PMU_TIMELINE, SaveSamplePmuTimelineData},
    {PROCESSOR_NAME_SAMPLE_PMU_SUMMARY, SaveSamplePmuSummaryData},
    {PROCESSOR_NAME_CPU_USAGE, SaveCpuUsageData},
    {PROCESSOR_NAME_CPU_FREQ, SaveHostCpuFreqData},
    {PROCESSOR_NAME_MEM_USAGE, SaveHostMemUsageData},
    {PROCESSOR_NAME_DISK_USAGE, SaveHostDiskUsageData},
    {PROCESSOR_NAME_NETWORK_USAGE, SaveHostNetworkUsageData},
    {PROCESSOR_NAME_OSRT_API, SaveOSRuntimeApiData},
    {PROCESSOR_NAME_OVERLAP_ANALYSIS, SaveOverlapAnalysisData},
    {PROCESSOR_NAME_QOS, SaveQosData},
    {PROCESSOR_NAME_FTRACE_GENERIC_EVENT, SaveFtraceGenericEventData},
    {PROCESSOR_NAME_HOST_PMU_COUNTER, SaveHostPmuCounterData},
    {PROCESSOR_NAME_CCU_MISSION, SaveCCUData},
};

// Savers every DB export includes regardless of the selected reports, so a report never misses the
// tables that describe the run itself.
const std::vector<std::string> DEFAULT_DATA_SAVER = {
    PROCESSOR_NAME_SESSION_TIME_INFO,
    PROCESSOR_NAME_META_DATA,
    PROCESSOR_NAME_HOST_INFO,
    PROCESSOR_NAME_NPU_INFO,
};

// The msprof DB schema is immutable, so every saver shares one instance instead of building it per node.
std::shared_ptr<Database> GetMsprofSchema()
{
    static const std::shared_ptr<Database> schema = []() -> std::shared_ptr<Database>
    {
        std::shared_ptr<Database> database;
        MAKE_SHARED0_NO_OPERATION(database, MsprofDB);
        return database;
    }();
    return schema;
}

// A DB saver only needs the shared schema and the planned DB file path.
DBInfo MakeMsprofDBInfo(const std::string& dbPath)
{
    DBInfo msprofDB;
    msprofDB.database = GetMsprofSchema();
    // ConstructDBRunner takes a mutable path, so build the runner through it on a copy of the planned path.
    std::string path = dbPath;
    if (!msprofDB.ConstructDBRunner(path))
    {
        ERROR("Create the msprof db runner failed, the path is %.", dbPath);
    }
    return msprofDB;
}

}  // namespace

TopoNodeCreatorFactory DBAssembler::CreateSaver(const std::string& name)
{
    return [name](const TopoBuildContext& context) -> Infra::ProcessCreator
    {
        const auto saverIter = DATA_SAVER.find(name.substr(DB_PREFIX.size()));
        if (saverIter == DATA_SAVER.end())
        {
            return Infra::ProcessCreator();
        }
        if (context.dbPath.empty())
        {
            ERROR("The DB export path is not prepared, saver % is skipped.", name);
            return Infra::ProcessCreator();
        }
        const DBSaveDataFunc saver = saverIter->second;
        const std::string dbPath = context.dbPath;
        const std::string profPath = context.profPath;
        return [name, saver, dbPath, profPath]() -> std::unique_ptr<Infra::Process>
        {
            return std::unique_ptr<Infra::Process>(new (std::nothrow) TopoCallbackProcess(
                [name, saver, dbPath, profPath]() -> bool
                {
                    INFO("Begin to save % data.", name);
                    DBInfo msprofDB = MakeMsprofDBInfo(dbPath);
                    const bool result = saver(msprofDB, profPath);
                    if (!result)
                    {
                        ERROR("Save % data failed.", name);
                    }
                    return result;
                }));
        };
    };
}

TopoNodeCreatorFactory DBAssembler::CreateStringIdsSaver()
{
    return [](const TopoBuildContext& context) -> Infra::ProcessCreator
    {
        if (context.dbPath.empty())
        {
            ERROR("The DB export path is not prepared, the StringIds saver is skipped.");
            return Infra::ProcessCreator();
        }
        const std::string dbPath = context.dbPath;
        const std::string profPath = context.profPath;
        return [dbPath, profPath]() -> std::unique_ptr<Infra::Process>
        {
            return std::unique_ptr<Infra::Process>(new (std::nothrow) TopoCallbackProcess(
                [dbPath, profPath]() -> bool
                {
                    DataInventory& dataInventory = DataInventory::GetInstance();
                    DBInfo msprofDB = MakeMsprofDBInfo(dbPath);
                    const bool stringsSaved = SaveStringIdsData(msprofDB, profPath);
                    const bool result = stringsSaved && (dataInventory.GetPtr<FtraceTablesSaved>() == nullptr ||
                                                         SaveFtraceMarker(FTRACE_META_COMPLETE_KEY, msprofDB));
                    PRINT_INFO("End exporting db output_file. The file is stored in the PROF file.");
                    if (result && !FinishDoneWriter::Append(dbPath))
                    {
                        WARN("Report the DB deliverable failed, file: %.", dbPath);
                    }
                    return result;
                }));
        };
    };
}

std::string DBAssembler::MakeDBPath(const std::string& outputDir)
{
    return Utils::File::PathJoin({outputDir, DB_NAME_MSPROF_DB + "_" + Analysis::Utils::GetFormatLocalTime() + ".db"});
}

void DBAssembler::GetTopologyRoots(const std::vector<std::string>& jsonKeys, std::vector<TopoNodeId>& roots)
{
    auto addSaver = [&roots](const std::string& saverName)
    {
        const TopoNodeId id{TopoNodeStage::DATABASE_PERSISTENCE, DB_PREFIX + saverName};
        if (TopoNodeRegistry::Find(id) == nullptr)
        {
            ERROR("DB execution list node % has no static topology registration, skip it.", id.name);
            return;
        }
        roots.push_back(id);
    };
    for (const auto& jsonKey : jsonKeys)
    {
        const std::vector<std::string> saverNames = GetDBSaverNames(jsonKey);
        if (saverNames.empty())
        {
            ERROR("DB report key % is not supported, skip it.", jsonKey);
            continue;
        }
        for (const auto& saverName : saverNames)
        {
            addSaver(saverName);
        }
    }
    for (const auto& saverName : DEFAULT_DATA_SAVER)
    {
        addSaver(saverName);
    }
    const TopoNodeId stringIds{TopoNodeStage::FLOW_CONTROL, DB_STRING_IDS};
    roots.push_back(stringIds);
}

std::vector<TopoNodeId> DBAssembler::ResolveSelectedDBSavers(const TopoBuildContext& context,
                                                             const std::vector<TopoNodeId>& roots)
{
    std::vector<TopoNodeId> dependencies;
    const auto& selectedRoots = context.selectedExportRoots.empty() ? roots : context.selectedExportRoots;
    for (const auto& root : selectedRoots)
    {
        if (root.stage == TopoNodeStage::DATABASE_PERSISTENCE)
        {
            dependencies.push_back(root);
        }
    }
    return dependencies;
}

}  // namespace Application
}  // namespace Analysis
