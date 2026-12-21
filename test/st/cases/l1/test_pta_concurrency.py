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
"""Profile smoke tests for multi-rank and multi-thread workloads."""

import pytest
from checkers.pta import outputs, run_pta
from checkers.pta_concurrency import check_hccl, check_thread_output

pytestmark = [pytest.mark.l1, pytest.mark.daily_smoke, pytest.mark.torchnpu_profiler, pytest.mark.needs_cann]


@pytest.mark.hccl
@pytest.mark.needs_hccl
@pytest.mark.cards(2)
@pytest.mark.parametrize("case_id", ["communication", "sys_io_db"])
def test_pta_hccl(collector, npu_lease, tmp_path, case_id):
    root = run_pta(collector, npu_lease, tmp_path, "pta_concurrency_hccl.py", case_id)
    for rank in range(2):
        [output] = outputs(root / f"rank_{rank}")
        check_hccl(output, case_id, rank)


@pytest.mark.cards(1)
def test_pta_multi_start_stop_in_thread(collector, npu_lease, tmp_path):
    root = run_pta(collector, npu_lease, tmp_path, "pta_concurrency_threads.py", "multi_start_stop_in_thread")
    for output in outputs(root, count=5):
        check_thread_output(output)


@pytest.mark.cards(3)
def test_pta_multi_thread_with_mstx(collector, npu_lease, tmp_path):
    root = run_pta(collector, npu_lease, tmp_path, "pta_concurrency_threads.py", "multi_thread_with_mstx")
    [output] = outputs(root)
    check_thread_output(output, npu_lease.ids)
