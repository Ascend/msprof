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
"""L0：DB-only 导出只产 DB，随后的全量导出恢复采集时的全部交付件。

采集：msprof CLI 包裹 ``python3 src/train.py --model resnet50``；
校验：
1. 删掉解析库与导出结果后，``msprof --export=on --type=db`` 必须产出 ``msprof_*.db``，但不得产出
   CSV / timeline 交付件；``mindstudio_profiler_output`` 目录本身允许存在，因为它承载导出完成标记
   ``finish.txt``，不算交付件；
2. ``msprof --export=on`` 必须恢复采集时产出的全部交付件类型（文件名里的时间戳忽略，因此按类型比对）。
"""

import glob
import os
import re
import shutil
from collections import Counter

import pytest
from st_framework.artifacts import prof_dirs
from st_framework.flows import collect_msprof, python_script
from st_framework.options import EXPORT_DB_TEXT_OPTS
from st_framework.verify import assert_verify

CASE_ID = "export_db_text"
OUTPUT_DIR_NAME = "mindstudio_profiler_output"
# 交付件文件名带时间戳，两次导出之间会变化，因此只比较交付件类型。
TIMESTAMP_PATTERN = re.compile(r"\d{6,}")
# 导出完成标记与写盘中间态不是交付件：每次导出都会创建 output 目录并写 finish.txt。
NON_DELIVERABLE_NAMES = {"finish.txt"}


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


def _strip_parsed_and_outputs(prof_dir: str) -> None:
    """删除解析库与导出结果，迫使后续导出从原始数据重建。"""
    shutil.rmtree(_output_root(prof_dir), ignore_errors=True)
    shutil.rmtree(os.path.join(prof_dir, "mindstudio_profiler_log"), ignore_errors=True)
    shutil.rmtree(os.path.join(prof_dir, "host", "sqlite"), ignore_errors=True)
    for device_sqlite in glob.glob(os.path.join(prof_dir, "device_*", "sqlite")):
        shutil.rmtree(device_sqlite, ignore_errors=True)
    for db_file in glob.glob(os.path.join(prof_dir, "msprof_*.db")):
        os.remove(db_file)


def _run_export(collector, lease, prof_dir: str, opts: str, plog_name: str):
    res = collector.run_msprof(opts, [], prof_dir, lease, plog_name=plog_name)
    if res.exit_code != 0:
        pytest.fail(
            f"{CASE_ID} 导出失败（{opts}，exit={res.exit_code}）\nplog: {res.plog}\n"
            f"--- plog 尾部 ---\n{res.tail()}",
            pytrace=False,
        )
    return res


def _assert_restored(prof_dir: str, expected_outputs: list) -> None:
    expected_types = Counter(_deliverable_type(name) for name in expected_outputs)
    actual_types = Counter(_deliverable_type(name) for name in _list_outputs(prof_dir))
    missing = sorted((expected_types - actual_types).elements())
    unexpected = sorted((actual_types - expected_types).elements())
    assert not missing and not unexpected, (
        f"{OUTPUT_DIR_NAME} 与采集结果不一致，missing={missing}, unexpected={unexpected}"
    )


@pytest.mark.l0
@pytest.mark.msprof_cli
@pytest.mark.cards(1)
@pytest.mark.needs_cann
def test_msprof_export_db_text(collector, npu_lease, tmp_path):
    out_dir = os.path.join(tmp_path, CASE_ID)
    app_cmd = python_script(collector, "train.py", "--model", "resnet50")
    _res, container = collect_msprof(collector, npu_lease, CASE_ID, EXPORT_DB_TEXT_OPTS, app_cmd, out_dir)

    candidates = prof_dirs(container)
    if not candidates:
        pytest.fail(f"{CASE_ID} 采集结束但未找到 PROF_* 目录：{container}", pytrace=False)
    prof_dir = candidates[0]

    expected_outputs = _list_outputs(prof_dir)
    if not expected_outputs:
        pytest.fail(f"{CASE_ID} 采集未在 {OUTPUT_DIR_NAME} 下产出交付件：{prof_dir}", pytrace=False)

    _strip_parsed_and_outputs(prof_dir)

    # 仅 DB 导出：必须产出 DB；output 目录允许存在（承载 finish.txt），但不得有交付件文件。
    _run_export(collector, npu_lease, prof_dir, "--export=on --type=db", "export_db_plog.txt")
    db_only_outputs = _list_outputs(prof_dir) if os.path.isdir(_output_root(prof_dir)) else []
    if db_only_outputs:
        pytest.fail(
            f"{CASE_ID} 仅 DB 导出不应产出交付件，实际产出 {sorted(db_only_outputs)}", pytrace=False)
    db_files = glob.glob(os.path.join(prof_dir, "msprof_*.db"))
    if not db_files:
        pytest.fail(f"{CASE_ID} 仅 DB 导出未在 {prof_dir} 下产出 msprof_*.db", pytrace=False)

    # 全量导出：必须把采集时的交付件全部恢复。
    _run_export(collector, npu_lease, prof_dir, "--export=on", "export_all_plog.txt")
    assert_verify(
        lambda _prof: _assert_restored(prof_dir, expected_outputs),
        prof_dir,
        CASE_ID,
        OUTPUT_DIR_NAME,
        hint="确认删掉解析库后全量导出仍会重建全部交付件，且导出模式与采集开关一致。",
    )
