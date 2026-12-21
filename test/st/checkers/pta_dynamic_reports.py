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
"""complete_process 的 advisor、双卡对比与集群分析结果。"""

from pathlib import Path

import pandas as pd
from utils.db_check import DBManager
from utils.file_check import FileChecker
from utils.table_fields import TableFields

from checkers.pta import check_fields

_KERNEL = "Kernel compare of Target and Benchmark"
_API = "Api compare of Target and Benchmark"
_KERNEL_METRICS = ["Total Duration(us)", "Avg Duration(us)", "Max Duration(us)", "Min Duration(us)", "Calls"]
_KERNEL_DIFF = ["Diff Total Ratio", "Diff Avg Ratio"]
_API_METRICS = ["Total Duration(ms)", "Self Time(ms)", "Avg Duration(ms)", "Calls"]
_API_DIFF = ["Diff Total Ratio", "Diff Self Ratio", "Diff Avg Ratio", "Diff Calls Ratio"]
_ADVISOR_FIELDS = {
    _KERNEL: ["Order Id", "Kernel Type", "Core Type"]
    + _KERNEL_METRICS
    + [f"Benchmark  {field}" for field in _KERNEL_METRICS]
    + _KERNEL_DIFF,
    _API: ["Order Id", "api name"] + _API_METRICS + [f"Benchmark  {field}" for field in _API_METRICS] + _API_DIFF,
    "Operator Dynamic Shape Issues": ["Description", "Suggestion"],
}
_MODULE = ["Order Id", "Module Class", "Module Level", "Module Name"]
_STACKS = ["Diff Total Ratio", "Base Call Stack", "Comparison Call Stack"]
_COMPARE_FIELDS = {
    "OverallMetrics": ["Index"]
    + ["Duration(ms)", "Duration Ratio", "Number"] * 2
    + ["Diff Duration(ms)", "Diff Ratio"],
    "CommunicationCompare": ["Order Id"]
    + ["Communication OP Name", "Task Name", "Calls", *_KERNEL_METRICS[:-1]] * 2
    + ["Diff Duration(us)", "Diff Ratio"],
    "ModuleCompareStatistic": _MODULE
    + ["Operator Name"]
    + ["Kernel Details", "Device Self Time(ms)", "Number", "Device Total Time(ms)"] * 2
    + ["Device Total Time Diff(ms)", "Device Self Time Diff(ms)", *_STACKS],
    "ModuleCompare": _MODULE
    + ["Operator Name", "Kernel Details", "Device Self Time(us)", "Device Total Time(us)"] * 2
    + ["Device Total Time Diff(us)", "Device Self Time Diff(us)", *_STACKS],
    "MemoryCompareStatistic": [
        "Top",
        "Operator Name",
        "Base Allocated Duration(ms)",
        "Base Allocated Memory(MB)",
        "Base Operator Number",
        "Comparison Allocated Duration(ms)",
        "Comparison Allocated Memory(MB)",
        "Comparison Operator Number",
        "Diff Memory(MB)",
        "Diff Ratio",
    ],
    "MemoryCompare": ["Order Id"]
    + ["Operator Name", "Input Shape", "Input Type", "Allocated Details", "Size(KB)"] * 2
    + ["Diff Size(KB)", "Diff Ratio"],
    "ApiCompare": ["Order Id", "api name"] + _API_METRICS * 2 + _API_DIFF,
    "KernelCompare": ["Order Id", "Kernel", "Input Shape"] + _KERNEL_METRICS * 2 + _KERNEL_DIFF,
}


def _report(directory, pattern):
    matches = list(directory.rglob(pattern))
    assert len(matches) == 1, f"{directory}: expected one {pattern}, got {matches}"
    return matches[0]


def _check_advisor(directory):
    html = _report(directory, "*.html")
    excel = _report(directory, "*.xlsx")
    for title, headers in _ADVISOR_FIELDS.items():
        FileChecker.check_html_table_headers(html, title, headers)

    problems = [
        "category",
        "description",
        "suggestion",
        "problem count",
        "total_time(us)",
        "time ratio",
        "income(us)",
        "income ratio",
    ]
    FileChecker.check_excel_headers(excel, "problems", problems)
    categories = set(pd.read_excel(excel, sheet_name="problems", usecols=["category"])["category"].dropna())
    assert categories, f"{excel}: empty problems sheet"
    # Excel 工作表名称最多 31 个字符。
    kernels = [
        "ForeachAddList",
        "ReduceSum",
        "MSELossV2",
        "Mul",
        "MemSet",
        "MatMulV2",
        "Fill",
        "Relu",
        "MseLossGrad",
        "ReluGrad",
    ]
    FileChecker.check_excel_headers(excel, _KERNEL[:31], _ADVISOR_FIELDS[_KERNEL])
    FileChecker.check_excel_items(excel, _KERNEL[:31], {"Kernel Type": kernels})
    FileChecker.check_excel_headers(excel, _API[:31], _ADVISOR_FIELDS[_API])
    FileChecker.check_excel_items(excel, _API[:31], {"api name": ["*Relu*", "*aten*", "*allreduce*"]})
    optional = {
        "ConjecturedGcAnalysis": ["timestamp", "duration(us)"],
        "Affinity API Issues": ["Affinity API", "Code stacks", "Stack called counts"],
        "Packet Analysis": ["SDMA total count", "Small SDMA count", "Small SDMA ratio", "Small SDMA duration(ms)"],
    }
    for title in categories.intersection(optional):
        FileChecker.check_excel_headers(excel, title, optional[title])


def _check_cluster(directory, devices):
    db = directory / "cluster_analysis_output" / "cluster_analysis.db"
    communication = ["ClusterCommunicationBandwidth", "ClusterCommunicationMatrix", "ClusterCommunicationTime"]
    tables = [*communication, "ClusterStepTraceTime", "CommunicationGroupMapping", "HostInfo", "RankDeviceMap"]
    check_fields(db, {table: TableFields.get_fields(table) for table in tables})
    content: dict[str, dict[str, list]] = {
        table: {"step": ["step10", "step11"], "hccl_op_name": ["Total Op Info"]} for table in communication
    }
    content.update(
        ClusterStepTraceTime={"step": ["10", "11"]},
        CommunicationGroupMapping={"rank_set": ["(0,1)"]},
        RankDeviceMap={"rankId": [0, 1], "deviceId": list(devices)},
    )
    DBManager.check_table_field_content(str(db), content)
    DBManager.check_table_field_values(
        str(db),
        "ClusterCommunicationTime",
        [
            "start_timestamp",
            "elapsed_time",
            "transit_time",
            "wait_time",
            "synchronization_time",
            "idle_time",
            "synchronization_time_ratio",
            "wait_time_ratio",
        ],
        lambda value: float(value) >= 0,
    )
    DBManager.check_table_field_values(
        str(db),
        "ClusterStepTraceTime",
        [
            "computing",
            "communication_not_overlapped",
            "overlapped",
            "communication",
            "free",
            "stage",
            "bubble",
            "communication_not_overlapped_and_exclude_receive",
            "preparing",
        ],
        lambda value: float(value) >= 0,
    )


def check_reports(collector, lease, root: Path, profiles: list[Path]):
    def analyze(name, *args):
        directory = root / name
        command = ["msprof-analyze", *args, "-o", str(directory)]
        result = collector.run_python(command, str(root), lease, plog_name=f"{name}.log")
        assert result.exit_code == 0, f"{name} exited with {result.exit_code}: {result.tail()}"
        FileChecker.check_file_for_keyword(result.plog, "error")
        return directory

    inputs = ["-d", str(profiles[0]), "-bp", str(profiles[1])]
    _check_advisor(analyze("advisor", "advisor", "all", *inputs, "-l", "en", "--force"))
    compare = _report(analyze("compare", "compare", *inputs, "--force"), "*.xlsx")
    for sheet, fields in _COMPARE_FIELDS.items():
        FileChecker.check_excel_row_fields(compare, sheet, 1, fields)
    _check_cluster(analyze("cluster", "-m", "all", "-d", str(root / "npu_trace")), lease.ids)
