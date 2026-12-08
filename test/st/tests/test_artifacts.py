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
"""交付件定位与 DB 辅助单测（不占 NPU）。"""

import sqlite3

import pytest
from st_framework import artifacts

pytestmark = pytest.mark.unit


def _make_prof_tree(root):
    prof = root / "PROF_000001_20260101000000000_00000000ABCDEFGH"
    output = prof / "mindstudio_profiler_output"
    output.mkdir(parents=True)
    (output / "op_summary_20260101000000.csv").write_text("Op Name,OP Type\nAdd,Add\n", encoding="utf-8")
    (prof / "device_0").mkdir()
    (prof / "device_1").mkdir()
    db_path = prof / "msprof_20260101000000.db"
    conn = sqlite3.connect(db_path)
    conn.execute("create table TASK(id integer)")
    conn.execute("create table NPU_MEM(id integer)")
    conn.commit()
    conn.close()
    return root


def test_find_prof_container_at_root(tmp_path):
    _make_prof_tree(tmp_path)
    assert artifacts.find_prof_container(str(tmp_path)) == str(tmp_path)


def test_find_prof_container_nested(tmp_path):
    inner = tmp_path / "hostname_123_20260101_ascend_pt"
    inner.mkdir()
    _make_prof_tree(inner)
    assert artifacts.find_prof_container(str(tmp_path)) == str(inner)


def test_find_prof_container_missing(tmp_path):
    assert artifacts.find_prof_container(str(tmp_path)) is None


def test_device_dirs_and_db_tables(tmp_path):
    _make_prof_tree(tmp_path)
    assert artifacts.device_dir_names(str(tmp_path)) == ["device_0", "device_1"]
    db_files = artifacts.db_paths(str(tmp_path))
    assert len(db_files) == 1
    assert artifacts.db_tables(db_files[0]) == {"TASK", "NPU_MEM"}
