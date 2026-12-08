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
"""NPU 卡池：跨 worker（xdist）共享的原子租约。

约束：同一张卡同一时刻只能跑一个采集（msprof / torch_npu.profiler 均如此）。

设计：
- 状态文件 pool.json + fcntl.flock 全局锁，所有 worker 对同一张卡看到同一份状态；
- 获取时「一次性占满所需卡或一张不占」，不存在先占部分再等其余，因此不会死锁；
- 陈旧租约（owner PID 已退出 / ts 超时）自动回收，worker 崩溃不会永久占卡；
- 租约决定子进程的 ASCEND_RT_VISIBLE_DEVICES，单卡用例天然落到不同卡上并行。
"""

import fcntl
import json
import os
import random
import tempfile
import time
import uuid
from contextlib import contextmanager
from dataclasses import dataclass, field

from st_framework import env as st_env

STATE_VERSION = 1


class LeaseError(RuntimeError):
    """卡池租约异常基类。"""


class LeaseTimeout(LeaseError):
    """在超时时间内没有等到足够的空闲卡。"""

    def __init__(self, message: str, snapshot: dict):
        super().__init__(message)
        self.snapshot = snapshot


@dataclass
class Lease:
    """一次卡租约。ids 为物理卡号，visible 用于 ASCEND_RT_VISIBLE_DEVICES。"""

    ids: list = field(default_factory=list)
    lease_id: str = ""
    exclusive: bool = False

    @property
    def visible(self) -> str:
        return ",".join(str(device) for device in self.ids)

    def __str__(self) -> str:
        return f"Lease(ids={self.ids}, exclusive={self.exclusive})"


def default_pool_dir() -> str:
    override = os.environ.get("MSPROF_ST_POOL_DIR")
    if override:
        return os.path.abspath(override)
    return os.path.join(tempfile.gettempdir(), f"msprof_st_pool_{os.getuid()}")


def requested_cards(node):
    """读取用例的 cards(...) 标记，返回 int 或 'all'；未声明返回 None。"""
    marker = node.get_closest_marker("cards")
    if marker is None or not marker.args:
        return None
    raw = marker.args[0]
    if isinstance(raw, str):
        raw = raw.strip()
        if raw.lower() == "all":
            return "all"
        return int(raw)
    return int(raw)


def pinned_devices(node):
    """读取可选 pin_devices('2,3') 标记。"""
    marker = node.get_closest_marker("pin_devices")
    if marker is None or not marker.args:
        return []
    raw = marker.args[0]
    if isinstance(raw, str):
        return st_env.parse_device_list(raw)
    return [int(device) for device in raw]


class NpuPool:
    """NPU 卡池（进程内实例，跨进程通过状态文件与 flock 协作）。"""

    def __init__(self, devices=None, pool_dir=None, timeout=None, poll_interval=0.3, ignore_busy=False):
        self.devices = sorted(devices if devices is not None else st_env.pool_devices())
        self.pool_dir = pool_dir or default_pool_dir()
        self.timeout = float(timeout if timeout is not None else os.environ.get("MSPROF_ST_POOL_TIMEOUT", "600"))
        self.poll_interval = float(poll_interval)
        self.ignore_busy = bool(ignore_busy or os.environ.get("MSPROF_ST_IGNORE_BUSY") == "1")
        self.stale_seconds = float(os.environ.get("MSPROF_ST_LEASE_TTL", "3600"))
        self.state_path = os.path.join(self.pool_dir, "pool.json")
        self.lock_path = os.path.join(self.pool_dir, "pool.lock")
        os.makedirs(self.pool_dir, exist_ok=True)

    # ------------------------------------------------------------------ 状态
    def _empty_state(self) -> dict:
        return {"version": STATE_VERSION, "leases": {}}

    def _load(self) -> dict:
        try:
            with open(self.state_path, "r", encoding="utf-8") as handle:
                state = json.load(handle)
        except (OSError, ValueError):
            return self._empty_state()
        if not isinstance(state, dict) or state.get("version") != STATE_VERSION:
            return self._empty_state()
        state.setdefault("leases", {})
        return state

    def _save(self, state: dict):
        tmp_path = f"{self.state_path}.{os.getpid()}.tmp"
        with open(tmp_path, "w", encoding="utf-8") as handle:
            json.dump(state, handle, ensure_ascii=False)
        os.replace(tmp_path, self.state_path)

    @contextmanager
    def _locked(self):
        with open(self.lock_path, "a+") as lock_file:
            fcntl.flock(lock_file.fileno(), fcntl.LOCK_EX)
            try:
                yield
            finally:
                fcntl.flock(lock_file.fileno(), fcntl.LOCK_UN)

    # ------------------------------------------------------------------ 回收
    @staticmethod
    def _pid_alive(pid: int) -> bool:
        try:
            os.kill(int(pid), 0)
            return True
        except ProcessLookupError:
            return False
        except PermissionError:
            return True
        except OSError:
            return False

    def _reclaim(self, state: dict) -> bool:
        """回收 owner 已退出或超时的租约；返回是否发生变更。"""
        changed = False
        now = time.time()
        for card, lease in list(state["leases"].items()):
            if not self._pid_alive(lease.get("pid", -1)) or now - float(lease.get("ts", 0)) > self.stale_seconds:
                del state["leases"][card]
                changed = True
        return changed

    # ------------------------------------------------------------------ 卡状态
    def _busy_devices(self) -> set:
        """按 npu-smi 进程表判断被他人占用的卡（仅 MSPROF_ST_IGNORE_BUSY=1 时启用）。"""
        if not self.ignore_busy:
            return set()
        out = st_env._run(["npu-smi", "info"])
        busy = set()
        for device in self.devices:
            if f"No running processes found in NPU {device}" not in out:
                busy.add(device)
        return busy

    def _select(self, state: dict, want, pin, busy: set):
        leases = state["leases"]
        free = [device for device in self.devices if str(device) not in leases and device not in busy]
        if want == "all":
            if leases or len(free) != len(self.devices):
                return None
            return list(self.devices)
        need = int(want)
        if need <= 0:
            return None
        if pin:
            pinned = list(pin)
            if len(pinned) < need:
                return None
            if any(str(device) in leases or device in busy for device in pinned):
                return None
            return pinned[:need]
        return free[:need] if len(free) >= need else None

    # ------------------------------------------------------------------ 租约
    def acquire(self, want, nodeid: str = "", pin=None, timeout=None) -> Lease:
        """申请 want 张卡（int 或 'all'）；超时抛 LeaseTimeout。"""
        if pin:
            outside = [device for device in pin if device not in self.devices]
            if outside:
                raise LeaseError(f"pin_devices {outside} 不在卡池 {self.devices} 内")
            if want != "all" and len(pin) < int(want):
                raise LeaseError(f"pin_devices 只有 {len(pin)} 张，少于 cards({want}) 的需求")
        timeout = self.timeout if timeout is None else float(timeout)
        deadline = time.monotonic() + timeout
        while True:
            busy = self._busy_devices()
            with self._locked():
                state = self._load()
                if self._reclaim(state):
                    self._save(state)
                chosen = self._select(state, want, pin, busy)
                if chosen is not None:
                    lease = Lease(ids=list(chosen), lease_id=uuid.uuid4().hex, exclusive=(want == "all"))
                    now = time.time()
                    for device in chosen:
                        state["leases"][str(device)] = {
                            "lease_id": lease.lease_id,
                            "pid": os.getpid(),
                            "nodeid": nodeid,
                            "ts": now,
                            "exclusive": lease.exclusive,
                        }
                    self._save(state)
                    return lease
            if time.monotonic() >= deadline:
                snapshot = self.snapshot()
                holders = ", ".join(
                    f"card={card} pid={lease.get('pid')} nodeid={lease.get('nodeid')}"
                    for card, lease in sorted(snapshot["leases"].items())
                ) or "(无)"
                raise LeaseTimeout(
                    f"等待 {timeout:.0f}s 仍未获得 {want} 张空闲 NPU 卡（pool={self.devices}）；"
                    f"当前持有: {holders}。可调大 MSPROF_ST_POOL_TIMEOUT、缩小 MSPROF_ST_DEVICES 范围，"
                    f"或清理陈旧状态目录 {self.pool_dir}",
                    snapshot,
                )
            time.sleep(self.poll_interval * (0.7 + 0.6 * random.random()))

    def release(self, lease: Lease):
        if lease is None or not lease.lease_id:
            return
        with self._locked():
            state = self._load()
            removed = False
            for card, item in list(state["leases"].items()):
                if item.get("lease_id") == lease.lease_id:
                    del state["leases"][card]
                    removed = True
            if removed:
                self._save(state)

    def release_owned_by_current_pid(self):
        """会话结束兜底：清掉本进程残留租约。"""
        with self._locked():
            state = self._load()
            removed = False
            for card, item in list(state["leases"].items()):
                if item.get("pid") == os.getpid():
                    del state["leases"][card]
                    removed = True
            if removed:
                self._save(state)

    def snapshot(self) -> dict:
        with self._locked():
            state = self._load()
            leases = state.get("leases", {})
        used = {int(card) for card in leases}
        return {
            "pool": list(self.devices),
            "leases": leases,
            "free": [device for device in self.devices if device not in used],
        }
