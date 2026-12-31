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
"""MSPTI CPU-to-NPU correlation workloads, one process per queue configuration."""

import os
import sys
from contextlib import ExitStack, nullcontext
from pathlib import Path

ITERATIONS = 20


def _worker(outpath, profile_enabled, two_sessions=False, active_stop=False, sync_launch=False):
    import torch
    import torch_npu
    from torch.profiler import ProfilerActivity, profile, record_function

    activities = [ProfilerActivity.CPU, ProfilerActivity.PrivateUse1]
    assert torch.npu.device_count() == 1, "Expected one visible NPU"
    torch.npu.set_device(0)
    a = torch.randn((512, 512), device="npu:0")
    b = torch.randn((512, 512), device="npu:0")

    sync_stream = torch_npu.npu.SyncLaunchStream() if sync_launch else None

    def workload():
        stream_context = torch_npu.npu.stream(sync_stream) if sync_stream is not None else nullcontext()
        with stream_context:
            with record_function("phase_matmul"):
                for _ in range(ITERATIONS):
                    mm = a @ b
            with record_function("phase_add"):
                for _ in range(ITERATIONS):
                    added = a + b
            with record_function("phase_reduce"):
                for _ in range(ITERATIONS):
                    reduced = a.sum()
        return mm, added, reduced

    for _ in range(2):
        workload()
    torch.npu.synchronize()
    if not profile_enabled:
        mm, added, reduced = workload()
        torch.npu.synchronize()
        assert mm.shape == added.shape == a.shape and reduced.ndim == 0
        torch.testing.assert_close(added.cpu(), a.cpu() + b.cpu())
        return
    if active_stop:
        # Keep the CPU scope alive across stop/restart to detect stale correlation.
        with ExitStack() as scopes:
            with profile(activities=activities):
                scopes.enter_context(record_function("scope_across_profiler_stop"))
                workload()
                torch.npu.synchronize()
            with profile(activities=activities) as prof:
                workload()
                torch.npu.synchronize()
        prof.export_chrome_trace(outpath)
        return

    for session in range(2 if two_sessions else 1):
        with profile(activities=activities) as prof:
            workload()
            torch.npu.synchronize()
        trace = outpath if session == 0 else str(Path(outpath).with_name(Path(outpath).stem + "_second.json"))
        prof.export_chrome_trace(trace)


def _worker_multidevice(outpath, restart=False):
    """One CPU producer issues work to two independent NPU device queues."""
    import torch
    import torch_npu  # noqa: F401
    from torch.profiler import ProfilerActivity, profile

    activities = [ProfilerActivity.CPU, ProfilerActivity.PrivateUse1]
    assert torch.npu.device_count() == 2, "Expected two visible NPUs"
    torch.npu.set_device(0)
    a0 = torch.ones((128, 128), device="npu:0")
    b0 = torch.ones_like(a0)
    torch.npu.set_device(1)
    a1 = torch.ones((128, 128), device="npu:1")
    b1 = torch.ones_like(a1)
    for _ in range(2):
        torch.npu.set_device(0)
        out0 = a0 @ b0
        torch.npu.set_device(1)
        out1 = a1 + b1
        if restart:
            torch.npu.set_device(0)
            a0.sum()
            torch.npu.set_device(1)
            a1.sum()
    for device in (0, 1):
        torch.npu.set_device(device)
        torch.npu.synchronize()

    if restart:
        # Deliberately submit work to both queues before stopping without an
        # explicit synchronize. Kineto may itself drain the queues at stop.
        with profile(activities=activities):
            for _ in range(ITERATIONS * 4):
                torch.npu.set_device(0)
                a0.sum()
                torch.npu.set_device(1)
                a1.sum()

    # One CPU producer exercises both device queues; worker CPU events are not recorded.
    with profile(activities=activities) as prof:
        for _ in range(ITERATIONS):
            torch.npu.set_device(0)
            out0 = a0 @ b0
            torch.npu.set_device(1)
            out1 = a1 + b1
        for device in (0, 1):
            torch.npu.set_device(device)
            torch.npu.synchronize()
    assert out0.numel() == out1.numel() == 128 * 128
    prof.export_chrome_trace(outpath)


def _allreduce_rank(rank, root, port):
    import torch
    import torch_npu
    from communication_train import DEV_NUM
    from torch import distributed as dist
    from torch.profiler import ProfilerActivity, profile

    torch_npu.npu.set_device(rank)
    dist.init_process_group("hccl", rank=rank, world_size=DEV_NUM, init_method=f"tcp://127.0.0.1:{port}")
    try:
        data = torch.full((1024,), rank + 1, dtype=torch.float32, device=f"npu:{rank}")
        dist.all_reduce(data.clone())
        torch.npu.synchronize()
        with profile(activities=[ProfilerActivity.CPU, ProfilerActivity.PrivateUse1]) as prof:
            dist.all_reduce(data)
            torch.npu.synchronize()
        prof.export_chrome_trace(str(Path(root) / f"allreduce_rank{rank}.json"))
        torch.testing.assert_close(data.cpu(), torch.full((1024,), 3.0))
    finally:
        dist.destroy_process_group()


def collect(case, out_dir, queue, per_stream):
    # These options must be set before torch or torch_npu is imported.
    os.environ["TORCH_DEVICE_BACKEND_AUTOLOAD"] = "0"
    os.environ["TASK_QUEUE_ENABLE"] = queue
    os.environ["PER_STREAM_QUEUE"] = per_stream
    os.environ.pop("ASCEND_LAUNCH_BLOCKING", None)

    Path(out_dir).mkdir(parents=True, exist_ok=True)
    outpath = str(Path(out_dir) / "trace.json")
    if case in ("multi-device", "multi-device-restart"):
        _worker_multidevice(outpath, restart=case == "multi-device-restart")
        # 独立采集每个 rank，避免通信内核混入单进程双卡的算子计数。
        from communication_train import DEV_NUM, _resolve_master_port
        from torch import multiprocessing as mp

        mp.spawn(_allreduce_rank, args=(out_dir, _resolve_master_port()), nprocs=DEV_NUM)
    elif case in ("profile", "sync-launch", "no-profile", "profile-twice", "active-stop"):
        _worker(
            outpath,
            profile_enabled=case != "no-profile",
            two_sessions=case == "profile-twice",
            active_stop=case == "active-stop",
            sync_launch=case == "sync-launch",
        )
    else:
        raise ValueError(f"Unknown MSPTI TaskQueue case: {case}")


if __name__ == "__main__":
    collect(*sys.argv[1:])
