# -------------------------------------------------------------------------
# This file is part of the MindStudio project.
# Copyright (c) 2026 Huawei Technologies Co.,Ltd.
#
# MindStudio is licensed under Mulan PSL v2.
# You can use this software according to the terms and conditions of the Mulan PSL v2.
# You may obtain a copy of Mulan PSL v2 at:
#
#          http://license.coscl.org.cn/MulanPSL2
#
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
# EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
# MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
# See the Mulan PSL v2 for more details.
# -------------------------------------------------------------------------

import os
import sqlite3
import tempfile
import unittest
from unittest import mock

from common_func.constant import Constant
from common_func.db_manager import DBManager
from msmodel.cluster_info.msprof_communication_model import MsprofCommunicationModel
from msmodel.interface.base_model import BaseModel

_OP_DDL = (
    "CREATE TABLE COMMUNICATION_OP ("
    "opName INTEGER, startNs INTEGER, endNs INTEGER, connectionId INTEGER, "
    "groupName INTEGER, opId INTEGER PRIMARY KEY, relay INTEGER, retry INTEGER, "
    "dataType INTEGER, algType INTEGER, count INTEGER, opType INTEGER, "
    "deviceId INTEGER, rankSize INTEGER)"
)
_TASK_INFO_DDL = (
    "CREATE TABLE COMMUNICATION_TASK_INFO ("
    "timestampNs INTEGER, name INTEGER, globalTaskId INTEGER, taskType INTEGER, "
    "planeId INTEGER, groupName INTEGER, notifyId INTEGER, rdmaType INTEGER, "
    "srcRank INTEGER, dstRank INTEGER, transportType INTEGER, size INTEGER, "
    "dataType INTEGER, linkType INTEGER, opId INTEGER, isMaster INTEGER, bandwidth REAL)"
)
_TASK_DDL = (
    "CREATE TABLE TASK ("
    "startNs INTEGER, endNs INTEGER, deviceId INTEGER, connectionId INTEGER, "
    "globalTaskId INTEGER, globalPid INTEGER, taskType INTEGER, "
    "contextId INTEGER, streamId INTEGER, taskId INTEGER, modelId INTEGER)"
)


def _seed_db(
    db_path: str,
    strings=(),
    ops=(),
    comm_tasks=(),
    tasks=(),
    include_task_tables: bool = True,
    include_enums: bool = True,
) -> None:
    conn = sqlite3.connect(db_path)
    try:
        conn.execute("CREATE TABLE STRING_IDS (id INTEGER, value TEXT)")
        conn.execute(_OP_DDL)
        conn.executemany("INSERT INTO STRING_IDS VALUES (?, ?)", strings)
        conn.executemany("INSERT INTO COMMUNICATION_OP VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?)", ops)
        if include_enums:
            for tbl, rows in (
                ("ENUM_HCCL_TRANSPORT_TYPE", [(0, "SDMA"), (2, "LOCAL")]),
                ("ENUM_HCCL_LINK_TYPE", [(1, "HCCS"), (4, "ON_CHIP")]),
                ("ENUM_HCCL_RDMA_TYPE", [(0, "INVALID_TYPE")]),
                ("ENUM_HCCL_DATA_TYPE", [(0, "FP16")]),
            ):
                conn.execute(f"CREATE TABLE {tbl} (id INTEGER, name TEXT)")
                conn.executemany(f"INSERT INTO {tbl} VALUES (?, ?)", rows)
        if include_task_tables:
            conn.execute(_TASK_INFO_DDL)
            conn.execute(_TASK_DDL)
            if comm_tasks:
                ph = ",".join("?" for _ in comm_tasks[0])
                conn.executemany(f"INSERT INTO COMMUNICATION_TASK_INFO VALUES ({ph})", comm_tasks)
            if tasks:
                conn.executemany("INSERT INTO TASK VALUES (?,?,?,?,?,?,?,?,?,?,?)", tasks)
        conn.commit()
    finally:
        conn.close()


class TestMsprofCommunicationModel(unittest.TestCase):
    def test_get_all_events_joins_task_resolves_enums_and_preserves_rowid_order(self):
        with tempfile.TemporaryDirectory() as tmp:
            db_path = os.path.join(tmp, "msprof_20261221.db")
            _seed_db(
                db_path,
                strings=[(1, "hcom_allReduce__1"), (2, "group_name_0"), (3, "Memcpy"), (4, "Notify_Wait"), (5, "grp_override")],
                ops=[
                    (1, 1000, 3000, 1, 2, 10, 0, 0, 0, 0, 1, 0, 0, 2),
                    (1, 1000, 3000, 1, 2, 11, 0, 0, 0, 0, 1, 0, 1, 2),
                ],
                comm_tasks=[
                    (2000, 4, 102, 4, 0, 2, -1, 0, 0, 1, 2, 0, 0, 4, 10, 1, 0.0),
                    (1000, 3, 101, 3, 0, 5, 1, 0, 0, 1, 0, 1048576, 0, 1, 10, 1, 20e9),
                    (1000, 3, 103, 3, 0, 2, 1, 0, 1, 0, 0, 1048576, 0, 1, 11, 1, 20e9),
                ],
                tasks=[
                    (2000, 2500, 0, 1, 102, 1, 0, 1, 2, 4, 9),
                    (1000, 1400, 0, 1, 101, 1, 0, 1, 2, 3, 9),
                    (1000, 1400, 1, 1, 103, 1, 0, 1, 2, 5, 9),
                ],
            )
            with MsprofCommunicationModel(db_path) as model:
                self.assertTrue(model.has_required_tables(is_level0=False))
                result = model.get_all_events_from_db({"iter_start": 1000, "iter_end": 5000, "device_id": 0})
            self.assertEqual(list(result.keys()), [10])
            tasks = result[10].tasks
            self.assertEqual([t.hccl_name for t in tasks], ["Notify_Wait", "Memcpy"])
            self.assertEqual(tasks[0].notify_id, -1)
            self.assertEqual(tasks[1].group_name, "grp_override")
            self.assertEqual(tasks[1].transport_type, "SDMA")
            self.assertEqual(tasks[1].link_type, "HCCS")
            self.assertAlmostEqual(tasks[1].bandwidth, 20.0)
            self.assertEqual((tasks[1].stream_id, tasks[1].task_id, tasks[1].duration), (2, 3, 400))

    def test_get_all_ops_from_db_level0_without_task_tables(self):
        with tempfile.TemporaryDirectory() as tmp:
            db_path = os.path.join(tmp, "msprof_l0.db")
            _seed_db(
                db_path,
                strings=[(1, "op_a"), (2, "grp_0"), (3, "op_b")],
                ops=[
                    (1, 100, 500, 1, 2, 1, 0, 0, 0, 0, 1, 0, 0, 2),
                    (3, 600, 900, 2, 2, 2, 0, 0, 0, 0, 1, 0, 1, 2),
                    (3, 50, 90, 3, 2, 3, 0, 0, 0, 0, 1, 0, 0, 2),
                ],
                include_task_tables=False,
                include_enums=False,
            )
            with MsprofCommunicationModel(db_path) as model:
                self.assertTrue(model.has_required_tables(is_level0=True))
                self.assertFalse(model.has_required_tables(is_level0=False))
                ops = model.get_all_ops_from_db({"iter_start": 100, "iter_end": 1000, "device_id": 0})
            self.assertEqual(list(ops.keys()), [1])
            self.assertEqual((ops[1].op_name, ops[1].group_name, ops[1].start, ops[1].end), ("op_a", "grp_0", 100, 500))

    def test_missing_enums_orphan_and_negative_duration_task(self):
        with tempfile.TemporaryDirectory() as tmp:
            db_path = os.path.join(tmp, "msprof_partial.db")
            _seed_db(
                db_path,
                strings=[(1, "op_a"), (2, "grp_a"), (3, "Memcpy")],
                ops=[(1, 100, 500, 1, 2, 1, 0, 0, 0, 0, 1, 0, 0, 2)],
                comm_tasks=[
                    (200, 3, 999, 3, 0, 2, 1, 0, 0, 1, 0, 100, 0, 1, 1, 1, 1.0),
                    (200, 3, 101, 3, 0, 2, 1, 0, 0, 1, 0, 100, 0, 1, 1, 1, None),
                ],
                tasks=[(300, 200, 0, 1, 101, 1, 0, 0, 1, 1, 1)],
                include_enums=False,
            )
            with MsprofCommunicationModel(db_path) as model:
                with mock.patch("msmodel.cluster_info.msprof_communication_model.logging.warning") as log_warn:
                    res = model.get_all_events_from_db({"iter_start": 0, "iter_end": 1000, "device_id": 0})
            self.assertEqual(len(res[1].tasks), 1)
            task = res[1].tasks[0]
            self.assertEqual(task.duration, 0)
            self.assertEqual(task.transport_type, Constant.NA)
            self.assertEqual(task.bandwidth, Constant.DEFAULT_INVALID_VALUE)
            log_warn.assert_called_once()

    def test_invalid_corrupt_zero_byte_and_missing_db_unusable(self):
        with tempfile.TemporaryDirectory() as tmp:
            db_path = os.path.join(tmp, "msprof_ok.db")
            _seed_db(db_path, strings=[(1, "op")], ops=[(1, 0, 10, 1, 1, 1, 0, 0, 0, 0, 1, 0, 0, 1)], include_task_tables=False)
            with MsprofCommunicationModel(db_path) as model:
                self.assertIsInstance(model, BaseModel)
                self.assertTrue(model.conn and model.cur)

            corrupt = os.path.join(tmp, "msprof_corrupt.db")
            with open(corrupt, "wb") as f:
                f.write(b"not a sqlite database")
            with MsprofCommunicationModel(corrupt) as model:
                self.assertFalse(model.has_required_tables(is_level0=True))

            zero = os.path.join(tmp, "msprof_zero.db")
            open(zero, "wb").close()
            with MsprofCommunicationModel(zero) as model:
                self.assertFalse(model.has_required_tables(is_level0=True))

            with MsprofCommunicationModel(os.path.join(tmp, "missing.db")) as model:
                self.assertFalse(model.conn and model.cur)

    def test_fetch_task_map_uses_task_index_and_handles_out_of_window_fallback(self):
        with tempfile.TemporaryDirectory() as tmp:
            db_path = os.path.join(tmp, "msprof_idx.db")
            _seed_db(
                db_path,
                strings=[(1, "hcom_allReduce__1"), (2, "grp"), (3, "Memcpy")],
                ops=[(1, 5_000_000_000, 6_000_000_000, 1, 2, 10, 0, 0, 0, 0, 1, 0, 0, 2)],
                comm_tasks=[
                    (5_100_000_000, 3, 101, 3, 0, 2, 1, 0, 0, 1, 0, 1024, 0, 1, 10, 1, 1e9),
                    (5_200_000_000, 3, 102, 3, 0, 2, 1, 0, 0, 1, 0, 1024, 0, 1, 10, 1, 1e9),
                ],
                tasks=[
                    (5_100_000_000, 5_100_000_400, 0, 1, 101, 1, 0, 1, 2, 3, 9),
                    (5_100_000_050, 5_100_000_999, 0, 1, 101, 1, 0, 1, 2, 99, 9),
                    (100, 500, 0, 1, 102, 1, 0, 1, 2, 4, 9),
                ],
            )
            conn = sqlite3.connect(db_path)
            try:
                conn.execute("CREATE UNIQUE INDEX TASK_INDEX ON TASK (startNs, globalTaskId)")
                plan = conn.execute(
                    "EXPLAIN QUERY PLAN SELECT globalTaskId, startNs, endNs, streamId, taskId, "
                    "contextId, modelId FROM TASK WHERE startNs >= ? AND startNs <= ? AND deviceId = ?",
                    (4_000_000_000, 7_000_000_000, 0),
                ).fetchall()
            finally:
                conn.close()
            self.assertTrue(any("TASK_INDEX" in str(row) for row in plan), msg=plan)
            with MsprofCommunicationModel(db_path) as model:
                res = model.get_all_events_from_db({"iter_start": 0, "iter_end": 10_000_000_000, "device_id": 0})
            self.assertEqual([t.task_id for t in res[10].tasks], [3, 4])

    def test_compute_task_time_window_clamps_int64_and_prefers_comm_rows(self):
        int64_max = (1 << 63) - 1
        win = MsprofCommunicationModel._compute_task_time_window(
            op_rows=[(1, 1, 2, -1, int64_max)],
            comm_rows=[(1, 10, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0.0, 5_000_000_000)],
        )
        self.assertEqual(win, (4_000_000_000, 6_000_000_000))
        win_max = MsprofCommunicationModel._compute_task_time_window(
            op_rows=[(1, 1, 2, int64_max, int64_max)],
            comm_rows=[],
        )
        self.assertEqual(win_max[1], int64_max)

    def test_pushed_down_task_query_filters_non_hccl_rows_in_sql(self):
        with tempfile.TemporaryDirectory() as tmp:
            db_path = os.path.join(tmp, "msprof_pushdown.db")
            _seed_db(
                db_path,
                strings=[(1, "hcom_allReduce__1"), (2, "grp"), (3, "Memcpy")],
                ops=[(1, 5_000_000_000, 6_000_000_000, 1, 2, 10, 0, 0, 0, 0, 1, 0, 0, 2)],
                comm_tasks=[(5_100_000_000, 3, 101, 3, 0, 2, 1, 0, 0, 1, 0, 1024, 0, 1, 10, 1, 1e9)],
                tasks=[(5_100_000_000, 5_100_000_400, 0, 1, 101, 1, 0, 1, 2, 3, 9)]
                + [(5_100_000_000 + i, 5_100_000_100 + i, 0, 1, 9000 + i, 1, 0, 1, 2, 5, 9) for i in range(50)],
            )
            conn = sqlite3.connect(db_path)
            try:
                conn.execute("CREATE UNIQUE INDEX TASK_INDEX ON TASK (startNs, globalTaskId)")
                plan = conn.execute(
                    "EXPLAIN QUERY PLAN SELECT globalTaskId, startNs, endNs, streamId, taskId, "
                    "contextId, modelId FROM TASK WHERE startNs >= ? AND startNs <= ? AND deviceId = ? "
                    "AND globalTaskId IN (SELECT globalTaskId FROM COMMUNICATION_TASK_INFO "
                    "WHERE globalTaskId IS NOT NULL)",
                    (4_000_000_000, 7_000_000_000, 0),
                ).fetchall()
            finally:
                conn.close()
            self.assertTrue(any("TASK_INDEX" in str(row) for row in plan), msg=plan)
            fetched_counts = []
            orig_fetch = DBManager.fetch_all_data

            def spy_fetch(cur, sql, param=None, dto_class=None):
                rows = orig_fetch(cur, sql, param=param, dto_class=dto_class)
                if "FROM TASK WHERE startNs >=" in sql:
                    fetched_counts.append(len(rows))
                return rows

            with mock.patch("common_func.db_manager.DBManager.fetch_all_data", side_effect=spy_fetch):
                with MsprofCommunicationModel(db_path) as model:
                    res = model.get_all_events_from_db({"iter_start": 0, "iter_end": 10_000_000_000, "device_id": 0})
            self.assertEqual(fetched_counts, [1])
            self.assertEqual([t.task_id for t in res[10].tasks], [3])
