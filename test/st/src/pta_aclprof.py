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
"""使用 torch.profiler 的 ACLprof 后端采集与 torch_npu 相同的 LeNet 训练负载。"""

import gc
import sys
import time

from pta_profiler_workload import prepare_profiler


def _all_params_config(profiler):
    return profiler._NPUExperimentalConfig(
        backend="aclprof",
        profiler_level=profiler.ProfilerLevel.Level2,
        export_type=[profiler.ExportType.Text, profiler.ExportType.Db],
        aic_metrics=profiler.AiCMetrics.ArithmeticUtilization,
        l2_cache=True,
        mstx=True,
        record_op_args=True,
        op_attr=True,
        record_python_gc_info=True,
        host_sys=[profiler.HostSystem.CPU, profiler.HostSystem.MEM],
        sys_io=True,
        sys_interconnection=True,
    )


def _profile_config(profiler, case_id):
    if case_id == "torch_profiler_aclprof_all_params":
        return _all_params_config(profiler)
    level = profiler.ProfilerLevel.Level0
    export_type = profiler.ExportType.Text
    if case_id == "torch_profiler_aclprof_level2_db":
        level = profiler.ProfilerLevel.Level2
        export_type = profiler.ExportType.Db
    elif case_id == "torch_profiler_aclprof_text_db":
        level = profiler.ProfilerLevel.Level1
        export_type = [profiler.ExportType.Text, profiler.ExportType.Db]
    elif case_id not in (
        "torch_profiler_aclprof", "torch_profiler_aclprof_schedule", "torch_profiler_aclprof_cpu_default"
    ):
        raise ValueError(f"Unknown ACLprof case: {case_id}")
    return profiler._NPUExperimentalConfig(backend="aclprof", profiler_level=level, export_type=export_type)


def main(case_id, out_dir):
    torch, torch_npu, out_dir = prepare_profiler(out_dir, queue="1")
    from pta_workload import make_train_step

    profiler = torch_npu.profiler
    config = _profile_config(profiler, case_id)
    torch_npu.npu.set_compile_mode(jit_compile=False)
    train_step = make_train_step()
    all_params = case_id == "torch_profiler_aclprof_all_params"
    activities = None
    if case_id != "torch_profiler_aclprof_cpu_default":
        activities = [torch.profiler.ProfilerActivity.CPU, torch.profiler.ProfilerActivity.PrivateUse1]

    schedule = None
    steps = 2
    if all_params or case_id == "torch_profiler_aclprof_schedule":
        wait = 0 if all_params else 1
        schedule = torch.profiler.schedule(wait=wait, warmup=1, active=2, repeat=1)
        steps = wait + 3
    elif case_id in ("torch_profiler_aclprof_level2_db", "torch_profiler_aclprof_text_db"):
        # 与 pta_export 的 type_db 保持相同采集窗口，生成 STEP_TIME。
        schedule = torch.profiler.schedule(wait=0, warmup=0, active=2, repeat=1, skip_first=1)
        steps = 5

    with torch.profiler.profile(
        activities=activities,
        schedule=schedule,
        on_trace_ready=profiler.tensorboard_trace_handler(str(out_dir)),
        experimental_config=config,
        record_shapes=True,
        profile_memory=True,
        with_stack=all_params,
        with_flops=all_params,
    ) as prof:
        for index in range(steps):
            train_step()
            if all_params and index:
                torch_npu.npu.mstx.mark("aclprof_all_params")
                gc.collect()
                # 留出相邻的系统采样点以计算网卡速率。
                time.sleep(0.5)
            prof.step()


if __name__ == "__main__":
    main(*sys.argv[1:])
