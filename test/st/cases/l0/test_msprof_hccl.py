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
"""L0：HCCL 通信训练场景采集（双卡）。

采集：msprof CLI 包裹 ``python3 src/train.py --model communication``（双卡 all_reduce）；
校验：checkers.communication（通信场景契约：timeline 通信事件、通信 CSV/DB 表、
``COMMUNICATION_OP.rankSize=2``；计算类交付件按场景可选，见该 checker 注释）。
"""

import os

import pytest
from checkers.communication import TestAscendMsprofCommunication
from st_framework.flows import collect_msprof, python_script
from st_framework.options import ALL_SWITCH_OPTS
from st_framework.verify import assert_checker


@pytest.mark.l0
@pytest.mark.hccl
@pytest.mark.msprof_cli
@pytest.mark.cards(2)
@pytest.mark.needs_cann
@pytest.mark.needs_hccl
def test_msprof_hccl(collector, npu_lease, tmp_path, coverage):
    out_dir = os.path.join(tmp_path, "hccl")
    app_cmd = python_script(collector, "train.py", "--model", "communication")
    _res, container = collect_msprof(collector, npu_lease, "hccl", ALL_SWITCH_OPTS, app_cmd, out_dir)
    assert_checker(TestAscendMsprofCommunication(container), "hccl", coverage)
