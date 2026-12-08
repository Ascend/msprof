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
"""ST pytest 顶层 conftest。

职责：
1. 会话环境自检（msprof/CANN/NPU/torch/triton 与插件可用性）与报告头；
2. marker 规则校验（层级/场景/资源）与派生 marker（single_card/multi_card/exclusive）；
3. 用例排序：cpu_only → 单卡 → 多卡 → 独占，避免全卡用例提前占满卡池；
4. fixture：环境快照、卡池、卡租约、采集器、覆盖矩阵记录。
"""

import os
import shutil

import pytest
from st_framework import env as st_env
from st_framework import markers
from st_framework.collector import Collector
from st_framework.device_pool import Lease, LeaseError, LeaseTimeout, NpuPool, pinned_devices, requested_cards
from st_framework.reporting import CoverageRecorder

RESULT_DIR = os.environ.get("MSPROF_ST_RESULT_DIR") or os.path.join(st_env.ST_ROOT, "result")


def pytest_sessionstart(session):
    env = st_env.detect_env()
    session.config._st_env = env
    if env.error:
        raise pytest.UsageError(env.error)


def pytest_report_header(config):
    env = getattr(config, "_st_env", None)
    if env is None:
        return []
    snapshot = NpuPool(devices=env.devices).snapshot()
    return [
        env.header(),
        f"pool snapshot : free={snapshot['free']} leases={sorted(snapshot['leases'])}",
    ]


@pytest.fixture(scope="session")
def st_env_obj(request):
    env = getattr(request.config, "_st_env", None)
    return env if env is not None else st_env.detect_env()


@pytest.fixture(scope="session")
def coverage():
    recorder = CoverageRecorder()
    yield recorder
    recorder.dump(RESULT_DIR)


@pytest.fixture(scope="session")
def npu_pool(st_env_obj):
    pool = NpuPool(devices=st_env_obj.devices)
    yield pool
    pool.release_owned_by_current_pid()


@pytest.fixture
def npu_lease(request, st_env_obj, npu_pool):
    """按用例 cards(...) 标记申请卡；结束释放。无 cards 标记的用例（CPU 校验）返回 None。"""
    want = requested_cards(request.node)
    if want is None:
        yield None
        return
    if not st_env_obj.has_npu:
        pytest.skip(f"环境无可用 NPU 卡（npu_count={st_env_obj.npu_count}, pool={st_env_obj.devices}）")
    if want != "all" and int(want) > len(st_env_obj.devices):
        pytest.skip(
            f"需要 {want} 张池内卡，但池内只有 {len(st_env_obj.devices)} 张"
            f"（MSPROF_ST_DEVICES={st_env_obj.devices}）；可调整 --devices 或该用例的 cards(n)"
        )
    if os.environ.get("MSPROF_ST_POOL") == "off":
        lease = Lease(ids=[st_env_obj.devices[0]], lease_id="pool-off")
        request.node.user_properties.append(("leased_devices", lease.visible))
        yield lease
        return
    try:
        lease = npu_pool.acquire(want, nodeid=request.node.nodeid, pin=pinned_devices(request.node))
    except LeaseTimeout as err:
        pytest.fail(str(err), pytrace=False)
    except LeaseError as err:
        pytest.fail(f"卡池配置错误：{err}", pytrace=False)
    request.node.user_properties.append(("cards", str(want)))
    request.node.user_properties.append(("leased_devices", lease.visible))
    try:
        yield lease
    finally:
        npu_pool.release(lease)


@pytest.fixture(scope="session")
def collector(st_env_obj):
    return Collector(st_env_obj, st_env_obj.st_root)


def _network_available(config) -> bool:
    """needs_network 的连通性探测（按会话缓存）；MSPROF_ST_REQUIRE_NETWORK=1 时跳过探测。"""
    cached = getattr(config, "_st_network", None)
    if cached is not None:
        return cached
    if os.environ.get("MSPROF_ST_REQUIRE_NETWORK") == "1":
        config._st_network = True
        return True
    import urllib.request

    try:
        with urllib.request.urlopen("https://gitcode.com", timeout=5):
            available = True
    except Exception:  # noqa: BLE001 - 网络探测失败一律视为不可达
        available = False
    config._st_network = available
    return available


def _module_available(name: str) -> bool:
    import importlib.util

    try:
        return importlib.util.find_spec(name) is not None
    except (ImportError, ValueError):
        return False


def _torchair_available() -> bool:
    """torchair 是 torch_npu.dynamo 下的包，未 import torch_npu 时顶层 find_spec 为 None。"""
    if _module_available("torchair"):
        return True
    import importlib.util

    try:
        spec = importlib.util.find_spec("torch_npu")
    except (ImportError, ValueError):
        return False
    for base in getattr(spec, "submodule_search_locations", None) or []:
        if os.path.isdir(os.path.join(base, "dynamo", "torchair")):
            return True
    return False


def pytest_runtest_setup(item):
    """按环境依赖 marker 在用例执行前 skip，而不是让用例各自报错。"""
    if item.get_closest_marker("unit"):
        return
    env = getattr(item.config, "_st_env", None)
    if env is None:
        return
    if item.get_closest_marker("needs_cann") and (not env.msprof or not env.cann_version):
        pytest.skip("环境缺少 CANN/msprof（请 source set_env.sh），跳过依赖 CANN 的用例")
    if item.get_closest_marker("needs_hccl") and len(env.devices) < 2:
        pytest.skip(f"需要 >=2 张池内 NPU 卡运行 HCCL 场景（pool={env.devices}），跳过")
    if item.get_closest_marker("needs_network") and not _network_available(item.config):
        pytest.skip(
            "需要访问上游仓库（gitcode.com 不可达，当前网络受限）；"
            "如需强制运行并让拉取失败判失败，设置 MSPROF_ST_REQUIRE_NETWORK=1"
        )
    if item.get_closest_marker("needs_triton") and not env.triton:
        pytest.skip("环境缺少 triton/triton_ascend，跳过 Triton 场景")
    if item.get_closest_marker("needs_torchair") and not _torchair_available():
        pytest.skip("环境缺少 torchair，跳过 TorchAir 场景")
    if item.get_closest_marker("needs_ascendc") and (
        not shutil.which("cmake") or not os.environ.get("ASCEND_HOME_PATH")
    ):
        pytest.skip("环境缺少 AscendC 构建条件（cmake 或 ASCEND_HOME_PATH），跳过 AscendC 场景")


def pytest_collection_modifyitems(session, config, items):
    """校验 marker 规则、追加派生 marker，并按「CPU → 单卡 → 多卡 → 独占」排序。"""
    try:
        rows = markers.check_and_derive(items)
    except markers.MarkerRuleError as err:
        raise pytest.UsageError(str(err)) from err
    for _kind, _index, item, derived in rows:
        for name in derived:
            item.add_marker(getattr(pytest.mark, name))
    items[:] = [item for _kind, _index, item, _derived in sorted(rows, key=lambda row: (row[0], row[1]))]
