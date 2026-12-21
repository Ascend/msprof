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
"""在独立 NPU 进程中采集 PTA 导出用例。"""

import sys
from pathlib import Path

from pta_workload import make_train_step
from torch_npu import profiler


def _start_stop(out_dir, train_step):
    prof = profiler.profile(
        with_stack=True,
        record_shapes=True,
        profile_memory=True,
        experimental_config=profiler._ExperimentalConfig(profiler_level=profiler.ProfilerLevel.Level0),
        on_trace_ready=profiler.tensorboard_trace_handler(str(out_dir)),
    )
    prof.start()
    try:
        for _ in range(2):
            train_step()
    finally:
        prof.stop()
    for _ in range(3):
        train_step()


def _profile_options(case_id, out_dir):
    if case_id == "export_chrome_trace_and_stacks":
        # 手动导出需要保留原始采集数据，交给上下文退出后的两个导出接口处理。
        return {
            "with_stack": True,
            "record_shapes": False,
            "profile_memory": False,
            "with_flops": False,
            "with_modules": False,
            "experimental_config": profiler._ExperimentalConfig(
                aic_metrics=profiler.AiCMetrics.ArithmeticUtilization,
                profiler_level=profiler.ProfilerLevel.Level2,
                l2_cache=True,
            ),
        }

    options = {"on_trace_ready": profiler.tensorboard_trace_handler(str(out_dir))}
    if case_id == "type_db":
        options["experimental_config"] = profiler._ExperimentalConfig(
            export_type=profiler.ExportType.Db,
            profiler_level=profiler.ProfilerLevel.Level1,
        )
    elif case_id == "experimental_config_record_op_args":
        options["experimental_config"] = profiler._ExperimentalConfig(record_op_args=True)
    elif case_id == "mutil_repeat":
        options["experimental_config"] = profiler._ExperimentalConfig(
            export_type=[profiler.ExportType.Text],
            profiler_level=profiler.ProfilerLevel.Level0,
            aic_metrics=profiler.AiCMetrics.AiCoreNone,
        )
    elif case_id != "add_metadata":
        raise ValueError(f"Unknown PTA export case: {case_id}")
    return options


def main(case_id, out_dir):
    out_dir.mkdir(parents=True, exist_ok=True)
    train_step = make_train_step()
    if case_id == "start_stop":
        _start_stop(out_dir, train_step)
        return

    if case_id == "mutil_repeat":
        schedule = profiler.schedule(wait=1, warmup=1, active=2, repeat=3, skip_first=1)
        epochs = 15
    else:
        active = 1 if case_id == "add_metadata" else 2
        schedule = profiler.schedule(wait=0, warmup=0, active=active, repeat=1, skip_first=1)
        epochs = 5

    with profiler.profile(
        activities=[profiler.ProfilerActivity.CPU, profiler.ProfilerActivity.NPU],
        schedule=schedule,
        **_profile_options(case_id, out_dir),
    ) as prof:
        for epoch in range(epochs):
            train_step()
            if case_id == "add_metadata" and epoch == 1:
                prof.add_metadata("test_key1", "test_val1")
                prof.add_metadata_json("test_key2", "[1,2,3]")
            prof.step()

    if case_id == "export_chrome_trace_and_stacks":
        prof.export_chrome_trace(str(out_dir / "profiler_trace.json"))
        prof.export_stacks(str(out_dir / "profiler_stacks.log"))


if __name__ == "__main__":
    main(sys.argv[1], Path(sys.argv[2]))
