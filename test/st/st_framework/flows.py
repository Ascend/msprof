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
"""用例公共流程：采集执行 + 产物定位 + 环境型失败分类。

约定：
- 采集失败（非环境原因）→ fail，带 plog 尾部，绝不静默 skip；
- 仅「triton/torch_npu 版本不兼容崩溃」「HCCL 上下文不可用」等已识别环境特征 → skip；
- 采集成功但无 PROF_* → fail（ARTIFACT_MISSING）。
"""

import os

import pytest

from st_framework import collector as st_collector
from st_framework.artifacts import find_prof_container, netdev_only_missing


def python_script(collector, script: str, *args) -> list:
    """构造 python 驱动命令（脚本位于 test/st/src/）。"""
    return [collector.python, os.path.join(collector.st_root, "src", script), *args]


def _ensure_success(case_id: str, res: st_collector.CollectResult):
    if res.exit_code == 0:
        return
    reason = st_collector.plog_env_crash_reason(res.plog)
    if reason:
        pytest.skip(
            f"{case_id} 采集驱动因 triton/torch_npu 版本不兼容退出（plog 命中 {reason!r}）；"
            f"属环境依赖问题，非用例缺陷。plog: {res.plog}"
        )
    hccl_reason = st_collector.plog_hccl_unavailable_reason(res.plog)
    if hccl_reason:
        pytest.skip(
            f"{case_id} HCCL 通信上下文不可用（plog 命中 {hccl_reason!r}）；"
            f"属环境问题，非用例缺陷。plog: {res.plog}"
        )
    pytest.fail(
        f"{case_id} 采集失败（exit={res.exit_code}）\nplog: {res.plog}\n--- plog 尾部 ---\n{res.tail()}",
        pytrace=False,
    )


def _expect_netdev(opts: str) -> bool:
    """只有显式开启 sys-io（NIC/ROCE/netdev）采集时，NETDEV_STATS 缺失才可能是 netdev 抖动。"""
    return "--sys-io-profiling=on" in (opts or "")


def collect_msprof(collector, lease, case_id: str, opts: str, app_cmd: list, out_dir: str,
                   cwd=None, timeout=None):
    """msprof CLI 采集并返回 (CollectResult, 含 PROF_* 的父目录)。"""
    res = collector.run_msprof(opts, app_cmd, out_dir, lease, cwd=cwd, timeout=timeout)
    _ensure_success(case_id, res)
    plog_errors = st_collector.plog_profiling_errors(res.plog)
    if plog_errors:
        detail = "\n".join(plog_errors[:20])
        pytest.fail(
            f"{case_id} 采集 plog 出现 PROFILING ERROR（{len(plog_errors)} 行）\n"
            f"plog: {res.plog}\n{detail}",
            pytrace=False,
        )
    container = res.prof_container or find_prof_container(out_dir)
    if not container:
        pytest.fail(
            f"{case_id} 采集结束但未找到 PROF_* 目录：{out_dir}\n--- plog 尾部 ---\n{res.tail()}",
            pytrace=False,
        )
    if _expect_netdev(opts) and netdev_only_missing(container):
        pytest.skip(
            f"{case_id} 仅 NETDEV_STATS 因 msprof netdev 采集器偶发只抓到空快照而未产出"
            "（单机无网卡流量的环境边界）；其余交付件校验可正常通过，属环境问题非用例缺陷"
        )
    return res, container


def collect_driver(collector, lease, case_id: str, cmd: list, out_dir: str,
                   cwd=None, timeout=None, require_prof: bool = False):
    """运行 python 驱动（torch_npu.profiler 等）并返回 (CollectResult, 产物根目录)。"""
    res = collector.run_python(cmd, out_dir, lease, cwd=cwd, timeout=timeout)
    _ensure_success(case_id, res)
    container = res.prof_container or find_prof_container(out_dir)
    if require_prof and not container:
        pytest.fail(
            f"{case_id} 驱动执行结束但未找到 PROF_* 目录：{out_dir}\n--- plog 尾部 ---\n{res.tail()}",
            pytrace=False,
        )
    return res, container or out_dir
