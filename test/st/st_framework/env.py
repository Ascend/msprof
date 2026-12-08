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
"""ST 运行环境探测。

统一收敛 msprof / CANN / NPU / torch / triton 的探测逻辑，供 conftest 与
采集器复用；探测失败时抛出可读异常，避免每个用例各自写出不同的报错。
"""

import glob
import importlib.metadata
import importlib.util
import os
import re
import shutil
import subprocess
from dataclasses import dataclass, field

# test/st 目录（本文件位于 test/st/st_framework/）
ST_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

_DEFAULT_CANN_HOMES = (
    "/usr/local/Ascend/ascend-toolkit/latest",
    "/usr/local/Ascend/cann",
)


class EnvError(RuntimeError):
    """采集/校验所需的环境不满足。"""


def repo_root() -> str:
    """向上查找仓库根目录（含 .git 或 analysis），支持 MSPROF_REPO_ROOT 覆盖。"""
    override = os.environ.get("MSPROF_REPO_ROOT")
    if override:
        return os.path.abspath(override)
    cur = ST_ROOT
    for _ in range(8):
        if os.path.isdir(os.path.join(cur, ".git")) or os.path.isdir(os.path.join(cur, "analysis")):
            return cur
        parent = os.path.dirname(cur)
        if parent == cur:
            break
        cur = parent
    raise EnvError(f"无法定位仓库根目录（从 {ST_ROOT} 向上未找到 .git/analysis），可设置 MSPROF_REPO_ROOT")


def _run(cmd: list, timeout: int = 10) -> str:
    try:
        return subprocess.run(cmd, capture_output=True, text=True, timeout=timeout, check=False).stdout
    except (OSError, subprocess.SubprocessError):
        return ""


def _read_version_info(path: str):
    if not os.path.isfile(path):
        return None
    try:
        with open(path, "r", encoding="utf-8", errors="ignore") as handle:
            for line in handle:
                match = re.match(r"\s*Version\s*=\s*(\S+)", line)
                if match:
                    return match.group(1)
    except OSError:
        return None
    return None


def _cann_homes() -> list:
    homes = [os.environ.get("ASCEND_HOME_PATH"), os.environ.get("ASCEND_TOOLKIT_HOME")]
    homes += list(_DEFAULT_CANN_HOMES)
    return [home for home in homes if home]


def cann_version() -> str:
    """读取 CANN 版本号；未安装 CANN 时返回空串。

    兼容三种布局：``<cann>/version.info``、``<cann>/share/info/<组件>/version.info``
    （CANN 9.x），以及 ``cann-x.y.z`` 形式的安装目录名兜底。
    """
    for home in _cann_homes():
        version = _read_version_info(os.path.join(home, "version.info"))
        if version:
            return version
    for component in ("runtime", "ge-executor", "compiler", "hccl"):
        for home in _cann_homes():
            version = _read_version_info(os.path.join(home, "share", "info", component, "version.info"))
            if version:
                return version
    for home in _cann_homes():
        match = re.search(r"cann-(\d+(?:\.\d+)*)", os.path.basename(home.rstrip("/")))
        if match:
            return match.group(1)
    return ""


def npu_count() -> int:
    """可用 NPU 卡数：优先 npu-smi，回退 /dev/davinci*。"""
    out = _run(["npu-smi", "info", "-l"])
    match = re.search(r"Total Count\s*:\s*(\d+)", out)
    if match:
        return int(match.group(1))
    return len(glob.glob("/dev/davinci[0-9]*"))


def parse_device_list(text: str):
    """解析 '0,2,3' / '0-3' 形式的卡列表，失败返回空列表。"""
    text = (text or "").strip()
    if not text:
        return []
    devices = []
    for item in text.split(","):
        item = item.strip()
        if not item:
            continue
        if "-" in item:
            left, _, right = item.partition("-")
            if left.isdigit() and right.isdigit():
                devices.extend(range(int(left), int(right) + 1))
                continue
            return []
        if not item.isdigit():
            return []
        devices.append(int(item))
    return sorted(set(devices))


def pool_devices() -> list:
    """参与卡池的卡：MSPROF_ST_DEVICES 优先，否则 0..npu_count-1。

    显式配置非法（无法解析/越界）时抛 EnvError，而不是静默回落到全卡，
    避免 ``--devices=0,abc`` 在 8 卡机上被当成「未配置」并行跑满全部卡。
    """
    raw = (os.environ.get("MSPROF_ST_DEVICES") or "").strip()
    count = npu_count()
    if not raw:
        return list(range(count))
    devices = parse_device_list(raw)
    if not devices:
        raise EnvError(f"MSPROF_ST_DEVICES 非法：{raw!r}；支持 '0,2,3' 或 '0-3'")
    invalid = [device for device in devices if device < 0 or device >= count]
    if invalid:
        raise EnvError(f"MSPROF_ST_DEVICES 含越界卡号 {invalid}（本机 npu_count={count}）")
    return devices


def _package_version(name: str):
    try:
        return importlib.metadata.version(name)
    except importlib.metadata.PackageNotFoundError:
        return ""


def _has_module(name: str) -> bool:
    try:
        return importlib.util.find_spec(name) is not None
    except (ImportError, ValueError):
        return False


@dataclass
class StEnv:
    """一次 ST 运行的环境快照。"""

    msprof: str = ""
    cann_version: str = ""
    npu_count: int = 0
    devices: list = field(default_factory=list)
    torch: str = ""
    triton: str = ""
    has_xdist: bool = False
    has_timeout_plugin: bool = False
    has_rerun_plugin: bool = False
    st_root: str = ST_ROOT
    repo: str = ""
    error: str = ""

    @property
    def has_npu(self) -> bool:
        return self.npu_count > 0 and bool(self.devices)

    def header(self) -> str:
        """pytest 报告头：一眼看清本次运行环境。"""
        return "\n".join(
            [
                f"ST root      : {self.st_root}",
                f"Repo root    : {self.repo}",
                f"msprof       : {self.msprof or '(未找到)'}",
                f"CANN version : {self.cann_version or '(未知)'}",
                f"NPU          : count={self.npu_count} pool={self.devices}",
                f"torch/triton : {self.torch or '-'} / {self.triton or '-'}",
                (
                    f"plugins      : xdist={self.has_xdist} timeout={self.has_timeout_plugin} "
                    f"rerun={self.has_rerun_plugin}"
                ),
                f"env error    : {self.error or '(无)'}",
            ]
        )


def detect_env() -> StEnv:
    """探测并返回环境快照。不抛异常，缺失项留空由 fixture 决定 fail/skip。"""
    error = ""
    try:
        devices = pool_devices()
    except EnvError as err:
        devices = []
        error = str(err)
    return StEnv(
        msprof=shutil.which("msprof") or "",
        cann_version=cann_version(),
        npu_count=npu_count(),
        devices=devices,
        error=error,
        torch=_package_version("torch"),
        triton=_package_version("triton"),
        has_xdist=_has_module("xdist"),
        has_timeout_plugin=_has_module("pytest_timeout"),
        has_rerun_plugin=_has_module("pytest_rerunfailures"),
        st_root=ST_ROOT,
        repo=repo_root(),
    )


def require_msprof(env: StEnv) -> str:
    """采集用例前置：msprof 必须在 PATH 中。"""
    if not env.msprof:
        raise EnvError("未找到 msprof：请先 source <CANN>/set_env.sh，并确认 tools/profiler/bin 在 PATH 中")
    return env.msprof
