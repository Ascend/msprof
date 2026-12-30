#!/usr/bin/python3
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

import os
import unittest
from unittest import mock

from common_func.constant import Constant
from common_func.db_name_constant import DBNameConstant
from msconfig.config_manager import ConfigManager
from msmodel.cluster_info.communication_analyzer_model import CommunicationAnalyzerModel

NAMESPACE = 'msmodel.cluster_info.communication_analyzer_model'


class TestCommunicationAnalyzerModel(unittest.TestCase):
    DIR_PATH = os.path.join(os.path.dirname(__file__), "analyze")
    communication_data = {
        "op_name@group_name": {
            "Communication Time Info": {
                "Start Timestamp(us)": 0.5,
                "Elapse Time(ms)": 0.5,
                "Transit Time(ms)": 0.1,
                "Wait Time(ms)": 0.5,
                "Synchronization Time(ms)": 0.0,
                "Idle Time(ms)": 0.5,
                "Wait Time Ratio": 0.2,
                "Synchronization Time Ratio": 0.0
            },
            "Communication Bandwidth Info": {
                "RDMA": {
                    "Transit Size(MB)": 0,
                    "Transit Time(ms)": 0,
                    "Bandwidth(GB/s)": 0,
                    "Large Packet Ratio": 0,
                    "Size Distribution": {}
                },
                "HCCS": {
                    "Transit Size(MB)": 0.1,
                    "Transit Time(ms)": 0.1,
                    "Bandwidth(GB/s)": 1.0,
                    "Large Packet Ratio": 0.0,
                    "Size Distribution": {"0.001024": [7, 0.1]}
                },
                "SDMA": {
                    "Transit Size(MB)": 0.1,
                    "Transit Time(ms)": 0.1,
                    "Bandwidth(GB/s)": 1.0,
                    "Large Packet Ratio": 0,
                    "Size Distribution": {}
                }
            }
        }
    }
    matrix_data = {
        "op_name@group_name": {
            "0-0": {
                "Transport Type": "LOCAL",
                "Transit Size(MB)": 0.1,
                "Transit Time(ms)": 0.2,
                "Bandwidth(GB/s)": 1.4
            },
            "0-7": {
                "Transport Type": "HCCS",
                "Transit Size(MB)": 0.3,
                "Transit Time(ms)": 0.4,
                "Bandwidth(GB/s)": 1.1
            },
            "0-6": {
                "Transport Type": "HCCS",
                "Transit Size(MB)": 0.5,
                "Transit Time(ms)": 0.6,
                "Bandwidth(GB/s)": 1.2
            }
        }
    }
    level0_communication_data = {
        "hcom_allReduce__1@group_name": {
            "Communication Time Info": {
                "Start Timestamp(us)": 1000.0,
                "Elapse Time(ms)": 2.0,
                "Transit Time(ms)": Constant.DEFAULT_INVALID_VALUE,
                "Wait Time(ms)": Constant.DEFAULT_INVALID_VALUE,
                "Synchronization Time(ms)": Constant.DEFAULT_INVALID_VALUE,
                "Idle Time(ms)": Constant.DEFAULT_INVALID_VALUE,
                "Wait Time Ratio": Constant.DEFAULT_INVALID_VALUE,
                "Synchronization Time Ratio": Constant.DEFAULT_INVALID_VALUE
            },
            "Communication Bandwidth Info": {}
        }
    }

    def test_get_band_info_handles_none_and_cancelling_values(self):
        model = CommunicationAnalyzerModel(
            self.DIR_PATH, [DBNameConstant.TABLE_COMM_ANALYZER_TIME, DBNameConstant.TABLE_COMM_ANALYZER_BAND]
        )
        raw = {
            "ZERO": {
                "Transit Size(MB)": None,
                "Transit Time(ms)": 0,
                "Bandwidth(GB/s)": None,
                "Large Packet Ratio": 0,
                "Size Distribution": {},
            },
            "NEG": {
                "Transit Size(MB)": -1.0,
                "Transit Time(ms)": 1.0,
                "Bandwidth(GB/s)": 0.0,
                "Large Packet Ratio": 0.0,
                "Size Distribution": {},
            },
        }
        _, rows = model.get_op_data({"op@g": {"Communication Bandwidth Info": raw}})
        self.assertEqual(rows, [["op", "g", "NEG", -1.0, 1.0, 0.0, 0.0, 0, 0, 0]])

    def test_flush_communication_data_to_db_when_analyzer_type_is_communication(self):
        with mock.patch("msmodel.interface.base_model.BaseModel.insert_data_to_db") as insert_mock:
            model = CommunicationAnalyzerModel(self.DIR_PATH,
                                               [DBNameConstant.TABLE_COMM_ANALYZER_TIME,
                                                DBNameConstant.TABLE_COMM_ANALYZER_BAND])
            model.conn = mock.MagicMock()
            model.flush_communication_data_to_db(self.communication_data)
        self.assertEqual(insert_mock.call_count, 2)
        self.assertEqual(insert_mock.call_args_list[0][0][0], DBNameConstant.TABLE_COMM_ANALYZER_TIME)
        self.assertEqual(insert_mock.call_args_list[1][0][0], DBNameConstant.TABLE_COMM_ANALYZER_BAND)

    def test_flush_communication_data_to_db_when_analyzer_type_is_communication_matrix(self):
        with mock.patch("msmodel.interface.base_model.BaseModel.insert_data_to_db") as insert_mock:
            model = CommunicationAnalyzerModel(self.DIR_PATH, [DBNameConstant.TABLE_COMM_ANALYZER_MATRIX])
            model.conn = mock.MagicMock()
            model.flush_communication_data_to_db(self.matrix_data)
        insert_mock.assert_called_once()
        self.assertEqual(insert_mock.call_args[0][0], DBNameConstant.TABLE_COMM_ANALYZER_MATRIX)
        self.assertEqual(len(insert_mock.call_args[0][1]), 3)

    def test_get_op_data_should_return_correct_result(self):
        op_name = "op_name"
        group_name = "group_name"
        expected_time = [[op_name, group_name, 0.5, 0.5, 0.1, 0.5, 0.0, 0.5]]
        expected_band = [
            [op_name, group_name, "HCCS", 0.1, 0.1, 1.0, 0.0, '0.001024', 7, 0.1],
            [op_name, group_name, "SDMA", 0.1, 0.1, 1.0, 0, 0, 0, 0]
        ]
        model = CommunicationAnalyzerModel(self.DIR_PATH,
                                           [DBNameConstant.TABLE_COMM_ANALYZER_TIME,
                                            DBNameConstant.TABLE_COMM_ANALYZER_BAND])
        time_result, band_result = model.get_op_data(self.communication_data)
        self.assertEqual(expected_time, time_result)
        self.assertEqual(expected_band, band_result)

    def test_get_op_data_should_return_none_when_input_is_none(self):
        model = CommunicationAnalyzerModel(self.DIR_PATH,
                                           [DBNameConstant.TABLE_COMM_ANALYZER_TIME,
                                            DBNameConstant.TABLE_COMM_ANALYZER_BAND])
        time_result, band_result = model.get_op_data(None)
        self.assertEqual([], time_result)
        self.assertEqual([], band_result)

    def test_get_op_data_should_keep_invalid_value_and_column_order_for_level0(self):
        expected_time_info = {
            "hccl_op_name": "hcom_allReduce__1",
            "group_name": "group_name",
            "start_timestamp": 1000.0,
            "elapse_time": 2.0,
            "transit_time": Constant.DEFAULT_INVALID_VALUE,
            "wait_time": Constant.DEFAULT_INVALID_VALUE,
            "synchronization_time": Constant.DEFAULT_INVALID_VALUE,
            "idle_time": Constant.DEFAULT_INVALID_VALUE,
        }
        model = CommunicationAnalyzerModel(self.DIR_PATH,
                                           [DBNameConstant.TABLE_COMM_ANALYZER_TIME,
                                            DBNameConstant.TABLE_COMM_ANALYZER_BAND])
        time_result, band_result = model.get_op_data(self.level0_communication_data)

        self.assertEqual(1, len(time_result))
        time_map = ConfigManager.get(ConfigManager.TABLES).items("CommAnalyzerTimeMap")
        # 校验 get_op_data 平铺出的行长度与表列数一致，避免 OpAnalysisType 新增字段后静默错列
        self.assertEqual(len(time_map), len(time_result[0]))
        for (column, _), value in zip(time_map, time_result[0]):
            self.assertEqual(expected_time_info[column], value)
        # level0 带宽信息为空字典，不应构造带宽行
        self.assertEqual([], band_result)

    def test_get_matrix_data_should_return_correct_result(self):
        op_name = "op_name"
        group_name = "group_name"
        expected_matrix = [
            [op_name, group_name, "0", "0", "LOCAL", 0.1, 0.2, 1.4],
            [op_name, group_name, "0", "7", "HCCS", 0.3, 0.4, 1.1],
            [op_name, group_name, "0", "6", "HCCS", 0.5, 0.6, 1.2]
        ]
        model = CommunicationAnalyzerModel(self.DIR_PATH, [DBNameConstant.TABLE_COMM_ANALYZER_MATRIX])
        matrix_result = model.get_matrix_data(self.matrix_data)
        self.assertEqual(expected_matrix, matrix_result)

    def test_get_matrix_data_should_return_none_when_input_is_none(self):
        model = CommunicationAnalyzerModel(self.DIR_PATH, [DBNameConstant.TABLE_COMM_ANALYZER_MATRIX])
        matrix_result = model.get_matrix_data(None)
        self.assertEqual([], matrix_result)

    def test_get_op_data_respects_explicit_keys_and_op_name_with_at(self):
        reordered = {
            "hcom@op@grp": {
                "Communication Time Info": {
                    "Idle Time(ms)": 0.4,
                    "Wait Time Ratio": 0.5,
                    "Synchronization Time(ms)": 0.1,
                    "Start Timestamp(us)": 10.0,
                    "Wait Time(ms)": 0.3,
                    "Transit Time(ms)": 0.2,
                    "Synchronization Time Ratio": 0.2,
                    "Elapse Time(ms)": 0.9,
                },
                "Communication Bandwidth Info": {
                    "HCCS": {
                        "Size Distribution": {"1.0": [2, 0.5]},
                        "Large Packet Ratio": 0.5,
                        "Bandwidth(GB/s)": 4.0,
                        "Transit Time(ms)": 0.5,
                        "Transit Size(MB)": 2.0,
                    },
                    "UB": {
                        "Size Distribution": None,
                        "Large Packet Ratio": None,
                        "Bandwidth(GB/s)": None,
                        "Transit Time(ms)": None,
                        "Transit Size(MB)": None,
                    },
                },
            }
        }
        model = CommunicationAnalyzerModel(
            self.DIR_PATH, [DBNameConstant.TABLE_COMM_ANALYZER_TIME, DBNameConstant.TABLE_COMM_ANALYZER_BAND]
        )
        time_res, band_res = model.get_op_data(reordered)
        self.assertEqual(time_res, [["hcom@op", "grp", 10.0, 0.9, 0.2, 0.3, 0.1, 0.4]])
        self.assertEqual(band_res, [["hcom@op", "grp", "HCCS", 2.0, 0.5, 4.0, 0.5, "1.0", 2, 0.5]])
        time_map = ConfigManager.get(ConfigManager.TABLES).items("CommAnalyzerTimeMap")
        band_map = ConfigManager.get(ConfigManager.TABLES).items("CommAnalyzerBandwidthMap")
        self.assertEqual(len(time_map), len(time_res[0]))
        self.assertEqual(len(band_map), len(band_res[0]))

    def test_flush_does_not_mutate_input_and_skips_total_entry(self):
        data = dict(self.communication_data)
        data["Total HCCL Operators"] = {
            "Communication Time Info": {"Start Timestamp(us)": 1.0, "Elapse Time(ms)": 9.0},
            "Communication Bandwidth Info": {},
        }
        model = CommunicationAnalyzerModel(
            self.DIR_PATH, [DBNameConstant.TABLE_COMM_ANALYZER_TIME, DBNameConstant.TABLE_COMM_ANALYZER_BAND]
        )
        model.conn = mock.MagicMock()
        with mock.patch("msmodel.interface.base_model.BaseModel.insert_data_to_db") as insert_mock:
            model.flush_communication_data_to_db(data)
        self.assertIn("Total HCCL Operators", data)
        time_call = insert_mock.call_args_list[0][0]
        self.assertEqual(time_call[0], DBNameConstant.TABLE_COMM_ANALYZER_TIME)
        self.assertEqual([r[0] for r in time_call[1]], ["op_name"])

    def test_get_matrix_data_skips_invalid_connection_and_total(self):
        bad_matrix = {
            "Total HCCL Operators": {"0-1": {}},
            "op@sub@grp": {
                "invalid_no_dash": {"Transport Type": "HCCS"},
                "0-1-2": {"Transport Type": "HCCS"},
                "0-1": {
                    "Bandwidth(GB/s)": 2.0,
                    "Transit Time(ms)": 0.5,
                    "Transit Size(MB)": 1.0,
                    "Transport Type": "HCCS",
                },
            },
        }
        model = CommunicationAnalyzerModel(self.DIR_PATH, [DBNameConstant.TABLE_COMM_ANALYZER_MATRIX])
        snapshot = dict(bad_matrix)
        result = model.get_matrix_data(bad_matrix)
        self.assertEqual(bad_matrix, snapshot)
        self.assertEqual(result, [["op@sub", "grp", "0", "1", "HCCS", 1.0, 0.5, 2.0]])
        matrix_map = ConfigManager.get(ConfigManager.TABLES).items("CommAnalyzerMatrixMap")
        self.assertEqual(len(matrix_map), len(result[0]))

    def test_flush_communication_data_to_db_returns_early_when_conn_is_none(self):
        model = CommunicationAnalyzerModel(
            self.DIR_PATH, [DBNameConstant.TABLE_COMM_ANALYZER_TIME, DBNameConstant.TABLE_COMM_ANALYZER_BAND]
        )
        self.assertIsNone(model.conn)
        with mock.patch("msmodel.interface.base_model.BaseModel.insert_data_to_db") as insert_mock:
            model.flush_communication_data_to_db(self.communication_data)
        insert_mock.assert_not_called()
