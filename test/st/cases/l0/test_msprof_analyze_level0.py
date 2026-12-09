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
"""L0：level0 性能数据的通信分析导出（``msprof --analyze=on``，双卡）。

采集：msprof CLI（``--task-time=l0``）包裹 ``python3 src/train.py --model communication``（双卡 allReduce）；
校验：
1. 采集产物 ``sample.json`` 确认为 level0；
2. 默认 ``msprof --analyze=on``（text 模式，默认双规则）：
   - ``communication_matrix`` 在 level0 下告警跳过，不得产出 ``communication_matrix.json`` 或 ``CommAnalyzerMatrix``；
   - ``analyze/communication.json`` 产出 ``allReduce`` 算子及 ``Total HCCL Operators``，算子级
     ``Start Timestamp(us)`` / ``Elapse Time(ms)`` 大于 0 且汇总耗时等于各算子之和，6 个未采集的细分耗时与
     ratio 字段均为 ``-1``，``Communication Bandwidth Info`` 为空字典；
   - ``analyze/communication_analyzer.db`` 中 ``CommAnalyzerTime`` 行数/字段/取值与 JSON 一致且 4 个细分耗时均为
     ``-1``（无 NULL / 0 填充），``CommAnalyzerBandwidth`` 为 0 行；
3. 清理 ``analyze/`` 后执行 ``msprof --analyze=on --type=db``：仅产出 ``communication_analyzer.db``，不得产出
   ``communication.json`` / ``communication_matrix.json``，且 DB 契约与上述一致。
"""

import glob
import json
import math
import os
import shutil
import sqlite3
from contextlib import closing

import pytest
from st_framework import collector as st_collector
from st_framework.artifacts import prof_dirs
from st_framework.flows import collect_msprof, python_script
from st_framework.options import LEVEL0_COMM_ANALYZE_OPTS
from st_framework.verify import assert_verify

CASE_ID = "analyze_level0"
ANALYZE_DIR_NAME = "analyze"
COMM_JSON_NAME = "communication.json"
COMM_MATRIX_JSON_NAME = "communication_matrix.json"
COMM_DB_NAME = "communication_analyzer.db"
TABLE_COMM_TIME = "CommAnalyzerTime"
TABLE_COMM_BANDWIDTH = "CommAnalyzerBandwidth"
TABLE_COMM_MATRIX = "CommAnalyzerMatrix"
TOTAL_OP_KEY = "Total HCCL Operators"
TIME_INFO_KEY = "Communication Time Info"
BANDWIDTH_INFO_KEY = "Communication Bandwidth Info"
START_TIME_KEY = "Start Timestamp(us)"
ELAPSE_TIME_KEY = "Elapse Time(ms)"
LEVEL0_INVALID_VALUE = -1
LEVEL0_INVALID_JSON_FIELDS = (
    "Transit Time(ms)",
    "Wait Time(ms)",
    "Synchronization Time(ms)",
    "Idle Time(ms)",
    "Wait Time Ratio",
    "Synchronization Time Ratio",
)
EXPECTED_TIME_COLUMNS = [
    "hccl_op_name",
    "group_name",
    "start_timestamp",
    "elapse_time",
    "transit_time",
    "wait_time",
    "synchronization_time",
    "idle_time",
]
LEVEL0_INVALID_DB_COLUMNS = (
    "transit_time",
    "wait_time",
    "synchronization_time",
    "idle_time",
)
MATRIX_SKIP_WARNING = 'Analyze rule "communication_matrix" will do nothing in prof level 0.'


def _is_numeric(value) -> bool:
    return isinstance(value, (int, float)) and not isinstance(value, bool)


def _is_invalid_value(value) -> bool:
    return _is_numeric(value) and value == LEVEL0_INVALID_VALUE


def _pick_device_prof_dir(container: str) -> str:
    candidates = prof_dirs(container)
    if not candidates:
        pytest.fail(f"{CASE_ID} 采集结束但未找到 PROF_* 目录：{container}", pytrace=False)
    device_candidates = [path for path in candidates if glob.glob(os.path.join(path, "device_*"))]
    if not device_candidates:
        pytest.fail(f"{CASE_ID} 采集结果中未找到包含 device_* 的 PROF_* 目录：{candidates}", pytrace=False)
    return device_candidates[0]


def _assert_sample_is_level0(prof_dir: str) -> None:
    sample_files = sorted(glob.glob(os.path.join(prof_dir, "*", "sample.json")))
    if not sample_files:
        raise FileNotFoundError(f"{prof_dir} 下未找到 sample.json")
    with open(sample_files[0], "r", encoding="utf-8") as handle:
        sample = json.load(handle)
    prof_level = sample.get("profLevel", "")
    prof_level_hisi = sample.get("prof_level", "")
    assert prof_level == "l0" or prof_level_hisi == "level0", (
        f"预期 level0 采集配置（profLevel='l0' 或 prof_level='level0'），"
        f"实际 profLevel={prof_level!r}, prof_level={prof_level_hisi!r}（{sample_files[0]}）"
    )


def _run_analyze(collector, lease, prof_dir: str, opts: str, plog_name: str):
    res = collector.run_msprof(opts, [], prof_dir, lease, plog_name=plog_name)
    if res.exit_code != 0:
        pytest.fail(
            f"{CASE_ID} 分析失败（{opts}，exit={res.exit_code}）\nplog: {res.plog}\n--- plog 尾部 ---\n{res.tail()}",
            pytrace=False,
        )
    plog_errors = st_collector.plog_profiling_errors(res.plog)
    if plog_errors:
        detail = "\n".join(plog_errors[:20])
        pytest.fail(
            f"{CASE_ID} 分析 plog 出现 PROFILING ERROR（{opts}，{len(plog_errors)} 行）\nplog: {res.plog}\n{detail}",
            pytrace=False,
        )
    with open(res.plog, "r", encoding="utf-8", errors="ignore") as handle:
        plog_text = handle.read()
    if MATRIX_SKIP_WARNING not in plog_text:
        pytest.fail(
            f"{CASE_ID} 分析 plog 缺少 level0 跳过 communication_matrix 的预期告警：{MATRIX_SKIP_WARNING!r}\n"
            f"plog: {res.plog}\n--- plog 尾部 ---\n{res.tail()}",
            pytrace=False,
        )
    return res


def _assert_comm_json(prof_dir: str) -> dict:
    analyze_dir = os.path.join(prof_dir, ANALYZE_DIR_NAME)
    comm_json = os.path.join(analyze_dir, COMM_JSON_NAME)
    matrix_json = os.path.join(analyze_dir, COMM_MATRIX_JSON_NAME)
    if not os.path.isfile(comm_json):
        raise FileNotFoundError(f"{analyze_dir} 下未产出 {COMM_JSON_NAME}")
    assert not os.path.exists(matrix_json), f"level0 下不应产出 {COMM_MATRIX_JSON_NAME}：{matrix_json}"

    with open(comm_json, "r", encoding="utf-8") as handle:
        data = json.load(handle)
    assert isinstance(data, dict) and data, f"{COMM_JSON_NAME} 为空或非 JSON 对象"
    assert TOTAL_OP_KEY in data, f"{COMM_JSON_NAME} 缺少汇总项 {TOTAL_OP_KEY!r}"

    op_entries = {key: value for key, value in data.items() if key != TOTAL_OP_KEY}
    assert op_entries, f"{COMM_JSON_NAME} 中无通信算子条目"
    assert any("allreduce" in key.lower() for key in op_entries), (
        f"{COMM_JSON_NAME} 未包含 allReduce 算子，实际 keys={sorted(op_entries)[:5]}"
    )

    op_elapse_sum = 0.0
    for op_key, entry in op_entries.items():
        assert "@" in op_key, f"算子 key 缺少 '@' 分隔符：{op_key!r}"
        assert entry.get(BANDWIDTH_INFO_KEY) == {}, (
            f"level0 下 {op_key} 的 {BANDWIDTH_INFO_KEY} 应为空字典，实际={entry.get(BANDWIDTH_INFO_KEY)!r}"
        )
        time_info = entry.get(TIME_INFO_KEY)
        assert isinstance(time_info, dict), f"{op_key} 缺少 {TIME_INFO_KEY}"
        start_ts = time_info.get(START_TIME_KEY)
        elapse_ms = time_info.get(ELAPSE_TIME_KEY)
        assert _is_numeric(start_ts) and start_ts > 0, f"{op_key} 的 {START_TIME_KEY} 非正数：{start_ts!r}"
        assert _is_numeric(elapse_ms) and elapse_ms > 0, f"{op_key} 的 {ELAPSE_TIME_KEY} 非正数：{elapse_ms!r}"
        op_elapse_sum += elapse_ms
        for field in LEVEL0_INVALID_JSON_FIELDS:
            val = time_info.get(field)
            assert _is_invalid_value(val), f"level0 下 {op_key} 的 {field!r} 应为 {LEVEL0_INVALID_VALUE}，实际={val!r}"

    total_entry = data[TOTAL_OP_KEY]
    assert total_entry.get(BANDWIDTH_INFO_KEY) == {}, (
        f"level0 下 {TOTAL_OP_KEY} 的 {BANDWIDTH_INFO_KEY} 应为空字典，实际={total_entry.get(BANDWIDTH_INFO_KEY)!r}"
    )
    total_time = total_entry.get(TIME_INFO_KEY)
    assert isinstance(total_time, dict), f"{TOTAL_OP_KEY} 缺少 {TIME_INFO_KEY}"
    total_elapse = total_time.get(ELAPSE_TIME_KEY)
    assert _is_numeric(total_elapse) and math.isclose(total_elapse, op_elapse_sum, rel_tol=1e-5, abs_tol=1e-6), (
        f"{TOTAL_OP_KEY} 耗时与各算子之和不一致：total={total_elapse!r}, sum={op_elapse_sum!r}"
    )
    for field in LEVEL0_INVALID_JSON_FIELDS:
        val = total_time.get(field)
        assert _is_invalid_value(val), (
            f"level0 下 {TOTAL_OP_KEY} 的 {field!r} 应为 {LEVEL0_INVALID_VALUE}，实际={val!r}"
        )

    return op_entries


def _assert_comm_db(prof_dir: str, expected_ops: dict) -> None:
    db_path = os.path.join(prof_dir, ANALYZE_DIR_NAME, COMM_DB_NAME)
    if not os.path.isfile(db_path):
        raise FileNotFoundError(f"未产出分析数据库：{db_path}")

    with closing(sqlite3.connect(f"file:{db_path}?mode=ro", uri=True)) as conn:
        tables = {
            row[0]
            for row in conn.execute("SELECT name FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%'")
        }
        assert TABLE_COMM_TIME in tables, f"{COMM_DB_NAME} 缺少表 {TABLE_COMM_TIME}，实际表={sorted(tables)}"
        assert TABLE_COMM_BANDWIDTH in tables, f"{COMM_DB_NAME} 缺少表 {TABLE_COMM_BANDWIDTH}，实际表={sorted(tables)}"
        assert TABLE_COMM_MATRIX not in tables, (
            f"level0 下 {COMM_DB_NAME} 不应包含表 {TABLE_COMM_MATRIX}，实际表={sorted(tables)}"
        )

        columns = [row[1] for row in conn.execute(f"PRAGMA table_info({TABLE_COMM_TIME})")]
        assert columns == EXPECTED_TIME_COLUMNS, (
            f"{TABLE_COMM_TIME} 表字段不符：expected={EXPECTED_TIME_COLUMNS}, actual={columns}"
        )

        rows = conn.execute(f"SELECT {', '.join(EXPECTED_TIME_COLUMNS)} FROM {TABLE_COMM_TIME}").fetchall()
        assert len(rows) == len(expected_ops) and rows, (
            f"{TABLE_COMM_TIME} 行数与 {COMM_JSON_NAME} 不一致：db={len(rows)}, json={len(expected_ops)}"
        )

        seen_keys = set()
        for row in rows:
            op_name, group_name, start_ts, elapse_ms, *breakdown = row
            assert isinstance(op_name, str) and op_name, f"{TABLE_COMM_TIME}.hccl_op_name 无效：{op_name!r}"
            assert isinstance(group_name, str) and group_name, f"{TABLE_COMM_TIME}.group_name 无效：{group_name!r}"
            op_key = f"{op_name}@{group_name}"
            assert op_key in expected_ops, f"{TABLE_COMM_TIME} 出现未知算子：{op_key!r}"
            seen_keys.add(op_key)
            assert _is_numeric(start_ts) and start_ts > 0, f"{op_key} 的 start_timestamp 非正数：{start_ts!r}"
            expected_elapse = expected_ops[op_key][TIME_INFO_KEY][ELAPSE_TIME_KEY]
            assert (
                _is_numeric(elapse_ms)
                and elapse_ms > 0
                and math.isclose(elapse_ms, expected_elapse, rel_tol=1e-5, abs_tol=1e-6)
            ), f"{op_key} 的 elapse_time 与 JSON 不一致：db={elapse_ms!r}, json={expected_elapse!r}"
            for col_name, val in zip(LEVEL0_INVALID_DB_COLUMNS, breakdown):
                assert _is_invalid_value(val), (
                    f"level0 下 {op_key} 的 {TABLE_COMM_TIME}.{col_name} 应为 {LEVEL0_INVALID_VALUE}，实际={val!r}"
                )

        assert seen_keys == set(expected_ops), (
            f"{TABLE_COMM_TIME} 算子集合与 {COMM_JSON_NAME} 不一致："
            f"missing={sorted(set(expected_ops) - seen_keys)}, extra={sorted(seen_keys - set(expected_ops))}"
        )

        band_count = conn.execute(f"SELECT COUNT(*) FROM {TABLE_COMM_BANDWIDTH}").fetchone()[0]
        assert band_count == 0, f"level0 下 {TABLE_COMM_BANDWIDTH} 应为 0 行，实际={band_count}"


def _assert_db_only_outputs(prof_dir: str, expected_ops: dict) -> None:
    analyze_dir = os.path.join(prof_dir, ANALYZE_DIR_NAME)
    for json_name in (COMM_JSON_NAME, COMM_MATRIX_JSON_NAME):
        json_path = os.path.join(analyze_dir, json_name)
        assert not os.path.exists(json_path), f"--analyze=on --type=db 不应产出 {json_name}：{json_path}"
    _assert_comm_db(prof_dir, expected_ops)


@pytest.mark.l0
@pytest.mark.hccl
@pytest.mark.msprof_cli
@pytest.mark.cards(2)
@pytest.mark.needs_cann
@pytest.mark.needs_hccl
def test_msprof_analyze_level0(collector, npu_lease, tmp_path):
    out_dir = os.path.join(tmp_path, CASE_ID)
    app_cmd = python_script(collector, "train.py", "--model", "communication")
    _res, container = collect_msprof(collector, npu_lease, CASE_ID, LEVEL0_COMM_ANALYZE_OPTS, app_cmd, out_dir)

    prof_dir = _pick_device_prof_dir(container)
    assert_verify(
        _assert_sample_is_level0,
        prof_dir,
        CASE_ID,
        "sample.json",
        hint="确认 --task-time=l0 采集出的 sample.json 标记为 level0。",
    )

    # 默认 text 模式：产出 communication.json + communication_analyzer.db，跳过 communication_matrix。
    _run_analyze(collector, npu_lease, prof_dir, "--analyze=on", "analyze_text_plog.txt")
    expected_ops = {}

    def _verify_text_and_db(target_prof: str) -> None:
        expected_ops.update(_assert_comm_json(target_prof))
        _assert_comm_db(target_prof, expected_ops)

    assert_verify(
        _verify_text_and_db,
        prof_dir,
        CASE_ID,
        f"{ANALYZE_DIR_NAME} (text+db)",
        hint="确认 level0 下 --analyze=on 正常产出 communication.json 与 CommAnalyzerTime（细分耗时为 -1），"
        "且不产出 communication_matrix.json 或 CommAnalyzerMatrix。",
    )

    # 清理 analyze 目录后切换为 DB-only 模式：仅产出 communication_analyzer.db，不得产出 JSON。
    shutil.rmtree(os.path.join(prof_dir, ANALYZE_DIR_NAME), ignore_errors=True)
    _run_analyze(collector, npu_lease, prof_dir, "--analyze=on --type=db", "analyze_db_plog.txt")
    assert_verify(
        lambda target_prof: _assert_db_only_outputs(target_prof, expected_ops),
        prof_dir,
        CASE_ID,
        f"{ANALYZE_DIR_NAME} (db-only)",
        hint="确认 level0 下 --analyze=on --type=db 仅产出 communication_analyzer.db，不产出 JSON 文件。",
    )
