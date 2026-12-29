/* -------------------------------------------------------------------------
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
 * -------------------------------------------------------------------------*/
#ifndef ANALYSIS_APPLICATION_SUMMARY_CONSTANT_H
#define ANALYSIS_APPLICATION_SUMMARY_CONSTANT_H

#include <stdint.h>

#include <map>
#include <string>

#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/utils/common_constant.h"

namespace Analysis
{
namespace Application
{
const std::string UNKNOWN = "Unknown";  // 仅mem使用 避免兼容性保持首字母大写不变
// file name
const std::string OP_SUMMARY_NAME = "op_summary";
const std::string NPU_MEMORY_NAME = "npu_mem";
const std::string NPU_MODULE_MEMORY_NAME = "npu_module_mem";
const std::string OPERATOR_MEMORY_NAME = "operator_memory";
const std::string MEMORY_RECORD_NAME = "memory_record";
const std::string API_STATISTIC_NAME = "api_statistic";
const std::string FUSION_OP_NAME = "fusion_op";
const std::string TASK_TIME_SUMMARY_NAME = "task_time";
const std::string STEP_TRACE_SUMMARY_NAME = "step_trace";
const std::string MSPROF_TX_SUMMARY_NAME = "msprof_tx";
const std::string COMM_STATISTIC_NAME = "communication_statistic";
const std::string OP_STATISTIC_NAME = "op_statistic";
const std::string PAGE_FAULT_NAME = "page_fault";
const std::string AICPU_NAME = "aicpu";
const std::string AICPU_DP_NAME = "dp";
const std::string AICPU_MI_NAME = "aicpu_mi";
const std::string HBM_SUMMARY_NAME = "hbm";
const std::string DDR_SUMMARY_NAME = "ddr";
const std::string HCCS_SUMMARY_NAME = "hccs";
const std::string PCIE_SUMMARY_NAME = "pcie";
const std::string NIC_SUMMARY_NAME = "nic";
const std::string ROCE_SUMMARY_NAME = "roce";
const std::string DVPP_SUMMARY_NAME = "dvpp";
const std::string UB_SUMMARY_NAME = "ub";
const std::string LLC_READ_WRITE_SUMMARY_NAME = "llc_read_write";
const std::string HOST_NETWORK_USAGE_NAME = "host_network_usage";
const std::string OS_RUNTIME_STATISTIC_NAME = "os_runtime_statistic";
const std::string CCU_MISSION_SUMMARY_NAME = "ccu_mission";
const std::string CCU_CHANNEL_SUMMARY_NAME = "ccu_channel";

const std::string SUMMARY_SUFFIX = ".csv";
const std::string SLICE = "slice";
constexpr uint32_t CSV_LIMIT = 1000000;  // csv文件每100w条记录切片一次
constexpr std::size_t CSV_ROW_BATCH = 8192;
}  // namespace Application
}  // namespace Analysis
#endif  // ANALYSIS_APPLICATION_SUMMARY_CONSTANT_H
