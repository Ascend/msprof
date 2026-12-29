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

import unittest
from unittest import mock

from common_func.constant import Constant
from common_func.info_conf_reader import InfoConfReader
from common_func.ms_constant.str_constant import StrConstant
from viewer.association.host_connect_device import FlowCategory
from viewer.association.host_connect_device import HostToDevice
from common_func.trace_view_header_constant import TraceViewHeaderConstant


NAMESPACE = "viewer.association.host_connect_device"


class TestHostToDevice(unittest.TestCase):
    def test_add_connect_line_api(self):
        api_data = [
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: "Node@launch",
                TraceViewHeaderConstant.TRACE_HEADER_PID: 228731802,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 2287318,
                TraceViewHeaderConstant.TRACE_HEADER_TS: 134524588477.77002,
                TraceViewHeaderConstant.TRACE_HEADER_DURATION: 390.26,
                TraceViewHeaderConstant.TRACE_HEADER_PH: "X",
                TraceViewHeaderConstant.TRACE_HEADER_ARGS: {
                    "Thread Id": 2287318, "Mode": "launch", "level": "node",
                    TraceViewHeaderConstant.TRACE_HEADER_ID: "0",
                    "item_id": "hcom_broadcast_", "connection_id": 19,
                }
            },
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: "Node@launch",
                TraceViewHeaderConstant.TRACE_HEADER_PID: 228731802,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 2290334,
                TraceViewHeaderConstant.TRACE_HEADER_TS: 134525368854.88,
                TraceViewHeaderConstant.TRACE_HEADER_DURATION: 12.6,
                TraceViewHeaderConstant.TRACE_HEADER_PH: "X",
                TraceViewHeaderConstant.TRACE_HEADER_ARGS: {
                    "Thread Id": 2290334, "Mode": "launch", "level": "node",
                    TraceViewHeaderConstant.TRACE_HEADER_ID: "0",
                    "item_id": "ApplyAdamW", "connection_id": 14983
                },
            },
        ]
        expected_data = api_data + [
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: "HostToDevice64355789963263",
                TraceViewHeaderConstant.TRACE_HEADER_PH: "s",
                TraceViewHeaderConstant.TRACE_HEADER_CAT: "HostToDevice",
                TraceViewHeaderConstant.TRACE_HEADER_ID: "64355789963263",
                TraceViewHeaderConstant.TRACE_HEADER_PID: 228731802,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 2290334,
                TraceViewHeaderConstant.TRACE_HEADER_TS: 134525368854.88
            }
        ]
        InfoConfReader()._info_json = {"devices": 0}
        with mock.patch(NAMESPACE + '.HostToDevice.get_node_tasks',
                        return_value={(4, 33573, 23): (2287318, 4294967295), (4, 33574, 23): (2287318, 4294967295)}), \
                mock.patch(NAMESPACE + ".HostToDevice.get_hccl_op_connection_ids", return_value={14983}), \
                mock.patch(NAMESPACE + ".HostToDevice.get_connection_id_to_context_ids_mapping",
                           return_value={14983: [4294967295]}):
            InfoConfReader()._info_json = {"devices": 0}
            connection = HostToDevice("")
            connection.add_connect_line(api_data, "api")
            self.assertEqual(api_data, expected_data)

    def test_add_connect_line_task_time(self):
        InfoConfReader()._local_time_offset = 10.0
        InfoConfReader()._host_local_time_offset = 10.0
        task_time_data = [
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: "SDMA",
                TraceViewHeaderConstant.TRACE_HEADER_PID: 3,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 11,
                TraceViewHeaderConstant.TRACE_HEADER_TS: 134524588800.38,
                TraceViewHeaderConstant.TRACE_HEADER_DURATION: 0.74,
                TraceViewHeaderConstant.TRACE_HEADER_PH: "X",
                TraceViewHeaderConstant.TRACE_HEADER_ARGS: {
                    "Task Type": "SDMA", "Physic Stream Id": 11, "Task Id": 4043,
                    "Batch Id": 0, "Subtask Id": 0, "connection_id": 19,
                }
            },
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: "ApplyAdamW",
                TraceViewHeaderConstant.TRACE_HEADER_PID: 3,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 4,
                TraceViewHeaderConstant.TRACE_HEADER_TS: 134525368863,
                TraceViewHeaderConstant.TRACE_HEADER_DURATION: 31.92,
                TraceViewHeaderConstant.TRACE_HEADER_PH: "X",
                TraceViewHeaderConstant.TRACE_HEADER_ARGS: {
                    "Task Type": "AI_CORE", "Physic Stream Id": 4, "Task Id": 33573,
                    "Batch Id": 23, "Subtask Id": 4294967295, "connection_id": 14983
                },
            },
        ]
        connection_id = (0 << 80) + (4 << 64) + (33573 << 48) + (23 << 32) + 4294967295
        expected_data = task_time_data + [
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: f"HostToDevice{connection_id}",
                TraceViewHeaderConstant.TRACE_HEADER_PH: "s",
                TraceViewHeaderConstant.TRACE_HEADER_CAT: "HostToDevice",
                TraceViewHeaderConstant.TRACE_HEADER_ID: str(connection_id),
                TraceViewHeaderConstant.TRACE_HEADER_PID: 3,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 2287318,
                TraceViewHeaderConstant.TRACE_HEADER_TS: "34789457752.030"
            },
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: f"HostToDevice{connection_id}",
                TraceViewHeaderConstant.TRACE_HEADER_PH: "f",
                TraceViewHeaderConstant.TRACE_HEADER_ID: str(connection_id),
                TraceViewHeaderConstant.TRACE_HEADER_TS: 134525368863,
                TraceViewHeaderConstant.TRACE_HEADER_CAT: "HostToDevice",
                TraceViewHeaderConstant.TRACE_HEADER_PID: 3,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 4,
                TraceViewHeaderConstant.TRACE_HEADER_BP: "e"
            },
        ]
        with mock.patch(NAMESPACE + '.HostToDevice.get_node_tasks',
                        return_value={(0, 4, 33573, 23): (2287318, 4294967295)}), \
                mock.patch(NAMESPACE + ".HostToDevice.get_cann_pid", return_value=3), \
                mock.patch(NAMESPACE + ".HostToDevice.get_connection_id_to_context_ids_mapping",
                           return_value={14983: [4294967295]}):
            InfoConfReader()._info_json = {"devices": 0}
            InfoConfReader()._host_freq = 123456
            connection = HostToDevice("")
            connection.add_connect_line(task_time_data, "task_time")
            self.assertEqual(task_time_data, task_time_data)

            connection.exist_api = True
            connection.add_connect_line(task_time_data, "task_time")
            self.assertEqual(task_time_data, expected_data)
    
    def test_add_connect_line_should_add_one_line_when_data_is_acl_event(self):
        InfoConfReader()._local_time_offset = 10.0
        InfoConfReader()._host_local_time_offset = 10.0
        acl_event_data = [
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: "EVENT_RECORD",
                TraceViewHeaderConstant.TRACE_HEADER_PID: 3,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 11,
                TraceViewHeaderConstant.TRACE_HEADER_TS: 134524588800,
                TraceViewHeaderConstant.TRACE_HEADER_DURATION: 0.74,
                TraceViewHeaderConstant.TRACE_HEADER_PH: "X",
                TraceViewHeaderConstant.TRACE_HEADER_ARGS: {
                    "Task Type": "EVENT_RECORD", "Physic Stream Id": 11, "Task Id": 4043,
                    "Batch Id": 0, "Subtask Id": 4294967295, "connection_id": 19,
                }
            },
        ]
        connection_id = (0 << 80) + (11 << 64) + (4043 << 48) + (0 << 32) + 4294967295
        expected_data = acl_event_data + [
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: f"HostToDevice{connection_id}",
                TraceViewHeaderConstant.TRACE_HEADER_PH: "s",
                TraceViewHeaderConstant.TRACE_HEADER_CAT: "HostToDevice",
                TraceViewHeaderConstant.TRACE_HEADER_ID: str(connection_id),
                TraceViewHeaderConstant.TRACE_HEADER_PID: 3,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 11,
                TraceViewHeaderConstant.TRACE_HEADER_TS: "134524588600"
            },
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: f"HostToDevice{connection_id}",
                TraceViewHeaderConstant.TRACE_HEADER_PH: "f",
                TraceViewHeaderConstant.TRACE_HEADER_ID: str(connection_id),
                TraceViewHeaderConstant.TRACE_HEADER_TS: 134524588800,
                TraceViewHeaderConstant.TRACE_HEADER_CAT: "HostToDevice",
                TraceViewHeaderConstant.TRACE_HEADER_PID: 3,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 11,
                TraceViewHeaderConstant.TRACE_HEADER_BP: "e"
            },
        ]
        data = {
            TraceViewHeaderConstant.TRACE_HEADER_NAME: "AscendCL@aclrtRecordEvent",
                TraceViewHeaderConstant.TRACE_HEADER_PID: 3,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 11,
                TraceViewHeaderConstant.TRACE_HEADER_TS: '134524588600',
                TraceViewHeaderConstant.TRACE_HEADER_DURATION: 0.74,
                TraceViewHeaderConstant.TRACE_HEADER_PH: "X",
                TraceViewHeaderConstant.TRACE_HEADER_ARGS: {
                    "Thread Id": "11", "Mode": 'ACL_RTS', "level": 'acl',
                    "id": 'aclrtRecordEvent', "item_id": 0, "connection_id": 19,
                }
        }
        with mock.patch(NAMESPACE + ".HostToDevice.get_cann_pid", return_value=3):
            InfoConfReader()._info_json = {"devices": 0}
            InfoConfReader()._host_freq = 123456
            connection = HostToDevice("")
            connection._acl_event_apis[19] = data
            connection.add_connect_line(acl_event_data, "task_time")
            self.assertEqual(acl_event_data, acl_event_data)
 
            connection.exist_api = True
            connection.add_connect_line(acl_event_data, "task_time")
            self.assertEqual(acl_event_data, expected_data)

    def test_add_connect_line_hccl(self):
        hccl_data = [
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: "hcom_broadcast__072_0",
                TraceViewHeaderConstant.TRACE_HEADER_PID: 228731811,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 0,
                TraceViewHeaderConstant.TRACE_HEADER_TS: 134524588800.38,
                TraceViewHeaderConstant.TRACE_HEADER_DURATION: 0.74,
                TraceViewHeaderConstant.TRACE_HEADER_ARGS: {"connection_id": 19},
                TraceViewHeaderConstant.TRACE_HEADER_PH: "X",
            },
        ]
        expected_data = hccl_data + [
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: "HostToDevice81604378623",
                TraceViewHeaderConstant.TRACE_HEADER_PH: "f",
                TraceViewHeaderConstant.TRACE_HEADER_ID: "81604378623",
                TraceViewHeaderConstant.TRACE_HEADER_TS: 134524588800.38,
                TraceViewHeaderConstant.TRACE_HEADER_CAT: "HostToDevice",
                TraceViewHeaderConstant.TRACE_HEADER_PID: 228731811,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 0,
                TraceViewHeaderConstant.TRACE_HEADER_BP: "e"
            },
        ]
        with mock.patch(NAMESPACE + '.HostToDevice.get_node_tasks', return_value={(4, 33573, 23), (4, 33574, 23)}), \
                mock.patch(NAMESPACE + ".HostToDevice.get_connection_id_to_context_ids_mapping",
                           return_value={14983: [4294967295]}):
            InfoConfReader()._info_json = {"devices": 0}
            connection = HostToDevice("")
            connection.add_connect_line(hccl_data, "communication")
            self.assertEqual(hccl_data, expected_data)

    def test_add_connect_line_should_add_two_line_when_input_one_node_has_two_task(self):
        InfoConfReader()._local_time_offset = 10.0
        InfoConfReader()._host_local_time_offset = 10.0
        task_time_data = [
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: "Task1",
                TraceViewHeaderConstant.TRACE_HEADER_PID: 3,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 4,
                TraceViewHeaderConstant.TRACE_HEADER_TS: "134525368863",
                TraceViewHeaderConstant.TRACE_HEADER_DURATION: 10, 
                TraceViewHeaderConstant.TRACE_HEADER_PH: "X",
                TraceViewHeaderConstant.TRACE_HEADER_ARGS: {
                    "Task Type": "AI_CORE", "Physic Stream Id": 4, "Task Id": 33573,
                    "Batch Id": 23, "Subtask Id": 1, "connection_id": 14983
                },
            },
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: "Task2",
                TraceViewHeaderConstant.TRACE_HEADER_PID: 3,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 4,
                TraceViewHeaderConstant.TRACE_HEADER_TS: "134525369863",
                TraceViewHeaderConstant.TRACE_HEADER_DURATION: 20,
                TraceViewHeaderConstant.TRACE_HEADER_PH: "X",
                TraceViewHeaderConstant.TRACE_HEADER_ARGS: {
                    "Task Type": "AI_CORE", "Physic Stream Id": 4, "Task Id": 33574,
                    "Batch Id": 23, "Subtask Id": 2, "connection_id": 14983
                },
            },
        ]
        task1_conn_id = (0 << 80) + (4 << 64) + (33573 << 48) + (23 << 32) + 1
        task2_conn_id = (0 << 80) + (4 << 64) + (33574 << 48) + (23 << 32) + 2
        expected_data = task_time_data + [
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: f"HostToDevice{task1_conn_id}",
                TraceViewHeaderConstant.TRACE_HEADER_PH: "s",
                TraceViewHeaderConstant.TRACE_HEADER_CAT: "HostToDevice",
                TraceViewHeaderConstant.TRACE_HEADER_ID: str(task1_conn_id),
                TraceViewHeaderConstant.TRACE_HEADER_PID: 3,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 2287318,
                TraceViewHeaderConstant.TRACE_HEADER_TS: "81000528.403"
            },
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: f"HostToDevice{task1_conn_id}",
                TraceViewHeaderConstant.TRACE_HEADER_PH: "f",
                TraceViewHeaderConstant.TRACE_HEADER_ID: str(task1_conn_id),
                TraceViewHeaderConstant.TRACE_HEADER_TS: "134525368863",
                TraceViewHeaderConstant.TRACE_HEADER_CAT: "HostToDevice",
                TraceViewHeaderConstant.TRACE_HEADER_PID: 3,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 4,
                TraceViewHeaderConstant.TRACE_HEADER_BP: "e"
            },
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: f"HostToDevice{task2_conn_id}",
                TraceViewHeaderConstant.TRACE_HEADER_PH: "s",
                TraceViewHeaderConstant.TRACE_HEADER_CAT: "HostToDevice",
                TraceViewHeaderConstant.TRACE_HEADER_ID: str(task2_conn_id),
                TraceViewHeaderConstant.TRACE_HEADER_PID: 3,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 2287318,
                TraceViewHeaderConstant.TRACE_HEADER_TS: "162001046.807"
            },
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: f"HostToDevice{task2_conn_id}",
                TraceViewHeaderConstant.TRACE_HEADER_PH: "f",
                TraceViewHeaderConstant.TRACE_HEADER_ID: str(task2_conn_id),
                TraceViewHeaderConstant.TRACE_HEADER_TS: "134525369863",
                TraceViewHeaderConstant.TRACE_HEADER_CAT: "HostToDevice",
                TraceViewHeaderConstant.TRACE_HEADER_PID: 3,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 4,
                TraceViewHeaderConstant.TRACE_HEADER_BP: "e"
            },
        ]

        with mock.patch(NAMESPACE + '.HostToDevice.get_node_tasks',
                        return_value={(0, 4, 33573, 23): (2287318, 10000000),
                                      (0, 4, 33574, 23): (2287318, 20000000)}), \
                mock.patch(NAMESPACE + ".HostToDevice.get_cann_pid", return_value=3):
            InfoConfReader()._info_json = {"devices": 0}
            InfoConfReader()._host_freq = 123456
            connection = HostToDevice("")
            connection.add_connect_line(task_time_data, "task_time")
            self.assertEqual(task_time_data, task_time_data)

            connection.exist_api = True
            connection.add_connect_line(task_time_data, "task_time")
            self.assertEqual(task_time_data, expected_data)

    def test_add_msproftx_ex_start_points_with_valid_data_in_host_dir(self):
        msproftx_data = [
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: "test",
                TraceViewHeaderConstant.TRACE_HEADER_PID: 0,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 0,
                TraceViewHeaderConstant.TRACE_HEADER_TS: 134524588477.77002,
                TraceViewHeaderConstant.TRACE_HEADER_DURATION: 0.0,
                TraceViewHeaderConstant.TRACE_HEADER_PH: "X",
                TraceViewHeaderConstant.TRACE_HEADER_ARGS: {
                    "mark_id": 0, "event_type": 'marker_ex'
                }
            }
        ]
        expected_data = msproftx_data + [
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: f'MsTx_0',
                TraceViewHeaderConstant.TRACE_HEADER_PH: 's',
                TraceViewHeaderConstant.TRACE_HEADER_ID: '0',
                TraceViewHeaderConstant.TRACE_HEADER_TS: 134524588477.77002,
                TraceViewHeaderConstant.TRACE_HEADER_CAT: 'MsTx',
                TraceViewHeaderConstant.TRACE_HEADER_PID: 0,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 0,
                TraceViewHeaderConstant.TRACE_HEADER_BP: 'e',
            }
        ]
        connection = HostToDevice("")
        connection.add_connect_line(msproftx_data, "msprof_tx")
        self.assertEqual(msproftx_data, expected_data)

    def test_add_msproftx_ex_start_points_with_invalid_data_in_host_dir(self):
        msproftx_data = []
        connection = HostToDevice("PROF_XXX/host")
        connection.add_connect_line(msproftx_data, "msprof_tx")
        self.assertEqual(msproftx_data, [])

    def test_get_cann_pid(self):
        InfoConfReader()._info_json = {TraceViewHeaderConstant.TRACE_HEADER_PID: 123}
        cann_pid = HostToDevice.get_cann_pid()
        self.assertEqual(cann_pid, 126207)

    def test_get_hccl_op_connection_ids(self):
        with mock.patch("common_func.msvp_common.path_check", return_value=False):
            connection = HostToDevice("")
            ret = connection.get_hccl_op_connection_ids()
            self.assertEqual(ret, set())

    def test_add_model_execute_connection_data_should_generate_start_and_end(self):
        InfoConfReader()._info_json = {"devices": 0}
        task_time_data = [
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: "MODEL_EXECUTE",
                TraceViewHeaderConstant.TRACE_HEADER_PID: 3971926464,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 46,
                TraceViewHeaderConstant.TRACE_HEADER_TS: 1784973685564085.895,
                TraceViewHeaderConstant.TRACE_HEADER_DURATION: 3.28,
                TraceViewHeaderConstant.TRACE_HEADER_PH: "X",
                TraceViewHeaderConstant.TRACE_HEADER_ARGS: {
                    "Task Type": "MODEL_EXECUTE", "Physic Stream Id": 46, "Task Id": 33024,
                    "Batch Id": 0, "Subtask Id": 4294967295, "connection_id": 251178,
                },
            }
        ]
        model_execute_apis = {
            251178: {
                TraceViewHeaderConstant.TRACE_HEADER_PID: 3971926271,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 3878834,
                TraceViewHeaderConstant.TRACE_HEADER_TS: 1784973685563984.540,
            }
        }
        added_ids = set()
        HostToDevice.add_model_execute_connection_data(task_time_data, 999, model_execute_apis, added_ids)
        flow_id = 251178 << 32
        expected = [
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: f'{FlowCategory.GRAPH.get_flow_name()}{flow_id}',
                TraceViewHeaderConstant.TRACE_HEADER_PH: 's',
                TraceViewHeaderConstant.TRACE_HEADER_CAT: FlowCategory.GRAPH.get_flow_name(),
                TraceViewHeaderConstant.TRACE_HEADER_ID: str(flow_id),
                TraceViewHeaderConstant.TRACE_HEADER_PID: 999,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 3878834,
                TraceViewHeaderConstant.TRACE_HEADER_TS: 1784973685563984.540,
            },
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: f'{FlowCategory.GRAPH.get_flow_name()}{flow_id}',
                TraceViewHeaderConstant.TRACE_HEADER_PH: 'f',
                TraceViewHeaderConstant.TRACE_HEADER_CAT: FlowCategory.GRAPH.get_flow_name(),
                TraceViewHeaderConstant.TRACE_HEADER_ID: str(flow_id),
                TraceViewHeaderConstant.TRACE_HEADER_TS: 1784973685564085.895,
                TraceViewHeaderConstant.TRACE_HEADER_PID: 3971926464,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 46,
                TraceViewHeaderConstant.TRACE_HEADER_BP: 'e',
            },
        ]
        self.assertEqual(task_time_data[1:], expected)
        self.assertEqual(added_ids, {flow_id})

    def test_add_model_execute_connection_data_should_skip_duplicated_flow(self):
        InfoConfReader()._info_json = {"devices": 0}
        task_time_data = [
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: "MODEL_EXECUTE",
                TraceViewHeaderConstant.TRACE_HEADER_PID: 1,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 2,
                TraceViewHeaderConstant.TRACE_HEADER_TS: 100.0,
                TraceViewHeaderConstant.TRACE_HEADER_PH: "X",
                TraceViewHeaderConstant.TRACE_HEADER_ARGS: {
                    "Task Type": "MODEL_EXECUTE", "Physic Stream Id": 2, "Task Id": 3,
                    "Batch Id": 0, "Subtask Id": 4294967295, "connection_id": 100,
                },
            }
        ]
        model_execute_apis = {100: {TraceViewHeaderConstant.TRACE_HEADER_TID: 5,
                                    TraceViewHeaderConstant.TRACE_HEADER_TS: 50.0}}
        added_ids = {100 << 32}
        HostToDevice.add_model_execute_connection_data(task_time_data, 0, model_execute_apis, added_ids)
        self.assertEqual(len(task_time_data), 1)

    def test_add_model_execute_connection_data_should_skip_unknown_connection_id(self):
        task_time_data = [
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: "MODEL_EXECUTE",
                TraceViewHeaderConstant.TRACE_HEADER_PID: 1,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 2,
                TraceViewHeaderConstant.TRACE_HEADER_TS: 100.0,
                TraceViewHeaderConstant.TRACE_HEADER_PH: "X",
                TraceViewHeaderConstant.TRACE_HEADER_ARGS: {
                    "Task Type": "MODEL_EXECUTE", "connection_id": 999,
                },
            },
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: "MODEL_EXECUTE",
                TraceViewHeaderConstant.TRACE_HEADER_PID: 1,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 2,
                TraceViewHeaderConstant.TRACE_HEADER_TS: 100.0,
                TraceViewHeaderConstant.TRACE_HEADER_PH: "X",
                TraceViewHeaderConstant.TRACE_HEADER_ARGS: {},
            },
        ]
        HostToDevice.add_model_execute_connection_data(task_time_data, 0, {}, set())
        self.assertEqual(len(task_time_data), 2)

    def test_add_task_connection_data_should_skip_model_execute_task(self):
        task_time_data = [
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: "MODEL_EXECUTE",
                TraceViewHeaderConstant.TRACE_HEADER_PID: 1,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 2,
                TraceViewHeaderConstant.TRACE_HEADER_TS: 100.0,
                TraceViewHeaderConstant.TRACE_HEADER_PH: "X",
                TraceViewHeaderConstant.TRACE_HEADER_ARGS: {
                    "Task Type": "MODEL_EXECUTE", "Physic Stream Id": 2, "Task Id": 3,
                    "Batch Id": 0, "Subtask Id": 4294967295, "connection_id": 100,
                },
            }
        ]
        HostToDevice.add_task_connection_data(task_time_data, 0, {}, 0, {})
        self.assertEqual(len(task_time_data), 1)

    def test_get_acl_event_trace_should_collect_model_execute_api(self):
        api_data = [
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: "AscendCL@aclmdlRIExecuteAsync",
                TraceViewHeaderConstant.TRACE_HEADER_ARGS: {"connection_id": 251178},
            },
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: "AscendCL@aclrtRecordEvent",
                TraceViewHeaderConstant.TRACE_HEADER_ARGS: {"connection_id": 1234},
            },
        ]
        connection = HostToDevice("")
        connection.get_acl_event_trace(api_data)
        self.assertIn(251178, connection._model_execute_apis)
        self.assertIn(1234, connection._acl_event_apis)

    def test_get_connection_id_to_context_ids_mapping_should_skip_model_execute(self):
        ascend_tasks = [
            (1, 2, 0, 0, 100, "MODEL_EXECUTE"),
            (1, 3, 0, 4294967295, 200, "KERNEL_AICORE"),
        ]
        with mock.patch(NAMESPACE + ".path_check", return_value=True), \
                mock.patch(NAMESPACE + ".ViewModel") as view_model:
            view_model.return_value.get_sql_data.return_value = ascend_tasks
            connection = HostToDevice("")
            result = connection.get_connection_id_to_context_ids_mapping({(0, 1, 3, 0): (1, 2)}, 0)
            self.assertNotIn(100, result)
            self.assertIn(200, result)

    def test_add_model_execute_connection_data_should_return_when_traces_is_not_list(self):
        HostToDevice.add_model_execute_connection_data(None, 0, {}, set())
        HostToDevice.add_model_execute_connection_data("invalid", 0, {}, set())

    def test_add_model_execute_connection_data_should_skip_kernel_trace_with_same_connection_id(self):
        """同一 connection_id 上 kernel trace 先到，不应抢占 flow id，只有 MODEL_EXECUTE 才连线"""
        InfoConfReader()._info_json = {"devices": 0}
        task_time_data = [
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: "aclnnMul_MulAiCore_Mul",
                TraceViewHeaderConstant.TRACE_HEADER_PID: 100,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 11,
                TraceViewHeaderConstant.TRACE_HEADER_TS: 200.0,
                TraceViewHeaderConstant.TRACE_HEADER_PH: "X",
                TraceViewHeaderConstant.TRACE_HEADER_ARGS: {
                    "Task Type": "AI_CORE", "Physic Stream Id": 11, "Task Id": 1,
                    "Batch Id": 0, "Subtask Id": 4294967295, "connection_id": 300,
                },
            },
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: "MODEL_EXECUTE",
                TraceViewHeaderConstant.TRACE_HEADER_PID: 100,
                TraceViewHeaderConstant.TRACE_HEADER_TID: 46,
                TraceViewHeaderConstant.TRACE_HEADER_TS: 210.0,
                TraceViewHeaderConstant.TRACE_HEADER_PH: "X",
                TraceViewHeaderConstant.TRACE_HEADER_ARGS: {
                    "Task Type": "MODEL_EXECUTE", "Physic Stream Id": 46, "Task Id": 2,
                    "Batch Id": 0, "Subtask Id": 4294967295, "connection_id": 300,
                },
            },
        ]
        model_execute_apis = {300: {TraceViewHeaderConstant.TRACE_HEADER_TID: 7,
                                    TraceViewHeaderConstant.TRACE_HEADER_TS: 100.0}}
        added_ids = set()
        HostToDevice.add_model_execute_connection_data(task_time_data, 999, model_execute_apis, added_ids)
        flows = [t for t in task_time_data if t.get("ph") in ("s", "f")]
        self.assertEqual(2, len(flows))
        end = [f for f in flows if f["ph"] == "f"][0]
        # 终点必须落在 MODEL_EXECUTE task 上（tid 46 / ts 210.0），不能是 kernel 的 tid 11 / ts 200.0
        self.assertEqual(46, end[TraceViewHeaderConstant.TRACE_HEADER_TID])
        self.assertEqual(210.0, end[TraceViewHeaderConstant.TRACE_HEADER_TS])

    def test_get_acl_event_trace_should_skip_invalid_connection_id(self):
        """connection_id 缺失或非法时不应写入 _model_execute_apis"""
        api_data = [
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: "AscendCL@aclmdlRIExecuteAsync",
                TraceViewHeaderConstant.TRACE_HEADER_ARGS: {},
            },
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: "AscendCL@aclmdlRIExecuteAsync",
                TraceViewHeaderConstant.TRACE_HEADER_ARGS: {"connection_id": None},
            },
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: "AscendCL@aclmdlRIExecuteAsync",
                TraceViewHeaderConstant.TRACE_HEADER_ARGS: {"connection_id": Constant.DEFAULT_INVALID_VALUE},
            },
            {
                TraceViewHeaderConstant.TRACE_HEADER_NAME: "AscendCL@aclmdlRIExecuteAsync",
                TraceViewHeaderConstant.TRACE_HEADER_ARGS: {"connection_id": 251178},
            },
        ]
        connection = HostToDevice("")
        connection.get_acl_event_trace(api_data)
        # 只有合法的 connection_id 入表，且不包含 None / -1 键
        self.assertEqual([251178], list(connection._model_execute_apis.keys()))


class TestHostToDeviceDpu(unittest.TestCase):
    """DPU 通信算子与 device 侧 HCCL 小算子之间的连线（HostToDevice(DPU)）"""

    @staticmethod
    def _make_dpu_hccl_trace(ts, notify_id="70000", aicpu_task_id=100, device_id=0):
        return {
            TraceViewHeaderConstant.TRACE_HEADER_NAME: "hcom_allReduce__072_0",
            TraceViewHeaderConstant.TRACE_HEADER_PID: 5,
            TraceViewHeaderConstant.TRACE_HEADER_TID: 3,
            TraceViewHeaderConstant.TRACE_HEADER_TS: ts,
            TraceViewHeaderConstant.TRACE_HEADER_PH: "X",
            TraceViewHeaderConstant.TRACE_HEADER_ARGS: {
                "AI CPU Device Id": device_id,
                "AI CPU Task Id": aicpu_task_id,
                "Notify Id": notify_id,
            },
        }

    @staticmethod
    def _make_dpu_task_trace(ts):
        return {
            TraceViewHeaderConstant.TRACE_HEADER_NAME: "SDMA",
            TraceViewHeaderConstant.TRACE_HEADER_PID: 5,
            TraceViewHeaderConstant.TRACE_HEADER_TID: 4,
            TraceViewHeaderConstant.TRACE_HEADER_TS: ts,
            TraceViewHeaderConstant.TRACE_HEADER_PH: "X",
            TraceViewHeaderConstant.TRACE_HEADER_ARGS: {
                "Task Type": "SDMA",
                "Physic Stream Id": 1,
                "Task Id": 2,
            },
        }

    @staticmethod
    def _make_hccl_task_trace(ts, notify_id="70000", stream_id=5, task_id=6):
        return {
            TraceViewHeaderConstant.TRACE_HEADER_NAME: "hcom_allReduce__072_0",
            TraceViewHeaderConstant.TRACE_HEADER_PID: 8,
            TraceViewHeaderConstant.TRACE_HEADER_TID: 6,
            TraceViewHeaderConstant.TRACE_HEADER_TS: ts,
            TraceViewHeaderConstant.TRACE_HEADER_PH: "X",
            TraceViewHeaderConstant.TRACE_HEADER_ARGS: {
                "stream id": stream_id,
                "task id": task_id,
                "notify_id": notify_id,
            },
        }

    @staticmethod
    def _get_flow_events(traces, phase):
        return [trace for trace in traces if trace.get(TraceViewHeaderConstant.TRACE_HEADER_PH) == phase]

    def _mock_dpu_db(
        self,
        dpu_hccl_data=(),
        aicpu_master_tasks=(),
        master_op_data=(),
        task_notify_data=(),
        db_exists=True,
    ):
        """
        构造 DPU 连线依赖的三个 ViewModel 的 mock，避免 UT 依赖真实 sqlite 文件

        :param dpu_hccl_data: DPUHcclTrack 行 [(npu_device_id, aicpu_task_id, notify_id, start_time)]
        :param aicpu_master_tasks: AicpuMasterStreamHcclTask 行，需带 aicpu_task_id/stream_id/task_id/batch_id
        :param master_op_data: 主流水 is_master=1 行 [(stream_id, task_id, batch_id, op_id)]
        :param task_notify_data: 通信小算子行 [(op_id, iter_id, stream_id, task_id, notify_id)]
        :param db_exists: 为 False 时模拟库或表缺失
        :return: 可用于 with 的 patch 上下文
        """
        aicpu_op_index = {}
        task_op_index = {
            (stream_id, task_id, batch_id): op_id for stream_id, task_id, batch_id, op_id in master_op_data
        }
        for data in aicpu_master_tasks:
            op_id = task_op_index.get((data.stream_id, data.task_id, data.batch_id))
            if op_id is not None:
                aicpu_op_index.setdefault(data.aicpu_task_id, set()).add(op_id)
        trace_flow_index = {}
        for op_id, iter_id, stream_id, task_id, notify_id in task_notify_data:
            notify_id = int(notify_id)
            if not HostToDevice.DPU_NOTIFY_ID_MIN < notify_id <= HostToDevice.DPU_NOTIFY_ID_MAX:
                continue
            trace_flow_index.setdefault((stream_id, task_id, notify_id), []).append(
                ((op_id, iter_id), f'{op_id}-{iter_id}-{notify_id}'))
        for candidates in trace_flow_index.values():
            candidates.sort(key=lambda item: item[0])
        dpu_model = mock.MagicMock()
        dpu_model.__enter__.return_value.check_db.return_value = db_exists
        dpu_model.__enter__.return_value.get_dpu_hccl_task_data.return_value = dpu_hccl_data
        if not db_exists:
            aicpu_op_index, trace_flow_index = {}, {}
        return mock.patch.multiple(
            NAMESPACE,
            path_check=mock.Mock(return_value=True),
            KfcInfoViewModel=mock.Mock(get_aicpu_op_index=mock.Mock(return_value=aicpu_op_index)),
            HcclViewModel=mock.Mock(get_hccl_notify_flow_index=mock.Mock(return_value=trace_flow_index)),
            DPUTaskViewModel=mock.Mock(return_value=dpu_model),
        )

    def test_flow_category_dpu_should_return_dpu_flow_name(self):
        self.assertEqual("HostToDevice(DPU)", FlowCategory.DPU.get_flow_name())
        self.assertEqual("HostToDevice", FlowCategory.DEFAULT.get_flow_name())

    def test_add_connect_line_dpu_should_pair_start_and_end_flow(self):
        """dpu 通信行与小算子行按 (aicpu_task_id, notify_id) 配对，两侧 flow id 必须一致"""
        InfoConfReader()._info_json = {"devices": 0}
        dpu_traces = [self._make_dpu_hccl_trace(1000)]
        hccl_traces = [self._make_hccl_task_trace(5000)]
        with self._mock_dpu_db(
            dpu_hccl_data=[(0, 100, "70000", 1000)],
            aicpu_master_tasks=[mock.Mock(aicpu_task_id=100, stream_id=11, task_id=22, batch_id=0)],
            master_op_data=[(11, 22, 0, 1)],
            task_notify_data=[(1, 1, 5, 6, "70000")],
        ), \
                mock.patch(NAMESPACE + ".HostToDevice.get_node_tasks", return_value={}):
            start_connection = HostToDevice("")
            start_connection.add_connect_line(dpu_traces, "dpu")
            end_connection = HostToDevice("")
            end_connection.add_connect_line(hccl_traces, "communication")

        self.assertEqual(2, len(dpu_traces))
        start = dpu_traces[-1]
        self.assertEqual("HostToDevice(DPU)1-1-70000", start[TraceViewHeaderConstant.TRACE_HEADER_NAME])
        self.assertEqual("s", start[TraceViewHeaderConstant.TRACE_HEADER_PH])
        self.assertEqual("HostToDevice(DPU)", start[TraceViewHeaderConstant.TRACE_HEADER_CAT])
        self.assertEqual("1-1-70000", start[TraceViewHeaderConstant.TRACE_HEADER_ID])
        self.assertEqual(1000, start[TraceViewHeaderConstant.TRACE_HEADER_TS])
        self.assertEqual(5, start[TraceViewHeaderConstant.TRACE_HEADER_PID])
        self.assertEqual(3, start[TraceViewHeaderConstant.TRACE_HEADER_TID])

        self.assertEqual(2, len(hccl_traces))
        end = hccl_traces[-1]
        self.assertEqual("HostToDevice(DPU)1-1-70000", end[TraceViewHeaderConstant.TRACE_HEADER_NAME])
        self.assertEqual("f", end[TraceViewHeaderConstant.TRACE_HEADER_PH])
        self.assertEqual("HostToDevice(DPU)", end[TraceViewHeaderConstant.TRACE_HEADER_CAT])
        self.assertEqual("1-1-70000", end[TraceViewHeaderConstant.TRACE_HEADER_ID])
        self.assertEqual(5000, end[TraceViewHeaderConstant.TRACE_HEADER_TS])
        self.assertEqual(8, end[TraceViewHeaderConstant.TRACE_HEADER_PID])
        self.assertEqual(6, end[TraceViewHeaderConstant.TRACE_HEADER_TID])
        self.assertEqual("e", end[TraceViewHeaderConstant.TRACE_HEADER_BP])
        self.assertEqual(start[TraceViewHeaderConstant.TRACE_HEADER_ID], end[TraceViewHeaderConstant.TRACE_HEADER_ID])

    def test_add_connect_line_dpu_should_skip_notify_id_out_of_range(self):
        """notify id 不在 (65535, 4294967295] 区间时不连线"""
        InfoConfReader()._info_json = {"devices": 0}
        dpu_traces = [self._make_dpu_hccl_trace(1000, notify_id="200")]
        hccl_traces = [self._make_hccl_task_trace(5000, notify_id="200")]
        with self._mock_dpu_db(
            dpu_hccl_data=[(0, 100, "200", 1000)],
            aicpu_master_tasks=[mock.Mock(aicpu_task_id=100, stream_id=11, task_id=22, batch_id=0)],
            master_op_data=[(11, 22, 0, 1)],
            task_notify_data=[(1, 1, 5, 6, "200")],
        ), \
                mock.patch(NAMESPACE + ".HostToDevice.get_node_tasks", return_value={}):
            start_connection = HostToDevice("")
            start_connection.add_connect_line(dpu_traces, "dpu")
            end_connection = HostToDevice("")
            end_connection.add_connect_line(hccl_traces, "communication")

        self.assertEqual(1, len(dpu_traces))
        self.assertEqual(1, len(hccl_traces))
        self.assertEqual([], self._get_flow_events(dpu_traces, "s"))
        self.assertEqual([], self._get_flow_events(hccl_traces, "f"))

    def test_add_connect_line_dpu_should_skip_trace_without_notify_id(self):
        """dpu traces 里的非通信行（args 无 Notify Id）不参与连线"""
        dpu_traces = [self._make_dpu_task_trace(999), self._make_dpu_hccl_trace(1000)]
        with self._mock_dpu_db(
            dpu_hccl_data=[(0, 100, "70000", 1000)],
            aicpu_master_tasks=[mock.Mock(aicpu_task_id=100, stream_id=11, task_id=22, batch_id=0)],
            master_op_data=[(11, 22, 0, 1)],
            task_notify_data=[(1, 1, 5, 6, "70000")],
        ):
            connection = HostToDevice("")
            connection.add_connect_line(dpu_traces, "dpu")

        starts = self._get_flow_events(dpu_traces, "s")
        self.assertEqual(1, len(starts))
        self.assertEqual("HostToDevice(DPU)1-1-70000", starts[0][TraceViewHeaderConstant.TRACE_HEADER_NAME])
        self.assertEqual(1000, starts[0][TraceViewHeaderConstant.TRACE_HEADER_TS])

    def test_add_connect_line_dpu_should_match_op_instance_in_order(self):
        """op 有两个 iter 实例、两条 dpu 任务时，按出现顺序分别连 iter1/iter2"""
        dpu_traces = [self._make_dpu_hccl_trace(1000), self._make_dpu_hccl_trace(2000)]
        hccl_traces = [self._make_hccl_task_trace(5000), self._make_hccl_task_trace(6000)]
        with self._mock_dpu_db(
            dpu_hccl_data=[(0, 100, "70000", 1000), (0, 100, "70000", 2000)],
            aicpu_master_tasks=[mock.Mock(aicpu_task_id=100, stream_id=11, task_id=22, batch_id=0)],
            master_op_data=[(11, 22, 0, 1)],
            task_notify_data=[(1, 1, 5, 6, "70000"), (1, 2, 5, 6, "70000")],
        ):
            start_connection = HostToDevice("")
            start_connection.add_connect_line(dpu_traces, "dpu")
            end_connection = HostToDevice("")
            end_connection.add_dpu_hccl_end_points(hccl_traces, 0)

        start_flows = self._get_flow_events(dpu_traces, "s")
        end_flows = self._get_flow_events(hccl_traces, "f")
        self.assertEqual(
            ["1-1-70000", "1-2-70000"], [flow[TraceViewHeaderConstant.TRACE_HEADER_ID] for flow in start_flows]
        )
        self.assertEqual(
            ["1-1-70000", "1-2-70000"], [flow[TraceViewHeaderConstant.TRACE_HEADER_ID] for flow in end_flows]
        )

    def test_add_connect_line_dpu_should_count_execution_order_for_same_key(self):
        """同一 (aicpu 任务, notify id) 第几次出现即第几次执行，计数与 iterId 一样从 1 开始"""
        dpu_traces = [self._make_dpu_hccl_trace(1000), self._make_dpu_hccl_trace(2000), self._make_dpu_hccl_trace(3000)]
        with self._mock_dpu_db(
            dpu_hccl_data=[(0, 100, "70000", 1000), (0, 100, "70000", 2000), (0, 100, "70000", 3000)],
            aicpu_master_tasks=[mock.Mock(aicpu_task_id=100, stream_id=11, task_id=22, batch_id=0)],
            master_op_data=[(11, 22, 0, 1)],
            task_notify_data=[(1, 1, 5, 6, "70000")],
        ):
            connection = HostToDevice("")
            connection.add_connect_line(dpu_traces, "dpu")

        start_ids = [flow[TraceViewHeaderConstant.TRACE_HEADER_ID] for flow in self._get_flow_events(dpu_traces, "s")]
        self.assertEqual(["1-1-70000", "1-2-70000", "1-3-70000"], start_ids)

    def test_add_connect_line_dpu_should_count_by_notify_id(self):
        """计数按 (aicpu 任务, notify id) 分别统计，不同 notify id 互不影响"""
        dpu_traces = [
            self._make_dpu_hccl_trace(1000),
            self._make_dpu_hccl_trace(2000),
            self._make_dpu_hccl_trace(3000, notify_id=70001),
        ]
        with self._mock_dpu_db(
            dpu_hccl_data=[(0, 100, "70000", 1000), (0, 100, "70000", 2000), (0, 100, "70001", 3000)],
            aicpu_master_tasks=[mock.Mock(aicpu_task_id=100, stream_id=11, task_id=22, batch_id=0)],
            master_op_data=[(11, 22, 0, 1)],
            task_notify_data=[(1, 1, 5, 6, "70000")],
        ):
            connection = HostToDevice("")
            connection.add_connect_line(dpu_traces, "dpu")

        start_ids = [flow[TraceViewHeaderConstant.TRACE_HEADER_ID] for flow in self._get_flow_events(dpu_traces, "s")]
        self.assertEqual(["1-1-70000", "1-2-70000", "1-1-70001"], start_ids)

    def test_add_connect_line_dpu_should_tolerate_missing_db(self):
        """device 目录、库或表缺失时不抛异常，traces 原样返回"""
        dpu_traces = [self._make_dpu_hccl_trace(1000)]
        hccl_traces = [self._make_hccl_task_trace(5000)]
        with mock.patch(NAMESPACE + ".path_check", return_value=False):
            connection = HostToDevice("")
            connection.add_connect_line(dpu_traces, "dpu")
            connection.add_dpu_hccl_end_points(hccl_traces, 0)
        self.assertEqual(1, len(dpu_traces))
        self.assertEqual(1, len(hccl_traces))

        with self._mock_dpu_db(db_exists=False):
            connection = HostToDevice("")
            connection.add_connect_line(dpu_traces, "dpu")
            connection.add_dpu_hccl_end_points(hccl_traces, 0)
        self.assertEqual(1, len(dpu_traces))
        self.assertEqual(1, len(hccl_traces))

    def test_add_dpu_hccl_end_points_should_set_end_point_by_own_condition(self):
        """终点只由本侧条件决定：notify 满足区间且能定位到 op 实例即设尾，不校验 dpu 侧是否设头"""
        connection = HostToDevice("")
        connection._dpu_end_index[0] = {
            (5, 6, 70000): [((1, 1), "1-1-70000"), ((1, 2), "1-2-70000")],
        }
        traces = [self._make_hccl_task_trace(5000), self._make_hccl_task_trace(6000, task_id=7)]
        connection.add_dpu_hccl_end_points(traces, 0)

        ends = self._get_flow_events(traces, "f")
        self.assertEqual(1, len(ends))
        self.assertEqual("1-1-70000", ends[0][TraceViewHeaderConstant.TRACE_HEADER_ID])
        self.assertEqual(5000, ends[0][TraceViewHeaderConstant.TRACE_HEADER_TS])

    def test_add_dpu_hccl_end_points_should_consume_op_instance_in_order(self):
        """同一 key 多次执行时按 op 实例顺序依次设尾，不重复使用同一 flow"""
        connection = HostToDevice("")
        connection._dpu_end_index[0] = {
            (5, 6, 70000): [((1, 1), "1-1-70000"), ((1, 2), "1-2-70000")],
        }
        traces = [self._make_hccl_task_trace(5000), self._make_hccl_task_trace(6000)]
        connection.add_dpu_hccl_end_points(traces, 0)

        end_ids = [event[TraceViewHeaderConstant.TRACE_HEADER_ID] for event in self._get_flow_events(traces, "f")]
        self.assertEqual(["1-1-70000", "1-2-70000"], end_ids)

    def test_add_connect_line_dpu_should_tolerate_load_error(self):
        """加载 DPU 连线索引异常时只关闭该 device 的连线能力，不中断导出"""
        dpu_traces = [self._make_dpu_hccl_trace(1000)]
        with mock.patch(NAMESPACE + ".HostToDevice.load_dpu_start_index", side_effect=OSError("db broken")):
            connection = HostToDevice("")
            connection.add_connect_line(dpu_traces, "dpu")

        self.assertEqual(1, len(dpu_traces))
        self.assertEqual({0: {}}, connection._dpu_start_index)

    def test_add_connect_line_dpu_should_emit_both_points_in_same_instance(self):
        """同一实例先后处理 dpu 与 communication 时，起点与终点都要输出（去重互不影响）"""
        InfoConfReader()._info_json = {"devices": 0}
        dpu_traces = [self._make_dpu_hccl_trace(1000)]
        hccl_traces = [self._make_hccl_task_trace(5000)]
        with self._mock_dpu_db(
            dpu_hccl_data=[(0, 100, "70000", 1000)],
            aicpu_master_tasks=[mock.Mock(aicpu_task_id=100, stream_id=11, task_id=22, batch_id=0)],
            master_op_data=[(11, 22, 0, 1)],
            task_notify_data=[(1, 1, 5, 6, "70000")],
        ), \
                mock.patch(NAMESPACE + ".HostToDevice.get_node_tasks", return_value={}):
            connection = HostToDevice("")
            connection.add_connect_line(dpu_traces, "dpu")
            connection.add_connect_line(hccl_traces, "communication")

        starts = self._get_flow_events(dpu_traces, "s")
        ends = self._get_flow_events(hccl_traces, "f")
        self.assertEqual(1, len(starts))
        self.assertEqual(1, len(ends))
        self.assertEqual(starts[0][TraceViewHeaderConstant.TRACE_HEADER_ID],
                         ends[0][TraceViewHeaderConstant.TRACE_HEADER_ID])

    def test_add_dpu_hccl_end_points_should_skip_non_number_notify_id(self):
        """通信小算子的 notify_id 非数字（如 N/A）时跳过，不抛异常"""
        InfoConfReader()._info_json = {"devices": 0}
        hccl_traces = [self._make_hccl_task_trace(5000, notify_id="N/A")]
        with self._mock_dpu_db(
            dpu_hccl_data=[(0, 100, "70000", 1000)],
            aicpu_master_tasks=[mock.Mock(aicpu_task_id=100, stream_id=11, task_id=22, batch_id=0)],
            master_op_data=[(11, 22, 0, 1)],
            task_notify_data=[(1, 1, 5, 6, "70000")],
        ), \
                mock.patch(NAMESPACE + ".HostToDevice.get_node_tasks", return_value={}):
            connection = HostToDevice("")
            connection.add_connect_line(hccl_traces, "communication")

        self.assertEqual(1, len(hccl_traces))
    def test_get_hccl_notify_flow_index_should_order_candidates_by_op_instance(self):
        """库返回顺序与时间顺序不一致时，候选列表仍按 (op_id, iter_id) 排列，避免终点挂错执行次数"""
        from msmodel.hccl.hccl_model import HcclViewModel as RealHcclViewModel
        hccl_model = mock.MagicMock()
        hccl_model.__enter__.return_value.check_db.return_value = True
        hccl_model.__enter__.return_value.get_hccl_task_notify_data.return_value = [
            (1, 2, 5, 6, "70000"), (1, 1, 5, 6, "70000")]

        class FakeHcclViewModel:
            DPU_NOTIFY_ID_MIN = 0xFFFF
            DPU_NOTIFY_ID_MAX = 0xFFFFFFFF

            def __new__(cls, *args, **kwargs):
                return hccl_model

        trace_flow_index = RealHcclViewModel.get_hccl_notify_flow_index.__func__(FakeHcclViewModel, "")
        candidates = trace_flow_index[(5, 6, 70000)]
        self.assertEqual(
            [((1, 1), "1-1-70000"), ((1, 2), "1-2-70000")],
            candidates,
        )

    def test_add_dpu_start_points_should_match_flow_by_trace_ts(self):
        """trace 列表顺序与 start_time 顺序不一致时，按 ts 排序后取 flow id，避免 iter 编号错位"""
        dpu_traces = [self._make_dpu_hccl_trace(2000), self._make_dpu_hccl_trace(1000)]
        with self._mock_dpu_db(
            dpu_hccl_data=[(0, 100, "70000", 1000), (0, 100, "70000", 2000)],
            aicpu_master_tasks=[mock.Mock(aicpu_task_id=100, stream_id=11, task_id=22, batch_id=0)],
            master_op_data=[(11, 22, 0, 1)],
            task_notify_data=[(1, 1, 5, 6, "70000"), (1, 2, 5, 6, "70000")],
        ):
            connection = HostToDevice("")
            connection.add_connect_line(dpu_traces, "dpu")

        starts = {event[TraceViewHeaderConstant.TRACE_HEADER_TS]: event for event in self._get_flow_events(dpu_traces, "s")}
        self.assertEqual("1-1-70000", starts[1000][TraceViewHeaderConstant.TRACE_HEADER_ID])
        self.assertEqual("1-2-70000", starts[2000][TraceViewHeaderConstant.TRACE_HEADER_ID])

    def test_add_dpu_hccl_end_points_should_attach_flow_in_op_instance_order(self):
        """多次执行时终点按候选顺序依次挂到各次执行的 trace 上"""
        connection = HostToDevice("")
        connection._dpu_end_index[0] = {
            (5, 6, 70000): [((1, 1), "1-1-70000"), ((1, 2), "1-2-70000")],
            (7, 8, 70001): [((1, 1), "1-1-70001")],
        }
        traces = [
            self._make_hccl_task_trace(5000),
            self._make_hccl_task_trace(5500),
            self._make_hccl_task_trace(6000, notify_id="70001", stream_id=7, task_id=8),
        ]
        connection.add_dpu_hccl_end_points(traces, 0)

        end_ids = [event[TraceViewHeaderConstant.TRACE_HEADER_ID] for event in self._get_flow_events(traces, "f")]
        self.assertEqual(["1-1-70000", "1-2-70000", "1-1-70001"], end_ids)