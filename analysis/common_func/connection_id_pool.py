# -------------------------------------------------------------------------
# This file is part of the MindStudio project.
# Copyright (c) 2026 Huawei Technologies Co.,Ltd.
#
# MindStudio is licensed under Mulan PSL v2.
# You can use this software according to the terms and conditions of the Mulan PSL v2.
# You may obtain a copy of Mulan PSL v2 at:
#
#          http://license.coscl.org.cn/MulanPSL2
#
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
# EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
# MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
# See the Mulan PSL v2 for more details.
# -------------------------------------------------------------------------

from enum import Enum
from typing import Any, Optional

from common_func.msvp_common import to_int


class ConnectionCategory(Enum):
    """连线类别：决定 flow id 的计算规则，与 C++ ConnectionCategory 对齐。"""

    GENERAL = "GENERAL"
    MSPROF_TX = "MSPROF_TX"
    DPU_HCCL = "DPU_HCCL"


class ConnectionIdPool:
    """统一计算 timeline 连线 flow id。"""

    DPU_NOTIFY_ID_MIN = 0xFFFF
    DPU_NOTIFY_ID_MAX = 0xFFFFFFFF

    @staticmethod
    def get_connection_id(category: ConnectionCategory, conn_id: int, iter_id: int = 0, notify_id: Any = "") -> str:
        """
        按连线类别计算 flow id。

        - GENERAL：conn_id 左移 32 位
        - MSPROF_TX：原样输出 conn_id
        - DPU_HCCL：conn_id 为通信大算子的 op_id，与执行次序、notify_id 拼接
        """
        if category == ConnectionCategory.GENERAL:
            return str(conn_id << 32)
        if category == ConnectionCategory.DPU_HCCL:
            return f"{conn_id}-{iter_id}-{notify_id}"
        return str(conn_id)

    @classmethod
    def parse_dpu_notify_id(cls, notify_id: Any) -> Optional[int]:
        """DPU 连线仅接受 (u16 上限, u32 上限] 内的 notify id，非法或越界返回 None。"""
        parsed = to_int(notify_id)
        if parsed is None or not cls.DPU_NOTIFY_ID_MIN < parsed <= cls.DPU_NOTIFY_ID_MAX:
            return None
        return parsed
