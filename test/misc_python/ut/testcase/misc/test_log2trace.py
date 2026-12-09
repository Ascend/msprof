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

import importlib
from pathlib import Path


def test_trace_preserves_process_and_thread_names_with_spaces(monkeypatch):
    monitor_dir = Path(__file__).resolve().parents[5] / 'misc' / 'function_monitor'
    monkeypatch.syspath_prepend(str(monitor_dir))
    log2trace = importlib.import_module('log2trace')
    line = (
        '[2026-01-01 12:00:00,000][INFO][function_monitor.py:213] '
        'name:step start:15 duration:20 rankId:0 pid:123 pname:training worker '
        'tid:456 tname:Data loader 0 extraInfo:event-1:7;event-2:11'
    )

    events = log2trace.convert_to_trace([log2trace.parse_line(line)])['traceEvents']

    assert events[0]['args'] == {'rankId': 0, 'event-1': '7', 'event-2': '11'}
    assert events[1]['args']['name'] == 'training worker'
    assert events[2]['args']['name'] == 'Thread 456 (Data loader 0)'


def test_trace_handles_empty_extra_info_empty_names_and_unknown_fields(monkeypatch):
    monitor_dir = Path(__file__).resolve().parents[5] / 'misc' / 'function_monitor'
    monkeypatch.syspath_prepend(str(monitor_dir))
    log2trace = importlib.import_module('log2trace')

    default_line = (
        '[2026-01-01 12:00:00,000][INFO][function_monitor.py:213] '
        'name:step start:15 duration:20 rankId:0 pid:123 pname:training worker '
        'tid:456 tname:Data loader 0 extraInfo:'
    )
    parsed_default = log2trace.parse_line(default_line)
    assert all(field in parsed_default for field in log2trace.REQUIRED_FIELDS)
    assert parsed_default['extraInfo'] == ''
    default_events = log2trace.convert_to_trace([parsed_default])['traceEvents']
    assert default_events[0]['args'] == {'rankId': 0}

    empty_names_line = (
        '[2026-01-01 12:00:00,000][INFO][function_monitor.py:213] '
        'name:step start:15 duration:20 rankId:0 pid:123 pname: '
        'tid:456 tname: customField:extra val extraInfo:event-pid:7;event-name:3'
    )
    parsed_empty = log2trace.parse_line(empty_names_line)
    assert parsed_empty['pname'] == ''
    assert parsed_empty['tname'] == ''
    assert parsed_empty['customField'] == 'extra val'
    empty_events = log2trace.convert_to_trace([parsed_empty])['traceEvents']
    assert empty_events[0]['args'] == {'rankId': 0, 'event-pid': '7', 'event-name': '3'}
