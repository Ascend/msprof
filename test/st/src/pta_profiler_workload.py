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
"""MSPTI 和 ACLprof 共用的采集环境初始化，以及 MSPTI 的矩阵乘法负载。"""

import os
from pathlib import Path


def prepare_profiler(out_dir, queue="0", per_stream="0"):
    # TaskQueue/stream options must be visible before torch and torch_npu import.
    os.environ["TASK_QUEUE_ENABLE"] = queue
    os.environ["PER_STREAM_QUEUE"] = per_stream
    os.environ.setdefault("TORCH_DEVICE_BACKEND_AUTOLOAD", "1")
    os.environ.pop("ASCEND_LAUNCH_BLOCKING", None)
    import torch
    import torch_npu

    out_dir = Path(out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    return torch, torch_npu, out_dir


def run_matmul(torch, device="npu:0", synchronize=True):
    x = torch.randn((64, 64), device=device)
    y = torch.randn((64, 64), device=device)
    z = x @ y
    if synchronize:
        torch.npu.synchronize()
    return z
