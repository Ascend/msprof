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
"""校验 PTA 不同采集后端的交付件、Flow 配对及 CPU 到 NPU 的关联。"""

import json
from collections import defaultdict
from pathlib import Path

from utils.file_check import FileChecker

_FLOW_CATEGORIES = {"HostToDevice", "async_npu", "async_task_queue"}


def check_native_mspti(root: Path):
    trace = root / "trace_view.json"
    FileChecker.check_file_exists(str(trace))
    events = _read_events(trace)
    for category in ("privateuse1_runtime", "kernel"):
        assert any(event.get("cat") == category for event in events), f"{trace}: missing {category} events"


def check_profiler_output(output: Path):
    trace = output / "trace_view.json"
    FileChecker.check_timeline_values(str(trace), "name", ["aten::matmul"])
    FileChecker.check_csv_headers(str(output / "kernel_details.csv"), ["Name"])
    _check_flows(trace, check_attribution=True)


def check_flows(output: Path, *, check_attribution=True):
    trace = output / "trace_view.json"
    FileChecker.check_file_exists(str(trace))
    _check_flows(trace, check_attribution)


def _read_events(trace_path):
    with trace_path.open(encoding="utf-8") as stream:
        payload = json.load(stream)
    events = payload.get("traceEvents") if isinstance(payload, dict) else payload
    assert isinstance(events, list), f"{trace_path}: expected an event list or a traceEvents array"
    for index, event in enumerate(events):
        assert isinstance(event, dict), f"{trace_path}: expected an object at event index {index}"
    return events


def _check_flows(trace_path, check_attribution):
    events = _read_events(trace_path)
    _check_strict_flow_pairs(trace_path, events)
    if check_attribution:
        _check_cpu_to_device_attribution(trace_path, events)


def _check_strict_flow_pairs(trace_path, events):
    flows = defaultdict(list)
    for event in events:
        if event.get("cat") in _FLOW_CATEGORIES:
            assert event.get("id") is not None, f"Flow event has no id: {event}"
            flows[(event.get("cat"), str(event.get("id")))].append(event.get("ph"))
    assert flows, f"No profiler flow events found in {trace_path}"
    for flow_key, phases in flows.items():
        assert sorted(phases) == ["f", "s"], f"Unpaired or duplicated flow {flow_key}: {phases}"


def _check_cpu_to_device_attribution(trace_path, events):
    """检查 async_npu 的时间归属、HostToDevice 的先后顺序和任务队列的进程号。"""

    def timestamp(event):
        return float(event.get("ts", 0))

    cpu_ops = [event for event in events if event.get("cat") == "cpu_op" and event.get("ph") == "X"]
    async_pairs = defaultdict(dict)
    for event in events:
        if event.get("cat") in _FLOW_CATEGORIES:
            async_pairs[(event.get("cat"), str(event.get("id")))][event.get("ph")] = event

    npu_pairs = [pair for (cat, _), pair in async_pairs.items() if cat == "async_npu"]
    assert npu_pairs, f"No async_npu attribution flows found in {trace_path}"
    enclosed = 0
    for pair in npu_pairs:
        start = pair.get("s")
        finish = pair.get("f")
        assert start and finish, f"Incomplete async_npu flow: {pair}"
        assert timestamp(start) <= timestamp(finish), f"Reversed async_npu flow: {pair}"
        if any(
            op.get("pid") == start.get("pid")
            and timestamp(op) <= timestamp(start) <= timestamp(op) + float(op.get("dur", 0))
            for op in cpu_ops
        ):
            enclosed += 1
    assert enclosed, "async_npu flows have no CPU-op timestamp attribution"

    for (cat, flow_id), pair in async_pairs.items():
        if cat == "HostToDevice":
            assert pair.get("s") and pair.get("f"), f"Incomplete HostToDevice flow {(cat, flow_id)}"
            assert timestamp(pair["s"]) <= timestamp(pair["f"]), f"Reversed HostToDevice flow {(cat, flow_id)}"
        if cat == "async_task_queue":
            assert pair.get("s") and pair.get("f"), f"Incomplete task queue flow {(cat, flow_id)}"
            assert pair["s"].get("pid") == pair["f"].get("pid"), f"Task queue pid mismatch {(cat, flow_id)}"
