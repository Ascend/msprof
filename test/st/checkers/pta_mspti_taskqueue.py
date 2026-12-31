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
"""Strict trace attribution checks for the MSPTI TaskQueue workloads."""

import json
from collections import Counter, defaultdict
from pathlib import Path

from src.pta_mspti_taskqueue import ITERATIONS

OPERATIONS = (
    ("MatMulV2", "aclnnMatmul"),
    ("Add", "aclnnAdd"),
    ("ReduceSum", "aclnnReduceSum"),
)


def _trace_events(path):
    return json.loads(Path(path).read_text(encoding="utf-8"))["traceEvents"]


def _position(event):
    return event.get("pid"), event.get("tid"), event.get("ts")


def check_allreduce(root, device_ids):
    """两个 rank 均需上报同一通信域的 AllReduce，并落在各自设备的通信流上。"""
    lanes = []
    groups = set()
    for rank in range(2):
        path = root / f"allreduce_rank{rank}.json"
        records = [
            event for event in _trace_events(path)
            if event.get("cat") == "collective_comm" and "allreduce" in event["name"].lower()
        ]
        assert records, f"{path}: missing AllReduce communication"
        for event in records:
            args = event["args"]
            assert event["dur"] > 0 and event["tid"] == args["streamId"], f"{path}: invalid stream or duration"
            assert args.get("commName"), f"{path}: missing commName"
            groups.add(args["commName"])
        devices = {event["pid"] for event in records}
        assert len(devices) == 1, f"{path}: unexpected device lanes {devices}"
        lanes.append(devices.pop())
    assert tuple(lanes) in ((0, 1), tuple(device_ids)), f"Unexpected AllReduce device lanes: {lanes}"
    assert len(groups) == 1, f"AllReduce communication groups differ: {groups}"


def _flow_audit(events):
    """校验整份 trace 的关联。含 ac2g 时必须完整配对，不能用 Kernel 字段补缺。"""
    kernels = [e for e in events if e.get("cat") == "kernel"]
    if not any(e.get("cat") == "ac2g" for e in events):
        # 新版 Kineto 直接在 Kernel 上记录 External id。
        cpu_ids = Counter(
            str(e["args"]["External id"])
            for e in events
            if e.get("cat") == "cpu_op" and e.get("args", {}).get("External id") is not None
        )
        failures = []
        linked_ids = {}
        for kernel in kernels:
            identifier = kernel.get("args", {}).get("External id")
            if identifier is None or cpu_ids[str(identifier)] != 1:
                failures.append(f"{kernel.get('name')}: missing or ambiguous CPU External id {identifier}")
            linked_ids[_position(kernel)] = str(identifier)
        if len(linked_ids) != len(kernels):
            failures.append("ambiguous kernel positions")
        return failures, linked_ids
    starts = [e for e in events if e.get("cat") == "ac2g" and e.get("ph") == "s"]
    finishes = [e for e in events if e.get("cat") == "ac2g" and e.get("ph") == "f"]
    failures = []
    starts_by_id = Counter(str(e.get("id")) for e in starts)
    finishes_by_id = Counter(str(e.get("id")) for e in finishes)
    if set(starts_by_id) != set(finishes_by_id):
        failures.append("unmatched ac2g flow start/finish IDs")
    if any(n != 1 for n in starts_by_id.values()):
        failures.append("duplicate ac2g flow start IDs")
    # Multiple kernels from one CPU launch may share a flow start. Match each
    # finish to its kernel by device lane and timestamp.
    kernel_positions = Counter(map(_position, kernels))
    finish_positions = Counter(map(_position, finishes))
    if kernel_positions != finish_positions:
        failures.append("orphan kernel or ac2g finish event")
    finish_at_position = defaultdict(list)
    for finish in finishes:
        finish_at_position[_position(finish)].append(str(finish.get("id")))
    if any(len(ids) != 1 for ids in finish_at_position.values()):
        failures.append("ambiguous ac2g finish positions")
    return failures, {position: ids[0] for position, ids in finish_at_position.items()}


def _index_cpu_launches(cpus, cpu_names, iterations, failures):
    launches = {}
    for cpu_name in cpu_names:
        cpu_ops = sorted((e for e in cpus if e.get("name") == cpu_name), key=lambda e: e["ts"])
        if len(cpu_ops) != iterations:
            failures.append(f"{cpu_name}: expected {iterations} CPU launches, got {len(cpu_ops)}")
        for ordinal, cpu in enumerate(cpu_ops):
            args = cpu.get("args")
            identifier = args.get("External id") if isinstance(args, dict) else None
            if identifier is None:
                failures.append(f"{cpu_name}#{ordinal}: missing External id")
                continue
            identifier = str(identifier)
            if identifier in launches:
                failures.append(f"duplicate CPU External id {identifier}")
            launches[identifier] = (cpu_name, ordinal)
    return launches


def _linked_ordinal(kernel, cpu_name, launches, linked_ids, failures, label):
    flow_id = linked_ids.get(_position(kernel))
    name, ordinal = launches.get(flow_id, (None, None))
    if name != cpu_name:
        failures.append(f"{label}: flow {flow_id} points to {name!r} instead of {cpu_name}")
        return None
    return ordinal


def audit_trace(path, iterations=ITERATIONS):
    """Check exact attribution for the deterministic single-stream fixture.

    Missing or ambiguous kernel records are inconclusive, not a PASS.
    """
    events = _trace_events(path)
    cpus = [e for e in events if e.get("cat") == "cpu_op"]
    kernels = [e for e in events if e.get("cat") == "kernel"]
    failures, linked_ids = _flow_audit(events)
    launches = _index_cpu_launches(cpus, (name for _, name in OPERATIONS), iterations, failures)

    for prefix, cpu_name in OPERATIONS:
        device_ops = sorted(
            (e for e in kernels if e.get("name", "").split("_", 1)[0] == prefix),
            key=lambda e: e["ts"],
        )
        if len(device_ops) < iterations:
            failures.append(f"{prefix}: inconclusive incomplete trace ({len(device_ops)}/{iterations} kernels)")
        if not device_ops:
            continue
        observed_ordinals = []
        for idx, kernel in enumerate(device_ops):
            ordinal = _linked_ordinal(
                kernel, cpu_name, launches, linked_ids, failures, f"{prefix} kernel#{idx}"
            )
            if ordinal is not None:
                observed_ordinals.append(ordinal)
        if not observed_ordinals:
            continue
        if len(device_ops) <= iterations and len(set(observed_ordinals)) != len(observed_ordinals):
            failures.append(f"{prefix}: duplicate CPU launch in incomplete/one-to-one trace (indeterminate)")
        # Require consecutive ordinals even when one launch emits multiple kernels.
        last = -1
        for ordinal in observed_ordinals:
            if ordinal < last or ordinal > last + 1:
                failures.append(f"{prefix}: non-prefix kernel-to-CPU ordering (indeterminate)")
                break
            last = ordinal
        if last != iterations - 1:
            failures.append(f"{prefix}: incomplete CPU launch coverage (indeterminate)")
    return failures


def audit_multidevice_trace(path, iterations=ITERATIONS, allow_previous_reduce=False, device_ids=(0, 1)):
    """Require complete per-device captures and correct CPU-to-kernel flows."""
    events = _trace_events(path)
    if allow_previous_reduce:
        # Only the previous recording submits ReduceSum. A late kernel may
        # be present in the new recording, but must not acquire a new flow.
        stale_positions = {
            (e.get("pid"), e.get("tid"), e.get("ts"))
            for e in events
            if e.get("cat") == "kernel" and e.get("name", "").split("_", 1)[0] == "ReduceSum"
        }
        current_ids = {
            str(e["args"]["External id"])
            for e in events
            if e.get("cat") == "cpu_op" and e.get("args", {}).get("External id") is not None
        }
        if any(
            e.get("cat") == "kernel" and _position(e) in stale_positions
            and str(e.get("args", {}).get("External id")) in current_ids
            for e in events
        ):
            return ["previous-session ReduceSum linked to a new CPU launch"]
        if any(
            e.get("cat") == "ac2g" and e.get("ph") == "f" and _position(e) in stale_positions
            for e in events
        ):
            return ["previous-session ReduceSum has a flow in the new session"]
        # Do not exempt any other kernel or flow from the strict audit.
        events = [
            e for e in events
            if not (e.get("cat") == "kernel" and e.get("name", "").split("_", 1)[0] == "ReduceSum")
        ]
    failures, linked_ids = _flow_audit(events)
    cpus = [e for e in events if e.get("cat") == "cpu_op"]
    kernels = [e for e in events if e.get("cat") == "kernel"]
    # A lease exposes physical cards as logical devices 0 and 1. MSPTI passes
    # device IDs through to trace PIDs; accept either complete numbering scheme,
    # not a mapping inferred from kernel names or correlation IDs.
    lanes = {e.get("pid") for e in kernels}
    device_ids = tuple(device_ids)
    if lanes == {0, 1}:
        device_ids = (0, 1)
    expected = {
        device_ids[0]: ("MatMulV2", "aclnnMatmul"),
        device_ids[1]: ("Add", "aclnnAdd"),
    }
    total_expected = len(expected) * iterations
    launches = _index_cpu_launches(cpus, (name for _, name in expected.values()), iterations, failures)

    if len(linked_ids) != total_expected or set(linked_ids.values()) != set(launches):
        failures.append(f"expected one kernel per CPU launch for all {total_expected} launches")
    if len(kernels) != total_expected:
        failures.append(f"expected {total_expected} total kernels, got {len(kernels)}")

    for device, (prefix, cpu_name) in expected.items():
        device_kernels = [e for e in kernels if e.get("pid") == device]
        if len(device_kernels) != iterations:
            failures.append(f"npu:{device}: expected {iterations} kernels, got {len(device_kernels)}")
        named = [e for e in device_kernels if e.get("name", "").startswith(prefix)]
        if len(named) != iterations:
            failures.append(f"npu:{device}: expected {iterations} {prefix} kernels, got {len(named)}")
        for kernel in device_kernels:
            _linked_ordinal(
                kernel, cpu_name, launches, linked_ids,
                failures, f"npu:{device} kernel at {_position(kernel)}"
            )
    unexpected = {e.get("pid") for e in kernels} - set(expected)
    if unexpected:
        failures.append(f"kernels on unexpected device lanes: {sorted(map(str, unexpected))}")
    return failures
