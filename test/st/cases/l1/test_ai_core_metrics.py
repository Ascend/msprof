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
"""L1：AI Core 指标采集（sample-based / task-based × 5 类指标）。

旧实现的 10 个独立 shell 用例合并为参数化用例；新增指标只需在 ``_METRIC_CASES``
加一行。PipeUtilization 属于 l0，见 ``cases/l0/test_msprof_pipeutilization.py``。
"""

import os

import pytest
from checkers.sample_arithmetic_utilization import TestAscendMsprofAppSampleBasedArithmeticUtilization
from checkers.sample_memory import TestAscendMsprofAppSampleBasedMemory
from checkers.sample_memory_l0 import TestAscendMsprofAppSampleBasedMemoryL0
from checkers.sample_memory_ub import TestAscendMsprofAppSampleBasedMemoryUB
from checkers.sample_resource_conflict_ratio import TestAscendMsprofAppSampleBasedResourceConflictRatio
from checkers.task_arithmetic_utilization import TestAscendMsprofAppTaskBasedArithmeticUtilization
from checkers.task_memory import TestAscendMsprofAppTaskBasedMemory
from checkers.task_memory_l0 import TestAscendMsprofAppTaskBasedMemoryL0
from checkers.task_memory_ub import TestAscendMsprofAppTaskBasedMemoryUB
from checkers.task_resource_conflict_ratio import TestAscendMsprofAppTaskBasedResourceConflictRatio
from st_framework.flows import collect_msprof, python_script
from st_framework.options import AIC_METRICS_BASE_OPTS
from st_framework.verify import assert_checker

_METRIC_CASES = [
    pytest.param("sample_arithmetic", "sample-based", "read", "ArithmeticUtilization",
                 TestAscendMsprofAppSampleBasedArithmeticUtilization, id="sample-arithmetic"),
    pytest.param("sample_memory", "sample-based", "read", "Memory",
                 TestAscendMsprofAppSampleBasedMemory, id="sample-memory"),
    pytest.param("sample_memory_l0", "sample-based", "read", "MemoryL0",
                 TestAscendMsprofAppSampleBasedMemoryL0, id="sample-memory-l0"),
    pytest.param("sample_memory_ub", "sample-based", "read", "MemoryUB",
                 TestAscendMsprofAppSampleBasedMemoryUB, id="sample-memory-ub"),
    pytest.param("sample_resource_conflict", "sample-based", "read", "ResourceConflictRatio",
                 TestAscendMsprofAppSampleBasedResourceConflictRatio, id="sample-resource-conflict"),
    pytest.param("task_arithmetic", "task-based", "write", "ArithmeticUtilization",
                 TestAscendMsprofAppTaskBasedArithmeticUtilization, id="task-arithmetic"),
    pytest.param("task_memory", "task-based", "write", "Memory",
                 TestAscendMsprofAppTaskBasedMemory, id="task-memory"),
    pytest.param("task_memory_l0", "task-based", "write", "MemoryL0",
                 TestAscendMsprofAppTaskBasedMemoryL0, id="task-memory-l0"),
    pytest.param("task_memory_ub", "task-based", "write", "MemoryUB",
                 TestAscendMsprofAppTaskBasedMemoryUB, id="task-memory-ub"),
    pytest.param("task_resource_conflict", "task-based", "write", "ResourceConflictRatio",
                 TestAscendMsprofAppTaskBasedResourceConflictRatio, id="task-resource-conflict"),
]


@pytest.mark.l1
@pytest.mark.msprof_cli
@pytest.mark.cards(1)
@pytest.mark.needs_cann
@pytest.mark.parametrize("case_id,mode,llc,metrics,checker_class", _METRIC_CASES)
def test_ai_core_metrics(case_id, mode, llc, metrics, checker_class, collector, npu_lease, tmp_path, coverage):
    opts = f"{AIC_METRICS_BASE_OPTS} --aic-mode={mode} --llc-profiling={llc} --aic-metrics={metrics}"
    out_dir = os.path.join(tmp_path, case_id)
    app_cmd = python_script(collector, "train.py", "--model", "resnet50")
    _res, container = collect_msprof(collector, npu_lease, case_id, opts, app_cmd, out_dir)
    assert_checker(checker_class(container), case_id, coverage)
