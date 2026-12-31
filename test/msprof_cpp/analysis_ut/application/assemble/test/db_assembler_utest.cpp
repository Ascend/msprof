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

#include <limits>
#include <set>
#include <typeindex>

#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"
#include "analysis/csrc/application/database/db_assembler.h"
#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/application/include/report_map.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/process/include/process_control.h"
#include "analysis/csrc/application/credential/id_pool.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/api_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/ascend_task_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/communication_info_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/memcpy_info_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/msprof_tx_host_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/task_info_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/kfc_turn_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/mc2_comm_info_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/ccu_mission_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/dpu_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/unified_pmu_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/acc_pmu_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/low_power_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/pmu_counter_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/ddr_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/hbm_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/ftrace_generic_event_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/hccs_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/host_platform_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/host_usage_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/llc_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/npu_mem_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/npu_op_mem_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/npu_module_mem_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/pcie_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/soc_bandwidth_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/sys_io_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/netdev_stats_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/qos_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/sio_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/ub_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/overlap_analysis_data.h"

using namespace Analysis::Application;
using namespace Analysis::Utils;
using namespace Analysis::Domain;
using namespace Analysis::Application;
using namespace Analysis::Domain::Environment;
using IdPool = Analysis::Application::Credential::IdPool;
using namespace Analysis::Infra;
using namespace Analysis::Common;
using namespace Analysis;

namespace {
const int DEPTH = 0;
const std::string DATA_DIR = "./db_assembler";
const std::string PROF = File::PathJoin(std::vector<std::string>{DATA_DIR, "PROF"});

// One report key may expand to a saver another selected key already covers, so only the distinct roots matter here.
size_t CountUniqueRoots(const std::vector<TopoNodeId>& roots)
{
    std::set<std::string> names;
    for (const auto& root : roots)
    {
        names.insert(root.name);
    }
    return names.size();
}

// Restores the global registry when the test leaves its scope, so a fatal assertion cannot leak an erased
// definition into the cases that run after it.
class TopoDefinitionSnapshot
{
   public:
    TopoDefinitionSnapshot() : saved_(TopoNodeRegistry::GetDefinitions()) {}
    ~TopoDefinitionSnapshot()
    {
        TopoNodeRegistry::MutableDefinitions() = saved_;
    }
    TopoDefinitionSnapshot(const TopoDefinitionSnapshot &other) = delete;
    TopoDefinitionSnapshot &operator=(const TopoDefinitionSnapshot &other) = delete;

   private:
    TopoNodeCollection saved_;
};

class DBAssemblerTestAdapter : public Analysis::Application::DBAssembler {
public:
    DBAssemblerTestAdapter() = default;
    DBAssemblerTestAdapter(const std::string& profPath, const std::string& outputPath)
        : profPath_(profPath), dbPath_(Analysis::Application::DBAssembler::MakeDBPath(outputPath))
    {
    }

    bool Run()
    {
        std::vector<TopoNodeId> roots;
        Analysis::Application::DBAssembler::GetTopologyRoots(Analysis::Application::GetAllDBJsonKeys(), roots);
        return RunRoots(roots);
    }

    bool RunSaver(const std::string& name)
    {
        const TopoNodeId saver{TopoNodeStage::DATABASE_PERSISTENCE, std::string("DB:") + name};
        const TopoNodeId stringIds{TopoNodeStage::FLOW_CONTROL, std::string("DB:") + TABLE_NAME_STRING_IDS};
        if (TopoNodeRegistry::Find(saver) == nullptr || TopoNodeRegistry::Find(stringIds) == nullptr)
        {
            return false;
        }
        return RunRoots({saver, stringIds});
    }

private:
    bool RunRoots(const std::vector<TopoNodeId>& roots)
    {
        TopoBuildContext context;
        context.scopeContexts["export"] = std::make_shared<Analysis::Infra::Context>();
        context.scopeContexts["host"] = std::make_shared<Analysis::Infra::Context>();
        context.profPath = profPath_;
        context.dbPath = dbPath_;
        RuntimeProcessCollection processes;
        TopoGraphBuilder builder;
        TopoNodeCollection definitions = TopoNodeRegistry::GetDefinitions();
        TopoNodeCollection& registeredDefinitions = TopoNodeRegistry::MutableDefinitions();
        for (TopoNodeCollection::iterator it = registeredDefinitions.begin(); it != registeredDefinitions.end(); ++it)
        {
            if (it->first.stage == TopoNodeStage::DATABASE_PERSISTENCE)
            {
                it->second.processDependencies.clear();
            }
        }
        const bool buildResult = builder.Build(context, roots, processes);
        registeredDefinitions = definitions;
        if (!buildResult)
        {
            return false;
        }
        ProcessControl processControl(processes);
        return processControl.ExecuteProcess();
    }

    std::string profPath_;
    std::string dbPath_;
};
}

#define DBAssembler DBAssemblerTestAdapter

class DBAssemblerUTest : public testing::Test {
protected:
    static void SetUpTestCase()
    {
        EXPECT_TRUE(File::CreateDir(DATA_DIR));
        EXPECT_TRUE(File::CreateDir(PROF));
        EXPECT_TRUE(File::CreateDir(File::PathJoin(std::vector<std::string>{PROF, DEVICE_PREFIX + "0"})));
    }

    static void TearDownTestCase()
    {
        EXPECT_TRUE(File::RemoveDir(DATA_DIR, 0));
    }

    virtual void SetUp()
    {
        EXPECT_TRUE(File::CreateDir(File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH})));
        nlohmann::json record = {
            {"startCollectionTimeBegin", "1715760307197379"},
            {"endCollectionTimeEnd",     "1715760313397397"},
            {"startClockMonotonicRaw",   "9691377159398230"},
            {"hostMonotonic",            "9691377161797070"},
            {"platform_version",         "5"},
            {"CPU",                      {{{"Frequency",      "100.000000"}}}},
            {"DeviceInfo",               {{{"hwts_frequency", "50"}, {"aic_frequency", "1650"}}}},
            {"devCntvct",                "484576969200418"},
            {"hostCntvctDiff",           "0"},
            {"hostname",                 "localhost"},
            {"hostCntvctDiff",           "0"},
            {"pid",                      "1"},
            {"llc_profiling",            "read"},
            {"ai_core_profiling_mode",   "task-based"},
            {"qosEvents",                "0:OTHERS,1:AIC_DAT_QOS"},
        };
        MOCKER_CPP(&Analysis::Domain::Environment::Context::GetInfoByDeviceId).stubs().will(returnValue(record));
        IdPool::GetInstance().Clear();
    }

    virtual void TearDown()
    {
        DeliverableConsumer::Instance().CloseAllDb();
        IdPool::GetInstance().Clear();
        if (File::Exist(File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}))) {
            EXPECT_TRUE(File::RemoveDir(File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}), DEPTH));
        }
        GlobalMockObject::verify();
    }
};

static std::string GetMsprofDbPath()
{
    std::vector<std::string> files = File::GetOriginData(File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}), {DB_NAME_MSPROF_DB}, {".json", ".csv"});
    EXPECT_EQ(files.size(), 1);
    return files.size() ? files[0] : "";
}

template<typename ElemT>
static void StubReserveFailureForElem()
{
    MOCKER_CPP(&Reserve<ElemT>).stubs().will(returnValue(false));
}

template<typename ElemT>
static void ResetReserveFailureForElem()
{
    MOCKER_CPP(&Reserve<ElemT>).reset();
}

template<typename VectorT>
static void StubReserveFailureForVector()
{
    StubReserveFailureForElem<typename VectorT::value_type>();
}

template<typename VectorT>
static void ResetReserveFailureForVector()
{
    ResetReserveFailureForElem<typename VectorT::value_type>();
}

static std::vector<ApiData> GenerateApiData()
{
    std::vector<ApiData> res;
    ApiData data;
    data.apiName = "launch";
    data.connectionId = 2762; // connectionId 2762
    data.id = "0";
    data.timestamp = 1717575960208020750; // start 1717575960208020750
    data.itemId = "hcom_broadcast_";
    data.level = MSPROF_REPORT_NODE_LEVEL;
    data.threadId = 87144; // threadId 87144
    data.end = 1717575960209010750; // end 1717575960209010750
    data.structType = "launch";
    res.push_back(data);
    return res;
}

static OverlapAnalysisData MakeOverlapAnalysisData(uint16_t deviceId, uint64_t timestamp, uint64_t duration,
                                                   OverlapAnalysisType type)
{
    OverlapAnalysisData data;
    data.deviceId = deviceId;
    data.timestamp = timestamp;
    data.duration = duration;
    data.type = type;
    return data;
}

static std::vector<OverlapAnalysisData> GenerateOverlapAnalysisData()
{
    std::vector<OverlapAnalysisData> res;
    res.push_back(MakeOverlapAnalysisData(0, 1000, 2000, OverlapAnalysisType::COMPUTE));
    res.push_back(MakeOverlapAnalysisData(0, 4000, 3000, OverlapAnalysisType::COMMUNICATION));
    res.push_back(MakeOverlapAnalysisData(1, 9000, 1000, OverlapAnalysisType::COMM_NOT_OVERLAP_COMP));
    res.push_back(MakeOverlapAnalysisData(1, 12000, 4000, OverlapAnalysisType::FREE));
    return res;
}

static std::vector<CommunicationOpData> GenerateOpData()
{
    std::vector<CommunicationOpData> res;
    CommunicationOpData data;
    data.opName = "hcom_broadcast__674_0_1";
    data.groupName = "16898834563344171674";
    data.connectionId = 2762; // connectionId 2762
    data.timestamp = 1717575960213957957; // start 1717575960213957957
    data.end = 1717575960214957957; // end 1717575960214957957
    data.relay = 0; // relay 0
    data.retry = 0; // retry 0
    data.dataType = "FP16"; // dataType FP16
    data.algType = "MESH-RING";
    data.count = 5; // count 5
    data.opType = "hcom_broadcast_";
    data.modelId = 4294967295; // modelId 4294967295
    data.deviceId = 0; // device 0
    res.push_back(data);
    return res;
}

static std::vector<KfcOpData> GenerateKfcOpData()
{
    std::vector<KfcOpData> res;
    KfcOpData data;
    data.opName = "hcom_allReduce__654_0_1";
    data.groupName = "1334992688230612654";
    data.connectionId = 1234; // connectionId 1234
    data.opKey = "1334992688230612654-0-1-1-1";
    data.timestamp = 1717575960213957958; // start 1717575960213957958
    data.end = 1717575960214957958; // end 1717575960214957958
    data.relay = 0; // relay 0
    data.retry = 0; // retry 0
    data.dataType = 1; // dataType 1
    data.algType = "MESH-RING";
    data.count = 5; // count 5
    data.opType = "allreduceAicpuKernel";
    data.modelId = 4294967295; // modelId 4294967295
    data.deviceId = 0; // device 0
    res.push_back(data);
    return res;
}

static std::vector<CommunicationTaskData> GenerateTaskData()
{
    std::vector<CommunicationTaskData> res;
    CommunicationTaskData data;
    data.planeId = 0; // planeId 0
    data.modelId = 4294967295; // modelId 4294967295
    data.streamId = 1; // streamId 1
    data.taskId = 1; // taskId 1
    data.contextId = 1; // contextId 1
    data.batchId = 1; // batchId 1
    data.srcRank = 0; // src 0
    data.dstRank = 1; // dst 1
    data.deviceId = 0; // device 0
    data.hcclName = "hcom_broadcast__674_0_1";
    data.taskType = "Notify_Wait";
    data.groupName = "16898834563344171674";
    data.transportType = "SDMA"; // transport SDMA
    data.size = 3200; // size 3200
    data.dataType = "FP16";
    data.linkType = "HCCS";
    data.notifyId = "456"; // notifyId 456
    data.rdmaType = "INVALID_TYPE";
    data.timestamp = 1717575960213957957; // start 1717575960213957957
    data.duration = 1000000.0; // dur 1000000.0
    data.bandwidth = 1.0; // bw 1.0
    res.push_back(data);
    return res;
}

static std::vector<KfcTaskData> GenerateKfcTaskData()
{
    std::vector<KfcTaskData> res;
    KfcTaskData data;
    data.planeId = 1; // planeId 1
    data.modelId = 4294967295; // modelId 4294967295
    data.streamId = 69; // streamId 69
    data.taskId = 1; // taskId 1
    data.contextId = 4294967295; // contextId 4294967295
    data.batchId = 1; // batchId 1
    data.srcRank = 0; // src 0
    data.dstRank = 1; // dst 1
    data.opKey = "1334992688230612654-1-1-1-1";
    data.deviceId = 0; // device 0
    data.opName = "hcom_allReduce__654_0_1";
    data.taskType = "Memcpy";
    data.groupName = "1334992688230612654";
    data.transportType = 2; // transport 2
    data.size = 3200; // size 3200
    data.dataType = UINT16_MAX;
    data.linkType = UINT16_MAX;
    data.notifyId = "456"; // notifyId 456
    data.rdmaType = UINT16_MAX;
    data.timestamp = 1717575960213957958; // start 1717575960213957958
    data.duration = 1000000.0; // dur 1000000.0
    data.bandwidth = 1.0; // bw 1.0
    res.push_back(data);
    return res;
}

static std::vector<AccPmuData> GenerateAccPmuData()
{
    std::vector<AccPmuData> res;
    AccPmuData data;
    data.accId = 128; // accID 128
    data.timestamp = 236368325745670; // timestampNs 236368325745670
    res.push_back(data);
    return res;
}

static std::vector<LowPowerData> GenerateAicoreFreqData()
{
    std::vector<LowPowerData> res;
    LowPowerData data;
    data.deviceId = 1; // device_1
    data.timestamp = 236368325745670; // timestamp 236368325745670
    data.freq = 50.0; // freq 50.0
    data.dieId = 1; // dieId 1
    res.push_back(data);
    return res;
}

static std::vector<DDRData> GenerateDDRData()
{
    std::vector<DDRData> res;
    DDRData data;
    data.deviceId = 2; // device_2
    data.timestamp = 236368325745670; // timestamp 236368325745670
    data.fluxRead = 100.0; // read 100.0
    data.fluxWrite = 50.0; // write 50.0
    res.push_back(data);
    return res;
}

static std::vector<HbmData> GenerateHbmData()
{
    std::vector<HbmData> res;
    HbmData data;
    data.deviceId = 0; // deviceId 0
    data.timestamp = 236368325745670; // localTime 236368325745670
    data.bandWidth = 100.0; // bandWidth 100.0
    data.hbmId = 1; // hbmId 50.0
    res.push_back(data);
    return res;
}

static std::vector<HccsData> GenerateHccsData()
{
    std::vector<HccsData> res;
    HccsData data;
    data.deviceId = 2; // deviceId 2
    data.timestamp = 236368325745660; // localTime 236368325745660
    data.txThroughput = 100; // txThroughput 100.0
    data.rxThroughput = 200; // rxThroughput 50.0
    res.push_back(data);
    return res;
}

static std::vector<LLcData> GenerateLlcData()
{
    std::vector<LLcData> res;
    LLcData data;
    data.deviceId = 2; // deviceId 2
    data.timestamp = 236368325745555; // localTime 236368325745555
    data.llcID = 10; // llcID 10
    data.hitRate = 30.5; // hitRate 30.5
    data.throughput = 50.0; // throughput 50.0
    res.push_back(data);
    return res;
}

static std::vector<MsprofTxHostData> GenerateMsprofTxData()
{
    std::vector<MsprofTxHostData> res;
    MsprofTxHostData data;
    data.timestamp = 236368325741111; // start 236368325741111
    data.end = 236368325742222; // end 236368325742222
    data.payloadValue = 10; // payloadValue 10
    data.category = 1962761985; // category 1962761985
    data.connectionId = UINT32_MAX; // connectionId 4294967295
    res.push_back(data);
    return res;
}

static std::vector<NpuMemData> GenerateNpuMemData()
{
    std::vector<NpuMemData> res;
    NpuMemData data;
    data.deviceId = 8; // deviceId 8
    data.event = "event"; // event "event"
    data.ddr = 10000000000; // ddr 10000000000
    data.hbm = 20000000000; // hbm 20000000000
    data.memory = 30000000000; // memory 30000000000
    data.timestamp = 236368325745555; // localTime 236368325745555
    res.push_back(data);
    return res;
}

static std::vector<PCIeData> GeneratePCIeData()
{
    std::vector<PCIeData> res;
    PCIeData data;
    data.deviceId = 1; // deviceId 1
    data.timestamp = 236368325745555; // timestamp 236368325745555
    BandwidthData txPost;
    txPost.min = 0; // min 0
    txPost.avg = 67; // avg 67
    txPost.min = 104; // min 104
    data.txPost = txPost;
    res.push_back(data);
    return res;
}

static std::vector<SocBandwidthData> GenerateSocData()
{
    std::vector<SocBandwidthData> res;
    SocBandwidthData data;
    data.deviceId = 1; // deviceId 1
    data.timestamp = 236368325745555; // timestamp 236368325745555
    data.l2BufferBwLevel = 2; // l2_buffer_bw_level 2
    data.mataBwLevel = 3; // mata_bw_level 3
    res.push_back(data);
    return res;
}

static std::vector<NicOriginalData> GenerateNicData()
{
    std::vector<SysIOOriginalData> res;
    SysIOOriginalData data;
    data.deviceId = 1; // deviceId 1
    data.timestamp = 236368325745555; // timestamp 236368325745555
    data.bandwidth = 12345; // bandwidth 12345.0
    data.rxPacketRate = 1200.0; // rxPacketRate 1200.0
    data.rxByteRate = 1300.0; // rxByteRate 1300.0
    res.push_back(data);
    NicOriginalData nicOriginal;
    nicOriginal.sysIOOriginalData = res;
    std::vector<NicOriginalData> nicOriginalData;
    nicOriginalData.push_back(nicOriginal);
    return nicOriginalData;
}

static std::vector<RoceOriginalData> GenerateRoceData()
{
    std::vector<SysIOOriginalData> res;
    SysIOOriginalData data;
    data.deviceId = 2; // deviceId 2
    data.timestamp = 236368325746666; // timestamp 236368325746666
    data.bandwidth = 12345; // bandwidth 12345.0
    data.rxPacketRate = 1200.0; // rxPacketRate 1200.0
    data.rxByteRate = 1300.0; // rxByteRate 1300.0
    res.push_back(data);
    RoceOriginalData roceOriginal;
    roceOriginal.sysIOOriginalData = res;
    std::vector<RoceOriginalData> roceOriginalData;
    roceOriginalData.push_back(roceOriginal);
    return roceOriginalData;
}

static std::vector<RoceOriginalData> GenerateEmptyRoceData()
{
    std::vector<SysIOOriginalData> res = {};
    RoceOriginalData roceOriginal;
    roceOriginal.sysIOOriginalData = res;
    std::vector<RoceOriginalData> roceOriginalData;
    roceOriginalData.push_back(roceOriginal);
    return roceOriginalData;
}

static std::vector<NpuOpMemData> GenerateNpuOpMemData()
{
    std::vector<NpuOpMemData> res;
    NpuOpMemData data;
    data.deviceId = 2; // deviceId 2
    data.operatorName = "NonZero57";
    data.addr = 20618011344896; // addr 20618011344896
    data.size = 1638400; // size 1638400
    data.timestamp = 1717575960208020750; // localTime 1717575960208020750
    data.threadId = 87144; // threadId 87144
    data.totalAllocateMemory = 1703936; // totalAllocateMemory 1703936
    data.totalReserveMemory = 625213440; // totalReserveMemory 625213440
    data.type = 100; // type 100
    res.push_back(data);
    return res;
}

static std::vector<NpuModuleMemData> GenerateNpuModuleMemData()
{
    std::vector<NpuModuleMemData> res;
    NpuModuleMemData data;
    data.deviceId = 2; // deviceId 2
    data.moduleId = 5; // moduleId 5
    data.timestamp = 236368325745555; // timestamp 236368325745555
    data.totalReserved = 1638400; // size 1638400
    res.push_back(data);
    return res;
}

static std::vector<AscendTaskData> GenerateAscendTaskData()
{
    std::vector<AscendTaskData> res;
    AscendTaskData data;
    data.deviceId = 0;  // device id 0
    data.indexId = -1; // index_id -1
    data.streamId = 1; // streamId 1
    data.taskId = 10; // taskId 10
    data.contextId = 1; // contextId 1
    data.batchId = 1; // batchId 1
    data.connectionId = 2345; // connectionId 2345
    data.timestamp = 1717575960208020758; // start 1717575960208020758
    data.duration = 450.78; // dur 450.78
    data.end = 1717575960208020759; // end 1717575960208020759
    data.hostType = "KERNEL_AICORE";
    data.deviceType = "AI_CORE";
    data.taskType = "KERNEL_AICORE";
    res.push_back(data);
    data.contextId = UINT32_MAX;
    res.push_back(data);
    return res;
}

static std::vector<MsprofTxDeviceData> GenerateDeviceTxData()
{
    std::vector<MsprofTxDeviceData> res;
    MsprofTxDeviceData data;
    data.deviceId = 0; // deviceId 0
    data.streamId = 2; // streamId 2
    data.taskId = 10; // taskId 10
    data.connectionId = 2346; // connectionId 2346
    data.timestamp = 1717575960208020759; // start 1717575960208020759
    data.duration = 450.78; // dur 450.78
    data.modelId = 1; // modelId 1
    res.push_back(data);
    return res;
}

static std::vector<MemcpyInfoData> GenerateMemcpyInfoData()
{
    std::vector<MemcpyInfoData> res;
    MemcpyInfoData data;
    res.push_back(data);
    return res;
}

static std::vector<TaskInfoData> GenerateComputeTaskInfo()
{
    std::vector<TaskInfoData> res;
    TaskInfoData data;
    data.deviceId = 0; // deviceId 0
    data.streamId = 1; // streamId 1
    data.taskId = 10; // taskId 10
    data.contextId = 1; // contextId 1
    data.batchId = 1; // batchId 1
    data.opName = "MatMulV3";
    data.inputFormats = "NC\"\"\"HW";
    res.push_back(data);
    data.contextId = UINT32_MAX;
    res.push_back(data);
    data.streamId = 2; // streamId 2
    res.push_back(data);
    return res;
}

static std::vector<MC2CommInfoData> GenerateKfcStreamData()
{
    std::vector<MC2CommInfoData> res;
    MC2CommInfoData data;
    data.aiCpuKfcStreamId = 2; // kfcStreamId 2
    data.commStreamIds = "3, 4, 5";
    res.push_back(data);
    return res;
}

static std::vector<UnifiedTaskPmu> GenerateUnifiedTaskPmuData()
{
    std::vector<UnifiedTaskPmu> res;
    UnifiedTaskPmu data;
    data.deviceId = 0; // deviceId 0
    data.streamId = 68; // streamId 68
    data.taskId = 22; // taskId 22
    data.subtaskId = 2344; // subtaskID 2344
    data.batchId = 4294967295; // batchId 4294967295
    data.header = "aic_total_time";
    data.value = 318360.0; // value 318360.0
    data.timestamp = 1701121739053206801; // context PMU时间换算后的wall-clock ns
    res.push_back(data);
    return res;
}

static std::vector<UnifiedSampleTimelinePmu> GenerateUnifiedSampleTimelinePmuData()
{
    std::vector<UnifiedSampleTimelinePmu> res;
    UnifiedSampleTimelinePmu data;
    data.deviceId = 0; // deviceId 0
    data.timestamp = 1701121739053206820; // timestamp 1701121739053206820
    data.totalCycle = 0; // totalCycle 0
    data.usage = 0.0; // usage 0.0
    data.freq = 1000.0; // freq 1000.0
    data.coreId = 0; // coreId 0
    data.coreType = 2;  // coreType 2
    res.push_back(data);
    return res;
}

static std::vector<UnifiedSampleSummaryPmu> GenerateUnifiedSampleSummaryPmuData()
{
    std::vector<UnifiedSampleSummaryPmu> res;
    UnifiedSampleSummaryPmu data;
    data.deviceId = 0; // deviceId 0
    data.metric = "total_time";
    data.value = 734951000.0; // value 734951000.0
    data.coreId = 0; // coreId 0
    data.coreType = 2; // coreType 2
    res.push_back(data);
    return res;
}

static std::vector<CpuUsageData> GenerateCpuUsageData()
{
    std::vector<CpuUsageData> res;
    CpuUsageData data;
    data.timestamp = 1719621074669030430; // start 1719621074669030430
    data.usage = 30; // usage 30
    data.cpuNo = "0"; // cpuNo 0
    res.push_back(data);

    data.timestamp = 1719621074669031430; // start 1719621074669031430
    data.usage = 18; // usage 18
    data.cpuNo = "Avg"; // cpuNo Avg
    res.push_back(data);

    data.timestamp = 1719621074669033430; // start 1719621074669033430
    data.usage = 32; // usage 32
    data.cpuNo = "Avg"; // cpuNo Avg
    res.push_back(data);

    data.timestamp = 1719621074669033430; // start 1719621074669033430
    data.usage = 31; // usage 31
    data.cpuNo = "sfjie"; // cpuNo sfjie
    res.push_back(data);
    return res;
}

static std::vector<MemUsageData> GenerateHostMemUsageData()
{
    std::vector<MemUsageData> res;
    MemUsageData data;
    data.timestamp = 1719621074669030430; // start 1719621074669030430
    data.usage = 30; // usage 30
    res.push_back(data);
    return res;
}

static std::vector<DiskUsageData> GenerateHostDiskUsageData()
{
    std::vector<DiskUsageData> res;
    DiskUsageData data;
    data.timestamp = 1719621074669030430; // start 1719621074669030430
    data.usage = 30; // usage 30
    data.readRate = 10; // readRate 10
    data.writeRate = 13; // writeRate 13
    res.push_back(data);
    return res;
}

static std::vector<NetWorkUsageData> GenerateHostNetWorkUsageData()
{
    std::vector<NetWorkUsageData> res;
    NetWorkUsageData data;
    data.timestamp = 1719621074669030430; // start 1719621074669030430
    data.usage = 30; // usage 30
    data.speed = 10; // speed 10
    res.push_back(data);
    return res;
}

static std::vector<OSRuntimeApiData> GenerateOSRuntimeApiData()
{
    std::vector<OSRuntimeApiData> res;
    OSRuntimeApiData data;
    data.timestamp = 1719621074669030430; // start 1719621074669030430
    data.endTime = 1719621074669040430; // end 1719621074669040430
    data.pid = 20; // pid 20
    data.tid = 123456; // tid 123456
    data.name = "clock_nanosleep"; // clock_nanosleep
    res.push_back(data);
    return res;
}

static std::vector<NetDevStatsEventData> GenerateNetDevStatsData()
{
    NetDevStatsEventData data;
    data.deviceId = 2; // deviceId 2
    data.timestamp = 1746706291651036160; // timestamp 1746706291651036160
    data.macTxPfcPkt = 5; // macTxPfcPkt 5
    data.macRxPfcPkt = 4; // macRxPfcPkt 4
    data.macTxByte = 128; // macTxByte 128
    data.macTxBandwidth = 6180.941; // macTxBandwidth 6180.941
    data.macRxByte = 64; // macRxByte 64
    data.macRxBandwidth = 3095.575; // macRxBandwidth 3095.575
    data.macTxBadByte = 16; // macTxBadByte 16
    data.macRxBadByte = 32; // macRxBadByte 32
    data.roceTxPkt = 35790; // roceTxPkt 35790
    data.roceRxPkt = 35633; // roceRxPkt 35633
    data.roceTxErrPkt = 10; // roceTxErrPkt 10
    data.roceRxErrPkt = 20; // roceRxErrPkt 20
    data.roceTxCnpPkt = 5; // roceTxCnpPkt 5
    data.roceRxCnpPkt = 5; // roceRxCnpPkt 5
    data.roceNewPktRty = 3; // roceNewPktRty 3
    data.nicTxByte = 2180; // nicTxByte 2180
    data.nicTxBandwidth = 105551.321; // nicTxBandwidth 105551.321
    data.nicRxByte = 2174; // nicRxByte 2174
    data.nicRxBandwidth = 105260.813; // nicRxBandwidth 105260.813
    return {data};
}

static std::vector<QosData> GenerateQosData()
{
    QosData data;
    std::vector<QosData> res;
    data.deviceId = 0; // deviceId 0
    data.timestamp = 1746706291651036160; // timestamp 1746706291651036160
    data.bw1 = 1; // bw1 1
    data.bw2 = 2; // bw2 2
    data.bw3 = 3; // bw3 3
    data.bw4 = 4; // bw4 4
    data.bw5 = 5; // bw5 5
    data.bw6 = 6; // bw6 6
    data.bw7 = 7; // bw7 7
    data.bw8 = 8; // bw8 8
    data.bw9 = 9; // bw9 9
    data.bw10 = 10; // bw10 10
    res.push_back(data);

    data.timestamp = 1746706291651050160; // timestamp 1746706291651050160
    res.push_back(data);

    data.deviceId = 1; // deviceId 1 data的deviceId和路径不匹配
    res.push_back(data);
    return res;
}

static std::vector<CCUMissionTimelineData> GenerateCCUData()
{
    std::vector<CCUMissionTimelineData> res;
    CCUMissionTimelineData loopData;
    loopData.deviceId = 0; // deviceId 0
    loopData.streamId = 7; // streamId 7
    loopData.taskId = 23; // taskId 23
    loopData.instructionId = 11; // instructionId 11
    loopData.timestamp = 1717575960208020750; // start 1717575960208020750
    loopData.duration = 1000.0; // duration 1000 ns
    loopData.timeType = CCU_TIME_TYPE_LOOP_GROUP;
    loopData.hasDieId = true;
    loopData.dieId = 1; // dieId 1
    loopData.hasDataSize = true;
    loopData.dataSize = 4096; // dataSize 4096
    loopData.hasBandwidth = true;
    loopData.bandwidth = 2.5; // bandwidth 2.5
    loopData.hasReduceInfo = true;
    loopData.reduceOpType = "sum";
    loopData.inputDataType = "fp16";
    loopData.outputDataType = "fp32";
    loopData.hasMask = true;
    loopData.mask = 3; // mask 3
    loopData.hasDelayChannel = true;
    loopData.maxDelayChannel = 4; // maxDelayChannel 4
    loopData.maxChannelDelay = 500; // maxChannelDelay 500
    res.push_back(loopData);

    CCUMissionTimelineData waitData;
    waitData.deviceId = 1; // deviceId 1
    waitData.streamId = 8; // streamId 8
    waitData.taskId = 24; // taskId 24
    waitData.instructionId = 12; // notify instructionId 12
    waitData.notifyRankIds = {17, 0, 17};
    waitData.timestamp = 1717575960209020750; // start 1717575960209020750
    waitData.duration = 2000.0; // duration 2000 ns
    waitData.timeType = CCU_TIME_TYPE_WAIT;
    res.push_back(waitData);
    return res;
}

static std::vector<DPUData> GenerateDPUData()
{
    std::vector<DPUData> res;
    DPUData taskData;
    taskData.dpuDeviceId = 2; // dpuDeviceId 2
    taskData.threadId = 123; // threadId 123
    taskData.timestamp = 1717575960208020750; // start 1717575960208020750
    taskData.endTime = 1717575960208021750; // end 1717575960208021750
    taskData.taskType = "DPU_TASK";
    taskData.streamId = 7; // streamId 7
    taskData.taskId = 23; // taskId 23
    taskData.opName = "dpu_kernel";
    taskData.isHccl = false;
    res.push_back(taskData);

    DPUData hcclData;
    hcclData.isHccl = true;
    hcclData.npuDeviceId = 0; // npuDeviceId 0
    hcclData.dpuDeviceId = 3; // dpuDeviceId 3
    hcclData.threadId = 124; // threadId 124
    hcclData.timestamp = 1717575960209020750; // start 1717575960209020750
    hcclData.endTime = 1717575960210020750; // end 1717575960210020750
    hcclData.opName = "dpu_hccl";
    hcclData.groupName = "group";
    hcclData.groupNameId = "100";
    hcclData.localRank = 1; // localRank 1
    hcclData.remoteRank = 2; // remoteRank 2
    hcclData.rankSize = 8; // rankSize 8
    hcclData.dataSize = 1024; // dataSize 1024
    hcclData.streamId = 8; // streamId 8
    hcclData.taskId = 24; // taskId 24
    hcclData.aicpuTaskId = 25; // aicpuTaskId 25
    hcclData.planeId = 1; // planeId 1
    hcclData.opType = "all_reduce";
    hcclData.dataType = "fp16";
    hcclData.linkType = "HCCS";
    hcclData.transportType = "RDMA";
    hcclData.rdmaType = "rdma";
    hcclData.notifyId = "notify";
    res.push_back(hcclData);
    return res;
}

static std::vector<SioData> GenerateSioData()
{
    std::vector<SioData> res;
    SioData data;
    data.deviceId = 0; // deviceId 0
    data.timestamp = 1746706291651036160; // timestamp 1746706291651036160
    data.name = "die 0";
    data.reqRxBandwidth = 1.0; // reqRxBandwidth 1 MB/s
    data.rspRxBandwidth = 2.0; // rspRxBandwidth 2 MB/s
    data.snpRxBandwidth = 3.0; // snpRxBandwidth 3 MB/s
    data.datRxBandwidth = 4.0; // datRxBandwidth 4 MB/s
    data.reqTxBandwidth = 5.0; // reqTxBandwidth 5 MB/s
    data.rspTxBandwidth = 6.0; // rspTxBandwidth 6 MB/s
    data.snpTxBandwidth = 7.0; // snpTxBandwidth 7 MB/s
    data.datTxBandwidth = 8.0; // datTxBandwidth 8 MB/s
    res.push_back(data);
    return res;
}

static std::vector<UbData> GenerateUbData()
{
    std::vector<UbData> res;
    UbData data;
    data.deviceId = 0; // deviceId 0
    data.portId = 3; // portId 3
    data.timestamp = 1746706291651036160; // timestamp 1746706291651036160
    data.udmaRxBind = 100; // udmaRxBind 100
    data.udmaTxBind = 200; // udmaTxBind 200
    res.push_back(data);
    return res;
}

static void InjectHcclData()
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    std::shared_ptr<std::vector<CommunicationTaskData>> dataTaskS;
    std::shared_ptr<std::vector<CommunicationOpData>> dataOpS;
    std::shared_ptr<std::vector<KfcTaskData>> kfcTaskS;
    std::shared_ptr<std::vector<KfcOpData>> kfcOpS;
    auto dataOp = GenerateOpData();
    auto dataTask = GenerateTaskData();
    auto kfcOp = GenerateKfcOpData();
    auto kfcTask = GenerateKfcTaskData();
    MAKE_SHARED_NO_OPERATION(dataOpS, std::vector<CommunicationOpData>, dataOp);
    MAKE_SHARED_NO_OPERATION(dataTaskS, std::vector<CommunicationTaskData>, dataTask);
    MAKE_SHARED_NO_OPERATION(kfcTaskS, std::vector<KfcTaskData>, kfcTask);
    MAKE_SHARED_NO_OPERATION(kfcOpS, std::vector<KfcOpData>, kfcOp);
    dataInventory.Inject(std::move(dataOpS));
    dataInventory.Inject(std::move(dataTaskS));
    dataInventory.Inject(std::move(kfcOpS));
    dataInventory.Inject(std::move(kfcTaskS));
}

static void CheckEnumValueByTableName(const std::shared_ptr<DBRunner>& dbRunner, const std::string& tableName,
                                      const std::unordered_map<std::string, uint16_t>& enumTable)
{
    using EnumDataFormat = std::vector<std::tuple<uint32_t, std::string>>;
    EnumDataFormat checkData;
    std::string sqlStr = "SELECT id, name FROM " + tableName;
    const uint32_t ID_INDEX = 0;
    const uint32_t NAME_INDEX = 1;
    const uint16_t expectNum = enumTable.size();
    EXPECT_TRUE(dbRunner->QueryData(sqlStr, checkData));
    EXPECT_EQ(expectNum, checkData.size());
    for (auto record : checkData) {
        EXPECT_EQ(std::get<ID_INDEX>(record), enumTable.find(std::get<NAME_INDEX>(record))->second);
    }
}

static void CheckStringId(std::vector<std::tuple<uint64_t, std::string>> data)
{
    const uint16_t stringIdIndex = 0;
    std::vector<uint64_t> stringIds;
    for (auto item : data) {
        stringIds.emplace_back(std::get<stringIdIndex>(item));
    }
    std::sort(stringIds.begin(), stringIds.end());
    for (int i = 0; i < 2; ++i) {
        EXPECT_EQ(stringIds[i], static_cast<uint64_t>(i));
    }
}

TEST_F(DBAssemblerUTest, TestRunApiDataShouldReturnTrueWhenRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    std::shared_ptr<std::vector<ApiData>> dataS;
    auto data = GenerateApiData();
    MAKE_SHARED_NO_OPERATION(dataS, std::vector<ApiData>, data);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    dataInventory.Inject(std::move(dataS), Analysis::Common::HOST_ID);
    EXPECT_TRUE(assembler.Run());

    // start, end, type, globalTid, connectionId, name
    using QueryDataFormat = std::vector<std::tuple<uint64_t, uint64_t, uint16_t,
        uint64_t, uint64_t, uint64_t>>;
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED_NO_OPERATION(dbRunner, DBRunner, GetMsprofDbPath());
    ASSERT_NE(dbRunner, nullptr);
    std::string sqlStr = "SELECT startNs, endNs, type, globalTid, connectionId, name FROM " + TABLE_NAME_CANN_API;
    QueryDataFormat checkData;
    EXPECT_TRUE(dbRunner->QueryData(sqlStr, checkData));
    EXPECT_EQ(1, checkData.size());
    auto start = std::get<0>(checkData[0]);
    uint64_t expectStart = 1717575960208020750;
    EXPECT_EQ(expectStart, start);
}

TEST_F(DBAssemblerUTest, TestRunApiDataShouldReturnFalseWhenReserveFailed)
{
    // start, end, type, globalTid, connectionId, name
    using SaveDataFormat = std::vector<std::tuple<uint64_t, uint64_t, uint16_t,
        uint64_t, uint64_t, uint64_t>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    std::shared_ptr<std::vector<ApiData>> dataS;
    auto data = GenerateApiData();
    MAKE_SHARED_NO_OPERATION(dataS, std::vector<ApiData>, data);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    dataInventory.Inject(std::move(dataS), Analysis::Common::HOST_ID);

    // Reserve failed
    StubReserveFailureForVector<SaveDataFormat>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<SaveDataFormat>();
}

TEST_F(DBAssemblerUTest, TestRunHcclDataShouldReturnTrueWhenRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    InjectHcclData();
    EXPECT_TRUE(assembler.Run());

    uint64_t expectName = IdPool::GetInstance().GetUint64Id("hcom_broadcast__674_0_1");
    // 小算子数据
    // timestampNs, name, globalTaskId, taskType, planeId, groupName, notifyId, rdmaType, srcRank, dstRank,
    // transportType, size, dataType, linkType, opId, isMaster, bandwidth
    using CommunicationTaskDataFormat =
        std::vector<std::tuple<uint64_t, uint64_t, uint64_t, uint64_t, uint32_t, uint64_t, uint64_t, uint64_t, int64_t,
                               int64_t, uint64_t, uint64_t, uint64_t, uint64_t, int64_t, uint16_t, double>>;
    CommunicationTaskDataFormat taskResult;
    std::string sql{"SELECT * FROM " + TABLE_NAME_COMMUNICATION_TASK_INFO};
    std::shared_ptr<DBRunner> msprofDBRunner;
    MAKE_SHARED0_NO_OPERATION(msprofDBRunner, DBRunner, GetMsprofDbPath());
    msprofDBRunner->QueryData(sql, taskResult);
    ASSERT_FALSE(taskResult.empty());
    EXPECT_EQ(std::get<0>(taskResult[0]), 1717575960213957957);
    uint64_t opName = std::get<1>(taskResult[0]);
    EXPECT_EQ(expectName, opName);

    // 大算子数据
    // opName, start, end, connectionId, group_name, opId, relay, retry, data_type, alg_type, count, op_type, deviceId, rank_size
    using CommunicationOpDataFormat = std::vector<std::tuple<uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
        int64_t, int32_t, int32_t, uint64_t, uint64_t, uint64_t, uint64_t, uint16_t, int64_t>>;
    CommunicationOpDataFormat opResult;
    sql = "SELECT * FROM " + TABLE_NAME_COMMUNICATION_OP;
    msprofDBRunner->QueryData(sql, opResult);
    opName = std::get<0>(opResult[0]);
    EXPECT_EQ(expectName, opName);
}

TEST_F(DBAssemblerUTest, TestRunHcclDataShouldReturnFalseWhenReserveFailed)
{
    // 小算子数据
    // timestampNs, name, globalTaskId, taskType, planeId, groupName, notifyId, rdmaType, srcRank, dstRank,
    // transportType, size, dataType, linkType, opId, isMaster, bandwidth
    using CommunicationTaskDataFormat =
        std::vector<std::tuple<uint64_t, uint64_t, uint64_t, uint64_t, uint32_t, uint64_t, uint64_t, uint64_t, int64_t,
                               int64_t, uint64_t, uint64_t, uint64_t, uint64_t, int64_t, uint16_t, double>>;
    // 大算子数据
    // opName, start, end, connectionId, group_name, opId, relay, retry, data_type, alg_type, count, op_type, deviceId,
    // rank_size
    using CommunicationOpDataFormat = std::vector<std::tuple<uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
        int64_t, int32_t, int32_t, uint64_t, uint64_t, uint64_t, uint64_t, uint16_t, int64_t>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    InjectHcclData();
    // Reserve CommunicationTaskDataFormat failed
    StubReserveFailureForVector<CommunicationTaskDataFormat>();
    // Reserve CommunicationOpDataFormat failed
    StubReserveFailureForVector<CommunicationOpDataFormat>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<CommunicationTaskDataFormat>();
    ResetReserveFailureForVector<CommunicationOpDataFormat>();
}

TEST_F(DBAssemblerUTest, TestRunHcclDataShouldSkipInvalidConnectionIdWhenSaveCommOp)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto opData = GenerateOpData();
    CommunicationOpData invalidOp = opData.front();
    invalidOp.connectionId = -1;
    opData.emplace_back(invalidOp);
    opData.emplace_back(invalidOp);
    std::shared_ptr<std::vector<CommunicationOpData>> opDataS;
    MAKE_SHARED_NO_OPERATION(opDataS, std::vector<CommunicationOpData>, opData);
    dataInventory.Inject(std::move(opDataS));

    EXPECT_TRUE(assembler.RunSaver(PROCESSOR_NAME_COMMUNICATION));

    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED0_NO_OPERATION(dbRunner, DBRunner, GetMsprofDbPath());
    ASSERT_NE(dbRunner, nullptr);
    std::vector<std::tuple<int64_t>> rows;
    ASSERT_TRUE(dbRunner->QueryData("SELECT connectionId FROM " + TABLE_NAME_COMMUNICATION_OP, rows));
    ASSERT_EQ(1ul, rows.size());
    EXPECT_EQ(2762, std::get<0>(rows[0]));
}

TEST_F(DBAssemblerUTest, TestRunHcclDataShouldFailWhenAllConnectionIdInvalid)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto opData = GenerateOpData();
    CommunicationOpData invalidOp = opData.front();
    invalidOp.connectionId = -1;
    opData.clear();
    opData.emplace_back(invalidOp);
    opData.emplace_back(invalidOp);
    std::shared_ptr<std::vector<CommunicationOpData>> opDataS;
    MAKE_SHARED_NO_OPERATION(opDataS, std::vector<CommunicationOpData>, opData);
    dataInventory.Inject(std::move(opDataS));

    // 过滤后无可写入数据，由 SaveData 阶段报错暴露；未进入插入阶段，不生成 msprof db 文件
    EXPECT_FALSE(assembler.RunSaver(PROCESSOR_NAME_COMMUNICATION));
    std::vector<std::string> dbFiles = File::GetOriginData(
        File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}), {DB_NAME_MSPROF_DB}, {".json", ".csv"});
    EXPECT_TRUE(dbFiles.empty());
}

TEST_F(DBAssemblerUTest, TestRunHcclDataShouldFailWhenSingleConnectionIdInvalid)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto opData = GenerateOpData();
    opData.front().connectionId = -1;
    std::shared_ptr<std::vector<CommunicationOpData>> opDataS;
    MAKE_SHARED_NO_OPERATION(opDataS, std::vector<CommunicationOpData>, opData);
    dataInventory.Inject(std::move(opDataS));

    // 单条无效记录同样被过滤为空，由 SaveData 阶段报错（旧逻辑下该记录可正常入库）
    EXPECT_FALSE(assembler.RunSaver(PROCESSOR_NAME_COMMUNICATION));
}

TEST_F(DBAssemblerUTest, TestRunHcclDataShouldFailWhenInvalidConnectionIdDiffIterId)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto opData = GenerateOpData();
    CommunicationOpData invalidOp = opData.front();
    invalidOp.connectionId = -1;
    CommunicationOpData anotherIterOp = invalidOp;
    anotherIterOp.iterId = 1;
    opData.clear();
    opData.emplace_back(invalidOp);
    opData.emplace_back(anotherIterOp);
    std::shared_ptr<std::vector<CommunicationOpData>> opDataS;
    MAKE_SHARED_NO_OPERATION(opDataS, std::vector<CommunicationOpData>, opData);
    dataInventory.Inject(std::move(opDataS));

    // 旧逻辑下 iterId 不同则 opId 不同、本可正常入库；过滤后为空由 SaveData 阶段报错
    EXPECT_FALSE(assembler.RunSaver(PROCESSOR_NAME_COMMUNICATION));
}

TEST_F(DBAssemblerUTest, TestRunHcclDataShouldSkipCommTaskTableWhenLevel0)
{
    MOCKER_CPP(&Analysis::Domain::Environment::Context::IsLevel0).stubs().will(returnValue(true));
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    InjectHcclData();

    EXPECT_TRUE(assembler.RunSaver(PROCESSOR_NAME_COMMUNICATION));

    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED0_NO_OPERATION(dbRunner, DBRunner, GetMsprofDbPath());
    ASSERT_NE(dbRunner, nullptr);
    EXPECT_TRUE(dbRunner->CheckTableExists(TABLE_NAME_COMMUNICATION_OP));
    EXPECT_FALSE(dbRunner->CheckTableExists(TABLE_NAME_COMMUNICATION_TASK_INFO));
}

TEST_F(DBAssemblerUTest, TestRunAccPmuDataShouldReturnTrueWhenRunSuccess)
{
    // accId, readBwLevel, writeBwLevel, readOstLevel, writeOstLevel, timestampNs, deviceId
    using AccPmuDataFormat = std::vector<std::tuple<uint16_t, uint32_t, uint32_t,
        uint32_t, uint32_t, uint64_t, uint16_t>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateAccPmuData();
    std::shared_ptr<std::vector<AccPmuData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<AccPmuData>, data);
    dataInventory.Inject<std::vector<AccPmuData>>(std::move(dataS));
    EXPECT_TRUE(assembler.Run());
}

TEST_F(DBAssemblerUTest, TestRunAccPmuDataShouldReturnFalseWhenReserveFailed)
{
    // accId, readBwLevel, writeBwLevel, readOstLevel, writeOstLevel, timestampNs, deviceId
    using SaveDataFormat = std::vector<std::tuple<uint16_t, uint32_t, uint32_t,
        uint32_t, uint32_t, uint64_t, uint16_t>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateAccPmuData();
    std::shared_ptr<std::vector<AccPmuData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<AccPmuData>, data);
    dataInventory.Inject<std::vector<AccPmuData>>(std::move(dataS));
    // Reserve failed
    StubReserveFailureForVector<SaveDataFormat>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<SaveDataFormat>();
}

TEST_F(DBAssemblerUTest, TestRunAicoreFreqDataShouldReturnTrueWhenRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateAicoreFreqData();
    std::shared_ptr<std::vector<LowPowerData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<LowPowerData>, data);
    dataInventory.Inject<std::vector<LowPowerData>>(std::move(dataS));
    EXPECT_TRUE(assembler.Run());

    // deviceId, timestampNs, freq, dieId
    using AicoreFreqDataFormat = std::vector<std::tuple<uint16_t, uint64_t, double, int32_t>>;
    AicoreFreqDataFormat checkData;
    std::shared_ptr<DBRunner> msprofDBRunner;
    MAKE_SHARED0_NO_OPERATION(msprofDBRunner, DBRunner, GetMsprofDbPath());
    ASSERT_NE(msprofDBRunner, nullptr);
    std::string sql = "SELECT deviceId, timestampNs, freq, dieId FROM " + TABLE_NAME_AICORE_FREQ;
    EXPECT_TRUE(msprofDBRunner->QueryData(sql, checkData));
    ASSERT_EQ(1, checkData.size());
    EXPECT_EQ(1, std::get<0>(checkData[0]));
    EXPECT_EQ(236368325745670, std::get<1>(checkData[0]));
    EXPECT_DOUBLE_EQ(50.0, std::get<2>(checkData[0]));
    EXPECT_EQ(1, std::get<3>(checkData[0]));
}

TEST_F(DBAssemblerUTest, TestRunAicoreFreqDataShouldReturnFalseWhenReserveFailed)
{
    // deviceId, timestampNs, freq, dieId
    using SaveDataFormat = std::vector<std::tuple<uint16_t, uint64_t, double, int32_t>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateAicoreFreqData();
    std::shared_ptr<std::vector<LowPowerData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<LowPowerData>, data);
    dataInventory.Inject<std::vector<LowPowerData>>(std::move(dataS));
    // Reserve failed
    StubReserveFailureForVector<SaveDataFormat>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<SaveDataFormat>();
}

TEST_F(DBAssemblerUTest, TestRunDDRDataShouldReturnTrueWhenRunSuccess)
{
    // device_id, timestamp, flux_read, flux_write
    using DDRDataFormat = std::vector<std::tuple<uint32_t, double, double, double>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateDDRData();
    std::shared_ptr<std::vector<DDRData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<DDRData>, data);
    dataInventory.Inject<std::vector<DDRData>>(std::move(dataS));
    EXPECT_TRUE(assembler.Run());
}

TEST_F(DBAssemblerUTest, TestRunDDRDataShouldReturnFalseWhenReserveFailed)
{
    // device_id, timestamp, flux_read, flux_write
    using SaveDataFormat = std::vector<std::tuple<uint16_t, uint64_t, uint64_t, uint64_t>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateDDRData();
    std::shared_ptr<std::vector<DDRData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<DDRData>, data);
    dataInventory.Inject<std::vector<DDRData>>(std::move(dataS));
    // Reserve failed
    StubReserveFailureForVector<SaveDataFormat>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<SaveDataFormat>();
}

TEST_F(DBAssemblerUTest, TestRunEnumDataShouldReturnTrueWhenProcessorRunSuccess)
{
    // 执行enum processor
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(assembler.Run());

    // 校验processor生成的若干表及内容
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED_NO_OPERATION(dbRunner, DBRunner, GetMsprofDbPath());
    ASSERT_NE(dbRunner, nullptr);
    CheckEnumValueByTableName(dbRunner, TABLE_NAME_ENUM_API_TYPE, API_LEVEL_TABLE);
    CheckEnumValueByTableName(dbRunner, TABLE_NAME_ENUM_MODULE, MODULE_NAME_TABLE);
    CheckEnumValueByTableName(dbRunner, TABLE_NAME_ENUM_HCCL_DATA_TYPE, HCCL_DATA_TYPE_TABLE);
    CheckEnumValueByTableName(dbRunner, TABLE_NAME_ENUM_HCCL_LINK_TYPE, HCCL_LINK_TYPE_TABLE);
    CheckEnumValueByTableName(dbRunner, TABLE_NAME_ENUM_HCCL_TRANSPORT_TYPE, HCCL_TRANSPORT_TYPE_TABLE);
    CheckEnumValueByTableName(dbRunner, TABLE_NAME_ENUM_HCCL_RDMA_TYPE, HCCL_RDMA_TYPE_TABLE);
    CheckEnumValueByTableName(dbRunner, TABLE_NAME_MSTX_EVENT_TYPE, MSTX_EVENT_TYPE_TABLE);
}

TEST_F(DBAssemblerUTest, TestRunShouldReturnFalseWhenReserveFailedThenDataIsEmpty)
{
    using SaveDataFormat = std::tuple<uint16_t, std::string>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    StubReserveFailureForElem<SaveDataFormat>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForElem<SaveDataFormat>();
}

TEST_F(DBAssemblerUTest, TestRunHbmDataShouldReturnTrueWhenRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateHbmData();
    std::shared_ptr<std::vector<HbmData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<HbmData>, data);
    dataInventory.Inject<std::vector<HbmData>>(std::move(dataS));
    EXPECT_TRUE(assembler.Run());
}

TEST_F(DBAssemblerUTest, TestRunHbmDataShouldReturnFalseWhenReserveFailed)
{
    // device_id, timestamp, flux_read, flux_write
    using SaveDataFormat = std::vector<std::tuple<uint16_t, uint64_t, uint64_t, uint8_t, uint64_t>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateHbmData();
    std::shared_ptr<std::vector<HbmData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<HbmData>, data);
    dataInventory.Inject<std::vector<HbmData>>(std::move(dataS));
    // Reserve failed
    StubReserveFailureForVector<SaveDataFormat>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<SaveDataFormat>();
}

TEST_F(DBAssemblerUTest, TestRunHostInfoShouldReturnTrueWhenProcessorRunSuccess)
{
    using HostInfoDataFormat = std::vector<std::tuple<std::string, std::string>>;
    std::vector<std::string> hostDirs = {"host"};
    std::string hostUid = "123456789";
    std::string hostName = "localhost";
    MOCKER_CPP(&File::GetFilesWithPrefix).stubs().will(returnValue(hostDirs));
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetHostUid).stubs().will(returnValue(hostUid));
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetHostName).stubs().will(returnValue(hostName));

    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(assembler.RunSaver(PROCESSOR_NAME_HOST_INFO));
    MOCKER_CPP(&File::GetFilesWithPrefix).reset();
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetHostUid).reset();
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetHostName).reset();
    std::shared_ptr<DBRunner> dbRunner;

    MAKE_SHARED_NO_OPERATION(dbRunner, DBRunner, GetMsprofDbPath());
    HostInfoDataFormat checkData;
    HostInfoDataFormat expectData = {
        {hostUid, hostName}
    };
    std::string sqlStr = "SELECT hostUid, hostName FROM " + TABLE_NAME_HOST_INFO;
    ASSERT_NE(dbRunner, nullptr);
    EXPECT_TRUE(dbRunner->QueryData(sqlStr, checkData));
    EXPECT_EQ(expectData, checkData);
}

TEST_F(DBAssemblerUTest, TestRunHostInfoShouldReturnTrueWhenNoHost)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(assembler.Run());
}


TEST_F(DBAssemblerUTest, TestRunHccsDataShouldReturnTrueWhenRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateHccsData();
    std::shared_ptr<std::vector<HccsData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<HccsData>, data);
    dataInventory.Inject<std::vector<HccsData>>(std::move(dataS));
    EXPECT_TRUE(assembler.Run());
}

TEST_F(DBAssemblerUTest, TestRunHccsDataShouldReturnFalseWhenReserveFailed)
{
    // deviceId, timestampNs, txThroughput, rxThroughput
    using SaveDataFormat = std::vector<std::tuple<uint16_t, uint64_t, uint64_t, uint64_t>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateHccsData();
    std::shared_ptr<std::vector<HccsData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<HccsData>, data);
    dataInventory.Inject<std::vector<HccsData>>(std::move(dataS));
    // Reserve failed
    StubReserveFailureForVector<SaveDataFormat>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<SaveDataFormat>();
}


TEST_F(DBAssemblerUTest, TestRunLLcDataShouldReturnTrueWhenRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateLlcData();
    std::shared_ptr<std::vector<LLcData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<LLcData>, data);
    dataInventory.Inject<std::vector<LLcData>>(std::move(dataS));
    EXPECT_TRUE(assembler.Run());
}

TEST_F(DBAssemblerUTest, TestRunLLcDataShouldReturnFalseWhenReserveFailed)
{
    // deviceId, llcID, timestamp, hitRate, throughput, mode
    using SaveDataFormat = std::vector<std::tuple<uint16_t, uint32_t, uint64_t, double, uint64_t, uint64_t>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateLlcData();
    std::shared_ptr<std::vector<LLcData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<LLcData>, data);
    dataInventory.Inject<std::vector<LLcData>>(std::move(dataS));
    // Reserve failed
    StubReserveFailureForVector<SaveDataFormat>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<SaveDataFormat>();
}

TEST_F(DBAssemblerUTest, TestRunMsprofTxDataShouldReturnTrueWhenRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateMsprofTxData();
    std::shared_ptr<std::vector<MsprofTxHostData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<MsprofTxHostData>, data);
    dataInventory.Inject<std::vector<MsprofTxHostData>>(std::move(dataS), Analysis::Common::HOST_ID);
    EXPECT_TRUE(assembler.Run());
}

TEST_F(DBAssemblerUTest, TestRunMsprofTxDataShouldReturnFalseWhenReserveFailed)
{
    // startNs, endNs, eventType, rangeId, category, message, globalTid, endGlobalTid, domainId, connectionId
    using SaveDataFormat = std::vector<std::tuple<uint64_t, uint64_t, uint16_t,
        uint32_t, uint32_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateMsprofTxData();
    std::shared_ptr<std::vector<MsprofTxHostData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<MsprofTxHostData>, data);
    dataInventory.Inject<std::vector<MsprofTxHostData>>(std::move(dataS), Analysis::Common::HOST_ID);
    // Reserve failed
    StubReserveFailureForVector<SaveDataFormat>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<SaveDataFormat>();
}

TEST_F(DBAssemblerUTest, TestRunNpuDataShouldReturnTrueWhenProcessorRunSuccess)
{
    using NpuInfoDataFormat = std::vector<std::tuple<uint32_t, std::string>>;
    using RankDeviceMapFormat = std::vector<std::tuple<int32_t, uint32_t>>;
    std::vector<std::string> deviceDirs = {"device_0", "device_1", "device_2", "device_3", "device_4", "device_5"};
    uint16_t chip0 = 0;
    uint16_t chip1 = 1;
    uint16_t chip4 = 4;
    uint16_t chip5 = 5;
    uint16_t chip7 = 7;
    uint16_t chipX = 20;
    MOCKER_CPP(&File::GetFilesWithPrefix).stubs().will(returnValue(deviceDirs));
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetPlatformVersion)
        .stubs()
        .will(returnValue(chip0))
        .then(returnValue(chip1))
        .then(returnValue(chip4))
        .then(returnValue(chip5))
        .then(returnValue(chip7))
        .then(returnValue(chipX));
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(assembler.RunSaver(PROCESSOR_NAME_NPU_INFO));
    MOCKER_CPP(&File::GetFilesWithPrefix).reset();
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetPlatformVersion).reset();
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED_NO_OPERATION(dbRunner, DBRunner, GetMsprofDbPath());
    NpuInfoDataFormat checkNpuInfoData;
    NpuInfoDataFormat expectNpuInfoData = {
        {0, "Ascend310"},
        {1, "Ascend910A"},
        {2, "Ascend310P"},
        {3, "Ascend910B"},
        {4, "Ascend310B"},
        {5, "UNKNOWN"},
    };
    std::string sqlStr = "SELECT id, name FROM " + TABLE_NAME_NPU_INFO;
    ASSERT_NE(dbRunner, nullptr);
    EXPECT_TRUE(dbRunner->QueryData(sqlStr, checkNpuInfoData));
    EXPECT_EQ(expectNpuInfoData, checkNpuInfoData);

    RankDeviceMapFormat checkRankDeviceMapData;
    RankDeviceMapFormat expectRankDeviceMapData = {
        {-1, 0},
        {-1, 1},
        {-1, 2},
        {-1, 3},
        {-1, 4},
        {-1, 5},
    };
    sqlStr = "SELECT rankId, deviceId FROM " + TABLE_NAME_RANK_DEVICE_MAP;
    EXPECT_TRUE(dbRunner->QueryData(sqlStr, checkRankDeviceMapData));
    EXPECT_EQ(expectRankDeviceMapData, checkRankDeviceMapData);
}

TEST_F(DBAssemblerUTest, TestRunNpuDataShouldReturnTrueWhenNoDevice)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(assembler.Run());
}

TEST_F(DBAssemblerUTest, TestRunNpuMemDataShouldReturnTrueWhenRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateNpuMemData();
    std::shared_ptr<std::vector<NpuMemData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<NpuMemData>, data);
    dataInventory.Inject<std::vector<NpuMemData>>(std::move(dataS));
    EXPECT_TRUE(assembler.Run());
}

TEST_F(DBAssemblerUTest, TestRunNpuMemDataShouldReturnFalseWhenReserveFailed)
{
    // type, ddr, hbm, timestamp, deviceId
    using SaveDataFormat = std::vector<std::tuple<uint64_t, uint64_t, uint64_t, uint64_t, uint16_t>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateNpuMemData();
    std::shared_ptr<std::vector<NpuMemData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<NpuMemData>, data);
    dataInventory.Inject<std::vector<NpuMemData>>(std::move(dataS));
    // Reserve failed
    StubReserveFailureForVector<SaveDataFormat>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<SaveDataFormat>();
}

TEST_F(DBAssemblerUTest, TestRunPCIeDataShouldReturnTrueWhenRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GeneratePCIeData();
    std::shared_ptr<std::vector<PCIeData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<PCIeData>, data);
    dataInventory.Inject<std::vector<PCIeData>>(std::move(dataS));
    EXPECT_TRUE(assembler.Run());
}

TEST_F(DBAssemblerUTest, TestRunPCIeDataShouldReturnFalseWhenReserveFailed)
{
    // deviceId, timestampNs, txPostMin, txPostMax, txPostAvg, txNonpostMin, txNonpostMax, txNonpostAvg,
    // txCplMin, txCplMax, txCplAvg, txNonpostLatencyMin, txNonpostLatencyMax, txNonpostLatencyAvg,
    // rxPostMin, rxPostMax, rxPostAvg, rxNonpostMin, rxNonpostMax, rxNonpostAvg, rxCplMin, rxCplMax, rxCplAvg
    using SaveDataFormat = std::vector<std::tuple<uint16_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
        uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
        uint64_t, uint64_t, uint64_t, uint64_t, uint64_t>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GeneratePCIeData();
    std::shared_ptr<std::vector<PCIeData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<PCIeData>, data);
    dataInventory.Inject<std::vector<PCIeData>>(std::move(dataS));
    // Reserve failed
    StubReserveFailureForVector<SaveDataFormat>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<SaveDataFormat>();
}

TEST_F(DBAssemblerUTest, TestRunSessionTimeInfoShouldReturnTrueWhenProcessorRunSuccess)
{
    using TimeDataFormat = std::vector<std::tuple<uint64_t, uint64_t>>;
    Utils::ProfTimeRecord expectRecord{1715760307197379000, 1715760313397397000, UINT64_MAX};
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    EXPECT_TRUE(assembler.Run());

    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED_NO_OPERATION(dbRunner, DBRunner, GetMsprofDbPath());
    TimeDataFormat checkData;
    TimeDataFormat expectData = {{expectRecord.startTimeNs, expectRecord.endTimeNs}};
    std::string sqlStr = "SELECT startTimeNs, endTimeNs FROM " + TABLE_NAME_SESSION_TIME_INFO;
    ASSERT_NE(dbRunner, nullptr);
    EXPECT_TRUE(dbRunner->QueryData(sqlStr, checkData));
    EXPECT_EQ(expectData, checkData);
}

TEST_F(DBAssemblerUTest, TestRunSessionTimeInfoShouldReturnFalseWhenGetTimeFailed)
{
    using TimeDataFormat = std::vector<std::tuple<uint64_t, uint64_t>>;
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetProfTimeRecordInfo).stubs().will(returnValue(false));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    EXPECT_FALSE(assembler.Run());
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetProfTimeRecordInfo).reset();
}

TEST_F(DBAssemblerUTest, TestRunSocShouldReturnTrueWhenProcessorRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateSocData();
    std::shared_ptr<std::vector<SocBandwidthData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<SocBandwidthData>, data);
    dataInventory.Inject<std::vector<SocBandwidthData>>(std::move(dataS));
    EXPECT_TRUE(assembler.Run());
}

TEST_F(DBAssemblerUTest, TestRunSocShouldReturnFalseWhenGetTimeFailed)
{
    // l2_buffer_bw_level, mata_bw_level, timestamp, deviceId
    using SaveDataFormat = std::vector<std::tuple<uint32_t, uint32_t, uint64_t, uint16_t>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateSocData();
    std::shared_ptr<std::vector<SocBandwidthData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<SocBandwidthData>, data);
    dataInventory.Inject<std::vector<SocBandwidthData>>(std::move(dataS));
    // Reserve failed
    StubReserveFailureForVector<SaveDataFormat>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<SaveDataFormat>();
}

TEST_F(DBAssemblerUTest, TestRunStringIdsShouldReturnTrueWhenProcessorRunSuccess)
{
    using IDS_DATA_FORMAT = std::vector<std::tuple<uint64_t, std::string>>;
    IDS_DATA_FORMAT result;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    IdPool::GetInstance().GetUint64Id("pool");
    IdPool::GetInstance().GetUint64Id("Conv2d");
    EXPECT_TRUE(assembler.Run());

    std::string sql{"SELECT * FROM STRING_IDS"};
    std::shared_ptr<DBRunner> MsprofDBRunner;
    MAKE_SHARED0_NO_OPERATION(MsprofDBRunner, DBRunner, GetMsprofDbPath());
    MsprofDBRunner->QueryData(sql, result);
    CheckStringId(result);
}

TEST_F(DBAssemblerUTest, TestRunStringIdsShouldReturnFalseWhenReserveFailedThenDataIsEmpty)
{
    using TempT = std::tuple<uint64_t, std::string>;
    using ProcessedDataFormat = std::vector<std::tuple<uint64_t, std::string>>;
    StubReserveFailureForVector<ProcessedDataFormat>();
    IdPool::GetInstance().GetUint64Id("pool");
    IdPool::GetInstance().GetUint64Id("Conv2d");
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<ProcessedDataFormat>();
}

TEST_F(DBAssemblerUTest, TestRunSysIOShouldReturnTrueWhenProcessorRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto nicData = GenerateNicData();
    auto roceData = GenerateRoceData();
    std::shared_ptr<std::vector<NicOriginalData>> nicDataS;
    std::shared_ptr<std::vector<RoceOriginalData>> roceDataS;
    MAKE_SHARED0_NO_OPERATION(nicDataS, std::vector<NicOriginalData>, nicData);
    MAKE_SHARED0_NO_OPERATION(roceDataS, std::vector<RoceOriginalData>, roceData);

    dataInventory.Inject(std::move(nicDataS));
    dataInventory.Inject(std::move(roceDataS));
    EXPECT_TRUE(assembler.Run());

    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED_NO_OPERATION(dbRunner, DBRunner, GetMsprofDbPath());
    std::string sqlStrNic = "SELECT deviceId, timestampNs FROM " + TABLE_NAME_NIC;
    std::string sqlStrRoce = "SELECT deviceId, timestampNs FROM " + TABLE_NAME_ROCE;
    ASSERT_NE(dbRunner, nullptr);
    std::vector<std::tuple<uint16_t, uint64_t>> resNic;
    std::vector<std::tuple<uint16_t, uint64_t>> resRoce;
    std::vector<std::tuple<uint16_t, uint64_t>> expectNic = {{1, 236368325745555}};
    std::vector<std::tuple<uint16_t, uint64_t>> expectRoce = {{2, 236368325746666}};

    EXPECT_TRUE(dbRunner->QueryData(sqlStrNic, resNic));
    EXPECT_EQ(expectNic, resNic);

    EXPECT_TRUE(dbRunner->QueryData(sqlStrRoce, resRoce));
    EXPECT_EQ(expectRoce, resRoce);
}

TEST_F(DBAssemblerUTest, TestRunSysIOShouldReturnTrueWhenRoceDataExistButSysIOOriginalDataEmpty)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto emptyData = GenerateEmptyRoceData();
    std::shared_ptr<std::vector<RoceOriginalData>> emptyDataS;
    MAKE_SHARED0_NO_OPERATION(emptyDataS, std::vector<RoceOriginalData>, emptyData);
    // test Run when roceData exist but sysIOOriginalData is empty
    dataInventory.Inject(std::move(emptyDataS));
    EXPECT_TRUE(assembler.Run());
}


TEST_F(DBAssemblerUTest, TestRunSysIOShouldReturnFalseWhenGetTimeFailed)
{
    IdPool::GetInstance().Clear();
    // deviceId, timestamp, bandwidth, rxPacketRate, rxByteRate, rxPackets, rxBytes, rxErrors, rxDropped
    // txPacketRate, txByteRate, txPackets, txBytes, txErrors, txDropped, funcId
    using SysIODataFormat = std::vector<std::tuple<uint16_t, uint64_t, uint64_t, double, double, uint64_t,
        uint64_t, uint64_t, uint64_t, double, double, uint64_t, uint64_t, uint64_t, uint64_t, uint16_t>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto nicData = GenerateNicData();
    std::shared_ptr<std::vector<NicOriginalData>> nicDataS;
    MAKE_SHARED0_NO_OPERATION(nicDataS, std::vector<NicOriginalData>, nicData);
    dataInventory.Inject(std::move(nicDataS));

    // Reserve failed
    StubReserveFailureForVector<SysIODataFormat>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<SysIODataFormat>();
}

TEST_F(DBAssemblerUTest, TestRunShouldReturnTrueWhenDataIsEmpty)
{
    IdPool::GetInstance().Clear();
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    EXPECT_TRUE(assembler.Run());
}

TEST_F(DBAssemblerUTest, TestRunSaveNpuOpMemDataShouldReturnTrueWhenRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateNpuOpMemData();
    std::shared_ptr<std::vector<NpuOpMemData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<NpuOpMemData>, data);
    dataInventory.Inject<std::vector<NpuOpMemData>>(std::move(dataS));
    EXPECT_TRUE(assembler.Run());
}

TEST_F(DBAssemblerUTest, TestRunSaveNpuModuleMemDataShouldReturnTrueWhenRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateNpuModuleMemData();
    std::shared_ptr<std::vector<NpuModuleMemData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<NpuModuleMemData>, data);
    dataInventory.Inject<std::vector<NpuModuleMemData>>(std::move(dataS));
    EXPECT_TRUE(assembler.Run());
}

TEST_F(DBAssemblerUTest, TestRunSaveAscendTaskDataShouldReturnTrueWhenRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateAscendTaskData();
    auto deviceTx = GenerateDeviceTxData();
    std::shared_ptr<std::vector<MsprofTxDeviceData>> txDataS;
    std::shared_ptr<std::vector<AscendTaskData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<AscendTaskData>, data);
    MAKE_SHARED0_NO_OPERATION(txDataS, std::vector<MsprofTxDeviceData>, deviceTx);
    dataInventory.Inject<std::vector<AscendTaskData>>(std::move(dataS));
    dataInventory.Inject<std::vector<MsprofTxDeviceData>>(std::move(txDataS));
    EXPECT_TRUE(assembler.Run());
}

TEST_F(DBAssemblerUTest, TestRunSaveComputeTaskInfoShouldReturnTrueWhenRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateComputeTaskInfo();
    auto kfcStream = GenerateKfcStreamData();
    std::shared_ptr<std::vector<MC2CommInfoData>> kfcStreamS;
    std::shared_ptr<std::vector<TaskInfoData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<TaskInfoData>, data);
    MAKE_SHARED0_NO_OPERATION(kfcStreamS, std::vector<MC2CommInfoData>, kfcStream);
    dataInventory.Inject<std::vector<TaskInfoData>>(std::move(dataS));
    dataInventory.Inject(std::move(kfcStreamS));
    EXPECT_TRUE(assembler.Run());
}

// Host PMU data is stored as three tables: an event dictionary (one row per name/source pair), one
// row per (event, core), and one row per sample. The same event counted on several cores must yield a
// single dictionary row -- repeating the name per core is exactly what the split exists to avoid.
// The dictionary also records what one unit of the value means, because "count" and "ns" cannot be
// added together and the sample table has no room to say which is which.
TEST_F(DBAssemblerUTest, TestRunSaveHostPmuCounterDataKeepsSoftwareProvenance)
{
    auto makeBundle = [](int32_t cpu) {
        Analysis::Domain::PmuCounterBundle bundle;
        bundle.pid = -1;
        bundle.cpu = cpu;
        bundle.intervalNs = 10000000;
        bundle.anchorMonoNs = 1000;
        bundle.anchorEpochNs = 2000;
        bundle.counters.resize(3);
        bundle.counters[0].name = "page-faults";
        bundle.counters[0].source = Analysis::Domain::PmuCounterSource::SOFTWARE;
        bundle.counters[0].unit = "count";
        bundle.counters[1].name = "cycles";
        bundle.counters[1].source = Analysis::Domain::PmuCounterSource::GENERIC;
        bundle.counters[1].unit = "count";
        // task-clock is a kernel counter that reports nanoseconds, so its unit must not be "count".
        bundle.counters[2].name = "task-clock";
        bundle.counters[2].source = Analysis::Domain::PmuCounterSource::SOFTWARE;
        bundle.counters[2].unit = "ns";

        Analysis::Domain::PmuCounterSample row0;
        row0.timestampNs = 200;
        row0.values = {7.0, 1000.0, 5000.0};
        // cycles was multiplexed: the kernel counted 500 of a 1000-slot window, so the value above is
        // the scaled 1000 and these fields keep the raw total and the ratio.
        row0.rawValues = {7, 500, 5000};
        row0.timeEnabled = {1000, 1000, 1000};
        row0.timeRunning = {1000, 500, 1000};
        Analysis::Domain::PmuCounterSample row1;
        row1.timestampNs = 400;
        // A nan means "could not be read", which must survive as valid=0 rather than a real 0.
        row1.values = {std::numeric_limits<double>::quiet_NaN(), 2000.0, 6000.0};
        row1.rawValues = {0, 1000, 6000};
        row1.timeEnabled = {1000, 1000, 1000};
        row1.timeRunning = {1000, 500, 1000};
        bundle.samples = {row0, row1};
        return bundle;
    };

    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    std::shared_ptr<std::vector<Analysis::Domain::PmuCounterBundle>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<Analysis::Domain::PmuCounterBundle>,
                              std::vector<Analysis::Domain::PmuCounterBundle>{makeBundle(0), makeBundle(1)});
    dataInventory.Inject<std::vector<Analysis::Domain::PmuCounterBundle>>(std::move(dataS), Analysis::Common::HOST_ID);
    EXPECT_TRUE(assembler.RunSaver(PROCESSOR_NAME_HOST_PMU_COUNTER));

    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED0_NO_OPERATION(dbRunner, DBRunner, GetMsprofDbPath());
    ASSERT_NE(dbRunner, nullptr);

    // Two cores share the same three events, so the dictionary must hold exactly three rows.
    using EventFormat = std::vector<std::tuple<uint64_t, std::string, uint64_t, std::string>>;
    EventFormat eventRows;
    EXPECT_TRUE(dbRunner->QueryData(
        "SELECT eventId, name, source, unit FROM " + TABLE_NAME_HOST_PMU_EVENTS + " ORDER BY eventId", eventRows));
    ASSERT_EQ(3, eventRows.size());
    constexpr size_t EVENTS_NAME_INDEX = 1;
    constexpr size_t EVENTS_SOURCE_INDEX = 2;
    constexpr size_t EVENTS_UNIT_INDEX = 3;
    const uint64_t SOFTWARE_SOURCE = static_cast<uint64_t>(Analysis::Domain::PmuCounterSource::SOFTWARE);
    const uint64_t GENERIC_SOURCE = static_cast<uint64_t>(Analysis::Domain::PmuCounterSource::GENERIC);
    EXPECT_EQ("page-faults", std::get<EVENTS_NAME_INDEX>(eventRows[0]));
    EXPECT_EQ(SOFTWARE_SOURCE, std::get<EVENTS_SOURCE_INDEX>(eventRows[0]));
    EXPECT_EQ("count", std::get<EVENTS_UNIT_INDEX>(eventRows[0]));
    EXPECT_EQ("cycles", std::get<EVENTS_NAME_INDEX>(eventRows[1]));
    EXPECT_EQ(GENERIC_SOURCE, std::get<EVENTS_SOURCE_INDEX>(eventRows[1]));
    EXPECT_EQ("count", std::get<EVENTS_UNIT_INDEX>(eventRows[1]));
    EXPECT_EQ("task-clock", std::get<EVENTS_NAME_INDEX>(eventRows[2]));
    EXPECT_EQ(SOFTWARE_SOURCE, std::get<EVENTS_SOURCE_INDEX>(eventRows[2]));
    EXPECT_EQ("ns", std::get<EVENTS_UNIT_INDEX>(eventRows[2])) << "a time-based counter must not be a count";

    // One row per (event, core): six rows, all pointing at the three dictionary rows.
    using CounterFormat = std::vector<std::tuple<uint64_t, uint64_t, int64_t, int64_t, uint64_t>>;
    CounterFormat counterRows;
    EXPECT_TRUE(dbRunner->QueryData(
        "SELECT counterId, eventId, pid, cpu, intervalNs FROM " + TABLE_NAME_HOST_PMU_COUNTER_INFO + " ORDER BY counterId",
        counterRows));
    ASSERT_EQ(6, counterRows.size());
    constexpr size_t COUNTER_EVENT_ID_INDEX = 1;
    constexpr size_t COUNTER_PID_INDEX = 2;
    constexpr size_t COUNTER_CPU_INDEX = 3;
    constexpr size_t COUNTER_INTERVAL_INDEX = 4;
    constexpr size_t EVENTS_PER_CORE = 3;
    for (size_t i = 0; i < counterRows.size(); ++i)
    {
        // cpu 0 owns counters 1-3, cpu 1 owns 4-6; each triple points at events 1, 2 then 3.
        EXPECT_EQ((i % EVENTS_PER_CORE) + 1, std::get<COUNTER_EVENT_ID_INDEX>(counterRows[i])) << "counter " << i;
        // The -1 sentinels must be stored as -1, not as their unsigned wraparound.
        EXPECT_EQ(-1, std::get<COUNTER_PID_INDEX>(counterRows[i]));
        EXPECT_EQ(static_cast<int64_t>(i / EVENTS_PER_CORE), std::get<COUNTER_CPU_INDEX>(counterRows[i]));
        EXPECT_EQ(10000000, std::get<COUNTER_INTERVAL_INDEX>(counterRows[i]));
    }

    // Six counters x two samples, with the nan row flagged invalid only where the nan was written.
    using SampleFormat = std::vector<std::tuple<uint64_t, uint64_t, double, uint64_t, uint64_t, uint64_t, uint64_t>>;
    SampleFormat sampleRows;
    EXPECT_TRUE(dbRunner->QueryData(
        "SELECT counterId, timestamp, countValue, valid, rawValue, timeEnabled, timeRunning FROM " +
            TABLE_NAME_HOST_PMU_COUNTER_DATA + " ORDER BY counterId, timestamp",
        sampleRows));
    ASSERT_EQ(12, sampleRows.size());
    constexpr size_t SAMPLE_COUNTER_ID_INDEX = 0;
    constexpr size_t SAMPLE_VALID_INDEX = 3;
    for (size_t i = 0; i < sampleRows.size(); i += 2)
    {
        const uint64_t counterId = std::get<SAMPLE_COUNTER_ID_INDEX>(sampleRows[i]);
        // Only the page-faults column carried a nan, and page-faults is the first counter of each
        // bundle, so the first of every three counters has an invalid second row.
        const uint64_t expectedSecondRow = (counterId % EVENTS_PER_CORE == 1) ? 0 : 1;
        EXPECT_EQ(1, std::get<SAMPLE_VALID_INDEX>(sampleRows[i])) << "counter " << counterId;
        EXPECT_EQ(expectedSecondRow, std::get<SAMPLE_VALID_INDEX>(sampleRows[i + 1])) << "counter " << counterId;
    }

    // Every valid sample must carry the raw total and both time fields; the raw value is stored as an
    // integer so a counter above 2^53 keeps every digit.
    constexpr size_t SAMPLE_COUNT_VALUE_INDEX = 2;
    constexpr size_t SAMPLE_RAW_VALUE_INDEX = 4;
    constexpr size_t SAMPLE_TIME_ENABLED_INDEX = 5;
    constexpr size_t SAMPLE_TIME_RUNNING_INDEX = 6;
    for (const auto &row : sampleRows)
    {
        const uint64_t counterId = std::get<SAMPLE_COUNTER_ID_INDEX>(row);
        if (std::get<SAMPLE_VALID_INDEX>(row) != 1)
        {
            continue;
        }
        const uint64_t raw = std::get<SAMPLE_RAW_VALUE_INDEX>(row);
        const uint64_t enabled = std::get<SAMPLE_TIME_ENABLED_INDEX>(row);
        const uint64_t running = std::get<SAMPLE_TIME_RUNNING_INDEX>(row);
        EXPECT_NE(0ULL, enabled) << "counter " << counterId;
        EXPECT_NE(0ULL, running) << "counter " << counterId;
        const bool multiplexed = (counterId % EVENTS_PER_CORE == 2);  // cycles is the second of each triple
        if (multiplexed)
        {
            EXPECT_EQ(500ULL, running) << "counter " << counterId;
            EXPECT_GE(raw, 500ULL) << "counter " << counterId;
        }
        const double scaled = std::get<SAMPLE_COUNT_VALUE_INDEX>(row);
        EXPECT_NEAR(scaled, static_cast<double>(raw) * enabled / running, 1e-6) << "counter " << counterId;
    }
}

// A counter that has been enabled but has not accumulated anything yet reports a raw total of 0.
// That is a reading, not a missing one: substituting the scaled value would make
// rawValue * timeEnabled / timeRunning stop matching countValue, the one invariant this table keeps.
TEST_F(DBAssemblerUTest, TestRunSaveHostPmuCounterDataKeepsZeroRawValue)
{
    auto makeBundle = []() {
        Analysis::Domain::PmuCounterBundle bundle;
        bundle.pid = -1;
        bundle.cpu = 0;
        bundle.intervalNs = 10000000;
        bundle.anchorMonoNs = 1000;
        bundle.anchorEpochNs = 2000;
        bundle.counters.resize(1);
        bundle.counters[0].name = "cycles";
        bundle.counters[0].source = Analysis::Domain::PmuCounterSource::GENERIC;
        bundle.counters[0].unit = "count";
        Analysis::Domain::PmuCounterSample row;
        // A timestamp no other case in this file writes, so the query below sees only this row.
        row.timestampNs = 777777;
        row.values = {50.0};
        row.rawValues = {0};
        row.timeEnabled = {500};
        row.timeRunning = {1000};
        bundle.samples = {row};
        return bundle;
    };

    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    std::shared_ptr<std::vector<Analysis::Domain::PmuCounterBundle>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<Analysis::Domain::PmuCounterBundle>,
                              std::vector<Analysis::Domain::PmuCounterBundle>{makeBundle()});
    dataInventory.Inject<std::vector<Analysis::Domain::PmuCounterBundle>>(std::move(dataS), Analysis::Common::HOST_ID);
    EXPECT_TRUE(assembler.RunSaver(PROCESSOR_NAME_HOST_PMU_COUNTER));

    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED0_NO_OPERATION(dbRunner, DBRunner, GetMsprofDbPath());
    ASSERT_NE(dbRunner, nullptr);

    using SampleFormat = std::vector<std::tuple<uint64_t, uint64_t, double, uint64_t, uint64_t, uint64_t, uint64_t>>;
    SampleFormat sampleRows;
    EXPECT_TRUE(dbRunner->QueryData(
        "SELECT counterId, timestamp, countValue, valid, rawValue, timeEnabled, timeRunning FROM " +
            TABLE_NAME_HOST_PMU_COUNTER_DATA + " WHERE timestamp = 777777",
        sampleRows));
    ASSERT_EQ(1, sampleRows.size());
    constexpr size_t COUNT_VALUE_INDEX = 2;
    constexpr size_t VALID_INDEX = 3;
    constexpr size_t RAW_VALUE_INDEX = 4;
    constexpr size_t TIME_ENABLED_INDEX = 5;
    constexpr size_t TIME_RUNNING_INDEX = 6;
    EXPECT_EQ(1ULL, std::get<VALID_INDEX>(sampleRows[0]));
    EXPECT_DOUBLE_EQ(50.0, std::get<COUNT_VALUE_INDEX>(sampleRows[0]));
    EXPECT_EQ(0ULL, std::get<RAW_VALUE_INDEX>(sampleRows[0]))
        << "a raw total of 0 must stay 0 instead of falling back to the scaled value";
    EXPECT_EQ(500ULL, std::get<TIME_ENABLED_INDEX>(sampleRows[0]));
    EXPECT_EQ(1000ULL, std::get<TIME_RUNNING_INDEX>(sampleRows[0]));
}

TEST_F(DBAssemblerUTest, TestRunSaveHostPmuCounterDataWithoutSamplesSkipsSampleTable)
{
    auto makeBundle = []() {
        Analysis::Domain::PmuCounterBundle bundle;
        bundle.pid = -1;
        bundle.cpu = 0;
        bundle.intervalNs = 10000000;
        bundle.anchorMonoNs = 1000;
        bundle.anchorEpochNs = 2000;
        bundle.counters.resize(1);
        bundle.counters[0].name = "cycles";
        bundle.counters[0].source = Analysis::Domain::PmuCounterSource::GENERIC;
        bundle.counters[0].unit = "count";
        // No samples: the parser keeps the bundle so the CPU still appears as collected.
        return bundle;
    };

    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    std::shared_ptr<std::vector<Analysis::Domain::PmuCounterBundle>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<Analysis::Domain::PmuCounterBundle>,
                              std::vector<Analysis::Domain::PmuCounterBundle>{makeBundle()});
    dataInventory.Inject<std::vector<Analysis::Domain::PmuCounterBundle>>(std::move(dataS), Analysis::Common::HOST_ID);
    EXPECT_TRUE(assembler.RunSaver(PROCESSOR_NAME_HOST_PMU_COUNTER));

    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED0_NO_OPERATION(dbRunner, DBRunner, GetMsprofDbPath());
    ASSERT_NE(dbRunner, nullptr);

    // The counter dictionary and instance table are still written from the definitions.
    using CounterFormat = std::vector<std::tuple<uint64_t, uint64_t, int64_t, int64_t, uint64_t>>;
    CounterFormat counterRows;
    EXPECT_TRUE(dbRunner->QueryData(
        "SELECT counterId, eventId, pid, cpu, intervalNs FROM " + TABLE_NAME_HOST_PMU_COUNTER_INFO, counterRows));
    ASSERT_EQ(1, counterRows.size());

    // No sample is written, so the sample table is not created either: the saver must still succeed instead
    // of failing on an index for a missing table.
    EXPECT_FALSE(dbRunner->CheckTableExists(TABLE_NAME_HOST_PMU_COUNTER_DATA));
}

TEST_F(DBAssemblerUTest, TestRunSaveMemcpyInfoDataShouldReturnTrueWhenRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateMemcpyInfoData();
    std::shared_ptr<std::vector<MemcpyInfoData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<MemcpyInfoData>, data);
    dataInventory.Inject<std::vector<MemcpyInfoData>>(std::move(dataS));
    EXPECT_TRUE(assembler.Run());
}

TEST_F(DBAssemblerUTest, TestRunSaveMemcpyInfoDataShouldReturnFalseWhenReserveFailedThenDataIsEmpty)
{
    using ProcessedDataFormat = std::vector<std::tuple<uint64_t, uint64_t, uint16_t>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateMemcpyInfoData();
    std::shared_ptr<std::vector<MemcpyInfoData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<MemcpyInfoData>, data);
    dataInventory.Inject<std::vector<MemcpyInfoData>>(std::move(dataS));
    StubReserveFailureForVector<ProcessedDataFormat>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<ProcessedDataFormat>();
}

TEST_F(DBAssemblerUTest, TestRunAssemblerShouldReturnFalseWhenProfPathIsEmpty)
{
    auto assembler = DBAssembler("", File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_FALSE(assembler.Run());
}


TEST_F(DBAssemblerUTest, TestSaveMetaDataShouldReturnFalseWhenReserveFailed)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    using DataFormat = std::vector<std::tuple<std::string, std::string>>;
    StubReserveFailureForVector<DataFormat>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<DataFormat>();
}

TEST_F(DBAssemblerUTest, TestSaveNpuOpMemDataShouldReturnFalseWhenReserveFailed)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    using NpuOpMemDataFormat = std::vector<std::tuple<uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
                                                      uint64_t, uint64_t, uint64_t, uint16_t>>;
    std::vector<NpuOpMemData> res;
    NpuOpMemData data;
    res.push_back(data);
    std::shared_ptr<std::vector<NpuOpMemData>> dataSave;
    MAKE_SHARED0_NO_OPERATION(dataSave, std::vector<NpuOpMemData>, res);
    dataInventory.Inject<std::vector<NpuOpMemData>>(std::move(dataSave));
    StubReserveFailureForVector<NpuOpMemDataFormat>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<NpuOpMemDataFormat>();
}

TEST_F(DBAssemblerUTest, TestSaveComputeTaskInfoShouldReturnFalseWhenReserveFailed)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    using ComputeTaskInfoFormat = std::vector<std::tuple<uint64_t, uint64_t, uint32_t, uint32_t,
                                                         uint64_t, uint64_t, uint64_t, uint64_t,
                                                         uint64_t, uint64_t, uint64_t, uint64_t,
                                                         uint64_t, uint64_t, uint64_t, uint64_t, uint64_t>>;
    std::vector<TaskInfoData> res;
    TaskInfoData data;
    res.push_back(data);
    std::shared_ptr<std::vector<TaskInfoData>> dataSave;
    MAKE_SHARED0_NO_OPERATION(dataSave, std::vector<TaskInfoData>, res);
    dataInventory.Inject<std::vector<TaskInfoData>>(std::move(dataSave));
    StubReserveFailureForVector<ComputeTaskInfoFormat>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<ComputeTaskInfoFormat>();
}

TEST_F(DBAssemblerUTest, TestSaveAscendTaskDataShouldReturnFalseWhenReserveFailed)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    using ascendTaskDataFormat = std::vector<std::tuple<uint64_t, uint64_t, uint32_t, int64_t, uint64_t,
                                                       uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t>>;
    std::vector<AscendTaskData> res;
    AscendTaskData data;
    res.push_back(data);
    std::shared_ptr<std::vector<AscendTaskData>> dataSave;
    MAKE_SHARED0_NO_OPERATION(dataSave, std::vector<AscendTaskData>, res);
    dataInventory.Inject<std::vector<AscendTaskData>>(std::move(dataSave));
    StubReserveFailureForVector<ascendTaskDataFormat>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<ascendTaskDataFormat>();
}

TEST_F(DBAssemblerUTest, TestRunSaveTaskPmuDataShouldReturnTrueWhenRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateUnifiedTaskPmuData();
    std::shared_ptr<std::vector<UnifiedTaskPmu>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<UnifiedTaskPmu>, data);
    dataInventory.Inject<std::vector<UnifiedTaskPmu>>(std::move(dataS));
    EXPECT_TRUE(assembler.Run());

    // 读回校验：TASK_PMU_INFO 表列为 timestampNs, globalTaskId, name(header), value
    using TaskPmuResultFormat = std::vector<std::tuple<uint64_t, uint64_t, uint64_t, double>>;
    TaskPmuResultFormat result;
    std::string sql{"SELECT * FROM " + TABLE_NAME_TASK_PMU_INFO};
    std::shared_ptr<DBRunner> msprofDBRunner;
    MAKE_SHARED0_NO_OPERATION(msprofDBRunner, DBRunner, GetMsprofDbPath());
    EXPECT_TRUE(msprofDBRunner->QueryData(sql, result));
    ASSERT_EQ(result.size(), data.size());
    EXPECT_EQ(std::get<0>(result[0]), data[0].timestamp);
    EXPECT_EQ(std::get<2>(result[0]), IdPool::GetInstance().GetUint64Id(data[0].header));
    EXPECT_DOUBLE_EQ(std::get<3>(result[0]), data[0].value);
}

TEST_F(DBAssemblerUTest, TestRunSaveSamplePmuTimelineDataShouldReturnTrueWhenRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateUnifiedSampleTimelinePmuData();
    std::shared_ptr<std::vector<UnifiedSampleTimelinePmu>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<UnifiedSampleTimelinePmu>, data);
    dataInventory.Inject<std::vector<UnifiedSampleTimelinePmu>>(std::move(dataS));
    EXPECT_TRUE(assembler.Run());
}

TEST_F(DBAssemblerUTest, TestRunSaveSamplePmuSummaryDataShouldReturnTrueWhenRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateUnifiedSampleSummaryPmuData();
    std::shared_ptr<std::vector<UnifiedSampleSummaryPmu>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<UnifiedSampleSummaryPmu>, data);
    dataInventory.Inject<std::vector<UnifiedSampleSummaryPmu>>(std::move(dataS));
    EXPECT_TRUE(assembler.Run());
}

TEST_F(DBAssemblerUTest, TestRunSaveTaskPmuDataShouldReturnFalseWhenReserveFailedThenDataIsEmpty)
{
    // 与 SaveTaskPmuData 中 PTFormat 保持一致：timestampNs, globalTaskId, name(header), value
    using PTFormat = std::vector<std::tuple<uint64_t, uint64_t, uint64_t, double>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateUnifiedTaskPmuData();
    std::shared_ptr<std::vector<UnifiedTaskPmu>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<UnifiedTaskPmu>, data);
    dataInventory.Inject<std::vector<UnifiedTaskPmu>>(std::move(dataS));
    StubReserveFailureForVector<PTFormat>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<PTFormat>();
}

TEST_F(DBAssemblerUTest, TestRunSaveSamplePmuTimelineDataShouldReturnFalseWhenReserveFailedThenDataIsEmpty)
{
    using PSTFormat = std::vector<std::tuple<uint16_t, uint64_t, uint64_t, double, double, uint16_t, uint64_t>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateUnifiedSampleTimelinePmuData();
    std::shared_ptr<std::vector<UnifiedSampleTimelinePmu>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<UnifiedSampleTimelinePmu>, data);
    dataInventory.Inject<std::vector<UnifiedSampleTimelinePmu>>(std::move(dataS));
    StubReserveFailureForVector<PSTFormat>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<PSTFormat>();
}

TEST_F(DBAssemblerUTest, TestRunSaveSamplePmuSummaryDataShouldReturnFalseWhenReserveFailedThenDataIsEmpty)
{
    using PSSFormat = std::vector<std::tuple<uint16_t, uint64_t, double, uint16_t, uint64_t>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateUnifiedSampleSummaryPmuData();
    std::shared_ptr<std::vector<UnifiedSampleSummaryPmu>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<UnifiedSampleSummaryPmu>, data);
    dataInventory.Inject<std::vector<UnifiedSampleSummaryPmu>>(std::move(dataS));
    StubReserveFailureForVector<PSSFormat>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<PSSFormat>();
}

TEST_F(DBAssemblerUTest, TestRunSaveTaskPmuDataShouldReturnTrueWhenTaskPmuDataIsNotExist)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(assembler.Run());
}

TEST_F(DBAssemblerUTest, TestRunSaveSamplePmuTimelineDataShouldReturnTrueWhenSamplePmuTimelineDataIsNotExist)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(assembler.Run());
}

TEST_F(DBAssemblerUTest, TestRunSaveSamplePmuSummaryDataShouldReturnTrueWhenSamplePmuSummaryDataIsNotExist)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(assembler.Run());
}

TEST_F(DBAssemblerUTest, TestRunSaveCpuUsageDataShouldReturnFalseWhenReserveFailedThenDataIsEmpty)
{
    using format = std::vector<std::tuple<uint64_t, uint64_t, double>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateCpuUsageData();
    std::shared_ptr<std::vector<CpuUsageData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<CpuUsageData>, data);
    dataInventory.Inject<std::vector<CpuUsageData>>(std::move(dataS), Analysis::Common::HOST_ID);
    StubReserveFailureForVector<format>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<format>();
}

TEST_F(DBAssemblerUTest, TestRunSaveCpuUsageDataShouldReturnTrueWhenRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateCpuUsageData();
    std::shared_ptr<std::vector<CpuUsageData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<CpuUsageData>, data);
    dataInventory.Inject<std::vector<CpuUsageData>>(std::move(dataS), Analysis::Common::HOST_ID);
    EXPECT_TRUE(assembler.Run());
}

TEST_F(DBAssemblerUTest, TestRunSaveHostMemUsageDataShouldReturnFalseWhenReserveFailedThenDataIsEmpty)
{
    using format = std::vector<std::tuple<uint64_t, double>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateHostMemUsageData();
    std::shared_ptr<std::vector<MemUsageData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<MemUsageData>, data);
    dataInventory.Inject<std::vector<MemUsageData>>(std::move(dataS), Analysis::Common::HOST_ID);
    StubReserveFailureForVector<format>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<format>();
}

TEST_F(DBAssemblerUTest, TestRunSaveHostMemUsageDataShouldReturnTrueWhenRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateHostMemUsageData();
    std::shared_ptr<std::vector<MemUsageData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<MemUsageData>, data);
    dataInventory.Inject<std::vector<MemUsageData>>(std::move(dataS), Analysis::Common::HOST_ID);
    EXPECT_TRUE(assembler.Run());
}

TEST_F(DBAssemblerUTest, TestRunSaveHostDiskUsageDataShouldReturnFalseWhenReserveFailedThenDataIsEmpty)
{
    using format = std::vector<std::tuple<uint64_t, double, double, double>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateHostDiskUsageData();
    std::shared_ptr<std::vector<DiskUsageData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<DiskUsageData>, data);
    dataInventory.Inject<std::vector<DiskUsageData>>(std::move(dataS), Analysis::Common::HOST_ID);
    StubReserveFailureForVector<format>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<format>();
}

TEST_F(DBAssemblerUTest, TestRunSaveHostDiskUsageDataShouldReturnTrueWhenRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateHostDiskUsageData();
    std::shared_ptr<std::vector<DiskUsageData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<DiskUsageData>, data);
    dataInventory.Inject<std::vector<DiskUsageData>>(std::move(dataS), Analysis::Common::HOST_ID);
    EXPECT_TRUE(assembler.Run());
}

TEST_F(DBAssemblerUTest, TestRunSaveHostNetworkUsageDataShouldReturnFalseWhenReserveFailedThenDataIsEmpty)
{
    using format = std::vector<std::tuple<uint64_t, double, double>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateHostNetWorkUsageData();
    std::shared_ptr<std::vector<NetWorkUsageData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<NetWorkUsageData>, data);
    dataInventory.Inject<std::vector<NetWorkUsageData>>(std::move(dataS), Analysis::Common::HOST_ID);
    StubReserveFailureForVector<format>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<format>();
}

TEST_F(DBAssemblerUTest, TestRunSaveHostNetworkUsageDataShouldReturnTrueWhenRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateHostNetWorkUsageData();
    std::shared_ptr<std::vector<NetWorkUsageData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<NetWorkUsageData>, data);
    dataInventory.Inject<std::vector<NetWorkUsageData>>(std::move(dataS), Analysis::Common::HOST_ID);
    EXPECT_TRUE(assembler.Run());
}

TEST_F(DBAssemblerUTest, TestRunSaveOSRuntimeApiDataShouldReturnFalseWhenReserveFailedThenDataIsEmpty)
{
    using format = std::vector<std::tuple<uint64_t, uint64_t, uint64_t, uint64_t>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateOSRuntimeApiData();
    std::shared_ptr<std::vector<OSRuntimeApiData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<OSRuntimeApiData>, data);
    dataInventory.Inject<std::vector<OSRuntimeApiData>>(std::move(dataS), Analysis::Common::HOST_ID);
    StubReserveFailureForVector<format>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<format>();
}

TEST_F(DBAssemblerUTest, TestRunSaveOSRuntimeApiDataShouldReturnTrueWhenRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateOSRuntimeApiData();
    std::shared_ptr<std::vector<OSRuntimeApiData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<OSRuntimeApiData>, data);
    dataInventory.Inject<std::vector<OSRuntimeApiData>>(std::move(dataS), Analysis::Common::HOST_ID);
    EXPECT_TRUE(assembler.Run());
}

TEST_F(DBAssemblerUTest, TestRunNetDevStatDataShouldReturnFalseWhenReserveFailed)
{
    // deviceId, timestampNs, macTxPfcPkt, macRxPfcPkt, macTxByte, macTxBandwidth,
    // macRxByte, macRxBandwidth, macTxBadByte, macRxBadByte, roceTxPkt, roceRxPkt, roceTxErrPkt, roceRxErrPkt,
    // roceTxCnpPkt, roceRxCnpPkt, roceNewPktRty, nicTxByte, nicTxBandwidth, nicRxByte, nicRxBandwidth
    using NetDevStatEventDataFormat =
        std::vector<std::tuple<uint16_t, uint64_t, uint64_t, uint64_t, uint64_t, double,
                               uint64_t, double, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
                               uint64_t, uint64_t, uint64_t, uint64_t, double, uint64_t, double>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    // Empty data
    EXPECT_TRUE(assembler.Run());
    auto data = GenerateNetDevStatsData();
    std::shared_ptr<std::vector<NetDevStatsEventData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<NetDevStatsEventData>, data);
    dataInventory.Inject<std::vector<NetDevStatsEventData>>(std::move(dataS));
    // Reserve failed
    StubReserveFailureForVector<NetDevStatEventDataFormat>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<NetDevStatEventDataFormat>();
}

TEST_F(DBAssemblerUTest, TestRunSaveNetDevStatsDataFailsOnEmptyInput)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    ASSERT_TRUE(dataInventory.Inject(std::make_shared<std::vector<NetDevStatsEventData>>()));
    EXPECT_FALSE(assembler.RunSaver(PROCESSOR_NAME_NETDEV_STATS));
}

TEST_F(DBAssemblerUTest, TestRunSaveNetDevStatsDataShouldReturnTrueWhenRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateNetDevStatsData();
    std::shared_ptr<std::vector<NetDevStatsEventData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<NetDevStatsEventData>, data);
    dataInventory.Inject<std::vector<NetDevStatsEventData>>(std::move(dataS));
    EXPECT_TRUE(assembler.Run());
}

TEST_F(DBAssemblerUTest, TestRunSaveQosDataShouldReturnTrueWhenReserveFailed)
{
    // deviceId, eventName, bandwidth, timestampNs
    using QosDataFormat = std::vector<std::tuple<uint64_t, uint64_t, uint64_t, uint64_t, int32_t>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateQosData();
    std::shared_ptr<std::vector<QosData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<QosData>, data);
    dataInventory.Inject<std::vector<QosData>>(std::move(dataS));
    // Reserve failed
    StubReserveFailureForVector<QosDataFormat>();
    EXPECT_FALSE(assembler.RunSaver(PROCESSOR_NAME_QOS));
    ResetReserveFailureForVector<QosDataFormat>();
}

TEST_F(DBAssemblerUTest, TestRunSaveQosDataShouldReturnTrueWhenDataNotExistOrRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    // Empty data
    EXPECT_TRUE(assembler.RunSaver(PROCESSOR_NAME_QOS));

    // Run success
    auto data = GenerateQosData();
    std::shared_ptr<std::vector<QosData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<QosData>, data);
    dataInventory.Inject<std::vector<QosData>>(std::move(dataS));
    EXPECT_TRUE(assembler.RunSaver(PROCESSOR_NAME_QOS));
}

TEST_F(DBAssemblerUTest, TestRunSaveQosDataShouldNotOverflowWhenBandwidthExceedsUint32Range)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    QosData qosData;
    qosData.deviceId = 0; // deviceId 0
    qosData.timestamp = 1746706291651036160; // timestamp 1746706291651036160
    qosData.bw1 = 5120; // 5120 MB/s，换算为 Byte/s 后为 5368709120
    qosData.bw2 = 8192; // 8192 MB/s，换算为 Byte/s 后为 8589934592
    std::vector<QosData> data{qosData};
    std::shared_ptr<std::vector<QosData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<QosData>, data);
    dataInventory.Inject<std::vector<QosData>>(std::move(dataS));
    EXPECT_TRUE(assembler.RunSaver(PROCESSOR_NAME_QOS));

    // deviceId, eventName, bandwidth, timestampNs, dieId
    using QosQueryFormat = std::vector<std::tuple<uint64_t, uint64_t, uint64_t, uint64_t, int32_t>>;
    QosQueryFormat checkData;
    std::shared_ptr<DBRunner> msprofDBRunner;
    MAKE_SHARED0_NO_OPERATION(msprofDBRunner, DBRunner, GetMsprofDbPath());
    ASSERT_NE(msprofDBRunner, nullptr);
    // 带宽换算为 Byte/s 后超出 uint32_t 范围，不应发生溢出回绕
    std::string sql = "SELECT deviceId, eventName, bandwidth, timestampNs, dieId FROM " + TABLE_NAME_QOS +
                      " ORDER BY bandwidth";
    EXPECT_TRUE(msprofDBRunner->QueryData(sql, checkData));
    ASSERT_EQ(2, checkData.size()); // sample.json 中 qosEvents 为 2 个事件
    // 通信类按 1000 换算：5 GB = 5e9 B，8 GB = 8e9 B
    EXPECT_EQ(5120000000, std::get<2>(checkData[0]));
    EXPECT_EQ(8192000000, std::get<2>(checkData[1]));
}

TEST_F(DBAssemblerUTest, TestRunSaveDPUDataShouldReturnTrueWhenRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateDPUData();
    std::shared_ptr<std::vector<DPUData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<DPUData>, data);
    dataInventory.Inject<std::vector<DPUData>>(std::move(dataS));
    EXPECT_TRUE(assembler.Run());

    // dpuDeviceId, globalTid, startNs, endNs, globalTaskId, streamId, taskId, opName, args
    using DPUDataFormat = std::vector<std::tuple<uint16_t, uint64_t, uint64_t, uint64_t,
        uint64_t, uint32_t, uint32_t, uint64_t, uint64_t>>;
    DPUDataFormat dpuResult;
    std::shared_ptr<DBRunner> msprofDBRunner;
    MAKE_SHARED0_NO_OPERATION(msprofDBRunner, DBRunner, GetMsprofDbPath());
    ASSERT_NE(msprofDBRunner, nullptr);
    std::string sql = "SELECT dpuDeviceId, globalTid, startNs, endNs, globalTaskId, streamId, taskId, opName, args FROM "
        + TABLE_NAME_DPU_TASK + " ORDER BY startNs";
    EXPECT_TRUE(msprofDBRunner->QueryData(sql, dpuResult));
    ASSERT_EQ(2, dpuResult.size());
    EXPECT_EQ(2, std::get<0>(dpuResult[0]));
    EXPECT_EQ(Contact(1, 123), std::get<1>(dpuResult[0]));  // globalTid = pid(1)<<32 | threadId
    EXPECT_EQ(1717575960208020750, std::get<2>(dpuResult[0]));
    EXPECT_EQ(1717575960208021750, std::get<3>(dpuResult[0]));
    EXPECT_EQ(7, std::get<5>(dpuResult[0]));
    EXPECT_EQ(23, std::get<6>(dpuResult[0]));
    EXPECT_EQ(3, std::get<0>(dpuResult[1]));
    EXPECT_EQ(Contact(1, 124), std::get<1>(dpuResult[1]));  // globalTid = pid(1)<<32 | threadId
    EXPECT_EQ(8, std::get<5>(dpuResult[1]));
    EXPECT_EQ(24, std::get<6>(dpuResult[1]));

    using StringIdFormat = std::vector<std::tuple<uint64_t, std::string>>;
    StringIdFormat stringIds;
    sql = "SELECT id, value FROM " + TABLE_NAME_STRING_IDS;
    EXPECT_TRUE(msprofDBRunner->QueryData(sql, stringIds));
    std::unordered_map<uint64_t, std::string> stringIdMap;
    for (const auto& item : stringIds) {
        stringIdMap[std::get<0>(item)] = std::get<1>(item);
    }

    EXPECT_EQ("dpu_kernel", stringIdMap[std::get<7>(dpuResult[0])]);
    EXPECT_EQ("dpu_hccl", stringIdMap[std::get<7>(dpuResult[1])]);
    const auto& taskArgs = stringIdMap[std::get<8>(dpuResult[0])];
    EXPECT_NE(std::string::npos, taskArgs.find("Thread Id"));
    EXPECT_NE(std::string::npos, taskArgs.find("Task Type"));
    const auto& hcclArgs = stringIdMap[std::get<8>(dpuResult[1])];
    EXPECT_NE(std::string::npos, hcclArgs.find("OP Type"));
    EXPECT_NE(std::string::npos, hcclArgs.find("AI CPU Device Id"));
    EXPECT_NE(std::string::npos, hcclArgs.find("Group Name"));
    EXPECT_NE(std::string::npos, hcclArgs.find("Bandwidth(B/s)"));
    EXPECT_NE(std::string::npos, hcclArgs.find("1024000"));
}

TEST_F(DBAssemblerUTest, TestRunSaveDPUDataShouldUseZeroPidWhenPidMissing)
{
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetPidFromInfoJson).stubs().will(returnValue(0u));
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateDPUData();
    std::shared_ptr<std::vector<DPUData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<DPUData>, data);
    dataInventory.Inject<std::vector<DPUData>>(std::move(dataS));
    EXPECT_TRUE(assembler.Run());

    using DPUDataFormat = std::vector<std::tuple<uint16_t, uint64_t, uint64_t, uint64_t,
        uint64_t, uint32_t, uint32_t, uint64_t, uint64_t>>;
    DPUDataFormat dpuResult;
    std::shared_ptr<DBRunner> msprofDBRunner;
    MAKE_SHARED0_NO_OPERATION(msprofDBRunner, DBRunner, GetMsprofDbPath());
    ASSERT_NE(msprofDBRunner, nullptr);
    std::string sql = "SELECT dpuDeviceId, globalTid, startNs, endNs, globalTaskId, streamId, taskId, opName, args FROM "
        + TABLE_NAME_DPU_TASK + " ORDER BY startNs";
    EXPECT_TRUE(msprofDBRunner->QueryData(sql, dpuResult));
    ASSERT_EQ(2, dpuResult.size());
    EXPECT_EQ(Contact(0, 123), std::get<1>(dpuResult[0]));
    EXPECT_EQ(Contact(0, 124), std::get<1>(dpuResult[1]));
}

TEST_F(DBAssemblerUTest, TestRunSaveDPUDataShouldReturnFalseWhenReserveFailed)
{
    using DPUDataFormat = std::vector<std::tuple<uint16_t, uint64_t, uint64_t, uint64_t,
        uint64_t, uint32_t, uint32_t, uint64_t, uint64_t>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateDPUData();
    std::shared_ptr<std::vector<DPUData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<DPUData>, data);
    dataInventory.Inject<std::vector<DPUData>>(std::move(dataS));

    StubReserveFailureForVector<DPUDataFormat>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<DPUDataFormat>();
}

TEST_F(DBAssemblerUTest, TestRunSaveSIODataShouldReturnTrueWhenRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateSioData();
    std::shared_ptr<std::vector<SioData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<SioData>, data);
    dataInventory.Inject<std::vector<SioData>>(std::move(dataS));
    EXPECT_TRUE(assembler.Run());

    using SioDataFormat = std::vector<std::tuple<uint16_t, uint64_t, uint64_t,
        double, double, double, double, double, double, double, double>>;
    SioDataFormat sioResult;
    std::shared_ptr<DBRunner> msprofDBRunner;
    MAKE_SHARED0_NO_OPERATION(msprofDBRunner, DBRunner, GetMsprofDbPath());
    ASSERT_NE(msprofDBRunner, nullptr);
    std::string sql = "SELECT deviceId, name, timestampNs, rxReq, rxRsp, rxSnp, rxDat, txReq, txRsp, txSnp, txDat FROM "
        + TABLE_NAME_SIO;
    EXPECT_TRUE(msprofDBRunner->QueryData(sql, sioResult));
    ASSERT_EQ(1, sioResult.size());
    EXPECT_EQ(0, std::get<0>(sioResult[0]));
    EXPECT_EQ(1746706291651036160, std::get<2>(sioResult[0]));
    // 通信类按 1000 换算
    EXPECT_DOUBLE_EQ(1.0 * 1000000, std::get<3>(sioResult[0]));
    EXPECT_DOUBLE_EQ(2.0 * 1000000, std::get<4>(sioResult[0]));
    EXPECT_DOUBLE_EQ(8.0 * 1000000, std::get<10>(sioResult[0]));

    using StringIdFormat = std::vector<std::tuple<uint64_t, std::string>>;
    StringIdFormat stringIds;
    sql = "SELECT id, value FROM " + TABLE_NAME_STRING_IDS;
    EXPECT_TRUE(msprofDBRunner->QueryData(sql, stringIds));
    std::unordered_map<uint64_t, std::string> stringIdMap;
    for (const auto& item : stringIds) {
        stringIdMap[std::get<0>(item)] = std::get<1>(item);
    }
    EXPECT_EQ("die 0", stringIdMap[std::get<1>(sioResult[0])]);
}

TEST_F(DBAssemblerUTest, TestRunSaveSIODataShouldReturnFalseWhenReserveFailed)
{
    using SioDataFormat = std::vector<std::tuple<uint16_t, uint64_t, uint64_t,
        double, double, double, double, double, double, double, double>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateSioData();
    std::shared_ptr<std::vector<SioData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<SioData>, data);
    dataInventory.Inject<std::vector<SioData>>(std::move(dataS));

    StubReserveFailureForVector<SioDataFormat>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<SioDataFormat>();
}

TEST_F(DBAssemblerUTest, TestRunSaveUBDataShouldReturnTrueWhenRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateUbData();
    std::shared_ptr<std::vector<UbData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<UbData>, data);
    dataInventory.Inject<std::vector<UbData>>(std::move(dataS));
    EXPECT_TRUE(assembler.Run());

    using UbDataFormat = std::vector<std::tuple<uint16_t, uint16_t, uint64_t, uint64_t, uint64_t>>;
    UbDataFormat ubResult;
    std::shared_ptr<DBRunner> msprofDBRunner;
    MAKE_SHARED0_NO_OPERATION(msprofDBRunner, DBRunner, GetMsprofDbPath());
    ASSERT_NE(msprofDBRunner, nullptr);
    std::string sql = "SELECT deviceId, portId, timestampNs, rxUdmaBind, txUdmaBind FROM " + TABLE_NAME_UB;
    EXPECT_TRUE(msprofDBRunner->QueryData(sql, ubResult));
    ASSERT_EQ(1, ubResult.size());
    EXPECT_EQ(0, std::get<0>(ubResult[0]));
    EXPECT_EQ(3, std::get<1>(ubResult[0]));
    EXPECT_EQ(1746706291651036160, std::get<2>(ubResult[0]));
    // 通信类按 1000 换算：100 MB/s -> 100e6 B/s，200 MB/s -> 200e6 B/s
    EXPECT_EQ(100000000, std::get<3>(ubResult[0]));
    EXPECT_EQ(200000000, std::get<4>(ubResult[0]));
}

TEST_F(DBAssemblerUTest, TestRunSaveUBDataShouldReturnFalseWhenReserveFailed)
{
    using UbDataFormat = std::vector<std::tuple<uint16_t, uint16_t, uint64_t, uint64_t, uint64_t>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateUbData();
    std::shared_ptr<std::vector<UbData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<UbData>, data);
    dataInventory.Inject<std::vector<UbData>>(std::move(dataS));

    StubReserveFailureForVector<UbDataFormat>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<UbDataFormat>();
}

TEST_F(DBAssemblerUTest, TestRunSaveOverlapAnalysisDataShouldReturnTrueWhenRunSuccess)
{
    using OverlapAnalysisDataFormat = std::vector<std::tuple<uint64_t, uint16_t, uint64_t, uint64_t, uint16_t>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateOverlapAnalysisData();
    std::shared_ptr<std::vector<OverlapAnalysisData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<OverlapAnalysisData>, data);
    dataInventory.Inject<std::vector<OverlapAnalysisData>>(std::move(dataS));
    EXPECT_TRUE(assembler.Run());

    OverlapAnalysisDataFormat overlapResult;
    const OverlapAnalysisDataFormat expectResult = {
        std::make_tuple(0, 0, 1000, 3000, static_cast<uint16_t>(OverlapAnalysisType::COMPUTE)),
        std::make_tuple(1, 0, 4000, 7000, static_cast<uint16_t>(OverlapAnalysisType::COMMUNICATION)),
        std::make_tuple(2, 1, 9000, 10000, static_cast<uint16_t>(OverlapAnalysisType::COMM_NOT_OVERLAP_COMP)),
        std::make_tuple(3, 1, 12000, 16000, static_cast<uint16_t>(OverlapAnalysisType::FREE))};
    std::shared_ptr<DBRunner> msprofDBRunner;
    MAKE_SHARED0_NO_OPERATION(msprofDBRunner, DBRunner, GetMsprofDbPath());
    ASSERT_NE(msprofDBRunner, nullptr);
    std::string sql = "SELECT id, deviceId, startNs, endNs, type FROM " + TABLE_NAME_OVERLAP_ANALYSIS +
        " ORDER BY id";
    EXPECT_TRUE(msprofDBRunner->QueryData(sql, overlapResult));
    EXPECT_EQ(expectResult, overlapResult);
}

TEST_F(DBAssemblerUTest, TestRunSaveOverlapAnalysisDataShouldReturnFalseWhenReserveFailed)
{
    using OverlapAnalysisDataFormat = std::vector<std::tuple<uint64_t, uint16_t, uint64_t, uint64_t, uint16_t>>;
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateOverlapAnalysisData();
    std::shared_ptr<std::vector<OverlapAnalysisData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<OverlapAnalysisData>, data);
    dataInventory.Inject<std::vector<OverlapAnalysisData>>(std::move(dataS));

    StubReserveFailureForVector<OverlapAnalysisDataFormat>();
    EXPECT_FALSE(assembler.Run());
    ResetReserveFailureForVector<OverlapAnalysisDataFormat>();
}

TEST_F(DBAssemblerUTest, TestRunSaveCCUDataShouldReturnTrueWhenRunSuccess)
{
    auto assembler = DBAssembler(PROF, File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH}));
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto data = GenerateCCUData();
    std::shared_ptr<std::vector<CCUMissionTimelineData>> dataS;
    MAKE_SHARED0_NO_OPERATION(dataS, std::vector<CCUMissionTimelineData>, data);
    dataInventory.Inject<std::vector<CCUMissionTimelineData>>(std::move(dataS));
    EXPECT_TRUE(assembler.Run());

    // deviceId, globalTaskId, name, startNs, endNs, args
    using CCUDataFormat = std::vector<std::tuple<uint16_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t>>;
    CCUDataFormat ccuResult;
    std::shared_ptr<DBRunner> msprofDBRunner;
    MAKE_SHARED0_NO_OPERATION(msprofDBRunner, DBRunner, GetMsprofDbPath());
    ASSERT_NE(msprofDBRunner, nullptr);
    std::string sql = "SELECT deviceId, globalTaskId, name, startNs, endNs, args FROM " + TABLE_NAME_CCU +
        " ORDER BY startNs";
    EXPECT_TRUE(msprofDBRunner->QueryData(sql, ccuResult));
    ASSERT_EQ(2, ccuResult.size());
    EXPECT_EQ(0, std::get<0>(ccuResult[0]));
    EXPECT_EQ(1717575960208020750, std::get<3>(ccuResult[0]));
    EXPECT_EQ(1717575960208021750, std::get<4>(ccuResult[0]));
    EXPECT_EQ(1, std::get<0>(ccuResult[1]));
    EXPECT_EQ(1717575960209020750, std::get<3>(ccuResult[1]));
    EXPECT_EQ(1717575960209022750, std::get<4>(ccuResult[1]));

    using StringIdFormat = std::vector<std::tuple<uint64_t, std::string>>;
    StringIdFormat stringIds;
    sql = "SELECT id, value FROM " + TABLE_NAME_STRING_IDS;
    EXPECT_TRUE(msprofDBRunner->QueryData(sql, stringIds));
    std::unordered_map<uint64_t, std::string> stringIdMap;
    for (const auto& item : stringIds) {
        stringIdMap[std::get<0>(item)] = std::get<1>(item);
    }

    EXPECT_EQ(CCU_TIME_TYPE_LOOP_GROUP, stringIdMap[std::get<2>(ccuResult[0])]);
    EXPECT_EQ(CCU_TIME_TYPE_WAIT, stringIdMap[std::get<2>(ccuResult[1])]);
    const auto& loopArgs = stringIdMap[std::get<5>(ccuResult[0])];
    EXPECT_NE(std::string::npos, loopArgs.find("Instruction ID"));
    EXPECT_NE(std::string::npos, loopArgs.find("Die Id"));
    EXPECT_NE(std::string::npos, loopArgs.find("Data Size"));
    EXPECT_NE(std::string::npos, loopArgs.find("Bandwidth (B/s)"));
    EXPECT_NE(std::string::npos, loopArgs.find("Reduce Op Type"));
    EXPECT_NE(std::string::npos, loopArgs.find("Mask"));
    EXPECT_NE(std::string::npos, loopArgs.find("Maximum Delay Channel"));

    const auto& waitArgs = stringIdMap[std::get<5>(ccuResult[1])];
    EXPECT_NE(std::string::npos, waitArgs.find("Notify Instruction ID"));
    EXPECT_NE(std::string::npos, waitArgs.find("\"Notify Rank ID\",\"17,0,17\""));
    EXPECT_EQ(std::string::npos, waitArgs.find("Data Size"));
}

TEST_F(DBAssemblerUTest, ShouldBuildAllSaverNodesAndMakeStringIdsRunLast)
{
    std::vector<TopoNodeId> roots;
    DBAssembler::GetTopologyRoots(GetAllDBJsonKeys(), roots);
    ASSERT_FALSE(roots.empty());

    TopoBuildContext context;
    context.scopeContexts["export"] = std::make_shared<Analysis::Infra::Context>();
    context.scopeContexts["host"] = std::make_shared<Analysis::Infra::Context>();
    DataInventory::GetInstance().Reset();
    context.profPath = PROF;
    context.dbPath = DBAssembler::MakeDBPath(context.profPath);
    RuntimeProcessCollection processes;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(context, roots, processes));

    const RuntimeProcessInfo* apiSaver = nullptr;
    const RuntimeProcessInfo* taskSaver = nullptr;
    const RuntimeProcessInfo* stringIdsSaver = nullptr;
    size_t dbNodeCount = 0;
    for (const auto& process : processes)
    {
        if (process.second.processName.find("DB:") != 0)
        {
            continue;
        }
        if (process.second.processName == "DB:" + PROCESSOR_NAME_API)
        {
            ++dbNodeCount;
            apiSaver = &process.second;
        }
        else if (process.second.processName == "DB:" + PROCESSOR_NAME_TASK)
        {
            ++dbNodeCount;
            taskSaver = &process.second;
        }
        else if (process.second.processName == "DB:" + TABLE_NAME_STRING_IDS)
        {
            stringIdsSaver = &process.second;
        }
        else
        {
            ++dbNodeCount;
        }
    }

    EXPECT_EQ(dbNodeCount + 1, CountUniqueRoots(roots));
    ASSERT_NE(apiSaver, nullptr);
    EXPECT_EQ(apiSaver->processDependence.size(), 1UL);
    EXPECT_EQ(apiSaver->paramTypes.size(), 1UL);
    ASSERT_NE(taskSaver, nullptr);
    EXPECT_EQ(taskSaver->processDependence.size(), 2UL);
    EXPECT_EQ(taskSaver->paramTypes.size(), 2UL);
    ASSERT_NE(stringIdsSaver, nullptr);
    EXPECT_EQ(stringIdsSaver->processDependence.size(), dbNodeCount);
    // STRING_IDS reads the marker injected by the ftrace saver, so it is the only node allowed to run last.
    EXPECT_EQ(stringIdsSaver->paramTypes.size(), 1UL);
    EXPECT_EQ(stringIdsSaver->paramTypes[0], std::type_index(typeid(FtraceTablesSaved)));
}

TEST_F(DBAssemblerUTest, ShouldSaveHostPlatformDataFromDataInventory)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    NumaLevelsHierarchyData hierarchy;
    hierarchy.id = 1;
    hierarchy.title0_id = 2;
    hierarchy.title1_id = 3;
    hierarchy.title2_id = 4;
    NumaMetricsData numaMetric;
    numaMetric.id = 5;
    numaMetric.ts = 6;
    numaMetric.value = 7.5;
    numaMetric.levels_id = 1;
    NumaScalingValuesData scalingValue;
    scalingValue.id = 8;
    scalingValue.level_id = 2;
    scalingValue.max_value = 9.5;
    NumaTitlesNamesData titlesName;
    titlesName.id = 10;
    titlesName.name = "title";
    titlesName.description = "description";
    titlesName.summary_flag = 1;
    titlesName.measurement_unit = "ns";
    titlesName.unique_id = 11;
    HostCoreThreadData thread;
    thread.id = 1;
    thread.tid = 2;
    thread.name = "thread";
    thread.processId = 3;
    thread.startTs = 4;
    thread.endTs = 5;
    HostCoreProcessData process;
    process.id = 3;
    process.pid = 4;
    process.name = "process";
    process.startTs = 5;
    process.endTs = 6;
    HostCoreMetricDescData metricDesc;
    metricDesc.id = 7;
    metricDesc.name = "metric";
    metricDesc.description = "description";
    metricDesc.measurementUnit = "ns";
    HostCoreMetricData metric;
    metric.id = 8;
    metric.timestamp = 9;
    metric.value = 1.5;
    metric.descId = 7;
    metric.tidId = 1;

    ASSERT_TRUE(dataInventory.Inject(std::make_shared<std::vector<NumaLevelsHierarchyData>>(
        std::vector<NumaLevelsHierarchyData>{hierarchy}), Analysis::Common::HOST_ID));
    ASSERT_TRUE(dataInventory.Inject(std::make_shared<std::vector<NumaMetricsData>>(
        std::vector<NumaMetricsData>{numaMetric}), Analysis::Common::HOST_ID));
    ASSERT_TRUE(dataInventory.Inject(std::make_shared<std::vector<NumaScalingValuesData>>(
        std::vector<NumaScalingValuesData>{scalingValue}), Analysis::Common::HOST_ID));
    ASSERT_TRUE(dataInventory.Inject(std::make_shared<std::vector<NumaTitlesNamesData>>(
        std::vector<NumaTitlesNamesData>{titlesName}), Analysis::Common::HOST_ID));
    ASSERT_TRUE(dataInventory.Inject(std::make_shared<std::vector<HostCoreThreadData>>(
        std::vector<HostCoreThreadData>{thread}), Analysis::Common::HOST_ID));
    ASSERT_TRUE(dataInventory.Inject(std::make_shared<std::vector<HostCoreProcessData>>(
        std::vector<HostCoreProcessData>{process}), Analysis::Common::HOST_ID));
    ASSERT_TRUE(dataInventory.Inject(std::make_shared<std::vector<HostCoreMetricDescData>>(
        std::vector<HostCoreMetricDescData>{metricDesc}), Analysis::Common::HOST_ID));
    ASSERT_TRUE(dataInventory.Inject(std::make_shared<std::vector<HostCoreMetricData>>(
        std::vector<HostCoreMetricData>{metric}), Analysis::Common::HOST_ID));

    DBAssembler assembler(PROF, File::PathJoin({PROF, OUTPUT_PATH}));
    ASSERT_TRUE(assembler.RunSaver(PROCESSOR_NAME_HOST_PLATFORM));

    DBRunner dbRunner(GetMsprofDbPath());
    EXPECT_TRUE(dbRunner.CheckTableExists(TABLE_NAME_NUMA_LEVELS_HIERARCHY_NAMES));
    EXPECT_TRUE(dbRunner.CheckTableExists(TABLE_NAME_NUMA_METRICS));
    EXPECT_TRUE(dbRunner.CheckTableExists(TABLE_NAME_NUMA_SCALING_VALUES));
    EXPECT_TRUE(dbRunner.CheckTableExists(TABLE_NAME_NUMA_TITLES_NAMES));
    EXPECT_TRUE(dbRunner.CheckTableExists(TABLE_NAME_HOST_CORE_THREAD));
    EXPECT_TRUE(dbRunner.CheckTableExists(TABLE_NAME_HOST_CORE_PROCESS));
    EXPECT_TRUE(dbRunner.CheckTableExists(TABLE_NAME_HOST_CORE_METRIC_DESC));
    EXPECT_TRUE(dbRunner.CheckTableExists(TABLE_NAME_HOST_CORE_METRIC));
    std::vector<std::tuple<int64_t, int64_t, std::string>> threads;
    ASSERT_TRUE(dbRunner.QueryData("SELECT id, tid, name FROM HOST_CORE_THREAD", threads));
    ASSERT_EQ(threads.size(), 1UL);
    EXPECT_EQ(std::get<2>(threads[0]), "thread");
    std::vector<std::tuple<int64_t, std::string>> processes;
    ASSERT_TRUE(dbRunner.QueryData("SELECT pid, name FROM HOST_CORE_PROCESS", processes));
    ASSERT_EQ(processes.size(), 1UL);
    EXPECT_EQ(std::get<0>(processes[0]), 4);
    std::vector<std::tuple<std::string, std::string>> metricDescs;
    ASSERT_TRUE(dbRunner.QueryData("SELECT description, measurementUnit FROM HOST_CORE_METRIC_DESC", metricDescs));
    ASSERT_EQ(metricDescs.size(), 1UL);
    EXPECT_EQ(std::get<1>(metricDescs[0]), "ns");
    std::vector<std::tuple<int64_t, double, int64_t>> metrics;
    ASSERT_TRUE(dbRunner.QueryData("SELECT ts, value, cpuId FROM HOST_CORE_METRIC", metrics));
    ASSERT_EQ(metrics.size(), 1UL);
    EXPECT_DOUBLE_EQ(std::get<1>(metrics[0]), 1.5);
    std::vector<std::tuple<uint64_t, uint64_t>> hierarchies;
    ASSERT_TRUE(dbRunner.QueryData("SELECT title0Id, title2Id FROM NUMA_LEVELS_HIERARCHY_NAMES", hierarchies));
    ASSERT_EQ(hierarchies.size(), 1UL);
    EXPECT_EQ(std::get<1>(hierarchies[0]), 4U);
    std::vector<std::tuple<uint64_t, double>> numaMetrics;
    ASSERT_TRUE(dbRunner.QueryData("SELECT ts, value FROM NUMA_METRICS", numaMetrics));
    ASSERT_EQ(numaMetrics.size(), 1UL);
    EXPECT_DOUBLE_EQ(std::get<1>(numaMetrics[0]), 7.5);
    std::vector<std::tuple<uint64_t, double>> scalingValues;
    ASSERT_TRUE(dbRunner.QueryData("SELECT levelId, maxValue FROM NUMA_SCALING_VALUES", scalingValues));
    ASSERT_EQ(scalingValues.size(), 1UL);
    EXPECT_DOUBLE_EQ(std::get<1>(scalingValues[0]), 9.5);
    std::vector<std::tuple<std::string, uint64_t>> titlesNames;
    ASSERT_TRUE(dbRunner.QueryData("SELECT measurementUnit, uniqueId FROM NUMA_TITLES_NAMES", titlesNames));
    ASSERT_EQ(titlesNames.size(), 1UL);
    EXPECT_EQ(std::get<0>(titlesNames[0]), "ns");
}

TEST_F(DBAssemblerUTest, ShouldSkipExecutionListNodeWithoutRegistration)
{
    const TopoDefinitionSnapshot snapshot;
    std::vector<TopoNodeId> defaultRoots;
    DBAssembler::GetTopologyRoots(GetAllDBJsonKeys(), defaultRoots);
    std::set<std::string> expectedNames;
    for (const auto& root : defaultRoots)
    {
        expectedNames.insert(root.name);
    }
    ASSERT_EQ(expectedNames.erase("DB:" + PROCESSOR_NAME_API), 1UL);
    TopoNodeRegistry::MutableDefinitions().erase({TopoNodeStage::DATABASE_PERSISTENCE, "DB:" + PROCESSOR_NAME_API});
    std::vector<TopoNodeId> roots;
    DBAssembler::GetTopologyRoots(GetAllDBJsonKeys(), roots);
    ASSERT_FALSE(roots.empty());
    EXPECT_EQ(roots.back().name, "DB:" + TABLE_NAME_STRING_IDS);
    std::set<std::string> actualNames;
    for (const auto& root : roots)
    {
        actualNames.insert(root.name);
    }
    // Only the unregistered saver is removed; every other default root must remain.
    EXPECT_EQ(actualNames, expectedNames);
}

TEST_F(DBAssemblerUTest, ShouldBuildSelectedSaverNodesAndKeepStringIdsLast)
{
    std::vector<TopoNodeId> roots;
    DBAssembler::GetTopologyRoots({"ddr", "hbm"}, roots);
    // The two selected savers, the 4 shared savers every DB export carries, and the StringIds node.
    ASSERT_EQ(roots.size(), 7UL);
    EXPECT_EQ(roots[0].stage, TopoNodeStage::DATABASE_PERSISTENCE);
    EXPECT_EQ(roots[0].name, "DB:" + PROCESSOR_NAME_DDR);
    EXPECT_EQ(roots[1].stage, TopoNodeStage::DATABASE_PERSISTENCE);
    EXPECT_EQ(roots[1].name, "DB:" + PROCESSOR_NAME_HBM);
    EXPECT_EQ(roots.back().stage, TopoNodeStage::FLOW_CONTROL);
    EXPECT_EQ(roots.back().name, "DB:" + TABLE_NAME_STRING_IDS);
}

TEST_F(DBAssemblerUTest, ShouldPlanEverySaverOfASelectedDomain)
{
    std::vector<TopoNodeId> roots;
    DBAssembler::GetTopologyRoots({"ascend_hardware"}, roots);
    // 5 savers of the domain, 4 shared savers, and the StringIds node.
    ASSERT_EQ(roots.size(), 10UL);
    EXPECT_EQ(roots[0].name, "DB:" + PROCESSOR_NAME_TASK);
    EXPECT_EQ(roots[1].name, "DB:" + PROCESSOR_NAME_COMPUTE_TASK_INFO);
    EXPECT_EQ(roots[2].name, "DB:" + PROCESSOR_NAME_MEMCPY_INFO);
    EXPECT_EQ(roots[3].name, "DB:" + PROCESSOR_NAME_TASK_PMU_INFO);
    EXPECT_EQ(roots[4].name, "DB:" + PROCESSOR_NAME_ENUM);
    EXPECT_EQ(roots.back().name, "DB:" + TABLE_NAME_STRING_IDS);

    // A domain covers every table that belongs to it.
    roots.clear();
    DBAssembler::GetTopologyRoots({"npu_mem"}, roots);
    ASSERT_EQ(roots.size(), 8UL);
    EXPECT_EQ(roots[0].name, "DB:" + PROCESSOR_NAME_NPU_MEM);
    EXPECT_EQ(roots[1].name, "DB:" + PROCESSOR_NAME_NPU_OP_MEM);
    EXPECT_EQ(roots[2].name, "DB:" + PROCESSOR_NAME_NPU_MODULE_MEM);
    EXPECT_EQ(roots.back().name, "DB:" + TABLE_NAME_STRING_IDS);

    // Domains are planned independently here, so their shared enum savers repeat until the plan merges them.
    roots.clear();
    DBAssembler::GetTopologyRoots({"ascend_hardware", "cann_api"}, roots);
    ASSERT_EQ(roots.size(), 12UL);
    EXPECT_EQ(CountUniqueRoots(roots), 11UL);
}

TEST_F(DBAssemblerUTest, ShouldRegisterEverySaverOfEveryReportKey)
{
    for (const auto& jsonKey : GetAllDBJsonKeys())
    {
        const auto saverNames = GetDBSaverNames(jsonKey);
        ASSERT_FALSE(saverNames.empty()) << jsonKey;
        for (const auto& saverName : saverNames)
        {
            const TopoNodeId id{TopoNodeStage::DATABASE_PERSISTENCE, "DB:" + saverName};
            EXPECT_NE(TopoNodeRegistry::Find(id), nullptr) << jsonKey << " -> " << saverName;
        }
    }
}

TEST_F(DBAssemblerUTest, ShouldSkipUnsupportedDBReportKey)
{
    std::vector<TopoNodeId> roots;
    DBAssembler::GetTopologyRoots({"ddr", "invalid_process"}, roots);
    // The valid key keeps its saver, the shared savers are added, and the unsupported key is skipped.
    ASSERT_EQ(roots.size(), 6UL);
    EXPECT_EQ(roots[0].name, "DB:" + PROCESSOR_NAME_DDR);
    EXPECT_EQ(roots.back().name, "DB:" + TABLE_NAME_STRING_IDS);
}

// CloseAllDb drops every writer. Destroying one DBAssembler must leave the writer
// registered, and a second insert on the same path must still land in that file.
TEST_F(DBAssemblerUTest, ShouldKeepDbWriterWhenAssemblerIsDestroyed)
{
    std::string output = File::PathJoin(std::vector<std::string>{PROF, OUTPUT_PATH});
    std::string dbPath = File::PathJoin(std::vector<std::string>{output, "msprof_lifetime.db"});
    DBInfo info;
    MAKE_SHARED0_NO_OPERATION(info.database, MsprofDB);
    ASSERT_NE(info.database, nullptr);
    ASSERT_TRUE(info.ConstructDBRunner(dbPath));
    using Row = std::tuple<uint64_t, uint64_t, uint16_t, uint64_t, uint64_t, uint64_t>;
    std::vector<Row> first;
    first.push_back(std::make_tuple(1ULL, 2ULL, static_cast<uint16_t>(3), 4ULL, 5ULL, 6ULL));
    ASSERT_TRUE(SaveData(first, TABLE_NAME_CANN_API, info));
    auto &consumer = DeliverableConsumer::Instance();
    ASSERT_TRUE(consumer.HasDbWriterForTest(dbPath));
    {
        DBAssembler assembler(PROF, output);
    }
    ASSERT_TRUE(consumer.HasDbWriterForTest(dbPath));
    std::vector<Row> second;
    second.push_back(std::make_tuple(7ULL, 8ULL, static_cast<uint16_t>(9), 10ULL, 11ULL, 12ULL));
    EXPECT_TRUE(SaveData(second, TABLE_NAME_CANN_API, info));

    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED_NO_OPERATION(dbRunner, DBRunner, dbPath);
    ASSERT_NE(dbRunner, nullptr);
    std::vector<std::tuple<uint64_t, uint64_t>> rows;
    const std::string sql = "SELECT startNs, endNs FROM " + TABLE_NAME_CANN_API + " ORDER BY startNs";
    ASSERT_TRUE(dbRunner->QueryData(sql, rows));
    ASSERT_EQ(2UL, rows.size());
    EXPECT_EQ(1ULL, std::get<0>(rows[0]));
    EXPECT_EQ(2ULL, std::get<1>(rows[0]));
    EXPECT_EQ(7ULL, std::get<0>(rows[1]));
    EXPECT_EQ(8ULL, std::get<1>(rows[1]));
}

static std::shared_ptr<std::vector<GenericEventBundle>> MakeFtraceBundle(bool duplicateValue)
{
    auto bundles = std::make_shared<std::vector<GenericEventBundle>>(1);
    auto& bundle = bundles->front();
    GenericEventTypeDef type;
    type.typeId = 1;
    type.kernelId = 42;
    type.system = "sched";
    type.name = "event";
    type.formatHash = "quote\"slash\\";
    GenericEventData event;
    event.typeId = type.typeId;
    event.rawTimestamp = 12;
    event.timestamp = 1715760307197379012ULL;
    event.flags = 0;
    const GenericFieldKind kinds[] = {GenericFieldKind::STRING_VALUE, GenericFieldKind::FLOAT_VALUE,
                                      GenericFieldKind::DOUBLE_VALUE, GenericFieldKind::INT_VALUE};
    for (uint32_t index = 0; index < 4; ++index)
    {
        GenericEventTypeField field;
        field.kind = kinds[index];
        field.name = "field" + std::to_string(index);
        field.size = 8;
        type.fields.emplace_back(field);
        GenericEventFieldValue value;
        value.fieldIdx = index;
        value.kind = field.kind;
        value.realVal = 1.25;
        event.values.emplace_back(value);
    }
    if (duplicateValue)
    {
        event.values.push_back(event.values.front());
    }
    bundle.meta.types.emplace_back(std::move(type));
    bundle.events.emplace_back(std::move(event));
    return bundles;
}

TEST_F(DBAssemblerUTest, FtraceSaverWritesTypedValuesAndMarkersAfterStrings)
{
    auto assembler = DBAssembler(PROF, File::PathJoin({PROF, OUTPUT_PATH}));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    // The empty string is the first ID in the shared pool. A ftrace string must still join successfully.
    ASSERT_EQ(0U, IdPool::GetInstance().GetUint64Id(""));
    inventory.Inject(MakeFtraceBundle(false));
    ASSERT_TRUE(assembler.RunSaver(PROCESSOR_NAME_FTRACE_GENERIC_EVENT));

    DBRunner db(GetMsprofDbPath());
    using MetaRow = std::tuple<std::string, std::string>;
    std::vector<MetaRow> markers;
    ASSERT_TRUE(db.QueryData("SELECT name, value FROM META_DATA ORDER BY name", markers));
    EXPECT_EQ((std::vector<MetaRow>{{"ftrace", "1"}, {"ftrace_events_complete", "1"}}), markers);
    std::vector<std::tuple<std::string>> groups;
    ASSERT_TRUE(db.QueryData("SELECT name FROM ENUM_GENERIC_EVENT_GROUP ORDER BY id", groups));
    EXPECT_EQ((std::vector<std::tuple<std::string>>{{"Unknown"}, {"FTrace"}}), groups);
    std::vector<std::tuple<std::string>> extra;
    ASSERT_TRUE(db.QueryData("SELECT data FROM GENERIC_EVENT_TYPES", extra));
    ASSERT_EQ(1U, extra.size());
    const auto json = nlohmann::json::parse(std::get<0>(extra[0]));
    EXPECT_EQ("quote\"slash\\", json["formatHash"].get<std::string>());

    using ValueRow = std::tuple<uint64_t, double, double, uint64_t, std::string>;
    std::vector<ValueRow> rows;
    ASSERT_TRUE(db.QueryData("SELECT d.fieldIdx, d.floatVal, d.doubleVal, d.strId, IFNULL(s.value, 'missing') "
                             "FROM GENERIC_EVENT_DATA d JOIN GENERIC_EVENTS e USING (genericEventId) "
                             "JOIN GENERIC_EVENT_TYPE_FIELDS f ON f.typeId = e.typeId AND f.fieldIdx = d.fieldIdx "
                             "LEFT JOIN STRING_IDS s ON f.type = 4 AND s.id = d.strId ORDER BY d.fieldIdx", rows));
    ASSERT_EQ(4U, rows.size());
    EXPECT_EQ(0U, std::get<3>(rows[0]));
    EXPECT_EQ("", std::get<4>(rows[0]));
    EXPECT_EQ(ValueRow(1, 1.25, 0, 0, "missing"), rows[1]);
    EXPECT_EQ(ValueRow(2, 0, 1.25, 0, "missing"), rows[2]);
    EXPECT_EQ(ValueRow(3, 0, 0, 0, "missing"), rows[3]);
    std::vector<std::tuple<uint64_t>> constraints;
    ASSERT_TRUE(db.QueryData("SELECT count(*) FROM pragma_table_info('GENERIC_EVENT_DATA') "
                             "WHERE [notnull] != 0 OR dflt_value IS NOT NULL", constraints));
    EXPECT_EQ((std::vector<std::tuple<uint64_t>>{{0}}), constraints);
    std::vector<std::tuple<uint64_t>> zeroFilled;
    ASSERT_TRUE(db.QueryData("SELECT count(*) FROM GENERIC_EVENT_DATA WHERE intVal = 0 AND uintVal = 0 AND strId = 0 "
                             "AND (fieldIdx = 1 OR floatVal = 0) AND (fieldIdx = 2 OR doubleVal = 0)", zeroFilled));
    EXPECT_EQ((std::vector<std::tuple<uint64_t>>{{4}}), zeroFilled);
    std::vector<std::tuple<uint64_t>> emptyStrings;
    ASSERT_TRUE(db.QueryData("SELECT count(*) FROM STRING_IDS WHERE value = ''", emptyStrings));
    ASSERT_EQ(1U, emptyStrings.size());
    EXPECT_EQ(1U, std::get<0>(emptyStrings[0]));
    std::vector<std::tuple<uint64_t>> timestamps;
    ASSERT_TRUE(db.QueryData("SELECT timestamp FROM GENERIC_EVENTS", timestamps));
    ASSERT_EQ(1U, timestamps.size());
    EXPECT_EQ(1715760307197379012ULL, std::get<0>(timestamps[0]));
    std::vector<std::tuple<uint64_t>> indexes;
    ASSERT_TRUE(db.QueryData("SELECT count(*) FROM sqlite_master WHERE type='index' AND "
                             "(name LIKE 'GenericEvent%Index' OR name LIKE 'UxGenericEvent%')", indexes));
    ASSERT_EQ(1U, indexes.size());
    EXPECT_EQ(6U, std::get<0>(indexes[0]));
    // (genericEventId, fieldIdx) must be backed by exactly one B-tree: the unique index that also
    // enforces the composite key. A second plain index on the same columns only bloats the file.
    std::vector<std::tuple<std::string>> eventDataIndexes;
    ASSERT_TRUE(db.QueryData(
        "SELECT name FROM sqlite_master WHERE type='index' AND tbl_name='GENERIC_EVENT_DATA' "
        "ORDER BY name",
        eventDataIndexes));
    EXPECT_EQ((std::vector<std::tuple<std::string>>{{"UxGenericEventData"}}), eventDataIndexes);
}

TEST_F(DBAssemblerUTest, FtraceSaverReusesNonemptyStringZeroId)
{
    auto assembler = DBAssembler(PROF, File::PathJoin({PROF, OUTPUT_PATH}));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_EQ(0U, IdPool::GetInstance().GetUint64Id("worker"));
    auto bundles = MakeFtraceBundle(false);
    bundles->front().events.front().values.front().strVal = "worker";
    inventory.Inject(std::move(bundles));
    ASSERT_TRUE(assembler.RunSaver(PROCESSOR_NAME_FTRACE_GENERIC_EVENT));
    DBRunner db(GetMsprofDbPath());
    std::vector<std::tuple<uint64_t, std::string>> strings;
    ASSERT_TRUE(db.QueryData("SELECT strId, value FROM GENERIC_EVENT_DATA "
                             "JOIN STRING_IDS ON strId = id WHERE fieldIdx = 0", strings));
    EXPECT_EQ((std::vector<std::tuple<uint64_t, std::string>>{{0, "worker"}}), strings);
}

TEST_F(DBAssemblerUTest, FtraceSaverSelectsValueColumnByFieldType)
{
    auto assembler = DBAssembler(PROF, File::PathJoin({PROF, OUTPUT_PATH}));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_EQ(0U, IdPool::GetInstance().GetUint64Id("worker"));
    auto bundles = MakeFtraceBundle(false);
    auto& bundle = bundles->front();
    bundle.events.front().values.front().strVal = "worker";
    GenericEventTypeField field;
    field.name = "unsigned";
    field.kind = GenericFieldKind::UINT_VALUE;
    field.size = 8;
    bundle.meta.types.front().fields.emplace_back(field);
    GenericEventFieldValue value;
    value.fieldIdx = 4;
    value.kind = GenericFieldKind::UINT_VALUE;
    bundle.events.front().values.emplace_back(value);
    inventory.Inject(std::move(bundles));
    ASSERT_TRUE(assembler.RunSaver(PROCESSOR_NAME_FTRACE_GENERIC_EVENT));

    DBRunner db(GetMsprofDbPath());
    using TypeRow = std::tuple<uint64_t, std::string>;
    std::vector<TypeRow> types;
    ASSERT_TRUE(db.QueryData("SELECT id, name FROM ENUM_GENERIC_EVENT_FIELD_TYPE ORDER BY id", types));
    EXPECT_EQ((std::vector<TypeRow>{{0, "Signed"}, {1, "Unsigned"}, {2, "Float"},
                                   {3, "Double"}, {4, "String"}}), types);
    std::vector<TypeRow> rows;
    ASSERT_TRUE(db.QueryData(
        "SELECT f.type, CASE f.type WHEN 0 THEN CAST(d.intVal AS TEXT) "
        "WHEN 1 THEN CAST(d.uintVal AS TEXT) WHEN 2 THEN CAST(d.floatVal AS TEXT) "
        "WHEN 3 THEN CAST(d.doubleVal AS TEXT) WHEN 4 THEN s.value END "
        "FROM GENERIC_EVENT_DATA d JOIN GENERIC_EVENTS e USING (genericEventId) "
        "JOIN GENERIC_EVENT_TYPE_FIELDS f ON f.typeId = e.typeId AND f.fieldIdx = d.fieldIdx "
        "LEFT JOIN STRING_IDS s ON f.type = 4 AND s.id = d.strId ORDER BY d.fieldIdx", rows));
    EXPECT_EQ((std::vector<TypeRow>{{4, "worker"}, {2, "1.25"}, {3, "1.25"}, {0, "0"}, {1, "0"}}), rows);
}

TEST_F(DBAssemblerUTest, FtraceSaverFiltersOnlyFieldFailedEvents)
{
    auto assembler = DBAssembler(PROF, File::PathJoin({PROF, OUTPUT_PATH}));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    auto bundles = MakeFtraceBundle(false);
    auto& events = bundles->front().events;
    const auto original = events.front();
    events.clear();
    for (uint32_t flags = 0; flags < 4; ++flags)
    {
        auto event = original;
        event.flags = flags;
        event.rawTimestamp += flags;
        event.timestamp += flags;
        event.values.front().strVal = "status" + std::to_string(flags);
        event.values[1].valid = (flags & FTRACE_EVENT_FLAG_FIELD_FAILED) == 0;
        events.emplace_back(std::move(event));
    }
    inventory.Inject(std::move(bundles));
    ASSERT_TRUE(assembler.RunSaver(PROCESSOR_NAME_FTRACE_GENERIC_EVENT));
    DBRunner db(GetMsprofDbPath());
    std::vector<std::tuple<uint64_t, uint64_t>> accepted;
    ASSERT_TRUE(db.QueryData("SELECT genericEventId, rawTimestamp FROM GENERIC_EVENTS "
                             "ORDER BY genericEventId", accepted));
    EXPECT_EQ((std::vector<std::tuple<uint64_t, uint64_t>>{{1, 12}, {2, 13}}), accepted);
    std::vector<std::tuple<uint64_t, uint64_t>> fields;
    ASSERT_TRUE(db.QueryData("SELECT genericEventId, count(*) FROM GENERIC_EVENT_DATA "
                             "GROUP BY genericEventId ORDER BY genericEventId", fields));
    EXPECT_EQ((std::vector<std::tuple<uint64_t, uint64_t>>{{1, 4}, {2, 4}}), fields);
    std::vector<std::tuple<std::string>> columns;
    ASSERT_TRUE(db.QueryData("SELECT name FROM pragma_table_info('GENERIC_EVENTS') ORDER BY cid", columns));
    EXPECT_EQ((std::vector<std::tuple<std::string>>{{"genericEventId"}, {"rawTimestamp"}, {"timestamp"},
                                                 {"typeId"}, {"globalTid"}, {"cpuId"}}), columns);
    std::vector<std::tuple<std::string>> strings;
    ASSERT_TRUE(db.QueryData("SELECT s.value FROM GENERIC_EVENT_DATA d JOIN STRING_IDS s ON d.strId = s.id "
                             "WHERE fieldIdx = 0 ORDER BY genericEventId", strings));
    EXPECT_EQ((std::vector<std::tuple<std::string>>{{"status0"}, {"status1"}}), strings);
    std::vector<std::tuple<uint64_t>> counts;
    ASSERT_TRUE(db.QueryData("SELECT count(*) FROM STRING_IDS WHERE value IN ('status2', 'status3')", counts));
    EXPECT_EQ((std::vector<std::tuple<uint64_t>>{{0}}), counts);
}

TEST_F(DBAssemblerUTest, FtraceSaverLeavesOnlyPresenceMarkerWhenAllEventsFailFields)
{
    auto assembler = DBAssembler(PROF, File::PathJoin({PROF, OUTPUT_PATH}));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    auto bundles = MakeFtraceBundle(false);
    auto& events = bundles->front().events;
    events.front().flags = FTRACE_EVENT_FLAG_FIELD_FAILED;
    events.front().values.front().valid = false;
    auto incomplete = events.front();
    incomplete.flags |= FTRACE_EVENT_FLAG_INCOMPLETE;
    events.emplace_back(std::move(incomplete));
    inventory.Inject(std::move(bundles));
    ASSERT_TRUE(assembler.RunSaver(PROCESSOR_NAME_FTRACE_GENERIC_EVENT));
    DBRunner db(GetMsprofDbPath());
    std::vector<std::tuple<std::string, std::string>> markers;
    ASSERT_TRUE(db.QueryData("SELECT name, value FROM META_DATA ORDER BY name", markers));
    EXPECT_EQ((std::vector<std::tuple<std::string, std::string>>{{"ftrace", "1"}}), markers);
    EXPECT_EQ(nullptr, inventory.GetPtr<FtraceTablesSaved>());
    std::vector<std::tuple<uint64_t>> tables;
    ASSERT_TRUE(db.QueryData("SELECT count(*) FROM sqlite_master WHERE type = 'table' "
                             "AND name IN ('GENERIC_EVENTS', 'GENERIC_EVENT_DATA')", tables));
    EXPECT_EQ((std::vector<std::tuple<uint64_t>>{{0}}), tables);
}

TEST_F(DBAssemblerUTest, FtraceSaverDoesNotMarkCompletionAfterUniqueIndexFailure)
{
    auto assembler = DBAssembler(PROF, File::PathJoin({PROF, OUTPUT_PATH}));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    inventory.Inject(MakeFtraceBundle(true));
    EXPECT_FALSE(assembler.RunSaver(PROCESSOR_NAME_FTRACE_GENERIC_EVENT));

    DBRunner db(GetMsprofDbPath());
    using MetaRow = std::tuple<std::string, std::string>;
    std::vector<MetaRow> markers;
    ASSERT_TRUE(db.QueryData("SELECT name, value FROM META_DATA ORDER BY name", markers));
    EXPECT_EQ((std::vector<MetaRow>{{"ftrace", "1"}}), markers);
}

TEST_F(DBAssemblerUTest, FtraceSaverLeavesNoMarkersWithoutArtifacts)
{
    auto assembler = DBAssembler(PROF, File::PathJoin({PROF, OUTPUT_PATH}));
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(assembler.RunSaver(PROCESSOR_NAME_FTRACE_GENERIC_EVENT));

    DBRunner db(GetMsprofDbPath());
    std::vector<std::tuple<std::string>> markers;
    ASSERT_TRUE(db.QueryData("SELECT name FROM META_DATA WHERE name IN ('ftrace', 'ftrace_events_complete')", markers));
    EXPECT_TRUE(markers.empty());
}

TEST_F(DBAssemblerUTest, ShouldGenerateTimestampedDbPathUnderOutputDirectory)
{
    const std::string outputDir = File::PathJoin({PROF, OUTPUT_PATH});
    const std::string dbPath = DBAssembler::MakeDBPath(outputDir);
    EXPECT_EQ(File::ParentPath(dbPath), outputDir);
    const std::string fileName = File::BaseName(dbPath);
    EXPECT_EQ(fileName.rfind(DB_NAME_MSPROF_DB + "_", 0), 0UL);
    const size_t suffix = fileName.rfind(".db");
    ASSERT_NE(suffix, std::string::npos);
    EXPECT_EQ(fileName.size() - suffix, 3UL);
}
