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
"""普通 PTA 采集、编译、任务队列和 GC 场景。"""

import gc
import os
import sys


def collect(case, out_dir):
    # 任务队列在运行时初始化时读取，必须早于 torch 的后端自动加载。
    if case == "queue-off":
        os.environ["TASK_QUEUE_ENABLE"] = "0"

    import torch
    from torch_npu import profiler

    from src.pta_workload import make_train_step

    torch.npu.set_compile_mode(jit_compile=case == "jit")
    train_step = make_train_step()
    options = {}
    if case in ("level1", "level2"):
        level = profiler.ProfilerLevel.Level1 if case == "level1" else profiler.ProfilerLevel.Level2
        options["experimental_config"] = profiler._ExperimentalConfig(profiler_level=level)
    elif case == "gc":
        options["with_modules"] = True
        options["experimental_config"] = profiler._ExperimentalConfig(
            profiler_level=profiler.ProfilerLevel.Level0,
            op_attr=True,
            gc_detect_threshold=1,
            export_type=profiler.ExportType.Db,
        )
    elif case == "jit":
        options["profile_memory"] = True

    if case != "default":
        options["activities"] = [profiler.ProfilerActivity.CPU, profiler.ProfilerActivity.NPU]
        options["schedule"] = profiler.schedule(wait=0, warmup=0, active=2, repeat=1, skip_first=1)

    with profiler.profile(on_trace_ready=profiler.tensorboard_trace_handler(out_dir), **options) as prof:
        for step in range(5):
            train_step()
            if case == "gc" and step in (1, 2):
                # 在采集窗口内回收一批循环引用，避免依赖自动 GC 或重用历史数据。
                cycles: list[object] = [None] * 20000
                for i in range(len(cycles)):
                    cycles[i] = [cycles]
                del cycles
                gc.collect()
            if case != "default":
                prof.step()


if __name__ == "__main__":
    collect(*sys.argv[1:])
