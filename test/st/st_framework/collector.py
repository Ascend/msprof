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
"""采集执行器：替代旧 base_msprof.sh 的编排职责。

- ``run_msprof``：msprof CLI 包裹应用（训练脚本 / demo 可执行文件）；
- ``run_python``：直接运行 python 驱动（torch_npu.profiler 场景，不经过 msprof CLI）；
- 两者都注入租约对应的 ``ASCEND_RT_VISIBLE_DEVICES``，并落 plog、带超时、杀进程组。
"""

import os
import shlex
import signal
import subprocess
import time
from dataclasses import dataclass

from st_framework import env as st_env
from st_framework.artifacts import find_prof_container

# 采集驱动因 triton/torch_npu 版本不兼容崩溃的特征（环境问题 → skip，不算用例缺陷）
ENV_CRASH_SIGNATURES = (
    "0 active drivers ([]). There should only be one.",
    "cannot import name 'triton_key'",
    "cannot import name 'make_backend'",
    "BackendCompilerFailed",
)

# 无 HCCL 通信上下文/环境不支持的特征（环境问题 → skip）
HCCL_UNAVAILABLE_SIGNATURES = (
    "Failed to init HCCL",
    "hcclCommInitRootInfo",
    "ERR03002",
    "HCCL_CONNECT_TIMEOUT",
)


class CollectionTimeout(RuntimeError):
    def __init__(self, message: str, plog: str):
        super().__init__(message)
        self.plog = plog


@dataclass
class CollectResult:
    out_dir: str
    plog: str
    exit_code: int
    duration: float
    prof_container: str = ""

    def tail(self, limit: int = 4000) -> str:
        try:
            with open(self.plog, "r", encoding="utf-8", errors="ignore") as handle:
                return handle.read()[-limit:]
        except OSError:
            return "(plog 不可读)"


def plog_env_crash_reason(plog_path: str):
    """命中 triton/torch_npu 环境不兼容特征时返回原因，否则返回 None。"""
    text = _read_text(plog_path)
    for signature in ENV_CRASH_SIGNATURES:
        if signature in text:
            return signature
    return None


def plog_hccl_unavailable_reason(plog_path: str):
    text = _read_text(plog_path)
    for signature in HCCL_UNAVAILABLE_SIGNATURES:
        if signature in text:
            return signature
    return None


def plog_profiling_errors(plog_path: str) -> list:
    """旧 ``base_msprof.sh`` 的 plog 门禁：同时含 ERROR 与 PROFILING 的行视为采集/分析错误。

    msprof 可能返回 0 但分析阶段已将错误写入 plog，因此成功路径也必须检查。
    """
    errors = []
    try:
        with open(plog_path, "r", encoding="utf-8", errors="ignore") as handle:
            for lineno, line in enumerate(handle, 1):
                if "ERROR" in line and "PROFILING" in line:
                    errors.append(f"{lineno}: {line.strip()}")
    except OSError:
        return []
    return errors


def _read_text(path: str) -> str:
    try:
        with open(path, "r", encoding="utf-8", errors="ignore") as handle:
            return handle.read()
    except OSError:
        return ""


class Collector:
    """采集执行器。python 解释器默认 python3，可用 MSPROF_ST_PYTHON 覆盖。"""

    def __init__(self, st_env_obj: st_env.StEnv, st_root: str, timeout: float = 900.0):
        self.env = st_env_obj
        self.st_root = st_root
        self.default_timeout = float(os.environ.get("MSPROF_ST_COLLECT_TIMEOUT", timeout))
        self.python = os.environ.get("MSPROF_ST_PYTHON", "python3")

    # ------------------------------------------------------------------ 环境
    def child_env(self, lease, extra_env=None) -> dict:
        child = dict(os.environ)
        if lease is not None:
            child["ASCEND_RT_VISIBLE_DEVICES"] = lease.visible
        # 与旧 base_msprof.sh 行为对齐，保证日志可见性与分析日志级别一致
        child.setdefault("ASCEND_SLOG_PRINT_TO_STDOUT", "1")
        child.setdefault("ASCEND_GLOBAL_LOG_LEVEL", "1")
        python_path = child.get("PYTHONPATH", "")
        child["PYTHONPATH"] = os.pathsep.join([self.st_root, python_path]) if python_path else self.st_root
        if extra_env:
            child.update(extra_env)
        return child

    # ------------------------------------------------------------------ 执行
    def run_msprof(self, opts: str, app_cmd: list, out_dir: str, lease, cwd=None, timeout=None,
                   plog_name: str = "plog.txt", extra_env=None) -> CollectResult:
        msprof = st_env.require_msprof(self.env)
        os.makedirs(out_dir, exist_ok=True)
        plog = os.path.join(out_dir, plog_name)
        cmd = [msprof, f"--output={out_dir}"] + shlex.split(opts) + list(app_cmd)
        return self._exec(cmd, out_dir, lease, cwd or out_dir, timeout, plog, extra_env)

    def run_python(self, cmd: list, out_dir: str, lease, cwd=None, timeout=None,
                   plog_name: str = "plog.txt", extra_env=None) -> CollectResult:
        os.makedirs(out_dir, exist_ok=True)
        plog = os.path.join(out_dir, plog_name)
        return self._exec(list(cmd), out_dir, lease, cwd or out_dir, timeout, plog, extra_env)

    def _exec(self, cmd: list, out_dir: str, lease, cwd: str, timeout, plog: str, extra_env) -> CollectResult:
        timeout = self.default_timeout if timeout is None else float(timeout)
        start = time.monotonic()
        with open(plog, "w", encoding="utf-8", errors="ignore") as log_handle:
            proc = subprocess.Popen(
                cmd,
                cwd=cwd,
                env=self.child_env(lease, extra_env),
                stdout=log_handle,
                stderr=subprocess.STDOUT,
                start_new_session=True,
            )
            try:
                exit_code = proc.wait(timeout=timeout)
            except subprocess.TimeoutExpired:
                self._kill_group(proc)
                raise CollectionTimeout(
                    f"采集超时（>{timeout:.0f}s）：{' '.join(cmd[:6])} ...；plog: {plog}",
                    plog,
                )
        duration = time.monotonic() - start
        return CollectResult(
            out_dir=out_dir,
            plog=plog,
            exit_code=exit_code,
            duration=duration,
            prof_container=find_prof_container(out_dir) or "",
        )

    @staticmethod
    def _kill_group(proc):
        try:
            os.killpg(os.getpgid(proc.pid), signal.SIGTERM)
            proc.wait(timeout=10)
        except (OSError, subprocess.TimeoutExpired):
            try:
                os.killpg(os.getpgid(proc.pid), signal.SIGKILL)
            except OSError:
                pass
