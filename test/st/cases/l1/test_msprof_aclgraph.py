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
"""L1：ACL Graph 场景（纯图 / ACL Graph+Triton / Inductor 三种形态）。

三种形态的采集入口与校验函数不同，用参数化 + 逐参数 marker 表达：
- pure：torch_npu.profiler 采集（``train.py --model acl_graph --prof-path``）；
- triton / inductor：msprof CLI 包裹对应驱动，走 op_summary 的 Model ID 断言。
"""

import os

import pytest
from checkers import acl_graph, acl_graph_and_triton, acl_graph_and_triton_inductor
from st_framework.flows import collect_driver, collect_msprof, python_script
from st_framework.options import DEFAULT_OPTS
from st_framework.verify import assert_verify

_ACLGRAPH_CASES = [
    pytest.param(
        "aclgraph_pure",
        "driver",
        None,
        acl_graph.verify,
        id="pure",
        marks=[pytest.mark.aclgraph, pytest.mark.torchnpu_profiler, pytest.mark.needs_cann],
    ),
    pytest.param(
        "aclgraph_triton",
        "msprof",
        "acl_graph_and_triton.py",
        acl_graph_and_triton.verify,
        id="triton",
        marks=[pytest.mark.aclgraph, pytest.mark.triton, pytest.mark.msprof_cli,
               pytest.mark.needs_cann, pytest.mark.needs_triton],
    ),
    pytest.param(
        "aclgraph_inductor",
        "msprof",
        "acl_graph_and_triton_inductor.py",
        acl_graph_and_triton_inductor.verify,
        id="inductor",
        marks=[pytest.mark.aclgraph, pytest.mark.triton, pytest.mark.msprof_cli,
               pytest.mark.needs_cann, pytest.mark.needs_triton],
    ),
]


@pytest.mark.l1
@pytest.mark.cards(1)
@pytest.mark.parametrize("case_id,kind,script,verify_fn", _ACLGRAPH_CASES)
def test_acl_graph_scenarios(case_id, kind, script, verify_fn, collector, npu_lease, tmp_path):
    out_dir = os.path.join(tmp_path, case_id)
    if kind == "driver":
        app_cmd = python_script(collector, "train.py", "--model", "acl_graph", "--prof-path", out_dir)
        collect_driver(collector, npu_lease, case_id, app_cmd, out_dir)
    else:
        app_cmd = python_script(collector, script)
        collect_msprof(collector, npu_lease, case_id, DEFAULT_OPTS, app_cmd, out_dir)
    assert_verify(
        verify_fn,
        out_dir,
        case_id,
        artifact_label="ASCEND_PROFILER_OUTPUT / op_summary",
        hint="核对图捕获与 Triton kernel 是否被采集、Model ID 是否落在有效范围",
    )
