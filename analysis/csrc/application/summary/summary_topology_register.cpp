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

#include <unordered_map>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/application/summary/summary_manager.h"
#include "analysis/csrc/domain/data_process/system/l2_cache_processor.h"
#include "analysis/csrc/domain/data_process/system/npu_op_mem_rec_summary_processor.h"
#include "analysis/csrc/domain/data_process/system/npu_op_mem_summary_processor.h"
#include "analysis/csrc/domain/data_process/system/soc_pmu_processor.h"
#include "analysis/csrc/domain/entities/hal/include/ascend_obj.h"
#include "analysis/csrc/domain/entities/hal/include/hal_hbm.h"
#include "analysis/csrc/domain/entities/hal/include/hal_llc_pcie.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/aicpu_summary_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/api_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/ascend_task_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/associated_task_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/ccu_summary_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/communication_info_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/fusion_op_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/hccl_statistic_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/metric_summary.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/model_name_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/msprof_tx_host_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/op_statistic_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/step_trace_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/task_info_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/ccu_channel_v62_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/ddr_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/dvpp_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/hbm_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/hccs_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/host_usage_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/llc_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/npu_mem_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/npu_module_mem_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/page_fault_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/sys_io_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/ub_data.h"

namespace Analysis
{
namespace Application
{
namespace
{
using namespace Analysis::Domain;
using StringMap = std::unordered_map<std::string, std::string>;

}  // namespace

REGISTER_TOPO_NODE_SEQUENCE(typeid(void), TOPO_NODE(SUMMARY_GENERATION, PROCESSOR_OP_SUMMARY), true,
                            SummaryManager::CreateSummaryAssembler(PROCESSOR_OP_SUMMARY),
                            TOPO_DEPS(TOPO_NODE(DATA_PROCESSING, PROCESSOR_NAME_TASK_ASSOCIATION),
                                      TOPO_NODE(DATA_PROCESSING, PROCESSOR_NAME_COMMUNICATION),
                                      TOPO_NODE(DATA_PROCESSING, PROCESSOR_PMU)),
                            nullptr);
REGISTER_TOPO_NODE_DEPENDENT_DATA(TOPO_NODE(SUMMARY_GENERATION, PROCESSOR_OP_SUMMARY), AssociatedTaskCollection,
                                  std::vector<CommunicationOpData>, MetricSummary);

#define REGISTER_SIMPLE_SUMMARY_NODE(Name, DataType, Dependency)                             \
    REGISTER_TOPO_NODE_SEQUENCE(typeid(void), TOPO_NODE(SUMMARY_GENERATION, Name), true,     \
                                SummaryManager::CreateSummaryAssembler(Name),                \
                                TOPO_DEPS(TOPO_NODE(DATA_PROCESSING, Dependency)), nullptr); \
    REGISTER_TOPO_NODE_DEPENDENT_DATA(TOPO_NODE(SUMMARY_GENERATION, Name), DataType)

REGISTER_SIMPLE_SUMMARY_NODE(PROCESSOR_NAME_COMM_STATISTIC, std::vector<HcclStatisticData>,
                             PROCESSOR_NAME_COMM_STATISTIC);
REGISTER_SIMPLE_SUMMARY_NODE(PROCESSOR_NAME_OP_STATISTIC, std::vector<OpStatisticData>, PROCESSOR_NAME_OP_STATISTIC);
REGISTER_SIMPLE_SUMMARY_NODE(PROCESSOR_NAME_NPU_MEM, std::vector<NpuMemData>, PROCESSOR_NAME_NPU_MEM);
REGISTER_SIMPLE_SUMMARY_NODE(PROCESSOR_NAME_NPU_MODULE_MEM, std::vector<NpuModuleMemData>,
                             PROCESSOR_NAME_NPU_MODULE_MEM);
REGISTER_SIMPLE_SUMMARY_NODE(PROCESSOR_NAME_NPU_OP_MEM_SUMMARY, std::vector<NpuOpMemSummaryData>,
                             PROCESSOR_NAME_NPU_OP_MEM_SUMMARY);
REGISTER_SIMPLE_SUMMARY_NODE(PROCESSOR_NAME_NPU_OP_MEM_REC_SUMMARY, std::vector<NpuOpMemRecSummaryData>,
                             PROCESSOR_NAME_NPU_OP_MEM_REC_SUMMARY);
REGISTER_SIMPLE_SUMMARY_NODE(PROCESSOR_NAME_API, std::vector<ApiData>, PROCESSOR_NAME_API);
REGISTER_SIMPLE_SUMMARY_NODE(PROCESSOR_NAME_STEP_TRACE, std::vector<TrainTraceData>, PROCESSOR_NAME_STEP_TRACE);
REGISTER_SIMPLE_SUMMARY_NODE(PROCESSOR_NAME_PAGE_FAULT, std::vector<PageFaultData>, PROCESSOR_NAME_PAGE_FAULT);
REGISTER_TOPO_NODE_SEQUENCE(typeid(void), TOPO_NODE(SUMMARY_GENERATION, PROCESSOR_NAME_AICPU), true,
                            SummaryManager::CreateSummaryAssembler(PROCESSOR_NAME_AICPU),
                            TOPO_DEPS(TOPO_NODE(DATA_PROCESSING, PROCESSOR_NAME_AICPU)), nullptr);
REGISTER_TOPO_NODE_DEPENDENT_DATA(TOPO_NODE(SUMMARY_GENERATION, PROCESSOR_NAME_AICPU), std::vector<AicpuSummaryData>,
                                  std::vector<AicpuDpData>, std::vector<AicpuMiData>);
REGISTER_SIMPLE_SUMMARY_NODE(PROCESSOR_NAME_HBM, std::vector<HbmBandwidthRow>, PROCESSOR_NAME_HBM);
REGISTER_SIMPLE_SUMMARY_NODE(PROCESSOR_NAME_DDR, std::vector<DDRData>, PROCESSOR_NAME_DDR);
REGISTER_SIMPLE_SUMMARY_NODE(PROCESSOR_NAME_HCCS, std::vector<HccsData>, PROCESSOR_NAME_HCCS);
REGISTER_SIMPLE_SUMMARY_NODE(PROCESSOR_NAME_PCIE, std::vector<HalPcieData>, PROCESSOR_NAME_PCIE);
REGISTER_SIMPLE_SUMMARY_NODE(PROCESSOR_NAME_NIC, std::vector<NicReportData>, PROCESSOR_NAME_NIC_REPORT);
REGISTER_SIMPLE_SUMMARY_NODE(PROCESSOR_NAME_ROCE, std::vector<RoceReportData>, PROCESSOR_NAME_ROCE_REPORT);
REGISTER_SIMPLE_SUMMARY_NODE(PROCESSOR_NAME_DVPP, std::vector<DvppReportData>, PROCESSOR_NAME_DVPP);
REGISTER_SIMPLE_SUMMARY_NODE(PROCESSOR_NAME_UB, std::vector<UbData>, PROCESSOR_NAME_UB);
REGISTER_SIMPLE_SUMMARY_NODE(PROCESSOR_NAME_LLC, std::vector<LLcSummaryData>, PROCESSOR_NAME_LLC);
REGISTER_SIMPLE_SUMMARY_NODE(PROCESSOR_NAME_SOC_PMU, std::vector<SocPmuSummaryData>, PROCESSOR_NAME_SOC_PMU);
REGISTER_SIMPLE_SUMMARY_NODE(PROCESSOR_NAME_L2_CACHE, std::vector<L2CacheSummaryData>, PROCESSOR_NAME_L2_CACHE);
REGISTER_SIMPLE_SUMMARY_NODE(PROCESSOR_NAME_NETWORK_USAGE, std::vector<NetWorkUsageData>, PROCESSOR_NAME_NETWORK_USAGE);
REGISTER_SIMPLE_SUMMARY_NODE(PROCESSOR_NAME_OSRT_API, std::vector<OSRuntimeApiData>, PROCESSOR_NAME_OSRT_API);
REGISTER_SIMPLE_SUMMARY_NODE(PROCESSOR_NAME_CCU_MISSION, std::vector<CCUMissionSummaryData>,
                             PROCESSOR_NAME_CCU_MISSION);
REGISTER_TOPO_NODE_SEQUENCE(typeid(void), TOPO_NODE(SUMMARY_GENERATION, PROCESSOR_NAME_CCU_CHANNEL), true,
                            SummaryManager::CreateSummaryAssembler(PROCESSOR_NAME_CCU_CHANNEL),
                            TOPO_DEPS(TOPO_NODE(DATA_PROCESSING, PROCESSOR_NAME_CCU_CHANNEL)), nullptr);
REGISTER_TOPO_NODE_DEPENDENT_DATA(TOPO_NODE(SUMMARY_GENERATION, PROCESSOR_NAME_CCU_CHANNEL),
                                  std::vector<CCUChannelSummaryData>, std::vector<CCUChannelV62SummaryData>);

// Keep Host rows when Device TX processing fails. The assembler fills missing device times with N/A.
REGISTER_TOPO_NODE_SEQUENCE(typeid(void), TOPO_NODE(SUMMARY_GENERATION, PROCESSOR_NAME_MSTX), true,
                            SummaryManager::CreateSummaryAssembler(PROCESSOR_NAME_MSTX),
                            TOPO_DEPS(TOPO_NODE(DATA_PROCESSING, PROCESSOR_NAME_MSTX),
                                      TOPO_NODE(DATA_PROCESSING, PROCESSOR_NAME_DEVICE_TX)),
                            nullptr, true);
REGISTER_TOPO_NODE_DEPENDENT_DATA(TOPO_NODE(SUMMARY_GENERATION, PROCESSOR_NAME_MSTX), std::vector<MsprofTxHostData>,
                                  std::vector<MsprofTxDeviceData>);

REGISTER_TOPO_NODE_SEQUENCE(typeid(void), TOPO_NODE(SUMMARY_GENERATION, PROCESSOR_NAME_FUSION_OP), true,
                            SummaryManager::CreateSummaryAssembler(PROCESSOR_NAME_FUSION_OP),
                            TOPO_DEPS(TOPO_NODE(DATA_PROCESSING, PROCESSOR_NAME_FUSION_OP),
                                      TOPO_NODE(DATA_PROCESSING, PROCESSOR_NAME_MODEL_NAME),
                                      TOPO_NODE(DATA_PROCESSING, PROCESSOR_NAME_HASH)),
                            nullptr);
REGISTER_TOPO_NODE_DEPENDENT_DATA(TOPO_NODE(SUMMARY_GENERATION, PROCESSOR_NAME_FUSION_OP), std::vector<FusionOpInfo>,
                                  std::vector<ModelName>, StringMap);

REGISTER_TOPO_NODE_SEQUENCE(typeid(void), TOPO_NODE(SUMMARY_GENERATION, PROCESSOR_TASK_TIME_SUMMARY), true,
                            SummaryManager::CreateSummaryAssembler(PROCESSOR_TASK_TIME_SUMMARY),
                            TOPO_DEPS(TOPO_NODE(DATA_PROCESSING, PROCESSOR_NAME_COMPUTE_TASK_INFO),
                                      TOPO_NODE(DATA_PROCESSING, PROCESSOR_HOST_TASK),
                                      TOPO_NODE(DATA_PROCESSING, PROCESSOR_NAME_TASK)),
                            nullptr);
REGISTER_TOPO_NODE_DEPENDENT_DATA(TOPO_NODE(SUMMARY_GENERATION, PROCESSOR_TASK_TIME_SUMMARY), std::vector<TaskInfoData>,
                                  std::vector<HostTask>, std::vector<AscendTaskData>);

#undef REGISTER_SIMPLE_SUMMARY_NODE

}  // namespace Application
}  // namespace Analysis
