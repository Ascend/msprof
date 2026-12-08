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
"""marker 规则与派生规则单测（不占 NPU）。"""

import pytest
from st_framework import markers

pytestmark = pytest.mark.unit


class FakeMarker:
    def __init__(self, name, args=()):
        self.name = name
        self.args = tuple(args)


class FakeItem:
    def __init__(self, nodeid, marker_pairs):
        self.nodeid = nodeid
        self._markers = [FakeMarker(name, args) for name, args in marker_pairs]

    def iter_markers(self):
        return list(self._markers)

    def get_closest_marker(self, name):
        for marker in self._markers:
            if marker.name == name:
                return marker
        return None


def classify(marker_pairs, nodeid="cases/l0/test_x.py::test_x"):
    return markers.classify(FakeItem(nodeid, marker_pairs))


def test_single_card_derives_single_card():
    kind, derived, errors = classify([("l0", ()), ("msprof_cli", ()), ("cards", (1,))])
    assert not errors
    assert kind == markers.KIND_SINGLE
    assert derived == ["single_card"]


def test_two_cards_derives_multi_card():
    kind, derived, errors = classify([("l0", ()), ("hccl", ()), ("cards", (2,))])
    assert not errors
    assert kind == markers.KIND_MULTI
    assert derived == ["multi_card"]


def test_all_cards_derives_exclusive():
    kind, derived, errors = classify([("l0", ()), ("msprof_cli", ()), ("cards", ("all",))])
    assert not errors
    assert kind == markers.KIND_EXCLUSIVE
    assert derived == ["multi_card", "exclusive"]


def test_cpu_only_is_cpu_kind():
    kind, derived, errors = classify([("l1", ()), ("upstream_enum", ()), ("cpu_only", ())])
    assert not errors
    assert kind == markers.KIND_CPU
    assert derived == []


def test_missing_level_is_error():
    _kind, _derived, errors = classify([("msprof_cli", ()), ("cards", (1,))])
    assert any("层级 marker" in error for error in errors)


def test_two_levels_is_error():
    _kind, _derived, errors = classify([("l0", ()), ("l1", ()), ("msprof_cli", ()), ("cards", (1,))])
    assert any("层级 marker" in error for error in errors)


def test_missing_scenario_is_error():
    _kind, _derived, errors = classify([("l0", ()), ("cards", (1,))])
    assert any("场景 marker" in error for error in errors)


def test_cards_and_cpu_only_conflict():
    _kind, _derived, errors = classify([("l0", ()), ("msprof_cli", ()), ("cards", (1,)), ("cpu_only", ())])
    assert any("不能同时声明" in error for error in errors)


def test_missing_resource_marker_is_error():
    _kind, _derived, errors = classify([("l0", ()), ("msprof_cli", ())])
    assert any("cards(n)" in error for error in errors)


def test_unit_items_bypass_case_rules():
    kind, derived, errors = classify([("unit", ())], nodeid="tests/test_x.py::test_y")
    assert not errors
    assert kind == markers.KIND_CPU
    assert derived == []


def test_check_and_derive_raises_on_invalid_items():
    items = [FakeItem("cases/l0/test_a.py::test_a", [("l0", ()), ("msprof_cli", ())])]
    with pytest.raises(markers.MarkerRuleError):
        markers.check_and_derive(items)
