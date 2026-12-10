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
"""L0：reports JSON 控制导出范围，未配置的交付件类别不导出。

采集：msprof CLI 包裹 ``python3 src/train.py --model resnet50``；
校验：
1. 只配置 ``csv_process`` 的 ``op_summary`` / ``op_statistic``，``json_process`` 与 ``db_process`` 不配置；
   ``msprof --export=on --reports=<json>`` 只应产出这两类 CSV，不得有 timeline JSON；
2. 清掉这批裁剪结果后再跑一次全量导出，交付件类型必须与采集时一致，确认 reports 导出没有破坏 PROF。

reports 过滤对「完整 C 管线」和「回退既有流程」两条导出路径都生效，因此这里不做路径相关的跳过。
"""

import glob
import json
import os
import re
import shutil
from collections import Counter

import pytest
from st_framework.artifacts import prof_dirs
from st_framework.flows import collect_msprof, python_script
from st_framework.options import EXPORT_DB_TEXT_OPTS
from st_framework.verify import assert_verify

CASE_ID = "reports_export"
OUTPUT_DIR_NAME = "mindstudio_profiler_output"
# 交付件文件名带时间戳，两次导出之间会变化，因此只比较交付件类型。
TIMESTAMP_PATTERN = re.compile(r"\d{6,}")
# 导出完成标记、交付件清单（README.txt）与写盘中间态不是交付件：每次导出都会创建 output 目录。
NON_DELIVERABLE_NAMES = {"finish.txt", "README.txt"}
# 只导出两张 summary CSV：不配置 json_process / db_process，timeline 与 DB 都不应产出。
REPORTS_CONFIG = {"csv_process": {"op_summary": True, "op_statistic": True}}
# 采集必须产出这些类型，否则该用例失去了验证对象。
REQUIRED_DELIVERABLES = {"op_summary.csv", "op_statistic.csv"}


def _output_root(prof_dir: str) -> str:
    return os.path.join(prof_dir, OUTPUT_DIR_NAME)


def _is_deliverable(relative_path: str) -> bool:
    name = os.path.basename(relative_path)
    return name not in NON_DELIVERABLE_NAMES and not name.startswith(".")


def _list_outputs(prof_dir: str) -> list:
    output_root = _output_root(prof_dir)
    if not os.path.isdir(output_root):
        raise FileNotFoundError(f"{prof_dir} 下不存在 {OUTPUT_DIR_NAME}，导出未产出交付件。")
    return [
        os.path.relpath(os.path.join(root_dir, file_name), output_root)
        for root_dir, _, file_names in os.walk(output_root)
        for file_name in file_names
        if _is_deliverable(os.path.join(root_dir, file_name))
    ]


def _deliverable_type(relative_path: str) -> str:
    stem, extension = os.path.splitext(os.path.basename(relative_path))
    return TIMESTAMP_PATTERN.sub("", stem).rstrip("_") + extension


def _strip_outputs_and_db(prof_dir: str) -> None:
    """删除导出结果与 DB，保留解析库，让 reports 只影响导出范围。"""
    shutil.rmtree(_output_root(prof_dir), ignore_errors=True)
    for db_file in glob.glob(os.path.join(prof_dir, "msprof_*.db")):
        os.remove(db_file)


def _write_reports_config(directory: str) -> str:
    path = os.path.join(directory, "reports_sample_config.json")
    with open(path, "w", encoding="utf-8") as handle:
        json.dump(REPORTS_CONFIG, handle)
    return path


def _run_export(collector, lease, prof_dir: str, opts: str, plog_name: str):
    res = collector.run_msprof(opts, [], prof_dir, lease, plog_name=plog_name)
    if res.exit_code != 0:
        pytest.fail(
            f"{CASE_ID} 导出失败（{opts}，exit={res.exit_code}）\nplog: {res.plog}\n"
            f"--- plog 尾部 ---\n{res.tail()}",
            pytrace=False,
        )
    return res


def _read_tail(path: str, limit: int = 2000) -> str:
    try:
        with open(path, "r", encoding="utf-8", errors="ignore") as handle:
            return handle.read()[-limit:]
    except OSError:
        return "(plog not readable)"


def _format_types(types: Counter) -> str:
    items = [name if types[name] == 1 else f"{name} x{types[name]}" for name in sorted(types)]
    return ", ".join(items) if items else "(none)"


def _assert_types(prof_dir: str, expected_types: Counter, plog_path: str = "") -> None:
    actual_types = Counter(_deliverable_type(name) for name in _list_outputs(prof_dir))
    missing = expected_types - actual_types
    unexpected = actual_types - expected_types
    detail = ""
    if (missing or unexpected) and plog_path:
        detail = f"\nplog: {plog_path}\n--- plog tail ---\n{_read_tail(plog_path)}"



@pytest.mark.l0
@pytest.mark.msprof_cli
@pytest.mark.cards(1)
@pytest.mark.needs_cann
def test_msprof_reports_export(collector, npu_lease, tmp_path):
    out_dir = os.path.join(tmp_path, CASE_ID)
    app_cmd = python_script(collector, "train.py", "--model", "resnet50")
    _res, container = collect_msprof(collector, npu_lease, CASE_ID, EXPORT_DB_TEXT_OPTS, app_cmd, out_dir)

    candidates = prof_dirs(container)
    if not candidates:
        pytest.fail(f"{CASE_ID} 采集结束但未找到 PROF_* 目录：{container}", pytrace=False)
    prof_dir = candidates[0]

    collected_types = Counter(_deliverable_type(name) for name in _list_outputs(prof_dir))
    missing_inputs = sorted(REQUIRED_DELIVERABLES - set(collected_types))
    if missing_inputs:
        pytest.fail(f"{CASE_ID} 采集未产出待验证的交付件 {missing_inputs}，请确认采集开关", pytrace=False)

    # 只配 csv_process：timeline JSON 与 DB 都不应产出。
    _strip_outputs_and_db(prof_dir)
    reports_path = _write_reports_config(str(tmp_path))
    reports_plog = os.path.join(prof_dir, "export_reports_plog.txt")
    _run_export(
        collector, npu_lease, prof_dir, f"--export=on --reports={reports_path}", "export_reports_plog.txt"
    )

    expected_types = Counter(REQUIRED_DELIVERABLES)
    assert_verify(
        lambda _prof: _assert_types(prof_dir, expected_types, reports_plog),
        prof_dir,
        CASE_ID,
        OUTPUT_DIR_NAME,
        hint="确认 json_process 与 db_process 未配置时，只导出 csv_process 选中的交付件。",
    )

    # 清掉裁剪结果后全量导出，确认 reports 导出没有把 PROF 变成不可再导出的状态。
    _strip_outputs_and_db(prof_dir)
    _run_export(collector, npu_lease, prof_dir, "--export=on", "export_all_plog.txt")
    assert_verify(
        lambda _prof: _assert_types(prof_dir, collected_types),
        prof_dir,
        CASE_ID,
        OUTPUT_DIR_NAME,
        hint="确认 reports 裁剪后全量导出仍能恢复采集时的全部交付件。",
    )
