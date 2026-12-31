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

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/data_process/ai_task/aicpu_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/api_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/ccu_mission_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/ccu_summary_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/communication_info_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/compute_task_info_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/dpu_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/fusion_op_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/fusion_task_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/hash_init_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/hccl_statistic_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/host_task_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/kfc_task_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/mc2_comm_info_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/memcpy_info_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/metric_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/model_name_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/msproftx_device_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/msproftx_host_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/mstx_resource_name_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/op_statistic_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/overlap_analysis_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/step_trace_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/task_association_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/task_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/unified_pmu_processor.h"
#include "analysis/csrc/domain/data_process/include/data_processor_factory.h"
#include "analysis/csrc/domain/data_process/system/acc_pmu_processor.h"
#include "analysis/csrc/domain/data_process/system/aicore_freq_processor.h"
#include "analysis/csrc/domain/data_process/system/biu_perf_processor.h"
#include "analysis/csrc/domain/data_process/system/block_detail_processor.h"
#include "analysis/csrc/domain/data_process/system/chip_trans_processor.h"
#include "analysis/csrc/domain/data_process/system/ddr_processor.h"
#include "analysis/csrc/domain/data_process/system/dvpp_processor.h"
#include "analysis/csrc/domain/data_process/system/ftrace_generic_event_processor.h"
#include "analysis/csrc/domain/data_process/system/hbm_processor.h"
#include "analysis/csrc/domain/data_process/system/hccs_processor.h"
#include "analysis/csrc/domain/data_process/system/host_platform_processor.h"
#include "analysis/csrc/domain/data_process/system/host_pmu_counter_processor.h"
#include "analysis/csrc/domain/data_process/system/host_usage_processor.h"
#include "analysis/csrc/domain/data_process/system/l2_cache_processor.h"
#include "analysis/csrc/domain/data_process/system/llc_processor.h"
#include "analysis/csrc/domain/data_process/system/low_power_processor.h"
#include "analysis/csrc/domain/data_process/system/netdev_stats_processor.h"
#include "analysis/csrc/domain/data_process/system/npu_mem_processor.h"
#include "analysis/csrc/domain/data_process/system/npu_module_mem_processor.h"
#include "analysis/csrc/domain/data_process/system/npu_op_mem_processor.h"
#include "analysis/csrc/domain/data_process/system/npu_op_mem_rec_summary_processor.h"
#include "analysis/csrc/domain/data_process/system/npu_op_mem_summary_processor.h"
#include "analysis/csrc/domain/data_process/system/page_fault_processor.h"
#include "analysis/csrc/domain/data_process/system/pcie_processor.h"
#include "analysis/csrc/domain/data_process/system/qos_processor.h"
#include "analysis/csrc/domain/data_process/system/sio_processor.h"
#include "analysis/csrc/domain/data_process/system/soc_bandwidth_processor.h"
#include "analysis/csrc/domain/data_process/system/soc_pmu_processor.h"
#include "analysis/csrc/domain/data_process/system/sys_io_processor.h"
#include "analysis/csrc/domain/data_process/system/ub_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_ai_task.h"
#include "analysis/csrc/domain/entities/hal/include/hal_ccu.h"
#include "analysis/csrc/domain/entities/hal/include/hal_dvpp_data.h"
#include "analysis/csrc/domain/entities/hal/include/hal_freq.h"
#include "analysis/csrc/domain/entities/hal/include/hal_hbm.h"
#include "analysis/csrc/domain/entities/hal/include/hal_hccl.h"
#include "analysis/csrc/domain/entities/hal/include/hal_host_ge.h"
#include "analysis/csrc/domain/entities/hal/include/hal_host_hash.h"
#include "analysis/csrc/domain/entities/hal/include/hal_host_runtime.h"
#include "analysis/csrc/domain/entities/hal/include/hal_llc_pcie.h"
#include "analysis/csrc/domain/entities/hal/include/hal_log.h"
#include "analysis/csrc/domain/entities/hal/include/hal_metric.h"
#include "analysis/csrc/domain/entities/hal/include/hal_netdev_stats.h"
#include "analysis/csrc/domain/entities/hal/include/hal_npu_mem.h"
#include "analysis/csrc/domain/entities/hal/include/hal_npu_module_mem.h"
#include "analysis/csrc/domain/entities/hal/include/hal_pmu.h"
#include "analysis/csrc/domain/entities/hal/include/hal_qos.h"
#include "analysis/csrc/domain/entities/hal/include/hal_soc_pmu.h"
#include "analysis/csrc/domain/entities/hal/include/hal_trace.h"
#include "analysis/csrc/domain/entities/hal/include/hal_ub.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/ddr_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/dvpp_data.h"
#include "analysis/csrc/domain/services/association/calculator/hccl/include/hccl_calculator.h"
#include "analysis/csrc/domain/services/association/calculator/hccl/include/kfc_calculator.h"
#include "analysis/csrc/domain/services/calculator/l2_cache/l2_cache_task_calculator.h"

using namespace Analysis::Common;

namespace Analysis
{
namespace Domain
{
#define REGISTER_PROCESSOR(Processor, Name, Mandatory, Dependencies, ...)                       \
    REGISTER_TOPO_NODE_SEQUENCE(typeid(Processor), TOPO_NODE(DATA_PROCESSING, Name), Mandatory, \
                                CreateDataProcessorFactory<Processor>(Name), Dependencies, nullptr, ##__VA_ARGS__)

#define REGISTER_PROCESSOR_WITH_DATA(Processor, Name, Mandatory, Dependencies, ...) \
    REGISTER_PROCESSOR(Processor, Name, Mandatory, Dependencies);                   \
    REGISTER_TOPO_NODE_DEPENDENT_DATA(TOPO_NODE(DATA_PROCESSING, Name), __VA_ARGS__)

// host 全局数据（GeHashMap / StreamMap）已由 HOST 阶段的 LoadHostGlobalData 单例节点统一加载并注册；
// HASH_INIT 节点等待该节点，作为下游依赖锚点保留（不再自行加载/注册）。
// 它要校验这两类数据的存在性，因此必须把它们声明为依赖数据（否则 LoadHostGlobalData 跑完就被当作无用数据回收）。
REGISTER_PROCESSOR_WITH_DATA(HashInitProcessor, PROCESSOR_NAME_HASH, true,
                             TOPO_DEPS(TOPO_NODE(HOST_PROCESSING, "LoadHostGlobalData")), GeHashMap, StreamMap);

REGISTER_PROCESSOR_WITH_DATA(ApiProcessor, PROCESSOR_NAME_API, true, TOPO_DEPS(), std::vector<HostApiEventRow>);

// DPU 连线只是可选增强：KfcCalculator 失败/跳过时 DPUProcessor 仍要执行，保证 DPU 基础数据不丢
REGISTER_TOPO_NODE_SEQUENCE(typeid(DPUProcessor), TOPO_NODE(DATA_PROCESSING, PROCESSOR_NAME_DPU), true,
                            CreateDataProcessorFactory<DPUProcessor>(PROCESSOR_NAME_DPU),
                            TOPO_DEPS(TOPO_NODE(DEVICE_PROCESSING, "KfcCalculator")), nullptr, true);
REGISTER_TOPO_NODE_DEPENDENT_DATA(TOPO_NODE(DATA_PROCESSING, PROCESSOR_NAME_DPU), std::vector<DpuTaskTrackRow>,
                                  std::vector<DpuHcclTrackRow>, std::vector<MasterStreamTaskData>,
                                  std::vector<DeviceHcclTask>, std::vector<KfcTaskRecord>);

REGISTER_PROCESSOR_WITH_DATA(CommunicationInfoProcessor, PROCESSOR_NAME_COMMUNICATION, true,
                             TOPO_DEPS(TOPO_NODE(DATA_PROCESSING, PROCESSOR_NAME_HASH),
                                       TOPO_NODE(DEVICE_PERSISTENCE, "DeviceHcclPersistence")),
                             GeHashMap, std::vector<HcclOpRow>, std::vector<HcclTaskRow>, std::vector<KfcTaskRow>,
                             std::vector<KfcOpRow>);

REGISTER_PROCESSOR_WITH_DATA(CCUMissionProcessor, PROCESSOR_NAME_CCU_MISSION, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "CcuPersistence")), std::vector<CcuMissionRow>,
                             std::vector<CcuChannelRow>, std::vector<CcuWaitSignalRow>, std::vector<CcuGroupInfoRow>);

REGISTER_PROCESSOR_WITH_DATA(CCUMissionV62Processor, PROCESSOR_NAME_CCU_MISSION_V62, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "CcuPersistence")), std::vector<CcuChannelV62Row>,
                             std::vector<CcuWaitSignalRow>, std::vector<CcuGroupInfoRow>);

REGISTER_PROCESSOR_WITH_DATA(ComputeTaskInfoProcessor, PROCESSOR_NAME_COMPUTE_TASK_INFO, true,
                             TOPO_DEPS(TOPO_NODE(DATA_PROCESSING, PROCESSOR_NAME_HASH)), GeHashMap,
                             std::vector<HostGeTaskInfoRow>);

REGISTER_PROCESSOR_WITH_DATA(KfcTaskProcessor, PROCESSOR_NAME_KFC_TASK, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "AicpuPersistence")), std::vector<KfcCommTurnRow>,
                             std::vector<KfcComputeTurnRow>);

REGISTER_PROCESSOR_WITH_DATA(MsprofTxDeviceProcessor, PROCESSOR_NAME_DEVICE_TX, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "TsTrackPersistence"),
                                       TOPO_NODE(DEVICE_PERSISTENCE, "StepTracePersistence"),
                                       TOPO_NODE(DEVICE_PERSISTENCE, "AicpuPersistence")),
                             std::vector<StepTraceRow>);

REGISTER_PROCESSOR_WITH_DATA(MsprofTxHostProcessor, PROCESSOR_NAME_MSTX, true, TOPO_DEPS(), MsprofTxHostRows);

REGISTER_PROCESSOR_WITH_DATA(MstxResourceNameProcessor, PROCESSOR_NAME_MSTX_RESOURCE_NAME, false,
                             TOPO_DEPS(TOPO_NODE(DATA_PROCESSING, PROCESSOR_NAME_HASH)), StreamMap, MsprofTxHostRows);

REGISTER_PROCESSOR_WITH_DATA(StepTraceProcessor, PROCESSOR_NAME_STEP_TRACE, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "TracePersistence")),
                             std::vector<TraceAllReduceRow>, std::vector<TraceGetNextRow>,
                             std::vector<TraceTrainingRow>);

REGISTER_PROCESSOR_WITH_DATA(TaskProcessor, PROCESSOR_NAME_TASK, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "AscendTaskPersistence")),
                             std::vector<AscendTaskRow>);

REGISTER_PROCESSOR_WITH_DATA(AccPmuProcessor, PROCESSOR_NAME_ACC_PMU, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "AccPmuPersistence")), std::vector<AccPmuRow>);

REGISTER_PROCESSOR_WITH_DATA(AicoreFreqProcessor, PROCESSOR_NAME_AICORE_FREQ, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "FreqPersistence"),
                                       TOPO_NODE(DEVICE_PERSISTENCE, "LpmInfoPersistence")),
                             std::vector<FreqRow>, std::vector<FreqLpmRow>);

REGISTER_PROCESSOR_WITH_DATA(ChipTransProcessor, PROCESSOR_NAME_CHIP_TRAINS, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "ChipTransPersistence")),
                             std::vector<ChipTransPaLinkRow>, std::vector<ChipTransPcieRow>,
                             std::vector<ChipTransPcieV6Row>);

REGISTER_PROCESSOR_WITH_DATA(DDRProcessor, PROCESSOR_NAME_DDR, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "DdrPersistence")), std::vector<DDRMetricRow>);

REGISTER_PROCESSOR_WITH_DATA(HBMProcessor, PROCESSOR_NAME_HBM, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "HbmPersistence")), std::vector<HbmBandwidthRow>);

REGISTER_PROCESSOR(HCCSProcessor, PROCESSOR_NAME_HCCS, true, TOPO_DEPS());

REGISTER_PROCESSOR_WITH_DATA(NetDevStatsProcessor, PROCESSOR_NAME_NETDEV_STATS, false,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "NetDevStatsPersistence")),
                             std::vector<HalNetDevStatsData>);

REGISTER_PROCESSOR(HostCpuUsageProcessor, PROCESSOR_NAME_CPU_USAGE, true, TOPO_DEPS());

REGISTER_PROCESSOR(HostCpuFreqProcessor, PROCESSOR_NAME_CPU_FREQ, true, TOPO_DEPS());

REGISTER_PROCESSOR(HostMemUsageProcessor, PROCESSOR_NAME_MEM_USAGE, true, TOPO_DEPS());

REGISTER_PROCESSOR(HostDiskUsageProcessor, PROCESSOR_NAME_DISK_USAGE, true, TOPO_DEPS());

REGISTER_PROCESSOR(HostNetworkUsageProcessor, PROCESSOR_NAME_NETWORK_USAGE, true, TOPO_DEPS());

REGISTER_PROCESSOR(OSRuntimeApiProcessor, PROCESSOR_NAME_OSRT_API, true, TOPO_DEPS());

REGISTER_PROCESSOR_WITH_DATA(HostPlatformProcessor, PROCESSOR_NAME_HOST_PLATFORM, true, TOPO_DEPS(),
                             std::vector<NumaLevelsHierarchyData>, std::vector<NumaMetricsData>,
                             std::vector<NumaScalingValuesData>, std::vector<NumaTitlesNamesData>,
                             std::vector<HostCoreThreadData>, std::vector<HostCoreProcessData>,
                             std::vector<HostCoreMetricDescData>, std::vector<HostCoreMetricData>);

REGISTER_PROCESSOR_WITH_DATA(LLcProcessor, PROCESSOR_NAME_LLC, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "LlcPersistence")), std::vector<LlcMetricData>);

REGISTER_PROCESSOR_WITH_DATA(NpuMemProcessor, PROCESSOR_NAME_NPU_MEM, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "NpuMemPersistence")), std::vector<HalNpuMemData>);

REGISTER_PROCESSOR_WITH_DATA(PCIeProcessor, PROCESSOR_NAME_PCIE, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "PciePersistence")), std::vector<HalPcieData>);
REGISTER_PROCESSOR_WITH_DATA(DvppProcessor, PROCESSOR_NAME_DVPP, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "DvppPersistence")), std::vector<DvppReportData>,
                             std::vector<HalDvppData>);

REGISTER_PROCESSOR_WITH_DATA(SioProcessor, PROCESSOR_NAME_SIO, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "SioPersistence")),
                             std::vector<HalSioBandwidthRow>);

REGISTER_PROCESSOR_WITH_DATA(SocBandwidthProcessor, PROCESSOR_NAME_SOC, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "InterSocPersistence")), std::vector<InterSocRow>);

REGISTER_PROCESSOR_WITH_DATA(PageFaultProcessor, PROCESSOR_NAME_PAGE_FAULT, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "SocPmuPersistence")),
                             std::vector<HostGeTaskInfoRow>);
REGISTER_PROCESSOR_WITH_DATA(L2CacheProcessor, PROCESSOR_NAME_L2_CACHE, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "L2CachePersistence")),
                             std::vector<L2CacheSummaryRow>);
REGISTER_PROCESSOR_WITH_DATA(SocPmuProcessor, PROCESSOR_NAME_SOC_PMU, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "SocPmuPersistence")),
                             std::vector<SocPmuSummaryRow>);

REGISTER_PROCESSOR_WITH_DATA(AicpuProcessor, PROCESSOR_NAME_AICPU, true,
                             TOPO_DEPS(TOPO_NODE(DATA_PROCESSING, PROCESSOR_NAME_TASK),
                                       TOPO_NODE(DATA_PROCESSING, PROCESSOR_NAME_COMPUTE_TASK_INFO),
                                       TOPO_NODE(DEVICE_PERSISTENCE, "AicpuPersistence")),
                             std::vector<AscendTaskData>, std::vector<TaskInfoData>);

REGISTER_PROCESSOR_WITH_DATA(NicTimelineProcessor, PROCESSOR_NAME_NIC_TIMELINE, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "SysIoPersistence")), SysIoPersistenceData);

REGISTER_PROCESSOR_WITH_DATA(RoCETimelineProcessor, PROCESSOR_NAME_ROCE_TIMELINE, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "SysIoPersistence")), SysIoPersistenceData);

REGISTER_PROCESSOR_WITH_DATA(NicProcessor, PROCESSOR_NAME_NIC, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "SysIoPersistence")), SysIoPersistenceData);

REGISTER_PROCESSOR_WITH_DATA(RoCEProcessor, PROCESSOR_NAME_ROCE, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "SysIoPersistence")), SysIoPersistenceData);

REGISTER_PROCESSOR_WITH_DATA(NicReportProcessor, PROCESSOR_NAME_NIC_REPORT, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "SysIoPersistence")), SysIoPersistenceData);

REGISTER_PROCESSOR_WITH_DATA(RoCEReportProcessor, PROCESSOR_NAME_ROCE_REPORT, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "SysIoPersistence")), SysIoPersistenceData);

REGISTER_PROCESSOR_WITH_DATA(QosProcessor, PROCESSOR_NAME_QOS, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "QosPersistence")), std::vector<HalQosBwData>,
                             std::vector<QosProfileBwData>);

REGISTER_PROCESSOR_WITH_DATA(MetricProcessor, PROCESSOR_PMU, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "MetricSummaryPersistence")),
                             std::vector<MetricSummaryRow>);

REGISTER_PROCESSOR_WITH_DATA(MemcpyInfoProcessor, PROCESSOR_NAME_MEMCPY_INFO, true, TOPO_DEPS(),
                             std::vector<MemcpyInfoRow>);
// MC2 通信信息：上游 PR !398 只做了 Parser/Dumper C 化，未把 processor 纳入拓扑，导致
// db_assembler（KFC schedule 过滤）与 overlap_analysis_processor（卡/通信重叠）永远拿不到
// std::vector<MC2CommInfoData>，行为与 Python 实现（op_summary_model 用 aicpu_kfc_stream_id
// 过滤 KFC stream）不一致。此处补注册，恢复该能力。
REGISTER_PROCESSOR_WITH_DATA(Mc2CommInfoProcessor, PROCESSOR_MC2_COMM_INFO, true, TOPO_DEPS(),
                             std::vector<Mc2CommInfoRow>);
REGISTER_PROCESSOR(FtraceGenericEventProcessor, PROCESSOR_NAME_FTRACE_GENERIC_EVENT, true, TOPO_DEPS());
REGISTER_PROCESSOR(HostPmuCounterProcessor, PROCESSOR_NAME_HOST_PMU_COUNTER, true, TOPO_DEPS());

REGISTER_PROCESSOR_WITH_DATA(NpuOpMemProcessor, PROCESSOR_NAME_NPU_OP_MEM, true,
                             TOPO_DEPS(TOPO_NODE(DATA_PROCESSING, PROCESSOR_NAME_HASH)), GeHashMap,
                             std::vector<NpuOpMemRawRow>);

REGISTER_PROCESSOR_WITH_DATA(NpuOpMemSummaryProcessor, PROCESSOR_NAME_NPU_OP_MEM_SUMMARY, true, TOPO_DEPS(),
                             std::vector<NpuOpMemLifecycleRow>);

REGISTER_PROCESSOR_WITH_DATA(NpuOpMemRecSummaryProcessor, PROCESSOR_NAME_NPU_OP_MEM_REC_SUMMARY, true, TOPO_DEPS(),
                             std::vector<NpuOpMemRecordRow>);

REGISTER_PROCESSOR_WITH_DATA(NpuModuleMemProcessor, PROCESSOR_NAME_NPU_MODULE_MEM, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "NpuModuleMemPersistence")),
                             std::vector<HalNpuModuleMemData>);

REGISTER_PROCESSOR_WITH_DATA(UnifiedPmuProcessor, PROCESSOR_NAME_UNIFIED_PMU, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "MetricSummaryPersistence")),
                             std::vector<MetricSummaryRow>);

REGISTER_PROCESSOR_WITH_DATA(FusionOpProcessor, PROCESSOR_NAME_FUSION_OP, true, TOPO_DEPS(),
                             std::vector<HostGeFusionOpRow>);

REGISTER_PROCESSOR_WITH_DATA(FusionTaskProcessor, PROCESSOR_NAME_FUSION_TASK, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "FusionTaskPersistence")),
                             std::vector<FusionTaskPersistedData>);

REGISTER_PROCESSOR_WITH_DATA(ModelNameProcessor, PROCESSOR_NAME_MODEL_NAME, true, TOPO_DEPS(),
                             std::vector<HostGeModelNameRow>);

REGISTER_PROCESSOR_WITH_DATA(HcclStatisticProcessor, PROCESSOR_NAME_COMM_STATISTIC, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "DeviceHcclPersistence")),
                             std::vector<HcclStatistics>, std::vector<KfcOpStatistics>);

REGISTER_PROCESSOR_WITH_DATA(TaskAssociationProcessor, PROCESSOR_NAME_TASK_ASSOCIATION, true,
                             TOPO_DEPS(TOPO_NODE(DATA_PROCESSING, PROCESSOR_NAME_COMPUTE_TASK_INFO),
                                       TOPO_NODE(DATA_PROCESSING, PROCESSOR_NAME_TASK)),
                             std::vector<TaskInfoData>, std::vector<AscendTaskData>);

REGISTER_PROCESSOR_WITH_DATA(OpStatisticProcessor, PROCESSOR_NAME_OP_STATISTIC, true,
                             TOPO_DEPS(TOPO_NODE(DATA_PROCESSING, PROCESSOR_NAME_TASK_ASSOCIATION)),
                             AssociatedTaskCollection);

REGISTER_PROCESSOR_WITH_DATA(HostTaskProcessor, PROCESSOR_HOST_TASK, true, TOPO_DEPS(),
                             std::vector<HostRuntimeTaskRow>);

REGISTER_PROCESSOR_WITH_DATA(OverlapAnalysisProcessor, PROCESSOR_NAME_OVERLAP_ANALYSIS, true,
                             TOPO_DEPS(TOPO_NODE(DATA_PROCESSING, PROCESSOR_NAME_TASK),
                                       TOPO_NODE(DATA_PROCESSING, PROCESSOR_NAME_COMPUTE_TASK_INFO),
                                       TOPO_NODE(DATA_PROCESSING, PROCESSOR_NAME_COMMUNICATION),
                                       TOPO_NODE(DATA_PROCESSING, PROCESSOR_MC2_COMM_INFO)),
                             std::vector<AscendTaskData>, std::vector<TaskInfoData>, std::vector<CommunicationOpData>,
                             std::vector<MC2CommInfoData>);

REGISTER_PROCESSOR_WITH_DATA(LowPowerProcessor, PROCESSOR_NAME_LOW_POWER, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "LowPowerPersistence")), std::vector<LowPowerRow>);

REGISTER_PROCESSOR(BiuPerfProcessor, PROCESSOR_NAME_BIU_PERF, true, TOPO_DEPS());

REGISTER_PROCESSOR_WITH_DATA(UbProcessor, PROCESSOR_NAME_UB, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "UbPersistence")), std::vector<HalUbBwData>);

REGISTER_PROCESSOR_WITH_DATA(BlockDetailProcessor, PROCESSOR_NAME_BLOCK_DETAIL, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "MetricSummaryPersistence")),
                             std::vector<V6BlockPmuRow>);

REGISTER_PROCESSOR_WITH_DATA(CCUChannelSummaryProcessor, PROCESSOR_NAME_CCU_CHANNEL, true,
                             TOPO_DEPS(TOPO_NODE(DEVICE_PERSISTENCE, "CcuPersistence")), std::vector<CcuChannelRow>,
                             std::vector<CcuChannelV62Row>);

#undef REGISTER_PROCESSOR_WITH_DATA
#undef REGISTER_PROCESSOR
}  // namespace Domain
}  // namespace Analysis
