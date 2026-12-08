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
"""L1：AscendC 自定义算子（MatMul / MatMul+LeakyReLU）场景。

旧 shell 在样例工程目录内做 cmake+make 并留下 ``build/``，这里把构建产物放到
``tmp_path``，既不污染仓库也便于失败时保留；构建完成后用 msprof 直调 demo。
"""

import os

import pytest
from builders.ascendc_builder import AscendCBuildError, build_demo
from checkers.matmul import TestAscendMsprofMatmulBasicApi
from checkers.matmul_leakyrelu import TestAscendMsprofMatmulLeakyreluBasicApi
from st_framework import env as st_env
from st_framework.flows import collect_msprof
from st_framework.options import ALL_SWITCH_OPTS
from st_framework.verify import assert_checker

_MATMUL_CASES = [
    pytest.param("matmul_basic_api", "matmul_basic_api", TestAscendMsprofMatmulBasicApi, id="matmul"),
    pytest.param("matmul_leakyrelu_basic_api", "matmul_leakyrelu_basic_api",
                 TestAscendMsprofMatmulLeakyreluBasicApi, id="matmul-leakyrelu"),
]


@pytest.mark.l1
@pytest.mark.ascendc
@pytest.mark.msprof_cli
@pytest.mark.cards(1)
@pytest.mark.needs_cann
@pytest.mark.needs_ascendc
@pytest.mark.parametrize("case_id,sample_name,checker_class", _MATMUL_CASES)
def test_msprof_ascendc_matmul(case_id, sample_name, checker_class, collector, npu_lease, tmp_path, coverage):
    case_dir = os.path.join(tmp_path, case_id)
    sample_dir = os.path.join(st_env.ST_ROOT, sample_name)
    build_dir = os.path.join(case_dir, "build")
    build_log = os.path.join(case_dir, "build.log")
    try:
        demo = build_demo(sample_dir, build_dir=build_dir, log_file=build_log)
    except AscendCBuildError as err:
        # 工具链就绪性已由 needs_ascendc 前置检查；此处失败视为样例/编译回归，不再当作环境问题 skip
        pytest.fail(f"AscendC 样例构建失败：{err}\n构建日志: {build_log}", pytrace=False)

    out_dir = os.path.join(case_dir, "result_dir")
    _res, container = collect_msprof(
        collector, npu_lease, case_id, ALL_SWITCH_OPTS, [demo], out_dir, cwd=build_dir
    )
    assert_checker(checker_class(container), case_id, coverage)
