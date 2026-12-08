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
"""卡池并发/独占/陈旧回收/超时单测（不占 NPU）。"""

import json
import os
import threading
import time

import pytest
from st_framework.device_pool import LeaseError, LeaseTimeout, NpuPool

pytestmark = pytest.mark.unit


def make_pool(tmp_path, devices=(0, 1, 2)):
    return NpuPool(devices=list(devices), pool_dir=str(tmp_path), timeout=3, poll_interval=0.02)


def test_acquire_release_roundtrip(tmp_path):
    pool = make_pool(tmp_path)
    lease = pool.acquire(1, nodeid="case-a")
    assert lease.ids == [0]
    assert pool.snapshot()["free"] == [1, 2]
    pool.release(lease)
    assert pool.snapshot()["free"] == [0, 1, 2]


def test_concurrent_acquire_uses_disjoint_cards(tmp_path):
    pool = make_pool(tmp_path)
    results = []
    errors = []
    barrier = threading.Barrier(3)

    def worker(index):
        try:
            barrier.wait(timeout=5)
            lease = pool.acquire(1, nodeid=f"case-{index}")
            results.append(lease.ids)
            time.sleep(0.05)
            pool.release(lease)
        except Exception as err:  # noqa: BLE001 - 测试需要收集线程内异常
            errors.append(err)

    threads = [threading.Thread(target=worker, args=(index,)) for index in range(3)]
    for thread in threads:
        thread.start()
    for thread in threads:
        thread.join(timeout=10)

    assert not errors, errors
    assert len(results) == 3
    assert sorted(item[0] for item in results) == [0, 1, 2]


def test_exclusive_waits_until_all_released(tmp_path):
    pool = make_pool(tmp_path)
    single = pool.acquire(1, nodeid="holder")
    got_exclusive = []
    done = threading.Event()

    def take_all():
        lease = pool.acquire("all", nodeid="exclusive", timeout=5)
        got_exclusive.append(lease.ids)
        done.set()
        pool.release(lease)

    thread = threading.Thread(target=take_all)
    thread.start()
    time.sleep(0.2)
    assert not done.is_set(), "独占租约不应在仍有卡被占用时获取成功"
    pool.release(single)
    assert done.wait(timeout=5), "释放后独占租约应能拿到全部卡"
    thread.join(timeout=5)
    assert got_exclusive == [[0, 1, 2]]


def test_stale_lease_reclaimed(tmp_path):
    pool = make_pool(tmp_path)
    state = {
        "version": 1,
        "leases": {"0": {"lease_id": "dead", "pid": 99999999, "nodeid": "crashed", "ts": time.time()}},
    }
    with open(pool.state_path, "w", encoding="utf-8") as handle:
        json.dump(state, handle)
    lease = pool.acquire(1, nodeid="fresh")
    assert lease.ids == [0]
    assert "0" not in pool.snapshot()["leases"] or pool.snapshot()["leases"]["0"]["lease_id"] == lease.lease_id


def test_timeout_reports_holders(tmp_path):
    pool = make_pool(tmp_path, devices=(0,))
    held = pool.acquire(1, nodeid="holder")
    started = time.monotonic()
    with pytest.raises(LeaseTimeout) as excinfo:
        pool.acquire(1, nodeid="waiter", timeout=0.3)
    assert time.monotonic() - started < 3
    assert "holder" in str(excinfo.value)
    pool.release(held)
    assert os.path.exists(pool.state_path)

def test_pin_outside_pool_raises(tmp_path):
    pool = make_pool(tmp_path, devices=(0, 1))
    with pytest.raises(LeaseError):
        pool.acquire(1, nodeid="pin-outside", pin=[7])


def test_pin_less_than_need_raises(tmp_path):
    pool = make_pool(tmp_path, devices=(0, 1, 2))
    with pytest.raises(LeaseError):
        pool.acquire(2, nodeid="pin-short", pin=[0])
