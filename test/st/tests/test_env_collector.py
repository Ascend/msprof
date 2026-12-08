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
"""环境解析与采集器子进程环境单测（不占 NPU）。"""

import os

import pytest
from st_framework import env as st_env
from st_framework.collector import Collector, plog_profiling_errors
from st_framework.device_pool import Lease

pytestmark = pytest.mark.unit


def test_parse_device_list():
    assert st_env.parse_device_list("0,2,3") == [0, 2, 3]
    assert st_env.parse_device_list("0-2") == [0, 1, 2]
    assert st_env.parse_device_list("0,1,1") == [0, 1]
    assert st_env.parse_device_list("bad") == []
    assert st_env.parse_device_list("") == []


def test_pool_devices_env_override(monkeypatch):
    monkeypatch.setenv("MSPROF_ST_DEVICES", "1,3")
    assert st_env.pool_devices() == [1, 3]


def test_pool_devices_invalid_raises(monkeypatch):
    monkeypatch.setenv("MSPROF_ST_DEVICES", "0,abc")
    monkeypatch.setattr(st_env, "npu_count", lambda: 8)
    with pytest.raises(st_env.EnvError):
        st_env.pool_devices()


def test_pool_devices_out_of_range_raises(monkeypatch):
    monkeypatch.setenv("MSPROF_ST_DEVICES", "0,99")
    monkeypatch.setattr(st_env, "npu_count", lambda: 8)
    with pytest.raises(st_env.EnvError):
        st_env.pool_devices()


def test_detect_env_reports_error_instead_of_raising(monkeypatch):
    monkeypatch.setenv("MSPROF_ST_DEVICES", "0,abc")
    monkeypatch.setattr(st_env, "npu_count", lambda: 8)
    env = st_env.detect_env()
    assert env.devices == []
    assert "非法" in env.error


def test_plog_profiling_errors(tmp_path):
    plog = tmp_path / "plog.txt"
    plog.write_text(
        "[INFO] PROFILING(1,msprof): start\n"
        "[ERROR] PROFILING(1,msprof): analysis failed\n"
        "[ERROR] GE: unrelated error\n",
        encoding="utf-8",
    )
    errors = plog_profiling_errors(str(plog))
    assert len(errors) == 1
    assert "PROFILING" in errors[0]


def test_repo_root_contains_analysis():
    root = st_env.repo_root()
    assert os.path.isdir(os.path.join(root, "analysis"))
    assert os.path.isdir(os.path.join(root, "test", "st"))


def test_child_env_injects_visible_devices(tmp_path):
    env = st_env.StEnv(msprof="/fake/msprof", st_root=str(tmp_path), repo=str(tmp_path))
    collector = Collector(env, str(tmp_path))
    child = collector.child_env(Lease(ids=[2, 5], lease_id="x"))
    assert child["ASCEND_RT_VISIBLE_DEVICES"] == "2,5"
    assert child["PYTHONPATH"].split(os.pathsep)[0] == str(tmp_path)
    assert child["ASCEND_SLOG_PRINT_TO_STDOUT"] == "1"


def test_child_env_all_devices_visible(tmp_path):
    env = st_env.StEnv(st_root=str(tmp_path), repo=str(tmp_path))
    collector = Collector(env, str(tmp_path))
    child = collector.child_env(Lease(ids=[0, 1, 2, 3], lease_id="y", exclusive=True))
    assert child["ASCEND_RT_VISIBLE_DEVICES"] == "0,1,2,3"
