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
"""两个 HCCL rank 的合成训练负载，由 msmonitor 在优化器的 step 边界采集。"""

import os
import sys
import time
from pathlib import Path

import torch
from torch import distributed as dist
from torch import nn
from torch.nn.parallel import DistributedDataParallel
from torch_npu import npu


def train(root):
    rank = int(os.environ["RANK"])
    npu.set_device(rank)
    rendezvous = (root / "hccl_store").resolve().as_uri()
    dist.init_process_group("hccl", init_method=rendezvous, rank=rank, world_size=int(os.environ["WORLD_SIZE"]))
    try:
        model = nn.Sequential(nn.Linear(5, 10), nn.ReLU(), nn.Linear(10, 5)).npu()
        model = DistributedDataParallel(model, device_ids=[rank])
        optimizer = torch.optim.SGD(model.parameters(), lr=0.001)
        criterion = nn.MSELoss()
        inputs = torch.full((10, 5), float(rank + 1))
        labels = torch.full((10, 5), float(2 - rank))
        classes = torch.randint(5, (10,)).npu()
        for step in range(15):
            # 保持真实时间跨度，覆盖 7 秒监测期及第 10、11 步的 trace。
            time.sleep(1)
            optimizer.zero_grad()
            logits = model(inputs.npu())
            # 交叉熵的 NLLLoss 产生 Advisor 检查的 MemSet，保留 MSE 的前反向算子。
            loss = criterion(logits, labels.npu()) + nn.functional.cross_entropy(logits, classes)
            loss.backward()
            npu.synchronize()
            optimizer.step()
            loss.cpu().item()
            if step == 0:
                (root / f"step0_rank{rank}").touch()
    finally:
        dist.destroy_process_group()


if __name__ == "__main__":
    train(Path(sys.argv[1]))
