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
"""使用 torch_npu.profiler 和 torch.profiler 采集 MSPTI 单线程及多线程负载。"""

import ctypes
import sys

from pta_profiler_workload import prepare_profiler, run_matmul


def _mspti_all_activities(torch, torch_npu, out_dir):
    npu = torch_npu.npu
    buf = torch.empty(4096, dtype=torch.uint8, device="npu:0")
    source = torch.ones_like(buf, device="cpu")
    stream = npu.current_stream()
    memset = ctypes.CDLL("libascendcl.so").aclrtMemsetAsync
    memset.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_int32, ctypes.c_size_t, ctypes.c_void_p]
    memset.restype = ctypes.c_int32
    size = buf.numel() * buf.element_size()
    matrix = torch.ones((64, 64), device="npu:0")
    torch.matmul(matrix, matrix)
    npu.synchronize()
    activities = [torch.profiler.ProfilerActivity.CPU, torch.profiler.ProfilerActivity.PrivateUse1]
    with torch.profiler.profile(activities=activities) as prof:
        npu.mstx.mark("mspti_mark", stream)
        marker = npu.mstx.range_start("mspti_range", stream)
        try:
            buf.copy_(source)
            status = memset(buf.data_ptr(), size, 7, size, stream.npu_stream)
            if status:
                raise RuntimeError(f"aclrtMemsetAsync failed: {status}")
            result = buf.clone().cpu()
            torch.matmul(matrix, matrix)
        finally:
            npu.mstx.range_end(marker)
        npu.synchronize()
    torch.testing.assert_close(result, torch.full_like(source, 7))
    prof.export_chrome_trace(str(out_dir / "trace_view.json"))


def _torch_npu_mspti(torch, torch_npu, out_dir):
    profiler = torch_npu.profiler
    config = profiler._ExperimentalConfig(profiler_level=profiler.ProfilerLevel.Level0)
    schedule = profiler.schedule(wait=0, warmup=1, active=2, repeat=1)
    with profiler.profile(
        activities=[profiler.ProfilerActivity.CPU, profiler.ProfilerActivity.NPU],
        schedule=schedule,
        on_trace_ready=profiler.tensorboard_trace_handler(str(out_dir)),
        record_shapes=True,
        profile_memory=True,
        with_stack=True,
        experimental_config=config,
    ) as prof:
        for _ in range(3):
            run_matmul(torch)
            prof.step()


def _torch_profiler_mspti(torch, torch_npu, out_dir, threaded=False):
    import threading

    with torch.profiler.profile(
        activities=[torch.profiler.ProfilerActivity.CPU, torch.profiler.ProfilerActivity.NPU],
        record_shapes=True,
        profile_memory=True,
        with_stack=False,
    ) as prof:
        if not threaded:
            for _ in range(3):
                run_matmul(torch)
                prof.step()
        else:
            errors = []

            def worker():
                try:
                    for _ in range(3):
                        run_matmul(torch, synchronize=False)
                except Exception as error:
                    errors.append(error)

            threads = [threading.Thread(target=worker) for _ in range(2)]
            for thread in threads:
                thread.start()
            for thread in threads:
                thread.join()
            assert not errors, errors
            torch.npu.synchronize()
            prof.step()
    # PTA's tensorboard handler is intentionally rejected for native MSPTI
    # profiles. Export directly through the native profiler to keep this path
    # as a supported collection regression.
    prof.export_chrome_trace(str(out_dir / "trace_view.json"))


def _torch_npu_mspti_threads(torch, torch_npu, out_dir):
    import threading

    profiler = torch_npu.profiler
    handler = profiler.tensorboard_trace_handler(str(out_dir))
    with profiler.profile(
        activities=[profiler.ProfilerActivity.CPU, profiler.ProfilerActivity.NPU],
        on_trace_ready=handler,
        record_shapes=True,
        profile_memory=True,
    ) as prof:
        errors = []

        def worker():
            try:
                for _ in range(3):
                    run_matmul(torch, synchronize=False)
            except Exception as error:
                errors.append(error)

        threads = [threading.Thread(target=worker) for _ in range(2)]
        for thread in threads:
            thread.start()
        for thread in threads:
            thread.join()
        assert not errors, errors
        torch.npu.synchronize()
        # Keep one synchronous launch in the same session so the checker can
        # validate the CPU External-id to async_npu attribution alongside the
        # asynchronous TaskQueue workload.
        run_matmul(torch, synchronize=True)
        prof.step()


def _torch_npu_mspti_twice(torch, torch_npu, out_dir):
    profiler = torch_npu.profiler
    for _ in range(2):
        with profiler.profile(
            activities=[profiler.ProfilerActivity.CPU, profiler.ProfilerActivity.NPU],
            on_trace_ready=profiler.tensorboard_trace_handler(str(out_dir)),
        ) as prof:
            run_matmul(torch)
            prof.step()


def _torch_npu_mspti_active_stop(torch, torch_npu, out_dir):
    profiler = torch_npu.profiler
    with profiler.profile(
        activities=[profiler.ProfilerActivity.CPU, profiler.ProfilerActivity.NPU],
        schedule=profiler.schedule(wait=0, warmup=0, active=10, repeat=1),
        on_trace_ready=profiler.tensorboard_trace_handler(str(out_dir)),
    ) as prof:
        run_matmul(torch)
        prof.step()
        # 在第二步有实际下发后提前停止，避免创建空的 ProfilerStep。
        run_matmul(torch)


def main(case_id, out_dir, queue="0", per_stream="0"):
    torch, torch_npu, out_dir = prepare_profiler(out_dir, queue, per_stream)
    if case_id == "torch_profiler_mspti_all_activities":
        _mspti_all_activities(torch, torch_npu, out_dir)
    elif case_id == "torch_npu_mspti":
        _torch_npu_mspti(torch, torch_npu, out_dir)
    elif case_id == "torch_profiler_mspti":
        _torch_profiler_mspti(torch, torch_npu, out_dir)
    elif case_id == "torch_profiler_mspti_threads":
        _torch_profiler_mspti(torch, torch_npu, out_dir, threaded=True)
    elif case_id == "torch_npu_mspti_threads":
        _torch_npu_mspti_threads(torch, torch_npu, out_dir)
    elif case_id == "torch_npu_mspti_twice":
        _torch_npu_mspti_twice(torch, torch_npu, out_dir)
    elif case_id == "torch_npu_mspti_active_stop":
        _torch_npu_mspti_active_stop(torch, torch_npu, out_dir)
    else:
        raise ValueError(f"unknown case: {case_id}")


if __name__ == "__main__":
    main(*sys.argv[1:])
