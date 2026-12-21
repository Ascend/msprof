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
"""L1：TorchAir 编译 Add 和全开关场景（torch_npu.profiler 采集）。

Add 采集：``python3 src/train.py --model torchair_add --prof-path=<out>``；
校验：checkers.torchair（kernel/operator_details、api/op statistic、step_trace、
trace_view 与 DB 交付件，Add 记录 Input Shapes 非 N/A）。

全开关用例通过 src/pta_metrics.py 采集，核对模型加载、执行、内存和系统指标。
"""

import os

import pytest
from checkers import pta_metrics, torchair
from checkers.pta import run_pta
from st_framework.flows import collect_driver, python_script
from st_framework.verify import assert_verify


@pytest.mark.l1
@pytest.mark.torchair
@pytest.mark.torchnpu_profiler
@pytest.mark.cards(1)
@pytest.mark.needs_cann
@pytest.mark.needs_torchair
def test_msprof_torchair_add(collector, npu_lease, tmp_path):
    case_id = "torchair_add"
    out_dir = os.path.join(tmp_path, case_id)
    app_cmd = python_script(collector, "train.py", "--model", "torchair_add", "--prof-path", out_dir)
    collect_driver(collector, npu_lease, case_id, app_cmd, out_dir)
    assert_verify(
        torchair.verify,
        out_dir,
        case_id,
        artifact_label="ASCEND_PROFILER_OUTPUT",
        hint="核对 TorchAir 编译产物是否被采集、Add 记录与 Input Shapes 是否有效",
    )


@pytest.mark.l1
@pytest.mark.daily_smoke
@pytest.mark.torchair
@pytest.mark.torchnpu_profiler
@pytest.mark.cards(1)
@pytest.mark.needs_cann
@pytest.mark.needs_torchair
def test_pta_torchair_all_params(collector, npu_lease, tmp_path):
    case_id = "torchair_all_params"
    root = run_pta(collector, npu_lease, tmp_path, "pta_metrics.py", case_id)
    assert_verify(
        pta_metrics.check_torchair_all_params,
        root,
        case_id,
        artifact_label="PTA",
        hint="核对 TorchAir 模型加载、执行事件和全开关交付件",
    )
