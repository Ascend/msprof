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
"""L0：AI Core PipeUtilization 指标采集（sample-based / task-based）。

原为两个独立 l0 shell 用例，这里参数化为一个文件；其余 5 类指标属于 l1，
见 ``cases/l1/test_ai_core_metrics.py``。
"""

import os

import pytest
from checkers.sample_pipeutilization import TestAscendMsprofAppSampleBasedPipeUtilization
from checkers.task_pipeutilization import TestAscendMsprofAppTaskBasedPipeUtilization
from st_framework.flows import collect_msprof, python_script
from st_framework.options import AIC_METRICS_BASE_OPTS
from st_framework.verify import assert_checker

_PIPE_CASES = [
    pytest.param("sample_pipeutilization", "sample-based", "read", TestAscendMsprofAppSampleBasedPipeUtilization,
                 id="sample-based"),
    pytest.param("task_pipeutilization", "task-based", "write", TestAscendMsprofAppTaskBasedPipeUtilization,
                 id="task-based"),
]


@pytest.mark.l0
@pytest.mark.msprof_cli
@pytest.mark.cards(1)
@pytest.mark.needs_cann
@pytest.mark.parametrize("case_id,mode,llc,checker_class", _PIPE_CASES)
def test_pipeutilization_metrics(case_id, mode, llc, checker_class, collector, npu_lease, tmp_path, coverage):
    opts = f"{AIC_METRICS_BASE_OPTS} --aic-mode={mode} --llc-profiling={llc} --aic-metrics=PipeUtilization"
    out_dir = os.path.join(tmp_path, case_id)
    app_cmd = python_script(collector, "train.py", "--model", "resnet50")
    _res, container = collect_msprof(collector, npu_lease, case_id, opts, app_cmd, out_dir)
    assert_checker(checker_class(container), case_id, coverage)
