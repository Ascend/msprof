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
"""结构化校验结果模型。

设计：
- 每条校验产出 ``CheckResult``（交付件 → 校验项 → 差异 → 建议），失败信息可直接定位；
- ``CheckReport`` 聚合一个用例的全部结果，**只做全量聚合**（不提供 fast-fail 开关），
  由 ``pytest.fail`` 一次性抛出，避免「修一个冒一个」。

实际的逐项校验仍复用 ``utils/file_check.py`` 与 ``utils/db_check.py`` 的解析逻辑。
"""

from dataclasses import dataclass


@dataclass
class CheckResult:
    artifact: str = ""
    item: str = ""
    passed: bool = True
    detail: str = ""
    diff_summary: str = ""
    hint: str = ""

    def render(self) -> str:
        """渲染为带上下文的多行失败信息。"""
        lines = [f"[校验失败] 交付件: {self.artifact or '<未知>'}"]
        if self.item:
            lines.append(f"  校验项: {self.item}")
        if self.detail:
            lines.append(f"  说明: {self.detail}")
        if self.diff_summary:
            lines.append(f"  差异: {self.diff_summary}")
        if self.hint:
            lines.append(f"  建议: {self.hint}")
        return "\n".join(lines)


class CheckReport:
    """一次用例校验的聚合结果。"""

    def __init__(self, case_name: str, prof_root: str = ""):
        self.case_name = case_name
        self.prof_root = prof_root
        self.results = []
        self._failed = []

    def add(self, result: CheckResult):
        self.results.append(result)
        if not result.passed:
            self._failed.append(result)

    def merge(self, other: "CheckReport"):
        self.results.extend(other.results)
        self._failed.extend(other._failed)

    @property
    def failed(self) -> list:
        return self._failed

    @property
    def ok(self) -> bool:
        return not self._failed

    def render_failures(self) -> str:
        if not self._failed:
            return ""
        blocks = [f"[用例: {self.case_name}] 校验失败 {len(self._failed)} 项:"]
        for result in self._failed:
            blocks.append(result.render())
        return "\n".join(blocks)

    def to_dict(self) -> dict:
        return {
            "case": self.case_name,
            "prof_root": self.prof_root,
            "total": len(self.results),
            "passed": sum(1 for result in self.results if result.passed),
            "failed": [
                {
                    "artifact": result.artifact,
                    "item": result.item,
                    "detail": result.detail,
                    "diff_summary": result.diff_summary,
                    "hint": result.hint,
                }
                for result in self._failed
            ],
        }


def ok(artifact: str, item: str, detail: str = "") -> CheckResult:
    return CheckResult(artifact=artifact, item=item, passed=True, detail=detail)


def fail(artifact: str, item: str, detail: str = "", diff_summary: str = "", hint: str = "") -> CheckResult:
    return CheckResult(
        artifact=artifact,
        item=item,
        passed=False,
        detail=detail,
        diff_summary=diff_summary,
        hint=hint,
    )
