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
"""Run PTA training on the main thread and two concurrent child threads."""

import sys
from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack
from threading import Barrier, BrokenBarrierError

from pta_workload import make_train_step
from torch_npu import npu, profiler

THREADS = 3
ROUNDS = 5


def _run_threads(work):
    barrier = Barrier(THREADS)

    def run(index):
        try:
            work(index, barrier)
        except BaseException as error:
            if isinstance(error, BrokenBarrierError) and barrier.broken:
                # A peer aborted the barrier and will propagate the original error.
                return
            barrier.abort()
            raise

    with ThreadPoolExecutor(max_workers=THREADS - 1) as pool:
        children = [pool.submit(run, index) for index in range(1, THREADS)]
        run(0)
        for child in children:
            child.result()


def _start_stop(root):
    device = npu.current_device()

    def train(index, barrier):
        npu.set_device(device)
        # The main thread supplies three workloads alongside the two child threads.
        steps = [make_train_step() for _ in range(3 if index == 0 else 1)]
        prof = None
        if index == 1:
            prof = profiler.profile(
                record_shapes=True,
                profile_memory=True,
                experimental_config=profiler._ExperimentalConfig(
                    profiler_level=profiler.ProfilerLevel.Level1,
                    export_type=[profiler.ExportType.Text, profiler.ExportType.Db],
                ),
                on_trace_ready=profiler.tensorboard_trace_handler(root),
            )
        for _ in range(ROUNDS):
            if prof is not None:
                prof.start()
            try:
                barrier.wait()
                for step in steps:
                    step()
                barrier.wait()
            finally:
                if prof is not None:
                    prof.stop()

    _run_threads(train)


def _train_with_mstx(index, barrier):
    npu.set_device(index)
    step = make_train_step()
    stream = npu.current_stream()
    with ExitStack() as thread:
        if index:
            profiler.profile.enable_profiler_in_child_thread()
            thread.callback(profiler.profile.disable_profiler_in_child_thread)
        for _ in range(ROUNDS):
            barrier.wait()
            with ExitStack() as ranges:
                npu.mstx.range_push("push_with_domain1", stream, domain="domain1")
                ranges.callback(npu.mstx.range_pop, domain="domain1")
                range_id = npu.mstx.range_start("range_with_domain2", stream, domain="domain2")
                ranges.callback(npu.mstx.range_end, range_id, domain="domain2")
                step()
                npu.mstx.mark("mark_id1")


def _multi_thread_with_mstx(root):
    if npu.device_count() < THREADS:
        raise RuntimeError(f"Expected {THREADS} visible NPUs, got {npu.device_count()}")
    with profiler.profile(
        activities=[profiler.ProfilerActivity.CPU, profiler.ProfilerActivity.NPU],
        on_trace_ready=profiler.tensorboard_trace_handler(root),
        experimental_config=profiler._ExperimentalConfig(
            profiler_level=profiler.ProfilerLevel.Level1,
            mstx=True,
            export_type=[profiler.ExportType.Text, profiler.ExportType.Db],
        ),
    ):
        _run_threads(_train_with_mstx)


if __name__ == "__main__":
    case_id, output_dir = sys.argv[1:]
    cases = {"multi_start_stop_in_thread": _start_stop, "multi_thread_with_mstx": _multi_thread_with_mstx}
    cases[case_id](output_dir)
