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
"""覆盖矩阵单测（不占 NPU）：PROF_* 层级拼接与「产出未断言」告警。"""

import pytest
from utils.coverage_matrix import CoverageMatrix

pytestmark = pytest.mark.unit

_OP_SUMMARY_DECLARED = {"op_summary": ["mindstudio_profiler_output/op_summary_*.csv"]}


def _make_prof(tmp_path, file_names=()):
    prof = tmp_path / "PROF_000001_20260101000000000_00000000ABCDEFGH"
    output = prof / "mindstudio_profiler_output"
    output.mkdir(parents=True)
    for name in file_names:
        (output / name).write_text("Op Name,OP Type\nAdd,Add\n", encoding="utf-8")
    return str(tmp_path)


def test_scan_matches_files_under_prof_star(tmp_path):
    root = _make_prof(tmp_path, ["op_summary_20260101000000.csv"])
    matrix = CoverageMatrix("case", root, dict(_OP_SUMMARY_DECLARED))
    ok, uncovered = matrix.report(verbose=False)
    assert not ok
    assert uncovered == ["op_summary"]


def test_record_asserted_clears_warning(tmp_path):
    root = _make_prof(tmp_path, ["op_summary_20260101000000.csv"])
    matrix = CoverageMatrix("case", root, dict(_OP_SUMMARY_DECLARED))
    matrix.record_asserted("op_summary")
    ok, uncovered = matrix.report(verbose=False)
    assert ok
    assert uncovered == []


def test_declared_but_unproduced_is_not_warned_as_uncovered(tmp_path):
    root = _make_prof(tmp_path)
    matrix = CoverageMatrix("case", root, dict(_OP_SUMMARY_DECLARED))
    ok, uncovered = matrix.report(verbose=False)
    assert ok
    assert uncovered == []
