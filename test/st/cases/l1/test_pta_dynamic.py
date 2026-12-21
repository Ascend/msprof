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
"""独占卡池运行动态采集，只向训练子进程暴露所需的卡。"""

from dataclasses import replace

import pytest
from checkers.pta import run_pta
from checkers.pta_dynamic import check_dynamic_windows, check_monitor, check_trace
from checkers.pta_dynamic_reports import check_reports

pytestmark = [
    pytest.mark.l1,
    pytest.mark.daily_smoke,
    pytest.mark.torchnpu_profiler,
    pytest.mark.needs_cann,
    pytest.mark.cards("all"),
]


def test_pta_dynamic_all_params(collector, npu_lease, tmp_path):
    lease = replace(npu_lease, ids=npu_lease.ids[:1])
    root = run_pta(collector, lease, tmp_path, "pta_dynamic.py", "dynamic_all_params")
    check_dynamic_windows(root)


@pytest.mark.hccl
@pytest.mark.needs_hccl
@pytest.mark.parametrize("case_id", ["msmonitor_npu_monitor", "msmonitor_npu_trace", "complete_process"])
def test_pta_msmonitor(collector, npu_lease, tmp_path, case_id):
    if len(npu_lease.ids) < 2:
        pytest.skip("msmonitor 需要两张可见的 NPU 卡")
    lease = replace(npu_lease, ids=npu_lease.ids[:2])
    root = run_pta(collector, lease, tmp_path, "pta_dynamic.py", case_id)
    if case_id == "msmonitor_npu_monitor":
        check_monitor(root / "npu_monitor")
        return

    complete = case_id == "complete_process"
    profiles = check_trace(root / "npu_trace", complete)
    if complete:
        check_reports(collector, lease, root, profiles)
