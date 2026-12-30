# -------------------------------------------------------------------------
# This file is part of the MindStudio project.
# Copyright (c) 2025 Huawei Technologies Co.,Ltd.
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

# pylint: disable=duplicate-code

import logging
import os

from common_func.db_manager import DBManager
from common_func.db_name_constant import DBNameConstant
from common_func.ms_constant.str_constant import CommunicationMatrixInfo
from common_func.ms_constant.str_constant import OpAnalysisType
from common_func.ms_constant.str_constant import OpBandWidthType
from common_func.ms_constant.str_constant import StrConstant
from msmodel.interface.base_model import BaseModel


class CommunicationAnalyzerModel(BaseModel):
    """
    export analyzer result of communication to db
    """

    TIME_COLUMNS = (
        OpAnalysisType.START_TIME,
        OpAnalysisType.ELAPSE_TIME,
        OpAnalysisType.TRANSIT_TIME,
        OpAnalysisType.WAIT_TIME,
        OpAnalysisType.SYNCHRONIZATION_TIME,
        OpAnalysisType.IDLE_TIME,
    )
    BANDWIDTH_COLUMNS = (
        OpBandWidthType.TRANSIT_SIZE_MB,
        OpBandWidthType.TRANSIT_TIME_MS,
        OpBandWidthType.BANDWIDTH_GB_S,
        OpBandWidthType.LARGE_PACKET_RATIO,
    )
    MATRIX_COLUMNS = (
        CommunicationMatrixInfo.TRANSPORT_TYPE,
        CommunicationMatrixInfo.TRANSIT_SIZE_MB,
        CommunicationMatrixInfo.TRANSIT_TIME_MS,
        CommunicationMatrixInfo.BANDWIDTH_GB_S,
    )

    def __init__(self, export_path, export_tables):
        super().__init__(export_path, DBNameConstant.DB_COMMUNICATION_ANALYZER, export_tables)
        self.analyzer_type = "matrix" if DBNameConstant.TABLE_COMM_ANALYZER_MATRIX in export_tables else "communication"
        self.conn = None
        self.cur = None

    @staticmethod
    def _split_op_group(op_key: str, op_group_map: dict = None):
        if op_group_map and op_key in op_group_map:
            return list(op_group_map[op_key])
        if '@' in op_key:
            return op_key.rsplit('@', 1)
        return None

    @classmethod
    def _build_time_row(cls, op_parts: list, raw_time_info: dict) -> list:
        return [*op_parts, *(raw_time_info.get(key) for key in cls.TIME_COLUMNS)]

    @classmethod
    def _build_band_rows(cls, op_parts: list, raw_band_info: dict) -> list:
        band_info_list = []
        for band_name, band_value in raw_band_info.items():
            transit_data = []
            for key in cls.BANDWIDTH_COLUMNS:
                val = band_value.get(key)
                transit_data.append(0 if val is None else val)
            if not any(transit_data):
                continue
            prefix = [*op_parts, band_name, *transit_data]
            package_data = band_value.get(OpBandWidthType.SIZE_DISTRIBUTION) or {}
            if not package_data:
                band_info_list.append([*prefix, 0, 0, 0])
            else:
                for key, value in package_data.items():
                    band_info_list.append([*prefix, key, *value[:2]])
        return band_info_list

    def init(self: any) -> bool:
        """
        create db and tables
        """
        self.conn, self.cur = DBManager.create_connect_db(os.path.join(self.result_dir, self.db_name))
        if not (self.conn and self.cur):
            return False
        self.create_table()
        return True

    def create_table(self: any) -> None:
        """
        create table
        """
        for table_name in self.table_list:
            if DBManager.judge_table_exist(self.cur, table_name):
                DBManager.drop_table(self.conn, table_name)
            table_map = "{0}Map".format(table_name)
            sql = DBManager.sql_create_general_table(table_map, table_name, self.TABLES_PATH)
            DBManager.execute_sql(self.conn, sql)

    def flush_communication_data_to_db(self, communication_info: dict, op_group_map: dict = None) -> None:
        """Write analyzed communication or matrix records into communication_analyzer.db."""
        if not self.conn:
            logging.warning("Database connection is not initialized for %s.", self.db_name)
            return
        if self.analyzer_type == "communication":
            time_data, band_data = self.get_op_data(communication_info, op_group_map=op_group_map)
            self.insert_data_to_db(DBNameConstant.TABLE_COMM_ANALYZER_TIME, time_data)
            self.insert_data_to_db(DBNameConstant.TABLE_COMM_ANALYZER_BAND, band_data)
        elif self.analyzer_type == "matrix":
            matrix_data = self.get_matrix_data(communication_info, op_group_map=op_group_map)
            self.insert_data_to_db(DBNameConstant.TABLE_COMM_ANALYZER_MATRIX, matrix_data)

    def _iter_valid_ops(self, raw_info: dict, op_group_map: dict = None):
        if not raw_info:
            logging.warning("The communication info is empty.")
            return
        for op_name, comm_info in raw_info.items():
            if op_name == StrConstant.TOTAL:
                continue
            op_parts = self._split_op_group(op_name, op_group_map)
            if op_parts is None:
                logging.error("invalid communication info format.")
                continue
            yield op_parts, comm_info

    def get_op_data(self, raw_info: dict, op_group_map: dict = None):
        time_data = []
        band_data = []
        for op_parts, comm_info in self._iter_valid_ops(raw_info, op_group_map):
            raw_time = comm_info.get(StrConstant.COMMUNICATION_TIME_INFO)
            if raw_time:
                time_data.append(self._build_time_row(op_parts, raw_time))
            if StrConstant.COMMUNICATION_BANDWIDTH_INFO in comm_info:
                band_data.extend(self._build_band_rows(op_parts, comm_info[StrConstant.COMMUNICATION_BANDWIDTH_INFO]))
        return time_data, band_data

    def get_matrix_data(self, raw_info: dict, op_group_map: dict = None):
        matrix_data = []
        for op_parts, comm_info in self._iter_valid_ops(raw_info, op_group_map):
            for connection, band_value in comm_info.items():
                parts = connection.split("-") if connection else []
                if len(parts) != 2 or not all(parts):
                    logging.error("invalid communication matrix info format.")
                    continue
                matrix_data.append([*op_parts, *parts, *(band_value.get(key) for key in self.MATRIX_COLUMNS)])
        return matrix_data
