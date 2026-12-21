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
"""PTA 默认配置、显式级别、编译开关和真实 GC 事件。"""

import json

import pytest
from checkers.pta import PROFILE_TABLES, check_db, outputs, run_pta
from utils.db_check import DBManager
from utils.file_check import FileChecker

pytestmark = [
    pytest.mark.l1,
    pytest.mark.daily_smoke,
    pytest.mark.torchnpu_profiler,
    pytest.mark.cards(1),
    pytest.mark.needs_cann,
]


@pytest.mark.parametrize("case", ["default", "level1", "level2", "jit", "queue-off"])
def test_profile_config(collector, npu_lease, tmp_path, case):
    root = run_pta(collector, npu_lease, tmp_path, "pta_profile.py", case)
    (output,) = outputs(root)
    categories = ["async_npu", "fwdbwd", "HostToDevice"]
    if case == "queue-off":
        with (output / "trace_view.json").open(encoding="utf-8") as stream:
            events = json.load(stream)
        assert not any(event.get("cat") == "async_task_queue" for event in events), "Task queue still active"
    else:
        categories.append("async_task_queue")
    FileChecker.check_timeline_values(str(output / "trace_view.json"), "cat", categories)
    FileChecker.check_csv_items(str(output / "kernel_details.csv"), {"Name": ["Conv2D*", "*TransData*"]})
    FileChecker.check_csv_items(str(output / "operator_details.csv"), {"Name": ["aten*"]})
    steps = str(output / "step_trace_time.csv")
    if case in ("level1", "level2", "queue-off"):
        FileChecker.check_csv_items(steps, {"Step": ["1", "2"]}, fuzzy_match=False)
    else:
        FileChecker.check_csv_headers(steps, ["Step"])
    if case == "default":
        check_db(output, (*PROFILE_TABLES, "ENUM_MEMCPY_OPERATION"))
    if case == "jit":
        FileChecker.check_csv_items(
            str(output / "memory_record.csv"), {"Component": ["APP", "PTA+GE", "PTA"]}, fuzzy_match=False
        )
        check_db(output, ("NPU_MEM", "NPU_MODULE_MEM", "NPU_OP_MEM", "OP_MEMORY"))


def test_gc_records(collector, npu_lease, tmp_path):
    root = run_pta(collector, npu_lease, tmp_path, "pta_profile.py", "gc")
    (output,) = outputs(root)
    db = str(output / "ascend_pytorch_profiler.db")
    FileChecker.check_file_exists(db)
    missing = {*PROFILE_TABLES, "GC_RECORD", "STEP_TIME"}.difference(DBManager.fetch_all_table_names(db))
    assert not missing, f"{db}: missing tables {sorted(missing)}"
    DBManager.check_item_in_table(db, "PYTORCH_API", "type", "50003")
    assert DBManager.fetch_table_row_count(db, "GC_RECORD") > 0, f"{db}: no GC events in active steps"
