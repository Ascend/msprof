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
"""Checker DFX runner：把既有 checker 的「逐交付件 check 方法」包成结构化结果。

迁移原则：不改写各用例的 SPEC 与断言逻辑，只把执行粒度从「首个异常即退出」改成
「逐交付件执行 + 全量聚合」，从而一次失败报告能看到所有问题。
"""

import glob
import os

from utils.check_result import CheckReport, fail, ok
from utils.coverage_matrix import CoverageMatrix

BASE_OUTPUT = "mindstudio_profiler_output"

# 文本交付件 check 方法 -> 覆盖矩阵中的交付件族
TEXT_CHECKS = [
    ("check_time_line_data", "timeline"),
    ("check_op_summary_data", "op_summary"),
    ("check_op_statistic_data", "op_statistic"),
    ("check_ai_core_utilization_data", "ai_core_utilization"),
    ("check_ai_vector_core_utilization_data", "ai_vector_core_utilization"),
    ("check_api_statistic_data", "api_statistic"),
    ("check_hbm_data", "hbm"),
    ("check_l2_cache_data", "l2_cache"),
    ("check_llc_read_write_data", "llc_read_write"),
    ("check_npu_mem_data", "npu_mem"),
    ("check_npu_module_mem_data", "npu_module_mem"),
    ("check_soc_pmu_data", "soc_pmu"),
    ("check_task_time_data", "task_time"),
    ("check_other_data", "other"),
    ("check_msprof_log", "msprof_log"),
]

# SPEC 属性 -> 交付件族（用于覆盖矩阵声明）
SPEC_ATTRS = {
    "OP_SUMMARY_SPEC": "op_summary",
    "OP_STATISTIC_SPEC": "op_statistic",
    "AI_CORE_UTILIZATION_SPEC": "ai_core_utilization",
    "AI_VECTOR_CORE_UTILIZATION_SPEC": "ai_vector_core_utilization",
    "API_STATISTIC_SPEC": "api_statistic",
    "HBM_SPEC": "hbm",
    "L2_CACHE_SPEC": "l2_cache",
    "LLC_READ_WRITE_SPEC": "llc_read_write",
    "NPU_MEM_SPEC": "npu_mem",
    "NPU_MODULE_MEM_SPEC": "npu_module_mem",
    "SOC_PMU_SPEC": "soc_pmu",
    "TASK_TIME_SPEC": "task_time",
}


class CheckerRunner:
    def __init__(self, checker, case_name: str = ""):
        self.checker = checker
        self.case_name = case_name or type(checker).__name__
        self.prof_path = checker.prof_path
        self.disabled = set(getattr(checker, "DISABLED_CHECKS", set()) or set())
        self.optional = set(getattr(checker, "OPTIONAL_CHECKS", set()) or set())
        self.declared = self._auto_declared()

    def _auto_declared(self) -> dict:
        declared = {}
        for attr, family in SPEC_ATTRS.items():
            spec = getattr(self.checker, attr, None)
            if spec and spec.get("pattern"):
                declared[family] = [f"{BASE_OUTPUT}/{spec['pattern']}"]
        for spec in getattr(self.checker, "OTHER_CSV_SPECS", []) or []:
            declared[spec.get("display_name", spec.get("pattern", "other"))] = [
                f"{BASE_OUTPUT}/{spec['pattern']}"
            ]
        if getattr(self.checker, "TIMELINE_CHECKS", None):
            declared["timeline"] = [f"{BASE_OUTPUT}/msprof_*.json"]
        if getattr(self.checker, "EXPECT_DB_TABLES", None) or getattr(self.checker, "DB_VALUE_SPECS", None):
            declared["db"] = ["msprof_*.db"]
        return declared

    def _produced(self, family: str) -> bool:
        """该交付件族是否实际产出（用于可选交付件判定）。"""
        for pattern in self.declared.get(family, []):
            if glob.glob(os.path.join(self.prof_path, "PROF_*", pattern)):
                return True
        return False

    def _active_text_checks(self):
        for method_name, family in TEXT_CHECKS:
            if family in self.disabled:
                continue
            method = getattr(self.checker, method_name, None)
            if method is not None:
                yield method, family

    def _run_single(self, method, family) -> CheckReport:
        report = CheckReport(self.case_name, self.prof_path)
        try:
            method()
            report.add(ok(family, family, detail="校验通过"))
        except FileNotFoundError as err:
            report.add(
                fail(
                    family,
                    family,
                    detail="采集未产出该交付件",
                    diff_summary=str(err)[:300],
                    hint="核对采集开关/参数/场景；或该交付件仅在特定开关或平台下产出",
                )
            )
        except (ValueError, AssertionError, KeyError) as err:
            report.add(
                fail(
                    family,
                    family,
                    detail="校验断言未通过",
                    diff_summary=str(err)[:500],
                    hint="核对实际数据与规格基线；列/取值随 msprof 版本或芯片型号变化时按基线条目调整",
                )
            )
        except Exception as err:  # noqa: BLE001 - 校验层需兜住任意解析异常并转成结构化失败
            report.add(
                fail(
                    family,
                    family,
                    detail=f"执行异常: {type(err).__name__}",
                    diff_summary=str(err)[:500],
                )
            )
        return report

    def _run_db(self):
        try:
            self.checker.check_msprof_db_file()
            return ok("db", "db_table/db_field/db_value", detail="DB 表/字段/取值校验通过")
        except FileNotFoundError as err:
            return fail(
                "db", "db", detail="DB 文件缺失", diff_summary=str(err)[:300],
                hint="核对 db 导出开关与 msprof 版本",
            )
        except (ValueError, AssertionError, KeyError) as err:
            return fail(
                "db", "db", detail="DB 表/字段/取值校验未通过", diff_summary=str(err)[:500],
                hint="核对 checkers 字段基线与当前 msprof 版本的 DB 结构",
            )
        except Exception as err:  # noqa: BLE001
            return fail("db", "db", detail=f"执行异常: {type(err).__name__}", diff_summary=str(err)[:500])

    def run(self) -> CheckReport:
        report = CheckReport(self.case_name, self.prof_path)
        for method, family in self._active_text_checks():
            if family in self.optional and not self._produced(family):
                report.add(ok(family, family, detail="场景不涉及，交付件未产出（可选）"))
                continue
            report.merge(self._run_single(method, family))
        if self.declared.get("db"):
            report.add(self._run_db())
        return report

    def coverage(self) -> CoverageMatrix:
        matrix = CoverageMatrix(self.case_name, self.prof_path, self.declared)
        for _method, family in self._active_text_checks():
            if family in self.optional and not self._produced(family):
                continue
            if family == "other":
                for spec in getattr(self.checker, "OTHER_CSV_SPECS", []) or []:
                    matrix.record_asserted(spec.get("display_name", spec.get("pattern", "other")))
                continue
            matrix.record_asserted(family)
        if self.declared.get("db"):
            matrix.record_asserted("db")
        return matrix
