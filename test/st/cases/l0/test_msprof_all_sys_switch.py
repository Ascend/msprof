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
"""L0：msprof 系统级开关组合采集。

注意：msprof 在「包裹应用」模式（``msprof ... <app>``）下会忽略 ``--sys-period`` /
``--sys-devices``（plog 明确告警 "useless when --application is not empty"），
系统侧数据只覆盖应用所在卡。因此本用例按单卡执行，不声明全卡独占；
``--sys-devices=all`` 仍保留在开关串中，用于覆盖「参数被接受且告警不影响交付件」的行为。
"""

import os

import pytest
from checkers.all_sys_switch import TestAscendMsprofAllSysSwitch
from st_framework.flows import collect_msprof, python_script
from st_framework.options import ALL_SYS_SWITCH_OPTS
from st_framework.verify import assert_checker


@pytest.mark.l0
@pytest.mark.msprof_cli
@pytest.mark.cards(1)
@pytest.mark.needs_cann
def test_msprof_all_sys_switch(collector, npu_lease, tmp_path, coverage):
    out_dir = os.path.join(tmp_path, "all_sys_switch")
    app_cmd = python_script(collector, "train.py", "--model", "resnet50")
    _res, container = collect_msprof(collector, npu_lease, "all_sys_switch", ALL_SYS_SWITCH_OPTS, app_cmd, out_dir)
    assert_checker(TestAscendMsprofAllSysSwitch(container), "all_sys_switch", coverage)
