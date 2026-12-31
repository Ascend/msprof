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
"""torch_npu.profiler 和 torch.profiler 的 MSPTI 采集、TaskQueue 及重复启停。"""

from itertools import product

import pytest
from checkers.pta import outputs, run_pta
from checkers.pta_profiler_trace import check_flows, check_mspti_activities, check_native_mspti, check_profiler_output

pytestmark = [
    pytest.mark.l1,
    pytest.mark.daily_smoke,
    pytest.mark.torchnpu_profiler,
    pytest.mark.needs_cann,
    pytest.mark.cards(1),
]

_CASES = [
    "torch_npu_mspti",
    "torch_npu_mspti_threads",
    "torch_profiler_mspti",
    "torch_profiler_mspti_threads",
    "torch_npu_mspti_active_stop",
]


@pytest.mark.parametrize("case_id", _CASES)
def test_pta_mspti(collector, npu_lease, tmp_path, case_id):
    root = run_pta(collector, npu_lease, tmp_path, "pta_mspti.py", case_id)
    if case_id in ("torch_profiler_mspti", "torch_profiler_mspti_threads"):
        check_native_mspti(root)
        return
    [output] = outputs(root)
    check_profiler_output(output)


@pytest.mark.parametrize("queue,per_stream", list(product(("0", "1", "2"), ("0", "1"))))
def test_pta_mspti_taskqueue(collector, npu_lease, tmp_path, queue, per_stream):
    case_id = "torch_npu_mspti_threads"
    root = run_pta(collector, npu_lease, tmp_path, "pta_mspti.py", case_id, queue, per_stream)
    [output] = outputs(root)
    check_flows(output)


def test_pta_mspti_all_activities(collector, npu_lease, tmp_path):
    root = run_pta(collector, npu_lease, tmp_path, "pta_mspti.py", "torch_profiler_mspti_all_activities")
    check_mspti_activities(root)


def test_pta_mspti_profile_twice(collector, npu_lease, tmp_path):
    root = run_pta(collector, npu_lease, tmp_path, "pta_mspti.py", "torch_npu_mspti_twice")
    for output in outputs(root, count=2):
        check_flows(output, check_attribution=False)
