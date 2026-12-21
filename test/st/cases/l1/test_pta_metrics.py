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
"""PTA 单卡 PMU、内存、系统资源和输出权限日常冒烟用例。"""

from functools import partial

import pytest
from checkers import pta_metrics
from checkers.pta import run_pta
from st_framework.verify import assert_verify

pytestmark = [
    pytest.mark.l1,
    pytest.mark.daily_smoke,
    pytest.mark.torchnpu_profiler,
    pytest.mark.needs_cann,
    pytest.mark.cards(1),
]

_CASES = {
    "cpu_memory": pta_metrics.check_cpu_memory,
    "npu_memory": pta_metrics.check_npu_memory,
    "host_sys": pta_metrics.check_host_sys,
    "all_params": pta_metrics.check_all_params,
    "output_permission_check": pta_metrics.check_output_permissions,
}


@pytest.mark.parametrize("metric", list(pta_metrics.PMU_HEADERS))
def test_pta_experimental_aic_metrics(metric, collector, npu_lease, tmp_path):
    case_id = "experimental_aic_metrics"
    root = run_pta(collector, npu_lease, tmp_path, "pta_metrics.py", case_id, metric)
    verify = partial(pta_metrics.check_aic_metrics, metric=metric)
    assert_verify(verify, root, case_id, artifact_label="kernel_details.csv", hint=f"核对 {metric} 指标列")


@pytest.mark.parametrize("case_id", list(_CASES))
def test_pta_metrics(case_id, collector, npu_lease, tmp_path):
    root = run_pta(collector, npu_lease, tmp_path, "pta_metrics.py", case_id)
    assert_verify(_CASES[case_id], root, case_id, artifact_label="PTA", hint="核对采集开关与交付件")
