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
"""marker 规则校验与派生。

把「层级/场景/资源」三件套的规则收在一处，conftest 只负责把结果应用到 pytest item，
框架自测（tests/）可以直接对纯逻辑做单测，不必启动完整 pytest 会话。
"""

from st_framework.device_pool import requested_cards

LEVELS = {"l0", "l1"}
SCENARIOS = {
    "msprof_cli",
    "hccl",
    "aclgraph",
    "triton",
    "torchair",
    "mc2",
    "ascendc",
    "torchnpu_profiler",
    "upstream_enum",
}

# 执行顺序：CPU 校验优先，其次单卡、多卡、全卡独占
KIND_CPU = 0
KIND_SINGLE = 1
KIND_MULTI = 2
KIND_EXCLUSIVE = 3


class MarkerRuleError(ValueError):
    def __init__(self, errors):
        self.errors = list(errors)
        super().__init__("ST marker 规则校验失败:\n  " + "\n  ".join(self.errors))


def _marker_names(item) -> set:
    return {marker.name for marker in item.iter_markers()}


def classify(item):
    """返回 (kind, derived_marker_names, errors)。

    规则：
    - 非 unit 用例：恰好一个 l0/l1；至少一个场景 marker；
    - 采集用例声明 cards(n)，CPU 校验用例声明 cpu_only，二者互斥且必须二选一；
    - cards(1) → single_card；cards(n>1) → multi_card；cards('all') → multi_card + exclusive。
    """
    if "unit" in _marker_names(item):
        return KIND_CPU, [], []
    errors = []
    names = _marker_names(item)
    levels = sorted(names & LEVELS)
    if len(levels) != 1:
        errors.append(f"{item.nodeid}: 必须且只能有一个层级 marker（l0/l1），实际={levels or '无'}")
    if not names & SCENARIOS:
        errors.append(f"{item.nodeid}: 至少需要一个场景 marker（{'/'.join(sorted(SCENARIOS))}）")
    has_cards = "cards" in names
    cpu_only = "cpu_only" in names
    if has_cards and cpu_only:
        errors.append(f"{item.nodeid}: cards(...) 与 cpu_only 不能同时声明")
    if not has_cards and not cpu_only:
        errors.append(f"{item.nodeid}: 采集用例必须声明 cards(n)，CPU 校验用例必须声明 cpu_only")
    if cpu_only:
        return KIND_CPU, [], errors
    if not has_cards:
        return KIND_CPU, [], errors
    want = requested_cards(item)
    if want is None:
        errors.append(f"{item.nodeid}: cards(...) 缺少参数，应写 cards(1)/cards(2)/cards('all')")
        return KIND_CPU, [], errors
    if want == "all":
        return KIND_EXCLUSIVE, ["multi_card", "exclusive"], errors
    if int(want) == 1:
        return KIND_SINGLE, ["single_card"], errors
    return KIND_MULTI, ["multi_card"], errors


def check_and_derive(items):
    """校验全部 item 并返回 [(kind, index, item, derived), ...]；有错误时抛 MarkerRuleError。"""
    rows = []
    errors = []
    for index, item in enumerate(items):
        kind, derived, item_errors = classify(item)
        errors.extend(item_errors)
        rows.append((kind, index, item, derived))
    if errors:
        raise MarkerRuleError(errors)
    return rows
