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
"""L1：Triton 自定义算子场景（msprof CLI 采集）。

采集：msprof CLI 包裹 ``src/triton_op.py``；校验：checkers.triton
（原生 triton_kernel_* 的算子名/OP Type 与 6 个 shape 列非 N/A）。
"""

import os

import pytest
from checkers import triton
from st_framework.flows import collect_msprof, python_script
from st_framework.options import DEFAULT_OPTS
from st_framework.verify import assert_verify


@pytest.mark.l1
@pytest.mark.triton
@pytest.mark.msprof_cli
@pytest.mark.cards(1)
@pytest.mark.needs_cann
@pytest.mark.needs_triton
def test_msprof_triton(collector, npu_lease, tmp_path):
    case_id = "triton"
    out_dir = os.path.join(tmp_path, case_id)
    app_cmd = python_script(collector, "triton_op.py")
    collect_msprof(collector, npu_lease, case_id, DEFAULT_OPTS, app_cmd, out_dir)
    assert_verify(
        triton.verify,
        out_dir,
        case_id,
        artifact_label="op_summary",
        hint="核对 Triton kernel 是否被采集、shape 元数据是否为 N/A",
    )
