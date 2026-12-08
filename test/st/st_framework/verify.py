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
"""校验入口：把既有 checker / verify 函数包装成 pytest 失败信息。

- ``assert_checker``：走 CheckerRunner，一次报告全部失败项，并记录覆盖矩阵；
- ``assert_verify``：包装 acl_graph / torchair / triton 这类自定义校验函数。
"""

import pytest
from checkers.runner import CheckerRunner


def assert_checker(checker, case_id: str, coverage=None):
    """执行 checker 并断言通过；失败时聚合渲染后 pytest.fail。"""
    runner = CheckerRunner(checker, case_name=case_id)
    report = runner.run()
    _ok, uncovered = runner.coverage().report(verbose=False)
    if uncovered:
        print(f"\n[覆盖矩阵] {case_id} 产出了但未断言的交付件: {uncovered}")
    if coverage is not None:
        coverage.record(case_id, uncovered)
    if not report.ok:
        pytest.fail(f"{case_id} 校验失败 {len(report.failed)} 项\n{report.render_failures()}", pytrace=False)
    return report


def assert_verify(verify_fn, prof_path: str, case_id: str, artifact_label: str = "delivery", hint: str = ""):
    """执行自定义校验函数；按根因分类给出可定位的失败信息。"""
    try:
        verify_fn(prof_path)
    except FileNotFoundError as err:
        pytest.fail(
            f"{case_id} 采集未产出所需交付件（{artifact_label}）：{err}\n"
            f"建议：核对采集开关/场景是否产出该交付件。{hint}",
            pytrace=False,
        )
    except (KeyError, AssertionError, ValueError) as err:
        pytest.fail(f"{case_id} 校验断言未通过（{artifact_label}）：{err}\n建议：{hint}", pytrace=False)
    except Exception as err:  # noqa: BLE001
        pytest.fail(
            f"{case_id} 校验执行异常（{artifact_label}）：{type(err).__name__}: {err}\n建议：{hint}",
            pytrace=False,
        )
