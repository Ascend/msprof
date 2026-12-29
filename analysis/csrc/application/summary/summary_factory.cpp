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

#include "analysis/csrc/application/summary/summary_factory.h"

#include <unordered_map>

#include "analysis/csrc/application/summary/aicpu_assembler.h"
#include "analysis/csrc/application/summary/api_statistic_assembler.h"
#include "analysis/csrc/application/summary/ccu_summary_assembler.h"
#include "analysis/csrc/application/summary/comm_statistic_assembler.h"
#include "analysis/csrc/application/summary/ddr_summary_assembler.h"
#include "analysis/csrc/application/summary/dvpp_summary_assembler.h"
#include "analysis/csrc/application/summary/fusion_op_assembler.h"
#include "analysis/csrc/application/summary/hbm_summary_assembler.h"
#include "analysis/csrc/application/summary/hccs_summary_assembler.h"
#include "analysis/csrc/application/summary/host_network_usage_assembler.h"
#include "analysis/csrc/application/summary/l2_cache_summary_assembler.h"
#include "analysis/csrc/application/summary/llc_summary_assembler.h"
#include "analysis/csrc/application/summary/msprof_tx_summary_assembler.h"
#include "analysis/csrc/application/summary/nic_summary_assembler.h"
#include "analysis/csrc/application/summary/npu_memory_assembler.h"
#include "analysis/csrc/application/summary/npu_module_mem_assembler.h"
#include "analysis/csrc/application/summary/npu_op_mem_rec_summary_assembler.h"
#include "analysis/csrc/application/summary/npu_op_mem_summary_assembler.h"
#include "analysis/csrc/application/summary/op_statistic_assembler.h"
#include "analysis/csrc/application/summary/op_summary_assembler.h"
#include "analysis/csrc/application/summary/os_runtime_statistic_assembler.h"
#include "analysis/csrc/application/summary/page_fault_assembler.h"
#include "analysis/csrc/application/summary/pcie_summary_assembler.h"
#include "analysis/csrc/application/summary/roce_summary_assembler.h"
#include "analysis/csrc/application/summary/soc_pmu_summary_assembler.h"
#include "analysis/csrc/application/summary/summary_step_trace_assembler.h"
#include "analysis/csrc/application/summary/task_time_assembler.h"
#include "analysis/csrc/application/summary/ub_summary_assembler.h"

namespace Analysis
{
namespace Application
{
using namespace Utils;
std::unordered_map<std::string, AssemblerCreator> SummaryFactory::assemblerTable_{
    {PROCESSOR_OP_SUMMARY, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, OpSummaryAssembler, PROCESSOR_OP_SUMMARY, profPath); }},
    {PROCESSOR_NAME_NPU_MEM, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, NpuMemoryAssembler, PROCESSOR_NAME_NPU_MEM, profPath); }},
    {PROCESSOR_NAME_NPU_MODULE_MEM, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, NpuModuleMemAssembler, PROCESSOR_NAME_NPU_MODULE_MEM, profPath); }},
    {PROCESSOR_NAME_NPU_OP_MEM_SUMMARY, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, NpuOpMemSummaryAssembler, PROCESSOR_NAME_NPU_OP_MEM_SUMMARY, profPath); }},
    {PROCESSOR_NAME_NPU_OP_MEM_REC_SUMMARY,
     [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     {
         MAKE_SHARED0_NO_OPERATION(assembler, NpuOpMemRecSummaryAssembler, PROCESSOR_NAME_NPU_OP_MEM_REC_SUMMARY,
                                   profPath);
     }},
    {PROCESSOR_NAME_API, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, ApiStatisticAssembler, PROCESSOR_NAME_API, profPath); }},
    {PROCESSOR_NAME_FUSION_OP, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, FusionOpAssembler, PROCESSOR_NAME_FUSION_OP, profPath); }},
    {PROCESSOR_TASK_TIME_SUMMARY, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, TaskTimeAssembler, PROCESSOR_TASK_TIME_SUMMARY, profPath); }},
    {PROCESSOR_NAME_STEP_TRACE, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, SummaryStepTraceAssembler, PROCESSOR_NAME_STEP_TRACE, profPath); }},
    {PROCESSOR_NAME_MSTX, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, MsprofTxSummaryAssembler, PROCESSOR_NAME_MSTX, profPath); }},
    {PROCESSOR_NAME_COMM_STATISTIC, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, CommStatisticAssembler, PROCESSOR_NAME_COMM_STATISTIC, profPath); }},
    {PROCESSOR_NAME_OP_STATISTIC, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, OpStatisticAssembler, PROCESSOR_NAME_OP_STATISTIC, profPath); }},
    {PROCESSOR_NAME_PAGE_FAULT, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, PageFaultAssembler, PROCESSOR_NAME_PAGE_FAULT, profPath); }},
    {PROCESSOR_NAME_AICPU, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, AicpuAssembler, PROCESSOR_NAME_AICPU, profPath); }},
    {PROCESSOR_NAME_HBM, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, HbmSummaryAssembler, PROCESSOR_NAME_HBM, profPath); }},
    {PROCESSOR_NAME_DDR, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, DdrSummaryAssembler, PROCESSOR_NAME_DDR, profPath); }},
    {PROCESSOR_NAME_HCCS, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, HccsSummaryAssembler, PROCESSOR_NAME_HCCS, profPath); }},
    {PROCESSOR_NAME_PCIE, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, PcieSummaryAssembler, PROCESSOR_NAME_PCIE, profPath); }},
    {PROCESSOR_NAME_NIC, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, NicSummaryAssembler, PROCESSOR_NAME_NIC, profPath); }},
    {PROCESSOR_NAME_ROCE, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, RoCESummaryAssembler, PROCESSOR_NAME_ROCE, profPath); }},
    {PROCESSOR_NAME_DVPP, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, DvppSummaryAssembler, PROCESSOR_NAME_DVPP, profPath); }},
    {PROCESSOR_NAME_UB, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, UbSummaryAssembler, PROCESSOR_NAME_UB, profPath); }},
    {PROCESSOR_NAME_L2_CACHE, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, L2CacheSummaryAssembler, PROCESSOR_NAME_L2_CACHE, profPath); }},
    {PROCESSOR_NAME_SOC_PMU, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, SocPmuSummaryAssembler, PROCESSOR_NAME_SOC_PMU, profPath); }},
    {PROCESSOR_NAME_LLC, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, LlcSummaryAssembler, PROCESSOR_NAME_LLC, profPath); }},
    {PROCESSOR_NAME_NETWORK_USAGE, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, HostNetworkUsageAssembler, PROCESSOR_NAME_NETWORK_USAGE, profPath); }},
    {PROCESSOR_NAME_OSRT_API, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, OsRuntimeStatisticAssembler, PROCESSOR_NAME_OSRT_API, profPath); }},
    {PROCESSOR_NAME_CCU_MISSION, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, CCUMissionSummaryAssembler, PROCESSOR_NAME_CCU_MISSION, profPath); }},
    {PROCESSOR_NAME_CCU_CHANNEL, [](const std::string& profPath, std::shared_ptr<SummaryAssembler>& assembler)
     { MAKE_SHARED0_NO_OPERATION(assembler, CCUChannelSummaryAssembler, PROCESSOR_NAME_CCU_CHANNEL, profPath); }},
};

std::shared_ptr<SummaryAssembler> SummaryFactory::GetAssemblerByName(const std::string& processName,
                                                                     const std::string& profPath)
{
    std::shared_ptr<SummaryAssembler> assembler{nullptr};
    auto it = assemblerTable_.find(processName);
    if (it != assemblerTable_.end())
    {
        it->second(profPath, assembler);
    }
    return assembler;
}
}  // namespace Application
}  // namespace Analysis
