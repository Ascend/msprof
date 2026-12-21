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
"""按采集窗口或 rank 核对动态采集交付件。"""

import csv
from pathlib import Path

from utils.db_check import DBManager
from utils.file_check import FileChecker
from utils.table_fields import TableFields

from checkers.pta import TRACE_TABLES, check_db, check_fields, outputs

_COMPLETE_TABLES = TRACE_TABLES + (
    "COMMUNICATION_OP",
    "COMMUNICATION_TASK_INFO",
    "PYTORCH_CALLCHAINS",
    "RANK_DEVICE_MAP",
)

# msmonitor 的通信表不含 rankSize，计算表截止到 hf32Eligible。
_MONITOR_FIELDS = {
    "CANN_API": TableFields.CANN_API,
    "COMMUNICATION_OP": [name for name in TableFields.COMMUNICATION_OP if name != "rankSize"],
    "COMPUTE_TASK_INFO": [name for name in TableFields.COMPUTE_TASK_INFO if name not in ("gridDim", "blockDim")],
    "TASK": TableFields.TASK,
}


def _check_text(output):
    trace = output / "trace_view.json"
    FileChecker.check_timeline_values(trace, "cat", ["async_npu", "async_task_queue", "fwdbwd", "HostToDevice"])
    names = ["CPU Usage", "Memory Usage", "PCIe", "HCCS", "NIC", "RoCE"]
    FileChecker.check_timeline_values(trace, "args", [{"name": name} for name in names], fuzzy_match=False)
    FileChecker.check_csv_items(output / "memory_record.csv", {"Component": ["PTA"]}, fuzzy_match=False)
    FileChecker.check_csv_items(output / "operator_details.csv", {"Name": ["aten*"]})
    FileChecker.check_csv_items(output / "operator_memory.csv", {"Name": ["aten*"]})
    FileChecker.check_csv_items(output / "npu_module_mem.csv", {"Component": ["UNKNOWN"]})
    with (output / "step_trace_time.csv").open(encoding="utf-8", newline="") as handle:
        return [row["Step"].strip() for row in csv.DictReader(handle)]


def check_dynamic_windows(root: Path):
    windows = []
    for output in outputs(root, count=2):
        windows.append(_check_text(output))
        FileChecker.check_csv_items(output / "op_statistic.csv", {"OP Type": ["TransData", "Cast"]}, fuzzy_match=False)
        op_names = ["Conv2D*", "*TransData*"]
        FileChecker.check_csv_items(output / "kernel_details.csv", {"Name": op_names})
        FileChecker.check_csv_items(output / "l2_cache.csv", {"Op Name": op_names})
        check_db(output, TRACE_TABLES + ("PYTORCH_CALLCHAINS",))
    assert sorted(windows) == [["3", "4"], ["8", "9"]], f"{root}: unexpected dynamic windows {windows}"


def check_monitor(root: Path):
    databases = list(root.glob("*.db"))
    ranks = {db.stem.rsplit("_", 1)[-1] for db in databases}
    assert ranks == {"0", "1"}, f"{root}: expected monitor databases for both ranks, got {databases}"
    for db in databases:
        check_fields(db, _MONITOR_FIELDS)
        for table in _MONITOR_FIELDS:
            assert DBManager.fetch_table_row_count(str(db), table) > 0, f"{db}: empty {table}"


def check_trace(root: Path, complete: bool) -> list[Path]:
    profiles = {}
    tables = _COMPLETE_TABLES if complete else TRACE_TABLES
    for output in outputs(root, count=2):
        steps = _check_text(output)
        assert steps == ["10", "11"], f"{output}: unexpected trace steps {steps}"
        FileChecker.check_csv_items(output / "op_statistic.csv", {"OP Type": ["MatMul", "Reduce"]})
        FileChecker.check_csv_items(output / "kernel_details.csv", {"Name": ["*allReduce*", "*MatMul*"]})
        FileChecker.check_csv_items(output / "l2_cache.csv", {"Op Name": ["*MatMul*", "*Reduce*"]})

        databases = list(output.glob("ascend_pytorch_profiler_*.db"))
        assert len(databases) == 1, f"{output}: expected one rank database, got {databases}"
        db = databases[0]
        rank = db.stem.removeprefix("ascend_pytorch_profiler_")
        check_db(output, tables, rank)
        profiles[rank] = output.parent
    assert profiles.keys() == {"0", "1"}, f"{root}: expected rank 0 and 1, got {profiles}"
    return [profiles["0"], profiles["1"]]
