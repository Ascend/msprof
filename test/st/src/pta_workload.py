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
"""离线卷积训练负载，保留芯片拷贝、混合精度转换、前反向及优化器事件。"""

import torch
from torch import nn


def make_train_step():
    device = torch.device("npu", torch.npu.current_device())
    features = nn.Sequential(
        nn.Conv2d(3, 16, 5),
        nn.ReLU(),
        nn.MaxPool2d(2),
        nn.Conv2d(16, 32, 5),
        nn.ReLU(),
        nn.MaxPool2d(2),
        nn.Flatten(),
    ).to(device)
    classifier = nn.Sequential(
        nn.Linear(32 * 5 * 5, 120, dtype=torch.float16),
        nn.ReLU(),
        nn.Linear(120, 84, dtype=torch.float16),
        nn.ReLU(),
        nn.Linear(84, 10, dtype=torch.float16),
    ).to(device)
    optimizer = torch.optim.Adam([*features.parameters(), *classifier.parameters()], lr=0.01)
    images = torch.rand(64, 3, 32, 32)
    labels = torch.randint(10, (64,))

    def train_step():
        optimizer.zero_grad()
        logits = classifier(features(images.to(device)).half())
        loss = nn.functional.cross_entropy(logits, labels.to(device))
        loss.backward()
        optimizer.step()
        torch.npu.synchronize()

    return train_step
