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

#include "analysis/csrc/infrastructure/db/include/database.h"

namespace Analysis
{
namespace Infra
{

namespace
{
const TableColumns ApiEventData = {{"struct_type", SQL_TEXT_TYPE}, {"id", SQL_TEXT_TYPE},
                                   {"level", SQL_TEXT_TYPE},       {"thread_id", SQL_INTEGER_TYPE},
                                   {"item_id", SQL_TEXT_TYPE},     {"start", SQL_INTEGER_TYPE},
                                   {"end", SQL_INTEGER_TYPE},      {"connection_id", SQL_INTEGER_TYPE},
                                   {"key", SQL_INTEGER_TYPE}};

const TableColumns CCUTaskInfo = {
    {"version", SQL_NUMERIC_TYPE},    {"work_flow_mode", SQL_NUMERIC_TYPE}, {"item_id", SQL_TEXT_TYPE},
    {"group_name", SQL_TEXT_TYPE},    {"rank_id", SQL_NUMERIC_TYPE},        {"rank_size", SQL_NUMERIC_TYPE},
    {"stream_id", SQL_NUMERIC_TYPE},  {"task_id", SQL_NUMERIC_TYPE},        {"die_id", SQL_NUMERIC_TYPE},
    {"mission_id", SQL_NUMERIC_TYPE}, {"instr_id", SQL_NUMERIC_TYPE},
};

const TableColumns CCUWaitSignalInfo = {
    {"version", SQL_NUMERIC_TYPE},   {"item_id", SQL_TEXT_TYPE},       {"group_name", SQL_TEXT_TYPE},
    {"rank_id", SQL_NUMERIC_TYPE},   {"rank_size", SQL_NUMERIC_TYPE},  {"work_flow_mode", SQL_NUMERIC_TYPE},
    {"stream_id", SQL_NUMERIC_TYPE}, {"task_id", SQL_NUMERIC_TYPE},    {"die_id", SQL_NUMERIC_TYPE},
    {"instr_id", SQL_NUMERIC_TYPE},  {"mission_id", SQL_NUMERIC_TYPE}, {"cke_id", SQL_NUMERIC_TYPE},
    {"mask", SQL_NUMERIC_TYPE},      {"channel_id", SQL_NUMERIC_TYPE}, {"remote_rank_id", SQL_NUMERIC_TYPE},
};

const TableColumns CCUGroupInfo = {
    {"version", SQL_NUMERIC_TYPE},         {"item_id", SQL_TEXT_TYPE},
    {"group_name", SQL_TEXT_TYPE},         {"rank_id", SQL_NUMERIC_TYPE},
    {"rank_size", SQL_NUMERIC_TYPE},       {"work_flow_mode", SQL_NUMERIC_TYPE},
    {"stream_id", SQL_NUMERIC_TYPE},       {"task_id", SQL_NUMERIC_TYPE},
    {"die_id", SQL_NUMERIC_TYPE},          {"instr_id", SQL_NUMERIC_TYPE},
    {"mission_id", SQL_NUMERIC_TYPE},      {"reduce_op_type", SQL_NUMERIC_TYPE},
    {"input_data_type", SQL_NUMERIC_TYPE}, {"output_data_type", SQL_NUMERIC_TYPE},
    {"data_size", SQL_NUMERIC_TYPE},       {"channel_id", SQL_NUMERIC_TYPE},
    {"remote_rank_id", SQL_NUMERIC_TYPE},
};

const TableColumns CCUMission = {{"stream_id", SQL_NUMERIC_TYPE},
                                 {"task_id", SQL_NUMERIC_TYPE},
                                 {"lp_instr_id", SQL_NUMERIC_TYPE},
                                 {"lp_start_time", SQL_NUMERIC_TYPE},
                                 {"lp_end_time", SQL_NUMERIC_TYPE},
                                 {"setckebit_instr_id", SQL_NUMERIC_TYPE},
                                 {"setckebit_start_time", SQL_NUMERIC_TYPE},
                                 {"rel_id", SQL_NUMERIC_TYPE},
                                 {"rel_end_time", SQL_NUMERIC_TYPE}};

const TableColumns CCUChannel = {
    {"channel_id", SQL_NUMERIC_TYPE}, {"timestamp", SQL_NUMERIC_TYPE}, {"max_bw", SQL_NUMERIC_TYPE},
    {"min_bw", SQL_NUMERIC_TYPE},     {"avg_bw", SQL_NUMERIC_TYPE},
};

const TableColumns CCUChannelV62 = {
    {"channel_id", SQL_NUMERIC_TYPE}, {"timestamp", SQL_TEXT_TYPE}, {"max_delay", SQL_NUMERIC_TYPE},
    {"avg_delay", SQL_NUMERIC_TYPE},  {"die_id", SQL_NUMERIC_TYPE},
};

const TableColumns HostTask = {
    {"model_id", SQL_INTEGER_TYPE},  {"request_id", SQL_INTEGER_TYPE},    {"stream_id", SQL_INTEGER_TYPE},
    {"task_id", SQL_INTEGER_TYPE},   {"context_ids", SQL_TEXT_TYPE},      {"batch_id", SQL_INTEGER_TYPE},
    {"task_type", SQL_TEXT_TYPE},    {"kernel_name", SQL_TEXT_TYPE},      {"device_id", SQL_INTEGER_TYPE},
    {"timestamp", SQL_NUMERIC_TYPE}, {"connection_id", SQL_INTEGER_TYPE}, {"thread_id", SQL_NUMERIC_TYPE},
};

const TableColumns TaskInfo = {
    {"model_id", SQL_INTEGER_TYPE},       {"op_name", SQL_TEXT_TYPE},       {"stream_id", SQL_INTEGER_TYPE},
    {"task_id", SQL_INTEGER_TYPE},        {"block_num", SQL_INTEGER_TYPE},  {"mix_block_num", SQL_INTEGER_TYPE},
    {"op_state", SQL_TEXT_TYPE},          {"task_type", SQL_TEXT_TYPE},     {"op_type", SQL_TEXT_TYPE},
    {"index_id", SQL_INTEGER_TYPE},       {"thread_id", SQL_INTEGER_TYPE},  {"timestamp", SQL_NUMERIC_TYPE},
    {"batch_id", SQL_INTEGER_TYPE},       {"tensor_num", SQL_INTEGER_TYPE}, {"input_formats", SQL_TEXT_TYPE},
    {"input_data_types", SQL_TEXT_TYPE},  {"input_shapes", SQL_TEXT_TYPE},  {"output_formats", SQL_TEXT_TYPE},
    {"output_data_types", SQL_TEXT_TYPE}, {"output_shapes", SQL_TEXT_TYPE}, {"device_id", SQL_INTEGER_TYPE},
    {"context_id", SQL_INTEGER_TYPE},     {"op_flag", SQL_TEXT_TYPE},       {"hashid", SQL_TEXT_TYPE},
    {"grid_dim", SQL_TEXT_TYPE},          {"block_dim", SQL_TEXT_TYPE}};

const TableColumns StepInfo = {{"model_id", SQL_INTEGER_TYPE},
                               {"thread_id", SQL_INTEGER_TYPE},
                               {"timestamp", SQL_NUMERIC_TYPE},
                               {"cur_iter_num", SQL_INTEGER_TYPE},
                               {"tag", SQL_TEXT_TYPE}};

const TableColumns GeHashInfo = {{"hash_key", SQL_TEXT_TYPE}, {"hash_value", SQL_TEXT_TYPE}};

const TableColumns StreamExpandSpec = {
    {"expand_status", SQL_NUMERIC_TYPE},
};

const TableColumns StaticOpMem = {{"op_name", SQL_TEXT_TYPE},           {"model_name", SQL_TEXT_TYPE},
                                  {"graph_id", SQL_NUMERIC_TYPE},       {"node_index_start", SQL_NUMERIC_TYPE},
                                  {"node_index_end", SQL_NUMERIC_TYPE}, {"op_mem_size", SQL_NUMERIC_TYPE}};

const TableColumns CaptureStreamInfo = {
    {"device_id", SQL_INTEGER_TYPE}, {"model_id", SQL_INTEGER_TYPE}, {"original_stream_id", SQL_INTEGER_TYPE},
    {"stream_id", SQL_INTEGER_TYPE}, {"batch_id", SQL_INTEGER_TYPE}, {"capture_status", SQL_INTEGER_TYPE},
    {"timestamp", SQL_NUMERIC_TYPE},
};

const TableColumns TypeHashInfo = {
    {"hash_key", SQL_TEXT_TYPE}, {"hash_value", SQL_TEXT_TYPE}, {"level", SQL_TEXT_TYPE}};

const TableColumns GeFusionOPInfo = {
    {"model_id", SQL_INTEGER_TYPE},   {"fusion_name", SQL_TEXT_TYPE},      {"fusion_op_nums", SQL_INTEGER_TYPE},
    {"op_names", SQL_TEXT_TYPE},      {"memory_input", SQL_TEXT_TYPE},     {"memory_output", SQL_TEXT_TYPE},
    {"memory_weight", SQL_TEXT_TYPE}, {"memory_workspace", SQL_TEXT_TYPE}, {"memory_total", SQL_TEXT_TYPE},
};

const TableColumns ModelName = {{"model_id", SQL_INTEGER_TYPE}, {"model_name", SQL_TEXT_TYPE}};

const TableColumns HCCLTask = {
    {"model_id", SQL_INTEGER_TYPE},   {"index_id", SQL_INTEGER_TYPE},    {"name", SQL_TEXT_TYPE},
    {"group_name", SQL_TEXT_TYPE},    {"plane_id", SQL_INTEGER_TYPE},    {"timestamp", SQL_NUMERIC_TYPE},
    {"stream_id", SQL_INTEGER_TYPE},  {"task_id", SQL_INTEGER_TYPE},     {"context_id", SQL_INTEGER_TYPE},
    {"batch_id", SQL_INTEGER_TYPE},   {"device_id", SQL_INTEGER_TYPE},   {"is_master", SQL_INTEGER_TYPE},
    {"local_rank", SQL_INTEGER_TYPE}, {"remote_rank", SQL_INTEGER_TYPE}, {"transport_type", SQL_TEXT_TYPE},
    {"size", SQL_REAL_TYPE},          {"data_type", SQL_TEXT_TYPE},      {"link_type", SQL_TEXT_TYPE},
    {"notify_id", SQL_TEXT_TYPE},     {"rdma_type", SQL_TEXT_TYPE},      {"thread_id", SQL_INTEGER_TYPE},
    {"rank_size", SQL_INTEGER_TYPE},  {"op_id", SQL_INTEGER_TYPE},
};

const TableColumns HCCLOP = {
    {"device_id", SQL_INTEGER_TYPE}, {"model_id", SQL_INTEGER_TYPE},      {"index_id", SQL_INTEGER_TYPE},
    {"thread_id", SQL_INTEGER_TYPE}, {"op_name", SQL_TEXT_TYPE},          {"task_type", SQL_TEXT_TYPE},
    {"op_type", SQL_TEXT_TYPE},      {"connection_id", SQL_INTEGER_TYPE}, {"kfc_connection_ids", SQL_TEXT_TYPE},
    {"relay", SQL_INTEGER_TYPE},     {"retry", SQL_INTEGER_TYPE},         {"data_type", SQL_TEXT_TYPE},
    {"alg_type", SQL_TEXT_TYPE},     {"count", SQL_NUMERIC_TYPE},         {"group_name", SQL_TEXT_TYPE}};

const TableColumns HostTaskFlip = {{"stream_id", SQL_INTEGER_TYPE},
                                   {"timestamp", SQL_NUMERIC_TYPE},
                                   {"task_id", SQL_INTEGER_TYPE},
                                   {"flip_num", SQL_INTEGER_TYPE}};

const TableColumns DeviceTaskFlip = {{"stream_id", SQL_INTEGER_TYPE},
                                     {"timestamp", SQL_NUMERIC_TYPE},
                                     {"task_id", SQL_INTEGER_TYPE},
                                     {"flip_num", SQL_INTEGER_TYPE}};

const TableColumns RuntimeOpInfo = {{"level", SQL_TEXT_TYPE},
                                    {"struct_type", SQL_TEXT_TYPE},
                                    {"thread_id", SQL_INTEGER_TYPE},
                                    {"timestamp", SQL_NUMERIC_TYPE},
                                    {"device_id", SQL_INTEGER_TYPE},
                                    {"model_id", SQL_INTEGER_TYPE},
                                    {"stream_id", SQL_INTEGER_TYPE},
                                    {"task_id", SQL_INTEGER_TYPE},
                                    {"op_name", SQL_TEXT_TYPE},
                                    {"task_type", SQL_TEXT_TYPE},
                                    {"op_type", SQL_TEXT_TYPE},
                                    {"hash_id", SQL_TEXT_TYPE},
                                    {"block_num", SQL_INTEGER_TYPE},
                                    {"mix_block_num", SQL_INTEGER_TYPE},
                                    {"op_flag", SQL_INTEGER_TYPE},
                                    {"is_dynamic", SQL_INTEGER_TYPE},
                                    {"tensor_num", SQL_INTEGER_TYPE},
                                    {"input_formats", SQL_TEXT_TYPE},
                                    {"input_data_types", SQL_TEXT_TYPE},
                                    {"input_shapes", SQL_TEXT_TYPE},
                                    {"output_formats", SQL_TEXT_TYPE},
                                    {"output_data_types", SQL_TEXT_TYPE},
                                    {"output_shapes", SQL_TEXT_TYPE}};

const TableColumns AscendTask = {
    {"model_id", SQL_INTEGER_TYPE},      {"index_id", SQL_INTEGER_TYPE},      {"stream_id", SQL_INTEGER_TYPE},
    {"task_id", SQL_INTEGER_TYPE},       {"context_id", SQL_INTEGER_TYPE},    {"batch_id", SQL_INTEGER_TYPE},
    {"start_time", SQL_NUMERIC_TYPE},    {"duration", SQL_NUMERIC_TYPE},      {"host_task_type", SQL_TEXT_TYPE},
    {"device_task_type", SQL_TEXT_TYPE}, {"connection_id", SQL_INTEGER_TYPE}, {"write_latency", SQL_NUMERIC_TYPE}};

const TableColumns HcclOpReport = {
    {"op_type", SQL_TEXT_TYPE}, {"occurrences", SQL_TEXT_TYPE}, {"total_time", SQL_NUMERIC_TYPE},
    {"min", SQL_NUMERIC_TYPE},  {"avg", SQL_NUMERIC_TYPE},      {"max", SQL_NUMERIC_TYPE},
};

const TableColumns KfcOpReport = {
    {"op_type", SQL_TEXT_TYPE}, {"occurrences", SQL_TEXT_TYPE}, {"total_time", SQL_NUMERIC_TYPE},
    {"min", SQL_NUMERIC_TYPE},  {"avg", SQL_NUMERIC_TYPE},      {"max", SQL_NUMERIC_TYPE},
};

const TableColumns StepTraceData = {{"index_id", SQL_INTEGER_TYPE},
                                    {"model_id", SQL_INTEGER_TYPE},
                                    {"step_start", SQL_INTEGER_TYPE},
                                    {"step_end", SQL_INTEGER_TYPE},
                                    {"iter_id", SQL_INTEGER_TYPE}};

const TableColumns StepTime = {{"index_id", SQL_INTEGER_TYPE},
                               {"model_id", SQL_INTEGER_TYPE},
                               {"step_start", SQL_INTEGER_TYPE},
                               {"step_end", SQL_INTEGER_TYPE},
                               {"iter_id", SQL_INTEGER_TYPE}};

const TableColumns AllReduce = {{"device_id", SQL_INTEGER_TYPE}, {"model_id", SQL_INTEGER_TYPE},
                                {"index_id", SQL_INTEGER_TYPE},  {"iteration_end", SQL_INTEGER_TYPE},
                                {"start", SQL_INTEGER_TYPE},     {"end", SQL_INTEGER_TYPE}};

const TableColumns GetNext = {{"model_id", SQL_INTEGER_TYPE},
                              {"index_id", SQL_INTEGER_TYPE},
                              {"start_time", SQL_INTEGER_TYPE},
                              {"end_time", SQL_INTEGER_TYPE}};

const TableColumns TrainingTrace = {
    {"device_id", SQL_INTEGER_TYPE},      {"model_id", SQL_INTEGER_TYPE},   {"iteration_id", SQL_INTEGER_TYPE},
    {"FP_start", SQL_INTEGER_TYPE},       {"BP_end", SQL_INTEGER_TYPE},     {"iteration_end", SQL_INTEGER_TYPE},
    {"iteration_time", SQL_INTEGER_TYPE}, {"fp_bp_time", SQL_INTEGER_TYPE}, {"grad_refresh_bound", SQL_INTEGER_TYPE},
    {"data_aug_bound", SQL_INTEGER_TYPE},
};

const TableColumns HCCLTaskSingleDevice = {
    {"model_id", SQL_INTEGER_TYPE},    {"index_id", SQL_INTEGER_TYPE},    {"hccl_name", SQL_TEXT_TYPE},
    {"group_name", SQL_TEXT_TYPE},     {"plane_id", SQL_INTEGER_TYPE},    {"timestamp", SQL_NUMERIC_TYPE},
    {"duration", SQL_REAL_TYPE},       {"op_id", SQL_INTEGER_TYPE},       {"is_master", SQL_INTEGER_TYPE},
    {"stream_id", SQL_INTEGER_TYPE},   {"task_id", SQL_INTEGER_TYPE},     {"context_id", SQL_INTEGER_TYPE},
    {"batch_id", SQL_INTEGER_TYPE},    {"size", SQL_INTEGER_TYPE},        {"bandwidth", SQL_REAL_TYPE},
    {"local_rank", SQL_INTEGER_TYPE},  {"remote_rank", SQL_INTEGER_TYPE}, {"rank_size", SQL_INTEGER_TYPE},
    {"transport_type", SQL_TEXT_TYPE}, {"data_type", SQL_TEXT_TYPE},      {"link_type", SQL_TEXT_TYPE},
    {"rdma_type", SQL_TEXT_TYPE},      {"notify_id", SQL_TEXT_TYPE},      {"iter_id", SQL_INTEGER_TYPE},
};

const TableColumns HCCLOpSingleDevice = {
    {"model_id", SQL_INTEGER_TYPE}, {"index_id", SQL_INTEGER_TYPE},      {"op_name", SQL_TEXT_TYPE},
    {"task_type", SQL_TEXT_TYPE},   {"op_type", SQL_TEXT_TYPE},          {"start", SQL_NUMERIC_TYPE},
    {"end", SQL_NUMERIC_TYPE},      {"relay", SQL_INTEGER_TYPE},         {"retry", SQL_INTEGER_TYPE},
    {"data_type", SQL_TEXT_TYPE},   {"alg_type", SQL_TEXT_TYPE},         {"count", SQL_NUMERIC_TYPE},
    {"group_name", SQL_TEXT_TYPE},  {"connection_id", SQL_INTEGER_TYPE}, {"rank_size", SQL_INTEGER_TYPE},
    {"iter_id", SQL_INTEGER_TYPE},
};

const TableColumns NpuMem = {{"event", SQL_TEXT_TYPE},
                             {"ddr", SQL_INTEGER_TYPE},
                             {"hbm", SQL_INTEGER_TYPE},
                             {"timestamp", SQL_NUMERIC_TYPE},
                             {"memory", SQL_INTEGER_TYPE}};

const TableColumns NpuModuleMem = {{"module_id", SQL_INTEGER_TYPE},
                                   {"syscnt", SQL_NUMERIC_TYPE},
                                   {"total_size", SQL_INTEGER_TYPE},
                                   {"device_type", SQL_TEXT_TYPE}};

const TableColumns NpuOpMemRaw = {{"operator", SQL_TEXT_TYPE},
                                  {"addr", SQL_TEXT_TYPE},
                                  {"size", SQL_INTEGER_TYPE},
                                  {"timestamp", SQL_NUMERIC_TYPE},
                                  {"thread_id", SQL_INTEGER_TYPE},
                                  {"total_allocate_memory", SQL_INTEGER_TYPE},
                                  {"total_reserve_memory", SQL_INTEGER_TYPE},
                                  {"level", SQL_INTEGER_TYPE},
                                  {"type", SQL_INTEGER_TYPE},
                                  {"device_type", SQL_TEXT_TYPE}};

const TableColumns NpuOpMem = {{"operator", SQL_TEXT_TYPE},
                               {"size", SQL_INTEGER_TYPE},
                               {"allocation_time", SQL_NUMERIC_TYPE},
                               {"release_time", SQL_NUMERIC_TYPE},
                               {"duration", SQL_NUMERIC_TYPE},
                               {"allocation_total_allocated", SQL_INTEGER_TYPE},
                               {"allocation_total_reserved", SQL_INTEGER_TYPE},
                               {"release_total_allocated", SQL_INTEGER_TYPE},
                               {"release_total_reserved", SQL_INTEGER_TYPE},
                               {"device_type", SQL_TEXT_TYPE},
                               {"name", SQL_TEXT_TYPE}};

const TableColumns NpuOpMemRec = {{"component", SQL_TEXT_TYPE},
                                  {"timestamp", SQL_NUMERIC_TYPE},
                                  {"total_reserve_memory", SQL_INTEGER_TYPE},
                                  {"total_allocate_memory", SQL_INTEGER_TYPE},
                                  {"device_type", SQL_TEXT_TYPE}};

// One row per parsed host PMU data file: the file's own clock anchor and sampling interval.
const TableColumns PmuCounterMeta = {{"id", SQL_INTEGER_TYPE},
                                     {"pid", SQL_INTEGER_TYPE},
                                     {"cpu", SQL_INTEGER_TYPE},
                                     {"interval_ns", SQL_INTEGER_TYPE},
                                     {"anchor_mono_ns", SQL_INTEGER_TYPE},
                                     {"anchor_epoch_ns", SQL_INTEGER_TYPE}};

// The counter dictionary of one meta row: which events the file recorded and their unit/source.
const TableColumns PmuCounterDict = {{"meta_id", SQL_INTEGER_TYPE},
                                     {"counter_index", SQL_INTEGER_TYPE},
                                     {"name", SQL_TEXT_TYPE},
                                     {"source", SQL_INTEGER_TYPE},
                                     {"unit", SQL_TEXT_TYPE}};

// One row per counter reading. is_valid is 0 when the collector reported the value as unavailable; value is
// then meaningless and the reader restores NaN rather than trusting a zero.
const TableColumns PmuCounterSample = {
    {"meta_id", SQL_INTEGER_TYPE},   {"counter_index", SQL_INTEGER_TYPE}, {"timestamp_ns", SQL_INTEGER_TYPE},
    {"raw_value", SQL_INTEGER_TYPE}, {"time_enabled", SQL_INTEGER_TYPE},  {"time_running", SQL_INTEGER_TYPE},
    {"value", SQL_REAL_TYPE},        {"is_valid", SQL_INTEGER_TYPE},      {"has_raw", SQL_INTEGER_TYPE}};

const TableColumns NicOriginalData = {
    {"device_id", SQL_INTEGER_TYPE}, {"replayid", SQL_INTEGER_TYPE}, {"timestamp", SQL_NUMERIC_TYPE},
    {"bandwidth", SQL_INTEGER_TYPE}, {"rxpacket", SQL_REAL_TYPE},    {"rxbyte", SQL_REAL_TYPE},
    {"rxpackets", SQL_REAL_TYPE},    {"rxbytes", SQL_REAL_TYPE},     {"rxerrors", SQL_REAL_TYPE},
    {"rxdropped", SQL_REAL_TYPE},    {"txpacket", SQL_REAL_TYPE},    {"txbyte", SQL_REAL_TYPE},
    {"txpackets", SQL_REAL_TYPE},    {"txbytes", SQL_REAL_TYPE},     {"txerrors", SQL_REAL_TYPE},
    {"txdropped", SQL_REAL_TYPE},    {"funcid", SQL_INTEGER_TYPE}};

const TableColumns NicReportData = {
    {"device_id", SQL_INTEGER_TYPE}, {"duration", SQL_REAL_TYPE},      {"bandwidth", SQL_REAL_TYPE},
    {"rxbandwidth", SQL_REAL_TYPE},  {"txbandwidth", SQL_REAL_TYPE},   {"rxpacket", SQL_REAL_TYPE},
    {"rxerrorrate", SQL_REAL_TYPE},  {"rxdroppedrate", SQL_REAL_TYPE}, {"txpacket", SQL_REAL_TYPE},
    {"txerrorrate", SQL_REAL_TYPE},  {"txdroppedrate", SQL_REAL_TYPE}, {"funcid", SQL_INTEGER_TYPE}};

const TableColumns NicReceiveSend = {{"device_id", SQL_INTEGER_TYPE},
                                     {"timestamp", SQL_REAL_TYPE},
                                     {"rx_bandwidth_efficiency", SQL_REAL_TYPE},
                                     {"rx_packets", SQL_REAL_TYPE},
                                     {"rx_error_rate", SQL_REAL_TYPE},
                                     {"rx_dropped_rate", SQL_REAL_TYPE},
                                     {"tx_bandwidth_efficiency", SQL_REAL_TYPE},
                                     {"tx_packets", SQL_REAL_TYPE},
                                     {"tx_error_rate", SQL_REAL_TYPE},
                                     {"tx_dropped_rate", SQL_REAL_TYPE},
                                     {"func_id", SQL_INTEGER_TYPE}};

const TableColumns RoceOriginalData = {
    {"device_id", SQL_INTEGER_TYPE}, {"replayid", SQL_INTEGER_TYPE}, {"timestamp", SQL_REAL_TYPE},
    {"bandwidth", SQL_INTEGER_TYPE}, {"rxpacket", SQL_REAL_TYPE},    {"rxbyte", SQL_REAL_TYPE},
    {"rxpackets", SQL_REAL_TYPE},    {"rxbytes", SQL_REAL_TYPE},     {"rxerrors", SQL_REAL_TYPE},
    {"rxdropped", SQL_REAL_TYPE},    {"txpacket", SQL_REAL_TYPE},    {"txbyte", SQL_REAL_TYPE},
    {"txpackets", SQL_REAL_TYPE},    {"txbytes", SQL_REAL_TYPE},     {"txerrors", SQL_REAL_TYPE},
    {"txdropped", SQL_REAL_TYPE},    {"funcid", SQL_INTEGER_TYPE}};

const TableColumns RoceReportData = {
    {"device_id", SQL_INTEGER_TYPE}, {"duration", SQL_REAL_TYPE},      {"bandwidth", SQL_REAL_TYPE},
    {"rxbandwidth", SQL_REAL_TYPE},  {"txbandwidth", SQL_REAL_TYPE},   {"rxpacket", SQL_REAL_TYPE},
    {"rxerrorrate", SQL_REAL_TYPE},  {"rxdroppedrate", SQL_REAL_TYPE}, {"txpacket", SQL_REAL_TYPE},
    {"txerrorrate", SQL_REAL_TYPE},  {"txdroppedrate", SQL_REAL_TYPE}, {"funcid", SQL_INTEGER_TYPE}};

const TableColumns RoceReceiveSend = {{"device_id", SQL_INTEGER_TYPE},
                                      {"timestamp", SQL_REAL_TYPE},
                                      {"rx_bandwidth_efficiency", SQL_REAL_TYPE},
                                      {"rx_packets", SQL_REAL_TYPE},
                                      {"rx_error_rate", SQL_REAL_TYPE},
                                      {"rx_dropped_rate", SQL_REAL_TYPE},
                                      {"tx_bandwidth_efficiency", SQL_REAL_TYPE},
                                      {"tx_packets", SQL_REAL_TYPE},
                                      {"tx_error_rate", SQL_REAL_TYPE},
                                      {"tx_dropped_rate", SQL_REAL_TYPE},
                                      {"func_id", SQL_INTEGER_TYPE}};

const TableColumns HBMOriginalData = {{"device_id", SQL_INTEGER_TYPE}, {"replayid", SQL_INTEGER_TYPE},
                                      {"timestamp", SQL_REAL_TYPE},    {"counts", SQL_INTEGER_TYPE},
                                      {"event_type", SQL_TEXT_TYPE},   {"hbmid", SQL_INTEGER_TYPE}};

const TableColumns HBMbwData = {{"device_id", SQL_INTEGER_TYPE},
                                {"timestamp", SQL_REAL_TYPE},
                                {"bandwidth", SQL_REAL_TYPE},
                                {"hbmid", SQL_INTEGER_TYPE},
                                {"event_type", SQL_TEXT_TYPE}};

const TableColumns DDRMetricData = {{"device_id", SQL_INTEGER_TYPE}, {"replayid", SQL_INTEGER_TYPE},
                                    {"timestamp", SQL_REAL_TYPE},    {"flux_read", SQL_REAL_TYPE},
                                    {"flux_write", SQL_REAL_TYPE},   {"fluxid_read", SQL_REAL_TYPE},
                                    {"fluxid_write", SQL_REAL_TYPE}};

const TableColumns DDROriginalData = {{"device_id", SQL_INTEGER_TYPE}, {"replayid", SQL_INTEGER_TYPE},
                                      {"timestamp", SQL_NUMERIC_TYPE}, {"counts", SQL_INTEGER_TYPE},
                                      {"unit", SQL_TEXT_TYPE},         {"event", SQL_TEXT_TYPE}};

const TableColumns FusionTask = {{"stream_id", SQL_INTEGER_TYPE},  {"task_id", SQL_INTEGER_TYPE},
                                 {"acc_id", SQL_INTEGER_TYPE},     {"task_type", SQL_TEXT_TYPE},
                                 {"start_time", SQL_REAL_TYPE},    {"end_time", SQL_REAL_TYPE},
                                 {"task_time", SQL_REAL_TYPE},     {"fusion_task_type", SQL_TEXT_TYPE},
                                 {"mission_id", SQL_INTEGER_TYPE}, {"ccu_die_id", SQL_INTEGER_TYPE}};

const TableColumns LLCOriginalData = {{"device_id", SQL_INTEGER_TYPE},
                                      {"timestamp", SQL_REAL_TYPE},
                                      {"counts", SQL_INTEGER_TYPE},
                                      {"event", SQL_INTEGER_TYPE},
                                      {"l3tid", SQL_INTEGER_TYPE}};

const TableColumns LLCEvents = {
    {"device_id", SQL_INTEGER_TYPE}, {"l3tid", SQL_INTEGER_TYPE},  {"timestamp", SQL_REAL_TYPE},
    {"event0", SQL_INTEGER_TYPE},    {"event1", SQL_INTEGER_TYPE}, {"event2", SQL_INTEGER_TYPE},
    {"event3", SQL_INTEGER_TYPE},    {"event4", SQL_INTEGER_TYPE}, {"event5", SQL_INTEGER_TYPE},
    {"event6", SQL_INTEGER_TYPE},    {"event7", SQL_INTEGER_TYPE}};

const TableColumns LLCMetrics = {{"device_id", SQL_INTEGER_TYPE},
                                 {"l3tid", SQL_INTEGER_TYPE},
                                 {"timestamp", SQL_REAL_TYPE},
                                 {"hitrate", SQL_REAL_TYPE},
                                 {"throughput", SQL_REAL_TYPE}};

const TableColumns SampleAICoreOriginalData = {
    {"mode", SQL_INTEGER_TYPE},   {"replayid", SQL_INTEGER_TYPE}, {"timestamp", SQL_NUMERIC_TYPE},
    {"coreid", SQL_INTEGER_TYPE}, {"task_cyc", SQL_TEXT_TYPE},    {"event1", SQL_TEXT_TYPE},
    {"event2", SQL_TEXT_TYPE},    {"event3", SQL_TEXT_TYPE},      {"event4", SQL_TEXT_TYPE},
    {"event5", SQL_TEXT_TYPE},    {"event6", SQL_TEXT_TYPE},      {"event7", SQL_TEXT_TYPE},
    {"event8", SQL_TEXT_TYPE},
};

const TableColumns SampleMetricSummary = {
    {"metric", SQL_TEXT_TYPE},
    {"value", SQL_NUMERIC_TYPE},
    {"coreid", SQL_INTEGER_TYPE},
};

const TableColumns PCIE = {{"timestamp", SQL_INTEGER_TYPE},         {"device_id", SQL_INTEGER_TYPE},
                           {"tx_p_bandwidth_min", SQL_REAL_TYPE},   {"tx_p_bandwidth_max", SQL_REAL_TYPE},
                           {"tx_p_bandwidth_avg", SQL_REAL_TYPE},   {"tx_np_bandwidth_min", SQL_REAL_TYPE},
                           {"tx_np_bandwidth_max", SQL_REAL_TYPE},  {"tx_np_bandwidth_avg", SQL_REAL_TYPE},
                           {"tx_cpl_bandwidth_min", SQL_REAL_TYPE}, {"tx_cpl_bandwidth_max", SQL_REAL_TYPE},
                           {"tx_cpl_bandwidth_avg", SQL_REAL_TYPE}, {"tx_np_latency_min", SQL_REAL_TYPE},
                           {"tx_np_latency_max", SQL_REAL_TYPE},    {"tx_np_latency_avg", SQL_REAL_TYPE},
                           {"rx_p_bandwidth_min", SQL_REAL_TYPE},   {"rx_p_bandwidth_max", SQL_REAL_TYPE},
                           {"rx_p_bandwidth_avg", SQL_REAL_TYPE},   {"rx_np_bandwidth_min", SQL_REAL_TYPE},
                           {"rx_np_bandwidth_max", SQL_REAL_TYPE},  {"rx_np_bandwidth_avg", SQL_REAL_TYPE},
                           {"rx_cpl_bandwidth_min", SQL_REAL_TYPE}, {"rx_cpl_bandwidth_max", SQL_REAL_TYPE},
                           {"rx_cpl_bandwidth_avg", SQL_REAL_TYPE}};

const TableColumns HCCS = {
    {"device_id", SQL_INTEGER_TYPE},
    {"timestamp", SQL_REAL_TYPE},
    {"txthroughput", SQL_INTEGER_TYPE},
    {"rxthroughput", SQL_INTEGER_TYPE},
};

const TableColumns AccPmu = {{"acc_id", SQL_INTEGER_TYPE},          {"read_bandwidth", SQL_INTEGER_TYPE},
                             {"write_bandwidth", SQL_INTEGER_TYPE}, {"read_ost", SQL_INTEGER_TYPE},
                             {"write_ost", SQL_INTEGER_TYPE},       {"timestamp", SQL_NUMERIC_TYPE}};

const TableColumns InterSoc = {
    {"l2_buffer_bw_level", SQL_INTEGER_TYPE}, {"mata_bw_level", SQL_INTEGER_TYPE}, {"sys_time", SQL_REAL_TYPE}};

const TableColumns FreqParse = {{"syscnt", SQL_INTEGER_TYPE}, {"freq", SQL_INTEGER_TYPE}};

const TableColumns AicVoltage = {{"syscnt", SQL_INTEGER_TYPE}, {"voltage", SQL_INTEGER_TYPE}};

const TableColumns BusVoltage = {{"syscnt", SQL_INTEGER_TYPE}, {"voltage", SQL_INTEGER_TYPE}};

const TableColumns MsprofTx = {
    {"pid", SQL_INTEGER_TYPE},        {"tid", SQL_INTEGER_TYPE},          {"category", SQL_INTEGER_TYPE},
    {"event_type", SQL_TEXT_TYPE},    {"payload_type", SQL_INTEGER_TYPE}, {"payload_value", SQL_INTEGER_TYPE},
    {"start_time", SQL_INTEGER_TYPE}, {"end_time", SQL_INTEGER_TYPE},     {"message_type", SQL_INTEGER_TYPE},
    {"message", SQL_TEXT_TYPE},
};

const TableColumns MstxResourceName = {
    {"pid", SQL_INTEGER_TYPE},
    {"tid", SQL_INTEGER_TYPE},
    {"resource_type", SQL_INTEGER_TYPE},
    {"identifier_kind", SQL_INTEGER_TYPE},
    {"resource_id", SQL_TEXT_TYPE},
    {"domain_hash", SQL_TEXT_TYPE},
    {"name", SQL_TEXT_TYPE},
    {"timestamp", SQL_INTEGER_TYPE},
    {"device_id", SQL_INTEGER_TYPE},
    {"stream_id", SQL_INTEGER_TYPE},
};

const TableColumns MsprofTxEx = {
    {"pid", SQL_INTEGER_TYPE},        {"tid", SQL_INTEGER_TYPE},      {"event_type", SQL_TEXT_TYPE},
    {"start_time", SQL_INTEGER_TYPE}, {"end_time", SQL_INTEGER_TYPE}, {"mark_id", SQL_INTEGER_TYPE},
    {"domain", SQL_TEXT_TYPE},        {"message", SQL_TEXT_TYPE},
};

const TableColumns StepTrace = {{"index_id", SQL_INTEGER_TYPE},  {"model_id", SQL_INTEGER_TYPE},
                                {"timestamp", SQL_NUMERIC_TYPE}, {"stream_id", SQL_INTEGER_TYPE},
                                {"task_id", SQL_INTEGER_TYPE},   {"tag_id", SQL_INTEGER_TYPE}};

const TableColumns TaskType = {{"timestamp", SQL_NUMERIC_TYPE},
                               {"stream_id", SQL_INTEGER_TYPE},
                               {"task_id", SQL_INTEGER_TYPE},
                               {"task_type", SQL_TEXT_TYPE},
                               {"task_state", SQL_INTEGER_TYPE}};

const TableColumns TsMemcpy = {{"timestamp", SQL_NUMERIC_TYPE},
                               {"stream_id", SQL_INTEGER_TYPE},
                               {"task_id", SQL_INTEGER_TYPE},
                               {"task_state", SQL_INTEGER_TYPE}};

const TableColumns Mc2CommInfo = {
    {"group_name", SQL_TEXT_TYPE},     {"rank_size", SQL_INTEGER_TYPE},           {"rank_id", SQL_INTEGER_TYPE},
    {"usr_rank_id", SQL_INTEGER_TYPE}, {"aicpu_kfc_stream_id", SQL_INTEGER_TYPE}, {"comm_stream_ids", SQL_TEXT_TYPE},
};

const TableColumns CpuUsage = {{"start_time", SQL_NUMERIC_TYPE},
                               {"end_time", SQL_NUMERIC_TYPE},
                               {"cpu_no", SQL_TEXT_TYPE},
                               {"usage", SQL_REAL_TYPE}};

const TableColumns CpuFreq = {{"timestamp", SQL_NUMERIC_TYPE}, {"cpu_no", SQL_TEXT_TYPE}, {"freq", SQL_REAL_TYPE}};

const TableColumns MemUsage = {
    {"start_time", SQL_NUMERIC_TYPE}, {"end_time", SQL_NUMERIC_TYPE}, {"usage", SQL_REAL_TYPE}};

const TableColumns DiskUsage = {{"start_time", SQL_NUMERIC_TYPE}, {"end_time", SQL_NUMERIC_TYPE},
                                {"disk_read", SQL_REAL_TYPE},     {"disk_write", SQL_REAL_TYPE},
                                {"swap_in", SQL_TEXT_TYPE},       {"usage", SQL_REAL_TYPE}};

const TableColumns NetworkUsage = {{"start_time", SQL_NUMERIC_TYPE},
                                   {"end_time", SQL_NUMERIC_TYPE},
                                   {"usage", SQL_REAL_TYPE},
                                   {"speed", SQL_REAL_TYPE}};

const TableColumns Syscall = {
    {"runtime_comm", SQL_TEXT_TYPE},     {"runtime_pid", SQL_INTEGER_TYPE},      {"runtime_tid", SQL_INTEGER_TYPE},
    {"runtime_api_name", SQL_TEXT_TYPE}, {"runtime_start_time", SQL_REAL_TYPE},  {"runtime_duration", SQL_REAL_TYPE},
    {"runtime_end_time", SQL_REAL_TYPE}, {"runtime_trans_start", SQL_REAL_TYPE}, {"runtime_trans_end", SQL_REAL_TYPE}};

const TableColumns NumaLevelsHierarchyNamesTable = {{"id", SQL_INTEGER_TYPE},
                                                    {"title0_id", SQL_INTEGER_TYPE},
                                                    {"title1_id", SQL_INTEGER_TYPE},
                                                    {"title2_id", SQL_INTEGER_TYPE}};

const TableColumns NumaMetricsTable = {
    {"id", SQL_INTEGER_TYPE}, {"ts", SQL_INTEGER_TYPE}, {"value", SQL_REAL_TYPE}, {"levels_id", SQL_INTEGER_TYPE}};

const TableColumns NumaScalingValuesTable = {
    {"id", SQL_INTEGER_TYPE}, {"level_id", SQL_INTEGER_TYPE}, {"max_value", SQL_REAL_TYPE}};

const TableColumns NumaTitlesNamesTable = {{"id", SQL_INTEGER_TYPE},
                                           {"name", SQL_TEXT_TYPE},
                                           {"description", SQL_TEXT_TYPE},
                                           {"summary_flag", SQL_INTEGER_TYPE},
                                           {"measurement_unit", SQL_TEXT_TYPE},
                                           {"unique_id", SQL_INTEGER_TYPE}};

const TableColumns HostCoreMetricTable = {{"id", SQL_INTEGER_TYPE},     {"ts", SQL_INTEGER_TYPE},
                                          {"value", SQL_REAL_TYPE},     {"desc_id", SQL_INTEGER_TYPE},
                                          {"tid_id", SQL_INTEGER_TYPE}, {"cpu_id", SQL_INTEGER_TYPE}};

const TableColumns HostCoreMetricDescTable = {{"id", SQL_INTEGER_TYPE},
                                              {"name", SQL_TEXT_TYPE},
                                              {"description", SQL_TEXT_TYPE},
                                              {"measurement_unit", SQL_TEXT_TYPE}};

const TableColumns HostCoreProcessTable = {{"id", SQL_INTEGER_TYPE},
                                           {"pid", SQL_INTEGER_TYPE},
                                           {"name", SQL_TEXT_TYPE},
                                           {"start_ts", SQL_INTEGER_TYPE},
                                           {"end_ts", SQL_INTEGER_TYPE}};

const TableColumns HostCoreThreadTable = {{"id", SQL_INTEGER_TYPE},        {"tid", SQL_INTEGER_TYPE},
                                          {"name", SQL_TEXT_TYPE},         {"process_id", SQL_INTEGER_TYPE},
                                          {"parent_id", SQL_INTEGER_TYPE}, {"start_ts", SQL_INTEGER_TYPE},
                                          {"end_ts", SQL_INTEGER_TYPE}};

const TableColumns PaLinkInfo = {{"pa_link_id", SQL_INTEGER_TYPE},
                                 {"pa_link_traffic_monit_rx", SQL_TEXT_TYPE},
                                 {"pa_link_traffic_monit_tx", SQL_TEXT_TYPE},
                                 {"sys_time", SQL_REAL_TYPE}};

const TableColumns PcieInfo = {{"pcie_id", SQL_INTEGER_TYPE},
                               {"pcie_write_bandwidth", SQL_INTEGER_TYPE},
                               {"pcie_read_bandwidth", SQL_INTEGER_TYPE},
                               {"sys_time", SQL_REAL_TYPE}};

const TableColumns PcieInfoV6 = {{"die_id", SQL_INTEGER_TYPE},
                                 {"sys_time", SQL_REAL_TYPE},
                                 {"pcie_write_bandwidth", SQL_INTEGER_TYPE},
                                 {"pcie_read_bandwidth", SQL_INTEGER_TYPE}};

const TableColumns GeLogicStreamInfo = {
    {"physic_stream", SQL_INTEGER_TYPE},
    {"logic_stream", SQL_INTEGER_TYPE},
};

const TableColumns KfcOP = {
    {"model_id", SQL_INTEGER_TYPE},      {"index_id", SQL_INTEGER_TYPE},  {"op_name", SQL_TEXT_TYPE},
    {"start", SQL_NUMERIC_TYPE},         {"end", SQL_NUMERIC_TYPE},       {"group_name", SQL_TEXT_TYPE},
    {"connection_id", SQL_INTEGER_TYPE}, {"op_type", SQL_TEXT_TYPE},      {"relay", SQL_INTEGER_TYPE},
    {"retry", SQL_INTEGER_TYPE},         {"data_type", SQL_TEXT_TYPE},    {"alg_type", SQL_TEXT_TYPE},
    {"count", SQL_NUMERIC_TYPE},         {"rank_size", SQL_INTEGER_TYPE}, {"iter_id", SQL_INTEGER_TYPE},
    {"source", SQL_INTEGER_TYPE},
};

const TableColumns KfcTask = {
    {"model_id", SQL_INTEGER_TYPE},    {"index_id", SQL_INTEGER_TYPE},    {"hccl_name", SQL_TEXT_TYPE},
    {"group_name", SQL_TEXT_TYPE},     {"plane_id", SQL_INTEGER_TYPE},    {"timestamp", SQL_NUMERIC_TYPE},
    {"duration", SQL_REAL_TYPE},       {"op_id", SQL_INTEGER_TYPE},       {"is_master", SQL_INTEGER_TYPE},
    {"stream_id", SQL_INTEGER_TYPE},   {"task_id", SQL_INTEGER_TYPE},     {"context_id", SQL_INTEGER_TYPE},
    {"batch_id", SQL_INTEGER_TYPE},    {"size", SQL_INTEGER_TYPE},        {"bandwidth", SQL_REAL_TYPE},
    {"local_rank", SQL_INTEGER_TYPE},  {"remote_rank", SQL_INTEGER_TYPE}, {"rank_size", SQL_INTEGER_TYPE},
    {"transport_type", SQL_TEXT_TYPE}, {"data_type", SQL_TEXT_TYPE},      {"link_type", SQL_TEXT_TYPE},
    {"rdma_type", SQL_TEXT_TYPE},      {"notify_id", SQL_TEXT_TYPE},      {"iter_id", SQL_INTEGER_TYPE},
    {"source", SQL_INTEGER_TYPE},
};

const TableColumns Sio = {{"acc_id", SQL_INTEGER_TYPE},   {"req_rx", SQL_NUMERIC_TYPE}, {"rsp_rx", SQL_NUMERIC_TYPE},
                          {"snp_rx", SQL_NUMERIC_TYPE},   {"dat_rx", SQL_NUMERIC_TYPE}, {"req_tx", SQL_NUMERIC_TYPE},
                          {"rsp_tx", SQL_NUMERIC_TYPE},   {"snp_tx", SQL_NUMERIC_TYPE}, {"dat_tx", SQL_NUMERIC_TYPE},
                          {"timestamp", SQL_NUMERIC_TYPE}};

const TableColumns TsBlockNum = {{"timestamp", SQL_NUMERIC_TYPE},
                                 {"stream_id", SQL_INTEGER_TYPE},
                                 {"task_id", SQL_INTEGER_TYPE},
                                 {"block_num", SQL_INTEGER_TYPE}};

const TableColumns QosBwData = {
    {"timestamp", SQL_NUMERIC_TYPE}, {"die_id", SQL_NUMERIC_TYPE}, {"bw1", SQL_NUMERIC_TYPE},
    {"bw2", SQL_NUMERIC_TYPE},       {"bw3", SQL_NUMERIC_TYPE},    {"bw4", SQL_NUMERIC_TYPE},
    {"bw5", SQL_NUMERIC_TYPE},       {"bw6", SQL_NUMERIC_TYPE},    {"bw7", SQL_NUMERIC_TYPE},
    {"bw8", SQL_NUMERIC_TYPE},       {"bw9", SQL_NUMERIC_TYPE},    {"bw10", SQL_NUMERIC_TYPE},
};

const TableColumns L2CacheParse = {{"task_type", SQL_NUMERIC_TYPE},
                                   {"stream_id", SQL_NUMERIC_TYPE},
                                   {"task_id", SQL_NUMERIC_TYPE},
                                   {"event_lists", SQL_TEXT_TYPE}};

const TableColumns L2CacheSummary = {{"task_type", SQL_NUMERIC_TYPE},
                                     {"stream_id", SQL_NUMERIC_TYPE},
                                     {"task_id", SQL_NUMERIC_TYPE},
                                     {"hit_rate", SQL_REAL_TYPE},
                                     {"victim_rate", SQL_REAL_TYPE}};

const TableColumns MemcpyInfo = {
    {"stream_id", SQL_NUMERIC_TYPE},        {"batch_id", SQL_NUMERIC_TYPE},  {"task_id", SQL_NUMERIC_TYPE},
    {"context_id", SQL_NUMERIC_TYPE},       {"device_id", SQL_NUMERIC_TYPE}, {"data_size", SQL_NUMERIC_TYPE},
    {"memcpy_direction", SQL_NUMERIC_TYPE},
};

const TableColumns NetDevStats = {{"device_id", SQL_INTEGER_TYPE},        {"timestamp", SQL_INTEGER_TYPE},
                                  {"mac_tx_pfc_pkt", SQL_INTEGER_TYPE},   {"mac_rx_pfc_pkt", SQL_INTEGER_TYPE},
                                  {"mac_tx_total_oct", SQL_INTEGER_TYPE}, {"mac_rx_total_oct", SQL_INTEGER_TYPE},
                                  {"mac_tx_bad_oct", SQL_INTEGER_TYPE},   {"mac_rx_bad_oct", SQL_INTEGER_TYPE},
                                  {"roce_tx_all_pkt", SQL_INTEGER_TYPE},  {"roce_rx_all_pkt", SQL_INTEGER_TYPE},
                                  {"roce_tx_err_pkt", SQL_INTEGER_TYPE},  {"roce_rx_err_pkt", SQL_INTEGER_TYPE},
                                  {"roce_tx_cnp_pkt", SQL_INTEGER_TYPE},  {"roce_rx_cnp_pkt", SQL_INTEGER_TYPE},
                                  {"roce_new_pkt_rty", SQL_INTEGER_TYPE}, {"nic_tx_all_oct", SQL_INTEGER_TYPE},
                                  {"nic_rx_all_oct", SQL_INTEGER_TYPE}};

const TableColumns OpReport = {
    {"op_type", SQL_TEXT_TYPE},       {"core_type", SQL_TEXT_TYPE}, {"occurrences", SQL_TEXT_TYPE},
    {"total_time", SQL_NUMERIC_TYPE}, {"min", SQL_NUMERIC_TYPE},    {"avg", SQL_NUMERIC_TYPE},
    {"max", SQL_NUMERIC_TYPE},        {"ratio", SQL_TEXT_TYPE},
};

const TableColumns V6BlockPmu = {{"stream_id", SQL_NUMERIC_TYPE},  {"task_id", SQL_NUMERIC_TYPE},
                                 {"subtask_id", SQL_NUMERIC_TYPE}, {"batch_id", SQL_NUMERIC_TYPE},
                                 {"start_time", SQL_NUMERIC_TYPE}, {"duration", SQL_REAL_TYPE},
                                 {"core_type", SQL_INTEGER_TYPE},  {"core_id", SQL_INTEGER_TYPE}};

const TableColumns UBBwData = {
    {"device_id", SQL_NUMERIC_TYPE},      {"port_id", SQL_NUMERIC_TYPE},      {"time_stamp", SQL_NUMERIC_TYPE},
    {"udma_rx_bind", SQL_NUMERIC_TYPE},   {"udma_tx_bind", SQL_NUMERIC_TYPE}, {"rx_port_band_width", SQL_NUMERIC_TYPE},
    {"rx_packet_rate", SQL_NUMERIC_TYPE}, {"rx_bytes", SQL_NUMERIC_TYPE},     {"rx_packets", SQL_NUMERIC_TYPE},
    {"rx_errors", SQL_NUMERIC_TYPE},      {"rx_dropped", SQL_NUMERIC_TYPE},   {"tx_port_band_width", SQL_NUMERIC_TYPE},
    {"tx_packet_rate", SQL_NUMERIC_TYPE}, {"tx_bytes", SQL_NUMERIC_TYPE},     {"tx_packets", SQL_NUMERIC_TYPE},
    {"tx_errors", SQL_NUMERIC_TYPE},      {"tx_dropped", SQL_NUMERIC_TYPE},
};

const TableColumns BiuInstrStatus = {
    {"group_id", "INTEGER"},  {"core_type", "TEXT"},   {"block_id", "INTEGER"},        {"instruction", "TEXT"},
    {"timestamp", "NUMERIC"}, {"duration", "NUMERIC"}, {"checkpoint_info", "INTEGER"},
};

const TableColumns DPUTaskTrack = {{"dpu_device_id", SQL_INTEGER_TYPE}, {"thread_id", SQL_INTEGER_TYPE},
                                   {"start_time", SQL_NUMERIC_TYPE},    {"end_time", SQL_NUMERIC_TYPE},
                                   {"task_type", SQL_TEXT_TYPE},        {"stream_id", SQL_INTEGER_TYPE},
                                   {"task_id", SQL_INTEGER_TYPE},       {"kernel_name", SQL_TEXT_TYPE}};

const TableColumns DPUHcclTrack = {{"npu_device_id", SQL_INTEGER_TYPE}, {"dpu_device_id", SQL_INTEGER_TYPE},
                                   {"thread_id", SQL_INTEGER_TYPE},     {"start_time", SQL_NUMERIC_TYPE},
                                   {"end_time", SQL_NUMERIC_TYPE},      {"op_name", SQL_TEXT_TYPE},
                                   {"group_name", SQL_TEXT_TYPE},       {"group_name_id", SQL_TEXT_TYPE},
                                   {"local_rank", SQL_INTEGER_TYPE},    {"remote_rank", SQL_INTEGER_TYPE},
                                   {"rank_size", SQL_INTEGER_TYPE},     {"src_addr", SQL_TEXT_TYPE},
                                   {"dst_addr", SQL_TEXT_TYPE},         {"data_size", SQL_INTEGER_TYPE},
                                   {"stream_id", SQL_INTEGER_TYPE},     {"task_id", SQL_INTEGER_TYPE},
                                   {"aicpu_task_id", SQL_INTEGER_TYPE}, {"plane_id", SQL_INTEGER_TYPE},
                                   {"op_type", SQL_TEXT_TYPE},          {"data_type", SQL_TEXT_TYPE},
                                   {"link_type", SQL_TEXT_TYPE},        {"transport_type", SQL_TEXT_TYPE},
                                   {"rdma_type", SQL_TEXT_TYPE},        {"role", SQL_TEXT_TYPE},
                                   {"ccl_tag", SQL_TEXT_TYPE},          {"notify_id", SQL_TEXT_TYPE},
                                   {"work_flow_mode", SQL_TEXT_TYPE},   {"stage", SQL_TEXT_TYPE}};
}  // namespace

const TableColumns AiCpuData = {{"stream_id", SQL_INTEGER_TYPE},  {"task_id", SQL_INTEGER_TYPE},
                                {"sys_start", SQL_NUMERIC_TYPE},  {"sys_end", SQL_NUMERIC_TYPE},
                                {"node_name", SQL_TEXT_TYPE},     {"compute_time", SQL_REAL_TYPE},
                                {"memcpy_time", SQL_REAL_TYPE},   {"task_time", SQL_REAL_TYPE},
                                {"dispatch_time", SQL_REAL_TYPE}, {"total_time", SQL_REAL_TYPE}};

const TableColumns AiCpuDp = {{"timestamp", SQL_NUMERIC_TYPE},
                              {"action", SQL_TEXT_TYPE},
                              {"source", SQL_TEXT_TYPE},
                              {"buffer_size", SQL_INTEGER_TYPE}};

const TableColumns ModelWithQ = {{"index_id", SQL_INTEGER_TYPE},
                                 {"model_id", SQL_INTEGER_TYPE},
                                 {"timestamp", SQL_NUMERIC_TYPE},
                                 {"tag_id", SQL_INTEGER_TYPE},
                                 {"event_id", SQL_INTEGER_TYPE}};

const TableColumns DataQueue = {{"node_name", SQL_TEXT_TYPE},
                                {"queue_size", SQL_INTEGER_TYPE},
                                {"start_time", SQL_REAL_TYPE},
                                {"end_time", SQL_REAL_TYPE},
                                {"duration", SQL_REAL_TYPE}};

const TableColumns KfcCommTurn = {{"device_id", SQL_INTEGER_TYPE},
                                  {"stream_id", SQL_INTEGER_TYPE},
                                  {"task_id", SQL_INTEGER_TYPE},
                                  {"comm_turn", SQL_INTEGER_TYPE},
                                  {"current_turn", SQL_INTEGER_TYPE},
                                  {"server_start_time", SQL_NUMERIC_TYPE},
                                  {"wait_msg_start_time", SQL_NUMERIC_TYPE},
                                  {"kfc_alg_exe_start_time", SQL_NUMERIC_TYPE},
                                  {"send_task_start_time", SQL_NUMERIC_TYPE},
                                  {"send_sqe_finish_time", SQL_NUMERIC_TYPE},
                                  {"rtsq_exe_end_time", SQL_NUMERIC_TYPE},
                                  {"server_end_time", SQL_NUMERIC_TYPE}};

const TableColumns KfcComputeTurn = {{"device_id", SQL_INTEGER_TYPE},
                                     {"stream_id", SQL_INTEGER_TYPE},
                                     {"task_id", SQL_INTEGER_TYPE},
                                     {"compute_turn", SQL_INTEGER_TYPE},
                                     {"current_turn", SQL_INTEGER_TYPE},
                                     {"wait_compute_start_time", SQL_NUMERIC_TYPE},
                                     {"compute_start_time", SQL_NUMERIC_TYPE},
                                     {"compute_exe_end_time", SQL_NUMERIC_TYPE}};

const TableColumns AicpuTaskFlip = {{"stream_id", SQL_INTEGER_TYPE},
                                    {"timestamp", SQL_NUMERIC_TYPE},
                                    {"task_id", SQL_INTEGER_TYPE},
                                    {"flip_num", SQL_INTEGER_TYPE}};

const TableColumns AicpuMasterStreamHcclTask = {
    {"timestamp", SQL_NUMERIC_TYPE},     {"aicpu_stream_id", SQL_INTEGER_TYPE},
    {"aicpu_task_id", SQL_INTEGER_TYPE}, {"aicpu_batch_id", SQL_INTEGER_TYPE},
    {"stream_id", SQL_INTEGER_TYPE},     {"task_id", SQL_INTEGER_TYPE},
    {"batch_id", SQL_INTEGER_TYPE},      {"type", SQL_INTEGER_TYPE}};

const TableColumns DeviceHcclOpInfo = {
    {"timestamp", SQL_NUMERIC_TYPE}, {"relay", SQL_INTEGER_TYPE},     {"retry", SQL_INTEGER_TYPE},
    {"data_type", SQL_TEXT_TYPE},    {"alg_type", SQL_TEXT_TYPE},     {"count", SQL_NUMERIC_TYPE},
    {"group_name", SQL_TEXT_TYPE},   {"stream_id", SQL_INTEGER_TYPE}, {"task_id", SQL_INTEGER_TYPE},
    {"rank_size", SQL_INTEGER_TYPE}, {"source", SQL_INTEGER_TYPE}};

const TableColumns KfcInfo = {
    {"timestamp", SQL_NUMERIC_TYPE},   {"op_name", SQL_TEXT_TYPE},           {"ccl_tag", SQL_TEXT_TYPE},
    {"group_name", SQL_TEXT_TYPE},     {"local_rank", SQL_INTEGER_TYPE},     {"remote_rank", SQL_INTEGER_TYPE},
    {"rank_size", SQL_INTEGER_TYPE},   {"work_flow_mode", SQL_INTEGER_TYPE}, {"plane_id", SQL_INTEGER_TYPE},
    {"context_id", SQL_INTEGER_TYPE},  {"notify_id", SQL_TEXT_TYPE},         {"stage", SQL_TEXT_TYPE},
    {"role", SQL_TEXT_TYPE},           {"src_addr", SQL_TEXT_TYPE},          {"dst_addr", SQL_TEXT_TYPE},
    {"size", SQL_INTEGER_TYPE},        {"op_type", SQL_TEXT_TYPE},           {"data_type", SQL_TEXT_TYPE},
    {"link_type", SQL_TEXT_TYPE},      {"transport_type", SQL_TEXT_TYPE},    {"rdma_type", SQL_TEXT_TYPE},
    {"stream_id", SQL_INTEGER_TYPE},   {"task_id", SQL_INTEGER_TYPE},        {"batch_id", SQL_INTEGER_TYPE},
    {"record_index", SQL_INTEGER_TYPE}};

const TableColumns LowPower = {
    {"timestamp", SQL_NUMERIC_TYPE},  {"die_id", SQL_NUMERIC_TYPE},     {"data0_hard", SQL_NUMERIC_TYPE},
    {"data1_hard", SQL_NUMERIC_TYPE}, {"data2_hard", SQL_NUMERIC_TYPE}, {"data3_hard", SQL_NUMERIC_TYPE},
    {"data4_hard", SQL_NUMERIC_TYPE}, {"data5_hard", SQL_NUMERIC_TYPE}, {"data6_hard", SQL_NUMERIC_TYPE},
    {"data7_hard", SQL_NUMERIC_TYPE}, {"data8_hard", SQL_NUMERIC_TYPE}, {"data9_hard", SQL_NUMERIC_TYPE},
    {"data0_soft", SQL_NUMERIC_TYPE}, {"data1_soft", SQL_NUMERIC_TYPE}, {"data2_soft", SQL_NUMERIC_TYPE},
    {"data3_soft", SQL_NUMERIC_TYPE}, {"data4_soft", SQL_NUMERIC_TYPE}, {"data5_soft", SQL_NUMERIC_TYPE},
    {"data6_soft", SQL_NUMERIC_TYPE}, {"data7_soft", SQL_NUMERIC_TYPE}, {"data8_soft", SQL_NUMERIC_TYPE},
    {"data9_soft", SQL_NUMERIC_TYPE},
};

std::string Database::GetDBName() const { return dbName_; }

TableColumns Database::GetTableCols(const std::string &tableName)
{
    auto iter = tableColNames_.find(tableName);
    if (iter == tableColNames_.end())
    {
        ERROR("There is no table name % in tableColNames.", tableName);
        return {};
    }
    return iter->second;
}

ApiEventDB::ApiEventDB()
{
    dbName_ = "api_event.db";
    tableColNames_["ApiData"] = ApiEventData;
}

CCUInfoDB::CCUInfoDB()
{
    dbName_ = "ccu_add_info.db";
    tableColNames_["CCUTaskInfo"] = CCUTaskInfo;
    tableColNames_["CCUWaitSignalInfo"] = CCUWaitSignalInfo;
    tableColNames_["CCUGroupInfo"] = CCUGroupInfo;
}

CCUDB::CCUDB()
{
    dbName_ = "ccu.db";
    tableColNames_["OriginMission"] = CCUMission;
    tableColNames_["OriginChannel"] = CCUChannel;
    tableColNames_["OriginChannelV62"] = CCUChannelV62;
}

RuntimeDB::RuntimeDB()
{
    dbName_ = "runtime.db";
    tableColNames_["HostTask"] = HostTask;
    tableColNames_["MemcpyInfo"] = MemcpyInfo;
}

GEInfoDB::GEInfoDB()
{
    dbName_ = "ge_info.db";
    tableColNames_["TaskInfo"] = TaskInfo;
    tableColNames_["StepInfo"] = StepInfo;
}

StreamExpandSpecDB::StreamExpandSpecDB()
{
    dbName_ = "stream_expand_spec.db";
    tableColNames_["StreamExpandSpec"] = StreamExpandSpec;
}

StaticOpMemDB::StaticOpMemDB()
{
    dbName_ = "static_op_mem.db";
    tableColNames_["StaticOpMem"] = StaticOpMem;
}

StreamInfoDB::StreamInfoDB()
{
    dbName_ = "stream_info.db";
    tableColNames_["CaptureStreamInfo"] = CaptureStreamInfo;
}

HashDB::HashDB()
{
    dbName_ = "ge_hash.db";
    tableColNames_["GeHashInfo"] = GeHashInfo;
    tableColNames_["TypeHashInfo"] = TypeHashInfo;
}

GeModelInfoDB::GeModelInfoDB()
{
    dbName_ = "ge_model_info.db";
    tableColNames_["GeFusionOpInfo"] = GeFusionOPInfo;
    tableColNames_["ModelName"] = ModelName;
}

HCCLDB::HCCLDB()
{
    dbName_ = "hccl.db";
    tableColNames_["HCCLTask"] = HCCLTask;
    tableColNames_["HCCLOP"] = HCCLOP;
}

RtsTrackDB::RtsTrackDB()
{
    dbName_ = "rts_track.db";
    tableColNames_["HostTaskFlip"] = HostTaskFlip;
    tableColNames_["RuntimeOpInfo"] = RuntimeOpInfo;
}

AscendTaskDB::AscendTaskDB()
{
    dbName_ = "ascend_task.db";
    tableColNames_["AscendTask"] = AscendTask;
}

TraceDB::TraceDB()
{
    dbName_ = "trace.db";
    tableColNames_["all_reduce"] = AllReduce;
    tableColNames_["get_next"] = GetNext;
    tableColNames_["training_trace"] = TrainingTrace;
}

HCCLSingleDeviceDB::HCCLSingleDeviceDB()
{
    dbName_ = "hccl_single_device.db";
    tableColNames_["HcclOpReport"] = HcclOpReport;
    tableColNames_["KfcOpReport"] = KfcOpReport;
    tableColNames_["HCCLOpSingleDevice"] = HCCLOpSingleDevice;
    tableColNames_["HCCLTaskSingleDevice"] = HCCLTaskSingleDevice;
    tableColNames_["KfcOP"] = KfcOP;
    tableColNames_["KfcTask"] = KfcTask;
}

NpuMemDB::NpuMemDB()
{
    dbName_ = "npu_mem.db";
    tableColNames_["NpuMem"] = NpuMem;
}

NpuModuleMemDB::NpuModuleMemDB()
{
    dbName_ = "npu_module_mem.db";
    tableColNames_["NpuModuleMem"] = NpuModuleMem;
}

TaskMemoryDB::TaskMemoryDB()
{
    dbName_ = "task_memory.db";
    tableColNames_["NpuOpMemRaw"] = NpuOpMemRaw;
    tableColNames_["NpuOpMem"] = NpuOpMem;
    tableColNames_["NpuOpMemRec"] = NpuOpMemRec;
}

PmuCounterDB::PmuCounterDB()
{
    dbName_ = "pmu_counter.db";
    tableColNames_["PmuCounterMeta"] = PmuCounterMeta;
    tableColNames_["PmuCounterDict"] = PmuCounterDict;
    tableColNames_["PmuCounterSample"] = PmuCounterSample;
}

NicDB::NicDB()
{
    dbName_ = "nic.db";
    tableColNames_["NicOriginalData"] = NicOriginalData;
    tableColNames_["NicReportData"] = NicReportData;
}

NicReceiveSendDB::NicReceiveSendDB()
{
    dbName_ = "nicreceivesend_table.db";
    tableColNames_["NicReceiveSend"] = NicReceiveSend;
}

RoceDB::RoceDB()
{
    dbName_ = "roce.db";
    tableColNames_["RoceOriginalData"] = RoceOriginalData;
    tableColNames_["RoceReportData"] = RoceReportData;
}

RoceReceiveSendDB::RoceReceiveSendDB()
{
    dbName_ = "rocereceivesend_table.db";
    tableColNames_["RoceReceiveSend"] = RoceReceiveSend;
}

HBMDB::HBMDB()
{
    dbName_ = "hbm.db";
    tableColNames_["HBMOriginalData"] = HBMOriginalData;
    tableColNames_["HBMbwData"] = HBMbwData;
}

DDRDB::DDRDB()
{
    dbName_ = "ddr.db";
    tableColNames_["DDROriginalData"] = DDROriginalData;
    tableColNames_["DDRMetricData"] = DDRMetricData;
}

FusionTaskDB::FusionTaskDB()
{
    dbName_ = "fusion_task.db";
    tableColNames_["FusionTask"] = FusionTask;
}

LLCDB::LLCDB()
{
    dbName_ = "llc.db";
    tableColNames_["LLCOriginalData"] = LLCOriginalData;
    tableColNames_["LLCEvents"] = LLCEvents;
    tableColNames_["LLCMetrics"] = LLCMetrics;
}
AccPmuDB::AccPmuDB()
{
    dbName_ = "acc_pmu.db";
    tableColNames_["AccPmu"] = AccPmu;
}

SocProfilerDB::SocProfilerDB()
{
    dbName_ = "soc_profiler.db";
    tableColNames_["InterSoc"] = InterSoc;
}

AicoreDB::AicoreDB()
{
    dbName_ = "aicore.db";
    tableColNames_["AICoreOriginalData"] = SampleAICoreOriginalData;
    tableColNames_["MetricSummary"] = SampleMetricSummary;
}

AiVectorCoreDB::AiVectorCoreDB()
{
    dbName_ = "ai_vector_core.db";
    tableColNames_["AICoreOriginalData"] = SampleAICoreOriginalData;
    tableColNames_["MetricSummary"] = SampleMetricSummary;
}

PCIeDB::PCIeDB()
{
    dbName_ = "pcie.db";
    tableColNames_["PcieOriginalData"] = PCIE;
}

HCCSDB::HCCSDB()
{
    dbName_ = "hccs.db";
    tableColNames_["HCCSEventsData"] = HCCS;
}

NetDevStatsDB::NetDevStatsDB()
{
    dbName_ = "netdev_stats.db";
    tableColNames_["NetDevStatsOriginalData"] = NetDevStats;
}

const TableColumns DvppOriginalData = {
    {"device_id", SQL_TEXT_TYPE}, {"replayid", SQL_TEXT_TYPE},   {"timestamp", SQL_NUMERIC_TYPE},
    {"dvppid", SQL_TEXT_TYPE},    {"enginetype", SQL_TEXT_TYPE}, {"engineid", SQL_TEXT_TYPE},
    {"alltime", SQL_REAL_TYPE},   {"allframe", SQL_REAL_TYPE},   {"allutilization", SQL_TEXT_TYPE},
    {"proctime", SQL_REAL_TYPE},  {"procframe", SQL_REAL_TYPE},  {"procutilization", SQL_TEXT_TYPE},
    {"lasttime", SQL_REAL_TYPE},  {"lastframe", SQL_REAL_TYPE},
};

const TableColumns DvppReportData = {
    {"dvppid", SQL_TEXT_TYPE},         {"device_id", SQL_TEXT_TYPE}, {"enginetype", SQL_TEXT_TYPE},
    {"engineid", SQL_TEXT_TYPE},       {"alltime", SQL_TEXT_TYPE},   {"allframe", SQL_TEXT_TYPE},
    {"allutilization", SQL_TEXT_TYPE},
};

const TableColumns DvppTreeData = {
    {"device_id", SQL_INTEGER_TYPE},
    {"engineType", SQL_INTEGER_TYPE},
    {"engineId", SQL_INTEGER_TYPE},
};

DvppDB::DvppDB()
{
    dbName_ = "peripheral.db";
    tableColNames_["DvppOriginalData"] = DvppOriginalData;
    tableColNames_["DvppReportData"] = DvppReportData;
    tableColNames_["DvppTreeData"] = DvppTreeData;
}

FreqDB::FreqDB()
{
    dbName_ = "freq.db";
    tableColNames_["FreqParse"] = FreqParse;
}

VoltageDB::VoltageDB()
{
    dbName_ = "voltage.db";
    tableColNames_["AicVoltage"] = AicVoltage;
    tableColNames_["BusVoltage"] = BusVoltage;
}

MsprofTxDB::MsprofTxDB()
{
    dbName_ = "msproftx.db";
    tableColNames_["MsprofTx"] = MsprofTx;
    tableColNames_["MsprofTxEx"] = MsprofTxEx;
    tableColNames_["MstxResourceName"] = MstxResourceName;
}

StepTraceDB::StepTraceDB()
{
    dbName_ = "step_trace.db";
    tableColNames_["StepTrace"] = StepTrace;
    tableColNames_["step_trace_data"] = StepTraceData;
    tableColNames_["StepTime"] = StepTime;
    tableColNames_["TaskType"] = TaskType;
    tableColNames_["TsMemcpy"] = TsMemcpy;
    tableColNames_["TsBlockNum"] = TsBlockNum;
    tableColNames_["DeviceTaskFlip"] = DeviceTaskFlip;
    tableColNames_["ModelWithQ"] = ModelWithQ;
}

KfcInfoDB::KfcInfoDB()
{
    dbName_ = "kfc_info.db";
    tableColNames_["KfcCommTurn"] = KfcCommTurn;
    tableColNames_["KfcComputeTurn"] = KfcComputeTurn;
    tableColNames_["AicpuTaskFlip"] = AicpuTaskFlip;
    tableColNames_["AicpuMasterStreamHcclTask"] = AicpuMasterStreamHcclTask;
    tableColNames_["DeviceHcclOpInfo"] = DeviceHcclOpInfo;
    tableColNames_["KfcInfo"] = KfcInfo;
}

Mc2CommInfoDB::Mc2CommInfoDB()
{
    dbName_ = "mc2_comm_info.db";
    tableColNames_["Mc2CommInfo"] = Mc2CommInfo;
}

HostCpuUsage::HostCpuUsage()
{
    dbName_ = "host_cpu_usage.db";
    tableColNames_["CpuUsage"] = CpuUsage;
}

HostCpuFreq::HostCpuFreq()
{
    dbName_ = "host_cpu_freq.db";
    tableColNames_["CpuFreq"] = CpuFreq;
}

HostMemUsage::HostMemUsage()
{
    dbName_ = "host_mem_usage.db";
    tableColNames_["MemUsage"] = MemUsage;
}

HostDiskUsage::HostDiskUsage()
{
    dbName_ = "host_disk_usage.db";
    tableColNames_["DiskUsage"] = DiskUsage;
}

HostNetworkUsage::HostNetworkUsage()
{
    dbName_ = "host_network_usage.db";
    tableColNames_["NetworkUsage"] = NetworkUsage;
}

HostRuntimeApi::HostRuntimeApi()
{
    dbName_ = "host_runtime_api.db";
    tableColNames_["Syscall"] = Syscall;
}

HostNuma::HostNuma()
{
    dbName_ = "platform.db";
    tableColNames_["NUMA_LEVELS_HIERARCHY_NAMES"] = NumaLevelsHierarchyNamesTable;
    tableColNames_["NUMA_METRICS"] = NumaMetricsTable;
    tableColNames_["NUMA_SCALING_VALUES"] = NumaScalingValuesTable;
    tableColNames_["NUMA_TITLES_NAMES"] = NumaTitlesNamesTable;
}

HostCore::HostCore()
{
    dbName_ = "thread.db";
    tableColNames_["HOST_CORE_METRIC"] = HostCoreMetricTable;
    tableColNames_["HOST_CORE_METRIC_DESC"] = HostCoreMetricDescTable;
    tableColNames_["HOST_CORE_PROCESS"] = HostCoreProcessTable;
    tableColNames_["HOST_CORE_THREAD"] = HostCoreThreadTable;
}

ChipTransDB::ChipTransDB()
{
    dbName_ = "chip_trans.db";
    tableColNames_["PaLinkInfo"] = PaLinkInfo;
    tableColNames_["PcieInfo"] = PcieInfo;
    tableColNames_["PcieInfoV6"] = PcieInfoV6;
}

GeLogicStreamDB::GeLogicStreamDB()
{
    dbName_ = "ge_logic_stream_info.db";
    tableColNames_["GeLogicStreamInfo"] = GeLogicStreamInfo;
}

SioDB::SioDB()
{
    dbName_ = "sio.db";
    tableColNames_["Sio"] = Sio;
}

QosDB::QosDB()
{
    dbName_ = "qos.db";
    tableColNames_["QosBwData"] = QosBwData;
}

OpCounterDB::OpCounterDB()
{
    dbName_ = "op_counter.db";
    tableColNames_["op_report"] = OpReport;
}

MetricSummaryDB::MetricSummaryDB()
{
    dbName_ = "metric_summary.db";
    tableColNames_["V6BlockPmu"] = V6BlockPmu;
}

AicpuDB::AicpuDB()
{
    dbName_ = "ai_cpu.db";
    tableColNames_["AiCpuData"] = AiCpuData;
    tableColNames_["AiCpuDP"] = AiCpuDp;
}

DataPreprocessDB::DataPreprocessDB()
{
    dbName_ = "data_preprocess.db";
    tableColNames_["DataQueue"] = DataQueue;
}

DPUDB::DPUDB()
{
    dbName_ = "dpu.db";
    tableColNames_["DPUTaskTrack"] = DPUTaskTrack;
    tableColNames_["DPUHcclTrack"] = DPUHcclTrack;
}
UbDB::UbDB()
{
    dbName_ = "ub.db";
    tableColNames_["UBBwData"] = UBBwData;
}

BiuPerfDB::BiuPerfDB()
{
    dbName_ = "biu_perf.db";
    tableColNames_["BiuInstrStatus"] = BiuInstrStatus;
}

SocPmuDB::SocPmuDB()
{
    dbName_ = "soc_pmu.db";
    const TableColumns rawColumns{{"task_type", SQL_NUMERIC_TYPE},
                                  {"stream_id", SQL_NUMERIC_TYPE},
                                  {"task_id", SQL_NUMERIC_TYPE},
                                  {"event_lists", SQL_TEXT_TYPE}};
    tableColNames_["SocPmu"] = rawColumns;
    tableColNames_["PageFault"] = rawColumns;
    tableColNames_["SocPmuSummary"] = {{"task_type", SQL_NUMERIC_TYPE},
                                       {"stream_id", SQL_NUMERIC_TYPE},
                                       {"task_id", SQL_NUMERIC_TYPE},
                                       {"hit_rate", SQL_NUMERIC_TYPE},
                                       {"miss_rate", SQL_NUMERIC_TYPE}};
}

L2CacheDB::L2CacheDB()
{
    dbName_ = "l2cache.db";
    tableColNames_["L2CacheParse"] = L2CacheParse;
    tableColNames_["L2CacheSummary"] = L2CacheSummary;
}
LowPowerDB::LowPowerDB()
{
    dbName_ = "lowpower.db";
    tableColNames_["LowPower"] = LowPower;
}
}  // namespace Infra
}  // namespace Analysis
