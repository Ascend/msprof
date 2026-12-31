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
"""torch.profiler 使用 ACLprof 采集时的调度、级别和导出格式。"""

import pytest
from checkers.pta import outputs, run_pta
from checkers.pta_export import check_op_args, check_start_stop, check_type_db
from checkers.pta_metrics import check_all_params
from checkers.pta_profiler_trace import check_flows
from utils.db_check import DBManager
from utils.file_check import FileChecker

pytestmark = [
    pytest.mark.l1,
    pytest.mark.daily_smoke,
    pytest.mark.torchnpu_profiler,
    pytest.mark.needs_cann,
    pytest.mark.cards(1),
]

_CASES = [
    "torch_profiler_aclprof",
    "torch_profiler_aclprof_schedule",
    "torch_profiler_aclprof_cpu_default",
    "torch_profiler_aclprof_level2_db",
    "torch_profiler_aclprof_text_db",
]


@pytest.mark.parametrize("case_id", _CASES)
def test_pta_aclprof(collector, npu_lease, tmp_path, case_id):
    root = run_pta(collector, npu_lease, tmp_path, "pta_aclprof.py", case_id)
    if case_id in ("torch_profiler_aclprof_level2_db", "torch_profiler_aclprof_text_db"):
        check_type_db(root)
    if case_id != "torch_profiler_aclprof_level2_db":
        check_start_stop(root)
        [output] = outputs(root)
        check_flows(output)
        if case_id == "torch_profiler_aclprof_schedule":
            FileChecker.check_csv_items(str(output / "step_trace_time.csv"), {"Step": ["2", "3"]}, fuzzy_match=False)


def test_pta_aclprof_all_params(collector, npu_lease, tmp_path):
    root = run_pta(collector, npu_lease, tmp_path, "pta_aclprof.py", "torch_profiler_aclprof_all_params")
    check_all_params(root)
    check_op_args(root)
    [output] = outputs(root)
    trace = str(output / "trace_view.json")
    FileChecker.check_timeline_values(trace, "cat", ["GC", "MsTx", "python_function"])
    FileChecker.check_timeline_values(trace, "name", ["aclprof_all_params"])
    db = str(output / "ascend_pytorch_profiler.db")
    for table in ("GC_RECORD", "MSTX_EVENTS"):
        assert DBManager.fetch_table_row_count(db, table) > 0, f"{db}: no records in {table}"
    [info] = output.parent.glob("profiler_info*.json")
    FileChecker.check_json_items(
        str(info),
        {
            "config.common_config.record_shapes": True,
            "config.common_config.with_flops": True,
            "config.experimental_config._op_attr": True,
        },
    )
