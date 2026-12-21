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
"""PTA 单卡导出与采集窗口日常冒烟用例。"""

import pytest
from checkers import pta_export
from checkers.pta import run_pta
from st_framework.verify import assert_verify

_CASES = {
    "type_db": pta_export.check_type_db,
    "add_metadata": pta_export.check_metadata,
    "experimental_config_record_op_args": pta_export.check_op_args,
    "export_chrome_trace_and_stacks": pta_export.check_trace_and_stacks,
    "start_stop": pta_export.check_start_stop,
    "mutil_repeat": pta_export.check_repeat,
}


@pytest.mark.l1
@pytest.mark.daily_smoke
@pytest.mark.torchnpu_profiler
@pytest.mark.needs_cann
@pytest.mark.cards(1)
@pytest.mark.parametrize("case_id", list(_CASES))
def test_pta_export(case_id, collector, npu_lease, tmp_path):
    root = run_pta(collector, npu_lease, tmp_path, "pta_export.py", case_id)
    assert_verify(_CASES[case_id], root, case_id, artifact_label="PTA", hint="核对采集窗口和导出配置")
