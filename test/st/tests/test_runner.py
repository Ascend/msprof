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
"""CheckerRunner 单测（不占 NPU）：other 交付件执行、可选交付件、失败聚合、覆盖矩阵。"""

import os

import pytest
from checkers.base import BaseAscendMsprofChecker
from checkers.runner import CheckerRunner

pytestmark = pytest.mark.unit


class _FakeChecker(BaseAscendMsprofChecker):
    """只保留一个 OTHER_CSV_SPECS 的假 checker，避免依赖真实采集产物。"""

    TIMELINE_CHECKS = ()
    OP_SUMMARY_SPEC = None
    OP_STATISTIC_SPEC = None
    AI_CORE_UTILIZATION_SPEC = None
    AI_VECTOR_CORE_UTILIZATION_SPEC = None
    API_STATISTIC_SPEC = None
    HBM_SPEC = None
    L2_CACHE_SPEC = None
    LLC_READ_WRITE_SPEC = None
    NPU_MEM_SPEC = None
    NPU_MODULE_MEM_SPEC = None
    SOC_PMU_SPEC = None
    TASK_TIME_SPEC = None
    EXPECT_DB_TABLES = ()
    DB_VALUE_SPECS = ()
    OTHER_CSV_SPECS = (
        {
            "display_name": "dvpp.csv",
            "pattern": "dvpp_*.csv",
            "headers": ["Device_id", "Engine Type"],
            "non_negative_columns": ["Device_id"],
        },
    )


def _make_prof(tmp_path, dvpp_header="Device_id,Engine Type\n0,DVPP\n"):
    prof = tmp_path / "PROF_000001_20260101000000000_00000000ABCDEFGH"
    output = prof / "mindstudio_profiler_output"
    output.mkdir(parents=True)
    log_dir = prof / "mindstudio_profiler_log"
    log_dir.mkdir()
    (log_dir / "msprof_analysis_1.log").write_text("[INFO] ok\n", encoding="utf-8")
    if dvpp_header is not None:
        (output / "dvpp_20260101000000.csv").write_text(dvpp_header, encoding="utf-8")
    return str(tmp_path)


def test_other_csv_is_executed_and_fails_when_missing(tmp_path):
    prof_root = _make_prof(tmp_path, dvpp_header=None)
    report = CheckerRunner(_FakeChecker(prof_root), case_name="fake").run()
    assert not report.ok
    assert len(report.failed) == 1
    assert report.failed[0].artifact == "other"
    assert "dvpp" in report.failed[0].diff_summary


def test_other_csv_passes_with_expected_header(tmp_path):
    prof_root = _make_prof(tmp_path)
    report = CheckerRunner(_FakeChecker(prof_root), case_name="fake").run()
    assert report.ok, report.render_failures()


def test_optional_check_not_produced_does_not_fail(tmp_path):
    prof_root = _make_prof(tmp_path, dvpp_header=None)

    class _OptionalChecker(_FakeChecker):
        OPTIONAL_CHECKS = frozenset({"other"})

    report = CheckerRunner(_OptionalChecker(prof_root), case_name="fake").run()
    assert report.ok, report.render_failures()


def test_failures_are_aggregated(tmp_path):
    prof_root = _make_prof(tmp_path, dvpp_header=None)
    os.remove(os.path.join(prof_root, "PROF_000001_20260101000000000_00000000ABCDEFGH",
                           "mindstudio_profiler_log", "msprof_analysis_1.log"))
    report = CheckerRunner(_FakeChecker(prof_root), case_name="fake").run()
    families = {result.artifact for result in report.failed}
    assert {"other", "msprof_log"} <= families


def test_coverage_records_other_display_names(tmp_path):
    prof_root = _make_prof(tmp_path)
    runner = CheckerRunner(_FakeChecker(prof_root), case_name="fake")
    runner.run()
    matrix = runner.coverage()
    matrix.scan()
    assert matrix.asserted.get("dvpp.csv") is True
    assert matrix.actual_hits.get("dvpp.csv"), "覆盖矩阵应能定位到 PROF_* 下的 dvpp 文件"
    ok, uncovered = matrix.report(verbose=False)
    assert ok and uncovered == []
