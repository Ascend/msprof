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
"""交付件覆盖矩阵：量化校验「充分性」。

思想：用例声明「本场景开启的开关 -> 应产出的交付件集合」；跑完校验后统计
    声明交付件 ∩ 实际产出 ∩ 已断言。
- 已断言 > 0：充分。
- 实际产出但未断言：告警（有交付件无人校验）。
- 声明但未产出：可能开关没开/未支持，交由采集侧判断（不重复归为告警）。

``prof_root`` 是包含 ``PROF_*`` 的父目录（与 checker 的 ``prof_path`` 一致），
扫描时需要补上 ``PROF_*`` 层级，否则 pattern 永远匹配不到真实文件。
"""

import glob
import os


class CoverageMatrix:
    def __init__(self, case_name: str, prof_root: str, declared: dict):
        """declared: {交付件族: glob pattern 列表}，pattern 相对 ``PROF_*/``。"""
        self.case_name = case_name
        self.prof_root = prof_root
        self.declared = declared or {}
        self.actual_hits = {}
        self.asserted = {}

    def record_asserted(self, artifact_family: str):
        """标记某交付件族已被断言。"""
        self.asserted[artifact_family] = True

    def scan(self):
        """扫描实际产出的交付件（``prof_root/PROF_*/<pattern>``）。"""
        for family, patterns in self.declared.items():
            hits = []
            for pattern in patterns:
                full = os.path.join(self.prof_root, "PROF_*", pattern.lstrip("/"))
                hits += glob.glob(full)
            self.actual_hits[family] = sorted(set(hits))

    def report(self, verbose: bool = True):
        """返回 (是否充分, 产出但未断言的交付件族列表)。"""
        self.scan()
        produced_unasserted = []
        declared_unproduced = []
        for family in self.declared:
            produced = bool(self.actual_hits.get(family))
            asserted = self.asserted.get(family, False)
            if produced and not asserted:
                produced_unasserted.append(family)
            if not produced:
                declared_unproduced.append(family)
        if verbose:
            print(f"[覆盖矩阵] 用例: {self.case_name}")
            print(f"  已声明族: {list(self.declared.keys())}")
            print(f"  实际产出未断言: {produced_unasserted if produced_unasserted else '(无)'}")
            print(f"  声明但未产出: {declared_unproduced if declared_unproduced else '(无)'}")
        return not produced_unasserted, produced_unasserted
