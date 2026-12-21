# -------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This file is part of the MindStudio project.
#
# MindStudio is licensed under Mulan PSL v2.
# You can use this software according to the terms and conditions of the Mulan PSL v2.
# You may obtain a copy of Mulan PSL v2 at:
#
#    http://license.coscl.org.cn/MulanPSL2
#
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
# EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
# MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
# See the Mulan PSL v2 for more details.
# -------------------------------------------------------------------------
"""PTA 单卡指标、内存、系统资源和全开关交付件校验。"""

import stat
from itertools import chain
from pathlib import Path

from utils.file_check import FileChecker

from checkers.pta import CORE_TABLES, HOST_TABLES, MEMORY_TABLES, TRACE_TABLES, check_db, outputs

_LENET_OPS = ["Conv2D*", "*TransData*"]
_KERNEL_HEADERS = [
    "Step Id",
    "Model ID",
    "Task ID",
    "Stream ID",
    "Name",
    "Type",
    "OP State",
    "Accelerator Core",
    "Start Time(us)",
    "Duration(us)",
    "Wait Time(us)",
    "Block Num",
    "Mix Block Num",
    "HF32 Eligible",
    "Input Shapes",
    "Input Data Types",
    "Input Formats",
    "Output Shapes",
    "Output Data Types",
    "Output Formats",
    "Context ID",
    "aicore_time(us)",
    "aic_total_cycles",
    "aiv_time(us)",
    "aiv_total_cycles",
]


def _pipe_headers(core: str, pipelines: tuple[str, ...]) -> list[str]:
    headers = []
    for pipe in pipelines:
        headers.extend([f"{core}_{pipe}_time(us)", f"{core}_{pipe}_ratio"])
    headers.append(f"{core}_icache_miss_rate")
    return headers


PMU_HEADERS = {
    "PipeUtilization": [
        *_pipe_headers("aic", ("mac", "scalar", "mte1", "mte2", "fixpipe")),
        *_pipe_headers("aiv", ("vec", "scalar", "mte2", "mte3")),
        "cube_utilization(%)",
    ],
    "ArithmeticUtilization": [
        "aic_mac_fp16_ratio",
        "aic_mac_int8_ratio",
        "aic_cube_fops",
        "aiv_vec_fp32_ratio",
        "aiv_vec_fp16_ratio",
        "aiv_vec_int32_ratio",
        "aiv_vec_misc_ratio",
        "aiv_vector_fops",
    ],
    "Memory": [
        "aic_l1_read_bw(GB/s)",
        "aic_l1_write_bw(GB/s)",
        "aic_main_mem_read_bw(GB/s)",
        "aic_main_mem_write_bw(GB/s)",
        "aic_l2_read_bw(GB/s)",
        "aic_l2_write_bw(GB/s)",
        "aiv_ub_read_bw(GB/s)",
        "aiv_ub_write_bw(GB/s)",
        "aiv_main_mem_read_bw(GB/s)",
        "aiv_main_mem_write_bw(GB/s)",
        "aiv_l2_read_bw(GB/s)",
        "aiv_l2_write_bw(GB/s)",
    ],
    "MemoryL0": [
        "aic_l0a_read_bw(GB/s)",
        "aic_l0a_write_bw(GB/s)",
        "aic_l0b_read_bw(GB/s)",
        "aic_l0b_write_bw(GB/s)",
        "aic_l0c_read_bw_cube(GB/s)",
        "aic_l0c_write_bw_cube(GB/s)",
        "aiv_l0c_read_bw(GB/s)",
        "aiv_l0c_write_bw(GB/s)",
    ],
    "ResourceConflictRatio": [
        "aiv_vec_bankgroup_cflt_ratio",
        "aiv_vec_bank_cflt_ratio",
        "aiv_vec_resc_cflt_ratio",
    ],
    "MemoryUB": [
        "aic_ub_read_bw_scalar(GB/s)",
        "aic_ub_write_bw_scalar(GB/s)",
        "aiv_ub_read_bw_vector(GB/s)",
        "aiv_ub_write_bw_vector(GB/s)",
        "aiv_ub_read_bw_scalar(GB/s)",
        "aiv_ub_write_bw_scalar(GB/s)",
    ],
    "L2Cache": [
        "aic_write_cache_hit",
        "aic_write_cache_miss_allocate",
        "aic_r0_read_cache_hit",
        "aic_r0_read_cache_miss_allocate",
        "aic_r1_read_cache_hit",
        "aic_r1_read_cache_miss_allocate",
        "aiv_write_cache_hit",
        "aiv_write_cache_miss_allocate",
        "aiv_r0_read_cache_hit",
        "aiv_r0_read_cache_miss_allocate",
        "aiv_r1_read_cache_hit",
        "aiv_r1_read_cache_miss_allocate",
    ],
}


def check_aic_metrics(root: Path, metric: str):
    output = outputs(root)[0]
    FileChecker.check_csv_headers(str(output / "kernel_details.csv"), _KERNEL_HEADERS + PMU_HEADERS[metric])


def check_cpu_memory(root: Path):
    output = outputs(root)[0]
    FileChecker.check_timeline_values(
        str(output / "trace_view.json"), "name", ["*ProfilerStep#1", "*ProfilerStep#2", "*aten::to*"]
    )
    FileChecker.check_csv_items(str(output / "memory_record.csv"), {"Component": ["PTA+GE", "PTA"]}, fuzzy_match=False)
    FileChecker.check_csv_items(str(output / "operator_memory.csv"), {"Name": ["aten*"]})
    FileChecker.check_csv_items(str(output / "operator_details.csv"), {"Name": ["aten*"]})


def check_npu_memory(root: Path):
    output = outputs(root)[0]
    FileChecker.check_timeline_values(str(output / "trace_view.json"), "name", ["*TransData*"])
    FileChecker.check_csv_items(
        str(output / "memory_record.csv"), {"Component": ["APP", "PTA+GE", "GE"]}, fuzzy_match=False
    )
    FileChecker.check_csv_items(str(output / "operator_memory.csv"), {"Name": ["*cann::Graph_*"]})
    check_db(output, CORE_TABLES + MEMORY_TABLES + ("COMPUTE_TASK_INFO", "ENUM_MEMCPY_OPERATION", "NPU_OP_MEM"))


def _check_system(output: Path):
    devices = ("CPU Usage", "Memory Usage", "PCIe", "HCCS", "NIC", "RoCE")
    FileChecker.check_timeline_values(
        str(output / "trace_view.json"), "args", [{"name": name} for name in devices], fuzzy_match=False
    )
    FileChecker.check_csv_items(str(output / "operator_details.csv"), {"Name": ["aten*"]})


def _check_lenet(output: Path):
    FileChecker.check_timeline_values(
        str(output / "trace_view.json"), "cat", ["async_npu", "async_task_queue", "fwdbwd", "HostToDevice"]
    )
    FileChecker.check_csv_items(str(output / "op_statistic.csv"), {"OP Type": ["TransData", "Cast"]}, fuzzy_match=False)
    FileChecker.check_csv_items(str(output / "kernel_details.csv"), {"Name": _LENET_OPS})
    FileChecker.check_csv_items(str(output / "step_trace_time.csv"), {"Step": ["1", "2"]}, fuzzy_match=False)


def check_host_sys(root: Path):
    output = outputs(root)[0]
    _check_system(output)
    _check_lenet(output)
    check_db(output, HOST_TABLES)


def _check_all_params(output: Path, op_names: list[str]):
    _check_system(output)
    FileChecker.check_csv_items(str(output / "memory_record.csv"), {"Component": ["PTA"]}, fuzzy_match=False)
    FileChecker.check_csv_items(str(output / "operator_memory.csv"), {"Name": ["aten*"]})
    FileChecker.check_csv_items(str(output / "l2_cache.csv"), {"Op Name": op_names})
    FileChecker.check_csv_items(str(output / "npu_module_mem.csv"), {"Component": ["UNKNOWN"]})
    check_db(output, TRACE_TABLES + ("PYTORCH_CALLCHAINS",))


def check_all_params(root: Path):
    output = outputs(root)[0]
    _check_lenet(output)
    _check_all_params(output, _LENET_OPS)


def check_torchair_all_params(root: Path):
    output = outputs(root)[0]
    FileChecker.check_timeline_values(
        str(output / "trace_view.json"), "name", ["Model@ModelLoad", "Model@ModelExecute"]
    )
    FileChecker.check_csv_items(str(output / "op_statistic.csv"), {"OP Type": ["Mul", "Add"]}, fuzzy_match=False)
    op_names = ["*MatMul*", "*Add*"]
    FileChecker.check_csv_items(str(output / "kernel_details.csv"), {"Name": op_names})
    _check_all_params(output, op_names)


def check_output_permissions(root: Path):
    # DBManager 打开数据库时会设置 0640，校验表结构前先检查子进程生成的原始权限。
    result_dir = root / "result_dir"
    for path in chain([result_dir], result_dir.rglob("*")):
        file_mode = path.stat().st_mode
        mode = stat.S_IMODE(file_mode)
        allowed = 0o750 if stat.S_ISDIR(file_mode) else 0o640
        assert not mode & ~allowed, f"{path} permissions {mode:#05o} exceed allowed bits {allowed:#05o}"
    check_all_params(result_dir)
