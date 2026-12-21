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
"""校验 PTA 导出文件、字段及各次采集的步号。"""

from pathlib import Path

from utils.file_check import FileChecker

from checkers.pta import PROFILE_TABLES, check_db, outputs


def check_type_db(root: Path):
    check_db(outputs(root)[0], PROFILE_TABLES + ("STEP_TIME", "TASK_PMU_INFO"))


def check_metadata(root: Path):
    metadata = outputs(root)[0].parent / "profiler_metadata.json"
    FileChecker.check_json_items(str(metadata), {"test_key1": "test_val1", "test_key2": [1, 2, 3]})


def check_op_args(root: Path):
    folders = [path for path in root.glob("*_ascend_pt_op_args") if path.is_dir()]
    if len(folders) != 1:
        raise AssertionError(f"Expected one *_ascend_pt_op_args directory under {root}, found {folders}")


def check_trace_and_stacks(root: Path):
    for name in ("profiler_trace.json", "profiler_stacks.log"):
        FileChecker.check_file_has_content(str(root / name))


def check_start_stop(root: Path):
    output = outputs(root)[0]
    FileChecker.check_timeline_values(
        str(output / "trace_view.json"), "cat", ["async_npu", "async_task_queue", "fwdbwd", "HostToDevice"]
    )
    for name in ("operator_details.csv", "operator_memory.csv"):
        FileChecker.check_csv_items(str(output / name), {"Name": ["aten*"]})
    FileChecker.check_csv_items(str(output / "kernel_details.csv"), {"Name": ["Conv2D*", "*TransData*"]})
    FileChecker.check_csv_items(str(output / "memory_record.csv"), {"Component": ["PTA"]}, fuzzy_match=False)


def check_repeat(root: Path):
    windows = (["3", "4"], ["7", "8"], ["11", "12"])
    traces = [output / "trace_view.json" for output in outputs(root, count=len(windows))]
    # 按 trace 落盘顺序校验，每个窗口的 kernel 必须来自同一份采集。
    traces.sort(key=lambda path: (path.stat().st_mtime_ns, path))
    for trace, steps in zip(traces, windows):
        FileChecker.check_timeline_values(str(trace), "name", [f"*ProfilerStep#{step}" for step in steps])
        FileChecker.check_csv_items(str(trace.parent / "kernel_details.csv"), {"Step Id": steps}, fuzzy_match=False)
