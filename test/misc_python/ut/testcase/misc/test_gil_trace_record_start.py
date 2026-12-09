# -------------------------------------------------------------------------
# This file is part of the MindStudio project.
# Copyright (c) 2026 Huawei Technologies Co.,Ltd.
#
# MindStudio is licensed under Mulan PSL v2.
# You can use this software according to the terms and conditions of the Mulan PSL v2.
# You may obtain a copy of Mulan PSL v2 at:
#
#          http://license.coscl.org.cn/MulanPSL2
#
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
# EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
# MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
# See the Mulan PSL v2 for more details.
# -------------------------------------------------------------------------

import importlib.util
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch


_path = Path(__file__).resolve().parents[5] / 'misc' / 'gil_tracer' / 'gil_trace_record.py'
_spec = importlib.util.spec_from_file_location('gil_trace_record', _path)
record = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(record)


def test_start_reports_command_failure():
    with patch.object(record.platform, 'system', return_value='Linux'), \
            patch.object(record.os, 'getuid', return_value=0, create=True), \
            patch.object(record.subprocess, 'run', return_value=SimpleNamespace(returncode=1, stderr='failed')):
        assert record.gil_trace_record_start([123], 1) is False


def test_start_reports_missing_command():
    with patch.object(record.platform, 'system', return_value='Linux'), \
            patch.object(record.os, 'getuid', return_value=0, create=True), \
            patch.object(record.subprocess, 'run', side_effect=FileNotFoundError('missing')):
        assert record.gil_trace_record_start([123], 1) is False


def test_main_does_not_wait_or_stop_after_failed_start():
    args = SimpleNamespace(pid=[123], duration=-1)
    with patch.object(record.signal, 'signal'), \
            patch.object(record, 'gil_trace_record_start', return_value=False), \
            patch.object(record, 'gil_trace_record_stop') as stop, \
            patch.object(record.time, 'sleep') as sleep:
        assert record.main(args) == 1
        stop.assert_not_called()
        sleep.assert_not_called()


def test_start_reports_success():
    with patch.object(record.platform, 'system', return_value='Linux'), \
            patch.object(record.os, 'getuid', return_value=0, create=True), \
            patch.object(record.subprocess, 'run', return_value=SimpleNamespace(returncode=0, stderr='')):
        assert record.gil_trace_record_start([123], 1) is True
