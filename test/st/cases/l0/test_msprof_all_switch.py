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
"""L0：msprof 全开关采集（训练场景）。

采集：msprof CLI 包裹 ``python3 src/train.py --model resnet50``；
校验：checkers.all_switch（全量 CSV/DB 断言）。
"""

import os

import pytest
from checkers.all_switch import TestAscendMsprofAllSwitch
from st_framework.flows import collect_msprof, python_script
from st_framework.options import ALL_SWITCH_OPTS
from st_framework.verify import assert_checker


@pytest.mark.l0
@pytest.mark.msprof_cli
@pytest.mark.cards(1)
@pytest.mark.needs_cann
def test_msprof_all_switch(collector, npu_lease, tmp_path, coverage):
    out_dir = os.path.join(tmp_path, "all_switch")
    app_cmd = python_script(collector, "train.py", "--model", "resnet50")
    _res, container = collect_msprof(collector, npu_lease, "all_switch", ALL_SWITCH_OPTS, app_cmd, out_dir)
    assert_checker(TestAscendMsprofAllSwitch(container), "all_switch", coverage)
