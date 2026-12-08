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
"""ST pytest 框架层。

仅保留与「运行框架」相关的能力：环境探测、卡池租约、采集执行、交付件与报告。
具体采集开关与断言仍在 ``src``（驱动）与 ``checkers``（校验）中维护。
"""

from st_framework.device_pool import Lease, LeaseError, LeaseTimeout, NpuPool, requested_cards  # noqa: F401
from st_framework.env import EnvError, StEnv, detect_env, require_msprof  # noqa: F401
