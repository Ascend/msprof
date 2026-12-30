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

import logging
import os
from enum import IntEnum

from common_func.constant import Constant
from common_func.db_manager import DBManager
from common_func.db_name_constant import DBNameConstant
from common_func.ms_constant.number_constant import NumberConstant
from mscalculate.hccl.hccl_task import HcclTask
from msmodel.cluster_info.communication_model import OpTaskData
from msmodel.interface.base_model import BaseModel


class _CommRowIdx(IntEnum):
    """Column indices for the fixed 17-column COMMUNICATION_TASK_INFO SELECT."""

    OP_ID = 0
    GLOBAL_TASK_ID = 1
    NAME = 2
    TASK_TYPE = 3
    PLANE_ID = 4
    GROUP_NAME = 5
    NOTIFY_ID = 6
    RDMA_TYPE = 7
    SRC_RANK = 8
    DST_RANK = 9
    TRANSPORT_TYPE = 10
    SIZE = 11
    DATA_TYPE = 12
    LINK_TYPE = 13
    IS_MASTER = 14
    BANDWIDTH = 15
    TIMESTAMP_NS = 16


class MsprofCommunicationModel(BaseModel):
    """Model for reading communication op/task data stored in unified msprof_*.db."""

    _IN_CHUNK_SIZE = 900
    _LEVEL0_REQUIRED_TABLES = (
        DBNameConstant.TABLE_COMMUNICATION_OP,
        DBNameConstant.TABLE_STRING_IDS,
    )
    _LEVEL1_REQUIRED_TABLES = (
        DBNameConstant.TABLE_COMMUNICATION_OP,
        DBNameConstant.TABLE_COMMUNICATION_TASK_INFO,
        DBNameConstant.TABLE_TASK,
        DBNameConstant.TABLE_STRING_IDS,
    )
    _ENUM_SQL = {
        DBNameConstant.TABLE_ENUM_HCCL_TRANSPORT_TYPE: "SELECT id, name FROM ENUM_HCCL_TRANSPORT_TYPE",
        DBNameConstant.TABLE_ENUM_HCCL_LINK_TYPE: "SELECT id, name FROM ENUM_HCCL_LINK_TYPE",
        DBNameConstant.TABLE_ENUM_HCCL_RDMA_TYPE: "SELECT id, name FROM ENUM_HCCL_RDMA_TYPE",
        DBNameConstant.TABLE_ENUM_HCCL_DATA_TYPE: "SELECT id, name FROM ENUM_HCCL_DATA_TYPE",
    }
    _TASK_WINDOW_PAD_NS = 1_000_000_000
    _OP_SELECT = "SELECT opId, opName, groupName, startNs, endNs FROM COMMUNICATION_OP "
    _TASK_INFO_COLS = (
        "opId, globalTaskId, name, taskType, planeId, groupName, notifyId, "
        "rdmaType, srcRank, dstRank, transportType, size, dataType, linkType, isMaster, bandwidth, timestampNs"
    )

    def __init__(self, db_path: str) -> None:
        super().__init__(os.path.dirname(db_path), os.path.basename(db_path), [])
        self.db_path = db_path
        self.conn = None
        self.cur = None

    @staticmethod
    def _resolve_text(mapping: dict, key) -> str:
        value = mapping.get(key)
        return Constant.NA if value is None else value

    @staticmethod
    def _default_if_none(value, default):
        return default if value is None else value

    @staticmethod
    def _build_comm_task_where(iter_start, iter_end, device_id: int) -> tuple:
        clauses = [
            "opId IN (SELECT opId FROM COMMUNICATION_OP WHERE deviceId = ?)",
            "timestampNs < ? AND timestampNs >= ?",
        ]
        return clauses, [device_id, iter_end, iter_start]

    def init(self) -> bool:
        """Open unified msprof_*.db via DBManager.check_connect_db_path."""
        self.conn, self.cur = DBManager.check_connect_db_path(self.db_path)
        return bool(self.conn and self.cur)

    def finalize(self) -> None:
        """Close SQLite cursor and connection if open."""
        super().finalize()
        self.conn = None
        self.cur = None

    def has_required_tables(self, is_level0: bool = False) -> bool:
        """Check whether the DB contains the required tables for level0 or level1 analysis."""
        if not (self.conn and self.cur):
            return False
        required = self._LEVEL0_REQUIRED_TABLES if is_level0 else self._LEVEL1_REQUIRED_TABLES
        return all(DBManager.judge_table_exist(self.cur, table) for table in required)

    def get_all_ops_from_db(self, conditions: dict) -> dict:
        """Load op-level communication records for level0 analysis, returning {op_id: OpTaskData}."""
        if self.cur is None:
            return {}
        iter_start = conditions.get('iter_start', 0)
        iter_end = conditions.get('iter_end', NumberConstant.DEFAULT_END_TIME)
        op_rows = self._query_op_rows(conditions.get('device_id'), time_window=(iter_start, iter_end))
        if not op_rows:
            return {}
        string_ids = {sid for _, op_name_id, group_name_id, _, _ in op_rows for sid in (op_name_id, group_name_id)}
        return self._build_op_info(op_rows, self._fetch_string_ids(string_ids))

    def get_all_events_from_db(self, conditions: dict) -> dict:
        """Load op and communication task records for level1 analysis, returning {op_id: OpTaskData}."""
        if self.cur is None:
            return {}
        iter_start = conditions.get('iter_start', 0)
        iter_end = conditions.get('iter_end', NumberConstant.DEFAULT_END_TIME)
        device_id = conditions.get('device_id')
        op_rows = self._query_op_rows(device_id)
        if not op_rows:
            return {}
        comm_clauses, comm_params = self._build_comm_task_where(iter_start, iter_end, device_id)
        comm_rows = self._query_comm_task_rows(comm_clauses, comm_params)
        if not comm_rows:
            return {}
        global_task_ids = {
            row[_CommRowIdx.GLOBAL_TASK_ID] for row in comm_rows if row[_CommRowIdx.GLOBAL_TASK_ID] is not None
        }
        time_window = self._compute_task_time_window(op_rows, comm_rows)
        task_map = self._fetch_task_map(global_task_ids, device_id, time_window, (comm_clauses, comm_params))
        string_ids = {sid for _, op_name_id, group_name_id, _, _ in op_rows for sid in (op_name_id, group_name_id)}
        for row in comm_rows:
            string_ids.update((row[_CommRowIdx.NAME], row[_CommRowIdx.TASK_TYPE], row[_CommRowIdx.GROUP_NAME]))
        string_map = self._fetch_string_ids(string_ids)
        op_info = self._build_op_info(op_rows, string_map)
        enum_maps = {
            table_name: self._fetch_kv_map(sql) if DBManager.judge_table_exist(self.cur, table_name) else {}
            for table_name, sql in self._ENUM_SQL.items()
        }
        return self._build_op_task_map(comm_rows, task_map, op_info, string_map, enum_maps, (iter_start, iter_end))

    def _fetch_kv_map(self, sql: str, params: tuple = ()) -> dict:
        rows = DBManager.fetch_all_data(self.cur, sql, params)
        return {row[0]: row[1] for row in rows}

    def _fetch_string_ids(self, string_ids: set) -> dict:
        ids = sorted(sid for sid in string_ids if sid is not None)
        result = {}
        for offset in range(0, len(ids), self._IN_CHUNK_SIZE):
            chunk = ids[offset : offset + self._IN_CHUNK_SIZE]
            placeholders = ",".join("?" for _ in chunk)
            sql = f"SELECT id, value FROM STRING_IDS WHERE id IN ({placeholders})"
            result.update(self._fetch_kv_map(sql, tuple(chunk)))
        return result

    def _query_op_rows(self, device_id: int, time_window=None) -> list:
        clauses = ["deviceId = ?"]
        params = [device_id]
        if time_window:
            clauses.append("startNs < ? AND endNs > ?")
            params.extend((time_window[1], time_window[0]))
        where = f"WHERE {' AND '.join(clauses)} "
        return DBManager.fetch_all_data(self.cur, f"{self._OP_SELECT}{where}ORDER BY rowid", tuple(params))

    def _query_comm_task_rows(self, clauses: list, params: list) -> list:
        where = f"WHERE {' AND '.join(clauses)} "
        sql = f"SELECT {self._TASK_INFO_COLS} FROM COMMUNICATION_TASK_INFO {where}ORDER BY rowid"
        return DBManager.fetch_all_data(self.cur, sql, tuple(params))

    @classmethod
    def _compute_task_time_window(cls, op_rows: list, comm_rows: list):
        # Prefer comm_rows timestamps when present so outlier sentinel op_rows cannot inflate the scan window.
        timestamps = [
            row[_CommRowIdx.TIMESTAMP_NS]
            for row in comm_rows
            if row[_CommRowIdx.TIMESTAMP_NS] is not None and row[_CommRowIdx.TIMESTAMP_NS] >= 0
        ]
        if not timestamps:
            timestamps = [
                ts for _, _, _, start_ns, end_ns in op_rows for ts in (start_ns, end_ns) if ts is not None and ts >= 0
            ]
        if not timestamps:
            return None
        start_bound = max(0, min(timestamps) - cls._TASK_WINDOW_PAD_NS)
        end_bound = min(NumberConstant.INT64_MAX, max(timestamps) + cls._TASK_WINDOW_PAD_NS)
        return start_bound, end_bound

    def _fetch_task_map(self, global_task_ids: set, device_id: int, time_window, comm_filter: tuple) -> dict:
        """Fetch TASK rows by globalTaskId (unique per C++ db_assembler) pushing comm-task filtering into SQL."""
        if not global_task_ids:
            return {}
        task_map = {}
        if time_window is not None:
            comm_clauses, comm_params = comm_filter
            sub_clauses = list(comm_clauses) + ["globalTaskId IS NOT NULL"]
            sub_where = f"WHERE {' AND '.join(sub_clauses)}"
            params = [time_window[0], time_window[1], device_id, *comm_params]
            # Push globalTaskId subquery into SQL so SQLite filters inside TASK_INDEX before materializing rows.
            sql = (
                "SELECT globalTaskId, startNs, endNs, streamId, taskId, contextId, modelId "
                "FROM TASK WHERE startNs >= ? AND startNs <= ? AND deviceId = ? "
                f"AND globalTaskId IN (SELECT globalTaskId FROM COMMUNICATION_TASK_INFO {sub_where})"
            )
            for row in DBManager.fetch_all_data(self.cur, sql, tuple(params)):
                task_map.setdefault(row[0], row[1:])
        missing_ids = list(global_task_ids - task_map.keys())
        # Chunk at _IN_CHUNK_SIZE (900) for compatibility with SQLite < 3.32 bind-variable limits.
        for offset in range(0, len(missing_ids), self._IN_CHUNK_SIZE):
            chunk = missing_ids[offset : offset + self._IN_CHUNK_SIZE]
            placeholders = ",".join("?" for _ in chunk)
            sql = (
                "SELECT globalTaskId, startNs, endNs, streamId, taskId, contextId, modelId "
                f"FROM TASK WHERE globalTaskId IN ({placeholders}) AND deviceId = ? ORDER BY rowid"
            )
            for row in DBManager.fetch_all_data(self.cur, sql, (*chunk, device_id)):
                task_map.setdefault(row[0], row[1:])
        return task_map

    def _build_op_info(self, rows: list, string_map: dict) -> dict:
        op_info = {}
        for op_id, op_name_id, group_name_id, start_ns, end_ns in rows:
            if op_id is None or start_ns is None or end_ns is None:
                continue
            op_info[op_id] = OpTaskData(
                op_name=self._resolve_text(string_map, op_name_id),
                group_name=self._resolve_text(string_map, group_name_id),
                start=start_ns,
                end=max(start_ns, end_ns),
            )
        return op_info

    def _build_hccl_task(
        self,
        row: tuple,
        op_task: OpTaskData,
        effective_ts,
        duration,
        task_meta: tuple,
        string_map: dict,
        enum_maps: dict,
    ) -> HcclTask:
        stream_id, task_id, context_id, model_id = task_meta
        bandwidth = row[_CommRowIdx.BANDWIDTH]
        bw_gb_s = (
            bandwidth / NumberConstant.COMM_BYTES_TO_GB if bandwidth is not None else Constant.DEFAULT_INVALID_VALUE
        )
        group_name_id = row[_CommRowIdx.GROUP_NAME]
        return HcclTask(
            op_id=row[_CommRowIdx.OP_ID],
            op_name=op_task.op_name,
            group_name=(
                self._resolve_text(string_map, group_name_id) if group_name_id is not None else op_task.group_name
            ),
            timestamp=effective_ts,
            duration=duration,
            hccl_name=self._resolve_text(string_map, row[_CommRowIdx.NAME]),
            task_type=self._resolve_text(string_map, row[_CommRowIdx.TASK_TYPE]),
            plane_id=self._default_if_none(row[_CommRowIdx.PLANE_ID], Constant.DEFAULT_VALUE),
            notify_id=self._default_if_none(row[_CommRowIdx.NOTIFY_ID], Constant.DEFAULT_INVALID_VALUE),
            rdma_type=self._resolve_text(
                enum_maps[DBNameConstant.TABLE_ENUM_HCCL_RDMA_TYPE], row[_CommRowIdx.RDMA_TYPE]
            ),
            local_rank=self._default_if_none(row[_CommRowIdx.SRC_RANK], Constant.DEFAULT_INVALID_VALUE),
            remote_rank=self._default_if_none(row[_CommRowIdx.DST_RANK], Constant.DEFAULT_INVALID_VALUE),
            transport_type=self._resolve_text(
                enum_maps[DBNameConstant.TABLE_ENUM_HCCL_TRANSPORT_TYPE], row[_CommRowIdx.TRANSPORT_TYPE]
            ),
            size=self._default_if_none(row[_CommRowIdx.SIZE], Constant.DEFAULT_INVALID_VALUE),
            data_type=self._resolve_text(
                enum_maps[DBNameConstant.TABLE_ENUM_HCCL_DATA_TYPE], row[_CommRowIdx.DATA_TYPE]
            ),
            link_type=self._resolve_text(
                enum_maps[DBNameConstant.TABLE_ENUM_HCCL_LINK_TYPE], row[_CommRowIdx.LINK_TYPE]
            ),
            is_master=self._default_if_none(row[_CommRowIdx.IS_MASTER], Constant.DEFAULT_INVALID_VALUE),
            bandwidth=bw_gb_s,
            stream_id=self._default_if_none(stream_id, Constant.DEFAULT_VALUE),
            task_id=self._default_if_none(task_id, Constant.DEFAULT_VALUE),
            context_id=self._default_if_none(context_id, Constant.DEFAULT_VALUE),
            model_id=self._default_if_none(model_id, Constant.DEFAULT_INVALID_VALUE),
        )

    def _build_op_task_map(
        self,
        comm_rows: list,
        task_map: dict,
        op_info: dict,
        string_map: dict,
        enum_maps: dict,
        time_window: tuple,
    ) -> dict:
        iter_start, iter_end = time_window
        op_task_map = {}
        missing_task_count = 0
        for row in comm_rows:
            op_id = row[_CommRowIdx.OP_ID]
            op_task = op_info.get(op_id)
            if op_task is None:
                continue
            task_rec = task_map.get(row[_CommRowIdx.GLOBAL_TASK_ID])
            if task_rec is None:
                missing_task_count += 1
                continue
            t_start, t_end = task_rec[0], task_rec[1]
            if t_start is None or t_end is None:
                missing_task_count += 1
                continue
            timestamp_ns = row[_CommRowIdx.TIMESTAMP_NS]
            effective_ts = timestamp_ns if timestamp_ns is not None else t_start
            if not (iter_start <= effective_ts < iter_end):
                continue
            task = self._build_hccl_task(
                row, op_task, effective_ts, max(0, t_end - t_start), task_rec[2:], string_map, enum_maps
            )
            op_task_map.setdefault(op_id, op_task).tasks.append(task)
        if missing_task_count:
            logging.warning(
                "Skipped %d communication task row(s) without valid TASK records in %s.",
                missing_task_count,
                self.db_path,
            )
        return op_task_map
