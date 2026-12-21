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
"""在租约指定的 NPU 上采集 PTA 指标、内存和系统资源。"""

import os
import sys
import time
from pathlib import Path

import torch
import torch_npu
from torch_npu import profiler

from src.pta_workload import make_train_step


class _TorchAirModel(torch.nn.Module):
    """保留原负载的三次中间层计算及 RMSNorm。"""

    def __init__(self):
        super().__init__()
        self.input_linear = torch.nn.Linear(1024, 4096)
        self.middle_linear = torch.nn.Linear(4096, 4096)
        self.output_linear = torch.nn.Linear(4096, 64)
        self.weight = torch.nn.Parameter(torch.ones(64))

    def forward(self, x):
        x = self.input_linear(x).clamp(min=0)
        for _ in range(3):
            x = self.middle_linear(x).clamp(min=0)
        x = self.output_linear(x)
        return x * torch.rsqrt(x.pow(2).mean(-1, keepdim=True) + 1e-6) * self.weight


def _torchair_step():
    from torch_npu.dynamo import torchair
    from torch_npu.dynamo.torchair.configs.compiler_config import CompilerConfig

    # 每步编译并执行，确保采集窗口内包含模型加载事件。
    inputs = torch.randn(256, 1024).npu()
    backend = torchair.get_npu_backend(compiler_config=CompilerConfig())
    model = torch.compile(_TorchAirModel().npu(), backend=backend, dynamic=False)
    model(inputs)
    torch_npu.npu.synchronize()


def _profile_options(case_id, metric):
    if case_id == "cpu_memory":
        return {"activities": [profiler.ProfilerActivity.CPU], "profile_memory": True}
    if case_id == "npu_memory":
        return {"activities": [profiler.ProfilerActivity.NPU], "profile_memory": True}

    activities = [profiler.ProfilerActivity.CPU, profiler.ProfilerActivity.NPU]
    if case_id == "experimental_aic_metrics":
        config = profiler._ExperimentalConfig(
            aic_metrics=getattr(profiler.AiCMetrics, metric),
            profiler_level=profiler.ProfilerLevel.Level1,
            l2_cache=False,
        )
        return {"activities": activities, "experimental_config": config}

    system = {
        "host_sys": [profiler.HostSystem.CPU, profiler.HostSystem.MEM],
        "sys_io": True,
        "sys_interconnection": True,
    }
    if case_id == "host_sys":
        config = profiler._ExperimentalConfig(profiler_level=profiler.ProfilerLevel.Level1, **system)
        return {"activities": activities, "experimental_config": config}
    if case_id not in ("all_params", "torchair_all_params"):
        raise ValueError(f"Unknown PTA metrics case: {case_id}")

    config = profiler._ExperimentalConfig(
        aic_metrics=profiler.AiCMetrics.ArithmeticUtilization,
        profiler_level=profiler.ProfilerLevel.Level2,
        l2_cache=True,
        export_type=[profiler.ExportType.Text, profiler.ExportType.Db],
        **system,
    )
    return {
        "activities": activities,
        "experimental_config": config,
        "record_shapes": True,
        "profile_memory": True,
        "with_stack": True,
    }


def _collect(case_id, out_dir, metric=None):
    options = _profile_options(case_id, metric)
    if case_id == "torchair_all_params":
        torch_npu.npu.set_device(torch_npu.npu.current_device())
        step = _torchair_step
    else:
        torch_npu.npu.set_compile_mode(jit_compile=case_id == "npu_memory")
        step = make_train_step()

    warmup, skip_first = (1, 0) if case_id == "host_sys" else (0, 1)
    with profiler.profile(
        on_trace_ready=profiler.tensorboard_trace_handler(out_dir),
        schedule=profiler.schedule(wait=0, warmup=warmup, active=2, repeat=1, skip_first=skip_first),
        with_flops=False,
        with_modules=False,
        **options,
    ) as prof:
        for index in range(5):
            step()
            # 网卡速率需要相邻快照。短训练步有时只覆盖一次约 10 ms 的采样。
            if case_id in ("host_sys", "all_params", "torchair_all_params") and index in (1, 2):
                time.sleep(0.5)
            prof.step()


def main(case_id, out_dir, *args):
    if case_id != "output_permission_check":
        _collect(case_id, out_dir, *args)
        return

    previous = os.umask(0o077)
    try:
        result_dir = Path(out_dir) / "result_dir"
        result_dir.mkdir()
        _collect("all_params", str(result_dir))
    finally:
        os.umask(previous)


if __name__ == "__main__":
    main(*sys.argv[1:])
