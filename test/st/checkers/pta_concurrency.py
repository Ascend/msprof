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
"""Validate PTA communication and multi-thread profiling outputs."""

import json
from pathlib import Path

from utils.db_check import DBManager
from utils.file_check import FileChecker

from checkers.pta import CORE_TABLES, check_db

_COMMON_TABLES = CORE_TABLES + ("ENUM_MEMCPY_OPERATION", "PYTORCH_API")
_THREAD_TABLES = _COMMON_TABLES + ("COMPUTE_TASK_INFO", "TASK_PMU_INFO")
_HCCL_TABLES = _COMMON_TABLES + (
    "COMMUNICATION_OP",
    "COMMUNICATION_TASK_INFO",
    "CONNECTION_IDS",
    "NETDEV_STATS",
    "NIC",
    "STEP_TIME",
)
_COMMUNICATION_TABLES = _HCCL_TABLES + (
    "ACC_PMU",
    "CPU_USAGE",
    "HCCS",
    "HOST_MEM_USAGE",
    "NPU_MEM",
    "NPU_MODULE_MEM",
    "PCIE",
    "PYTORCH_CALLCHAINS",
    "QOS",
    "ROCE",
    "SOC_BANDWIDTH_LEVEL",
)
_SYS_IO_TABLES = _HCCL_TABLES + ("RANK_DEVICE_MAP",)
_TIME_FIELDS = {
    "Start Timestamp(us)",
    "Elapse Time(ms)",
    "Transit Time(ms)",
    "Wait Time(ms)",
    "Synchronization Time(ms)",
    "Idle Time(ms)",
    "Wait Time Ratio",
    "Synchronization Time Ratio",
}
_TRACE_FIELDS = {"rank_size", "connection_id", "model id", "data_type", "alg_type", "count", "relay", "retry"}


def _check_fields(path, operator, records, expected):
    if not records:
        raise AssertionError(f"No {operator} found in {path}")
    for record in records:
        if not isinstance(record, dict) or record.keys() != expected:
            raise AssertionError(f"{path}: expected {operator} fields {expected}, got {record}")


def _check_communication_text(output):
    trace = output / "trace_view.json"
    FileChecker.check_timeline_values(trace, "cat", ["async_npu", "async_task_queue", "HostToDevice"])
    names = ["CPU Usage", "Memory Usage", "PCIe", "HCCS", "NIC", "RoCE"]
    FileChecker.check_timeline_values(trace, "args", [{"name": name} for name in names], fuzzy_match=False)
    with trace.open(encoding="utf-8") as file:
        events = json.load(file)
    for operator in ("hcom_allReduce", "hcom_broadcast"):
        args = [event.get("args") for event in events if event.get("name", "").startswith(operator)]
        _check_fields(trace, operator, args, _TRACE_FIELDS)

    communication = output / "communication.json"
    with communication.open(encoding="utf-8") as file:
        steps = json.load(file)
    times = [
        op.get("Communication Time Info")
        for step in steps.values()
        for name, op in step.get("collective", {}).items()
        if "allReduce" in name
    ]
    _check_fields(communication, "allReduce", times, _TIME_FIELDS)

    FileChecker.check_csv_items(str(output / "operator_details.csv"), {"Name": ["allreduce*"]})
    FileChecker.check_csv_items(output / "kernel_details.csv", {"Name": ["*allReduce*"]})
    FileChecker.check_csv_items(output / "step_trace_time.csv", {"Step": ["1", "2"]}, fuzzy_match=False)
    FileChecker.check_csv_items(output / "npu_module_mem.csv", {"Component": ["HCCL", "HCCP"]}, fuzzy_match=False)


def check_hccl(output: Path, case_id: str, rank: int):
    communication = case_id == "communication"
    tables = _COMMUNICATION_TABLES if communication else _SYS_IO_TABLES
    db = check_db(output, tables, rank)
    DBManager.check_table_field_expected_values(
        db,
        "COMMUNICATION_OP",
        "rankSize",
        [2],
        where_clause="opName IN (SELECT id FROM STRING_IDS WHERE value LIKE '%allReduce%')",
    )
    if communication:
        _check_communication_text(output)


def check_thread_output(output: Path, device_ids=None):
    trace = str(output / "trace_view.json")
    step_trace = str(output / "step_trace_time.csv")
    FileChecker.check_file_exists(trace)
    FileChecker.check_file_exists(step_trace)
    FileChecker.check_csv_items(str(output / "operator_details.csv"), {"Name": ["aten*"]})
    db = check_db(output, _THREAD_TABLES)
    if device_ids is not None:
        FileChecker.check_timeline_values(trace, "name", ["push_with_domain1", "range_with_domain2", "mark_id1"])
        FileChecker.check_csv_items(
            step_trace, {"Device_id": [str(device) for device in device_ids]}, fuzzy_match=False
        )
        FileChecker.check_db_table_exist(db, "MSTX_EVENTS")
