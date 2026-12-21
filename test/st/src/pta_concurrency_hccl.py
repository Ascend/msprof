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
"""Collect PTA data from two local HCCL ranks."""

import sys
import time
from pathlib import Path

import torch
from communication_train import DEV_NUM, _resolve_master_port
from torch import distributed as dist
from torch import multiprocessing as mp
from torch_npu import npu, profiler


def _experimental_config(communication):
    options = {
        "profiler_level": profiler.ProfilerLevel.Level2,
        "aic_metrics": profiler.AiCMetrics.ArithmeticUtilization,
        "l2_cache": True,
        "sys_io": True,
        "export_type": [profiler.ExportType.Db],
    }
    if communication:
        options.update(
            export_type=[profiler.ExportType.Text, profiler.ExportType.Db],
            host_sys=[profiler.HostSystem.CPU, profiler.HostSystem.MEM],
            sys_interconnection=True,
        )
    else:
        options["data_simplification"] = False
    return profiler._ExperimentalConfig(**options)


def _profile_rank(rank, case_id, root, port):
    npu.set_device(rank)
    communication = case_id == "communication"
    rank_dir = Path(root) / f"rank_{rank}"
    rank_dir.mkdir(parents=True, exist_ok=True)
    dist.init_process_group(backend="hccl", rank=rank, world_size=DEV_NUM, init_method=f"tcp://127.0.0.1:{port}")
    try:
        data = torch.full((5,), rank + 1, dtype=torch.float32).npu()
        with profiler.profile(
            activities=[profiler.ProfilerActivity.CPU, profiler.ProfilerActivity.NPU],
            on_trace_ready=profiler.tensorboard_trace_handler(str(rank_dir)),
            schedule=profiler.schedule(wait=0, warmup=0, active=2, repeat=1, skip_first=1),
            record_shapes=True,
            profile_memory=communication,
            with_stack=communication,
            with_modules=not communication,
            experimental_config=_experimental_config(communication),
        ) as prof:
            for index in range(5):
                dist.all_reduce(data, op=dist.ReduceOp.SUM)
                if communication:
                    # Both operators have a trace contract in the communication case.
                    dist.broadcast(data, src=0)
                if index in (1, 2):
                    # 小张量通信很快，留足时间完成多次 NETDEV_STATS 周期采样。
                    time.sleep(0.5)
                prof.step()
    finally:
        dist.destroy_process_group()


if __name__ == "__main__":
    mp.spawn(_profile_rank, args=(*sys.argv[1:], _resolve_master_port()), nprocs=DEV_NUM)
