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
"""L1 动态采集：重复启停和首次 Graph 回放后开启采集。"""

from pathlib import Path

import pytest
from builders.ascendc_builder import build_demo
from checkers.graph_replay import check_graph_replay
from src.graph_replay import REPLAYS, collect_graph_replay
from st_framework.env import ST_ROOT

pytestmark = [
    pytest.mark.l1,
    pytest.mark.daily_smoke,
    pytest.mark.msprof_cli,
    pytest.mark.ascendc,
    pytest.mark.needs_cann,
    pytest.mark.needs_ascendc,
    pytest.mark.cards(1),
]


@pytest.fixture(scope="module")
def replay_demo(tmp_path_factory):
    build = tmp_path_factory.mktemp("graph_replay")
    return build_demo(str(Path(ST_ROOT) / "graph_replay"), build_dir=str(build))


def test_dynamic_repeat_stability(collector, npu_lease, replay_demo, tmp_path):
    for run in range(1, 4):
        profiles = collect_graph_replay(collector, npu_lease, replay_demo, tmp_path / f"run{run}", post=False)
        for profile in profiles:
            check_graph_replay(profile, expected_rows=REPLAYS)


def test_dynamic_post_after_one_replay(collector, npu_lease, replay_demo, tmp_path):
    [profile] = collect_graph_replay(collector, npu_lease, replay_demo, tmp_path / "post", post=True)
    check_graph_replay(profile)
