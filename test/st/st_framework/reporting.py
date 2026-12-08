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
"""运行报告：覆盖矩阵汇总与 JUnit 属性。

每个用例校验完成后把「实际产出但未断言」的交付件族交给 CoverageRecorder，
会话结束统一写 ``result/coverage_matrix.json``，用于量化「产出了但没人校验」。
"""

import os

from st_framework.artifacts import dump_json


class CoverageRecorder:
    def __init__(self):
        self._rows = []

    def record(self, case_id: str, uncovered: list):
        if uncovered:
            self._rows.append({"case": case_id, "produced_unasserted": list(uncovered)})

    @property
    def rows(self) -> list:
        return list(self._rows)

    def dump(self, result_dir: str) -> str:
        os.makedirs(result_dir, exist_ok=True)
        return dump_json(
            {"cases_with_unasserted_artifacts": self._rows, "count": len(self._rows)},
            result_dir,
            "coverage_matrix.json",
        )
