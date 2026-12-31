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
"""Hardware regression coverage for MSPTI TaskQueue correlation.

Requires the torch_npu TaskQueue correlation fix and thread-isolated MSPTI
external correlation stacks (Ascend/pytorch#48814, Ascend/mspti#94).
"""

import pytest

from checkers.pta import run_pta
from checkers.pta_mspti_taskqueue import audit_multidevice_trace, audit_trace, check_allreduce

pytestmark = [
    pytest.mark.l1,
    pytest.mark.daily_smoke,
    pytest.mark.torchnpu_profiler,
    pytest.mark.needs_cann,
    pytest.mark.parametrize("per_stream", [0, 1], ids=["per-stream-off", "per-stream-on"]),
]


@pytest.mark.cards(1)
@pytest.mark.parametrize("queue", [0, 1, 2], ids=["queue-0", "queue-1", "queue-2"])
@pytest.mark.parametrize("case", ["profile", "sync-launch", "no-profile", "profile-twice", "active-stop"])
def test_mspti_taskqueue_single_device(collector, npu_lease, tmp_path, case, queue, per_stream):
    root = run_pta(collector, npu_lease, tmp_path, "pta_mspti_taskqueue.py", case, str(queue), str(per_stream))
    trace = root / "trace.json"
    if case == "no-profile":
        assert not trace.exists(), f"{case}: unexpected profile trace"
        return

    traces = [trace]
    if case == "profile-twice":
        traces.append(root / "trace_second.json")
    for path in traces:
        failures = audit_trace(path)
        assert not failures, f"{path}: " + "\n".join(failures)


@pytest.mark.hccl
@pytest.mark.needs_hccl
@pytest.mark.cards(2)
@pytest.mark.parametrize(
    "case,queue",
    [
        ("multi-device", 0),
        ("multi-device", 1),
        ("multi-device", 2),
        ("multi-device-restart", 1),
        ("multi-device-restart", 2),
    ],
)
def test_mspti_taskqueue_multi_device(collector, npu_lease, tmp_path, case, queue, per_stream):
    root = run_pta(collector, npu_lease, tmp_path, "pta_mspti_taskqueue.py", case, str(queue), str(per_stream))
    trace = root / "trace.json"
    failures = audit_multidevice_trace(
        trace,
        allow_previous_reduce=case == "multi-device-restart",
        device_ids=npu_lease.ids,
    )
    assert not failures, f"{trace}: " + "\n".join(failures)
    check_allreduce(root, npu_lease.ids)
