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
"""动态采集 Graph 回放的原始数据与算子名称校验。"""

import csv
import re

_COMPUTE_TYPES = {"AI_CORE", "AI_VECTOR_CORE", "MIX_AIC", "MIX_AIV"}


def check_graph_replay(profile, expected_rows=None):
    assert any(
        path.is_file() and path.suffix not in (".done", ".complete") and path.stat().st_size
        for path in profile.glob("device_*/data/*")
    ), f"{profile}: missing or empty device data"
    for name in ("task_track", "capture_stream_info"):
        pattern = re.compile(rf"(?:un)?aging\.compact\.{name}(?:_v2)?\.slice_\d+")
        assert any(
            pattern.fullmatch(path.name) and path.is_file() and path.stat().st_size
            for path in profile.glob("host/data/*")
        ), f"{profile}: missing or empty {name}"

    files = list((profile / "mindstudio_profiler_output").glob("task_time_*.csv"))
    assert len(files) == 1, f"{profile}: expected one task_time CSV, got {files}"
    count = 0
    with files[0].open(encoding="utf-8-sig", newline="") as stream:
        for line, row in enumerate(csv.DictReader(stream), 2):
            if row["kernel_type"] in _COMPUTE_TYPES:
                assert (row["kernel_name"] or "").strip() not in ("", "N/A"), f"{files[0]}:{line}: unnamed kernel"
                count += 1
    assert count > 0, f"{files[0]}: no compute tasks"
    if expected_rows is not None:
        assert count == expected_rows, f"{files[0]}: expected {expected_rows} compute tasks, got {count}"
