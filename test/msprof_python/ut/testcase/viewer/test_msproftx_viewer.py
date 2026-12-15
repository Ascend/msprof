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
import json
import tempfile
import unittest
from collections import OrderedDict
from pathlib import Path
from unittest import mock

from common_func.constant import Constant
from common_func.db_name_constant import DBNameConstant
from common_func.info_conf_reader import InfoConfReader
from common_func.msvp_constant import MsvpConstant
from common_func.profiling_scene import ProfilingScene
from common_func.trace_view_header_constant import TraceViewHeaderConstant
from common_func.trace_view_manager import TraceViewManager
from msinterface.msprof_export_data import MsProfExportDataUtils
from msinterface.msprof_timeline import MsprofTimeline
from msmodel.msproftx.msproftx_model import MstxResourceNameModel
from viewer.msproftx_viewer import MsprofTxViewer
from profiling_bean.db_dto.msproftx_dto import MsprofTxDto, MsprofTxExDto

NAMESPACE = 'viewer.peripheral_report'


class TestMsprofTxViewer(unittest.TestCase):
    TRACE_HEADER_ARGS = 'args'
    TRACE_HEADER_PID = 'pid'
    TRACE_HEADER_TID = 'tid'
    TRACE_HEADER_PH = 'ph'
    TRACE_HEADER_NAME = 'name'
    TRACE_HEADER_ID = 'id'
    TEST_MSPROF_TX_MSG = 'test'
    MSPROFTX_DEVICE_HEADERS = ['index_id', 'start_time(us)', 'end_time(us)']
    configs = {'handler': '_get_msproftx_data',
               'headers': ['pid', 'tid', 'category', 'event_type', 'payload_type', 'payload_value', 'Start_time',
                           'End_time', 'message_type', 'message', 'domain', 'mark_id'],
               'db': 'msproftx.db',
               'unused_cols': []}
    params = {'data_type': 'msprof_tx', 'project': 'D:\\Job\\analyzer_testcase\\origin_data\\1910_mini_no_ai_core',
              'device_id': '0', 'job_id': 'job_default', 'export_type': 'summary', 'iter_id': 1, 'export_format': 'csv',
              'model_id': 1}


    def setUp(self):
        InfoConfReader()._host_freq = None
        InfoConfReader()._local_time_offset = 10.0
        InfoConfReader()._host_local_time_offset = 10.0
        InfoConfReader()._local_time_offset = 10.0
        InfoConfReader()._dev_cnt = 0.0
        InfoConfReader()._host_mon = 0.0
        InfoConfReader()._info_json = {
            'devices': '0', "pid": '1000', 'DeviceInfo': [{"hwts_frequency": "100"}], 'CPU': [{'Frequency': "1000"}]
        }

    def tearDown(self):
        InfoConfReader()._info_json = None

    def test_get_summary_data_return_valid_data_with_get_summary_from_model(self):
        valid_start_time = '10.001\t'
        with mock.patch('msmodel.msproftx.msproftx_model.MsprofTxModel.get_summary_data',
                        return_value=((0, 0, 0, 0, 0, 0, 0, 5, 0, 'test'), (0, 1, 0, 0, 1, 0, 1, 7, 0, 'test'))), \
                mock.patch('msmodel.msproftx.msproftx_model.MsprofTxExModel.get_summary_data',
                           return_value=((0, 0, 3, 1, 1, 'test', 'domain', 0), (0, 1, 3, 2, 11, 'test', 'domain', 1))):
            result = MsprofTxViewer(self.configs, self.params).get_summary_data()
            self.assertEqual(result,
                             (['pid', 'tid', 'category', 'event_type', 'payload_type', 'payload_value',
                               'Start_time', 'End_time', 'message_type', 'message', 'domain', 'mark_id'],
                              [(0, 0, 0, 0, 0, 0, '10.000\t', '10.005\t', 0, 'test', Constant.NA, Constant.NA),
                               (0, 1, 0, 0, 1, 0, valid_start_time, '10.007\t', 0, 'test', Constant.NA, Constant.NA),
                               (0, 0, Constant.NA, 3, Constant.NA, Constant.NA,
                                valid_start_time, valid_start_time, Constant.NA, 'test', 'domain', 0),
                               (0, 1, Constant.NA, 3, Constant.NA, Constant.NA,
                                '10.002\t', '10.011\t', Constant.NA, 'test', 'domain', 1)],
                              4))

    def test_get_summary_data_return_empty_data_with_get_none_summary_from_model(self):
        with mock.patch('msmodel.msproftx.msproftx_model.MsprofTxModel.get_summary_data',
                        return_value=()), \
                mock.patch('msmodel.msproftx.msproftx_model.MsprofTxExModel.get_summary_data',
                           return_value=()):
            result = MsprofTxViewer(self.configs, self.params).get_summary_data()
            self.assertEqual(result, MsvpConstant.MSVP_EMPTY_DATA)

    def test_get_timeline_data_return_empty_data_with_get_none_data_from_model(self):
        with mock.patch('msmodel.msproftx.msproftx_model.MsprofTxModel.get_timeline_data',
                       return_value=[]), \
                mock.patch('msmodel.msproftx.msproftx_model.MsprofTxExModel.get_timeline_data',
                           return_value=[]):
            result = MsprofTxViewer(self.configs, self.params).get_timeline_data()
            self.assertEqual(result, [])

    def test_standalone_uses_host_thread_names_for_observed_pid_tid_pairs(self):
        timeline = MsprofTimeline()
        self.addCleanup(timeline.init_export_data)
        timeline.init_export_data()
        timeline._index_resource_names([
            (123, 99, 1, 0, '12', '0', 'older worker name', 10, None, None),
            (123, 99, 1, 0, '12', '0', 'worker', 20, None, None),
            (124, 99, 1, 0, '12', '0', 'unobserved worker', 20, None, None),
        ])
        records = [MsprofTxDto(pid=123, tid=12), MsprofTxDto(pid=124, tid=13)]
        with mock.patch('msmodel.msproftx.msproftx_model.MsprofTxModel.get_timeline_data', return_value=records), \
                mock.patch('msmodel.msproftx.msproftx_model.MsprofTxExModel.get_timeline_data', return_value=[]):
            events = MsProfExportDataUtils._get_msproftx_data({}, {'export_type': 'timeline', 'project': 'host'})

        labels = {(event['pid'], event['tid']): event['args']['name']
                  for event in events if event['name'] == 'thread_name'}
        self.assertEqual({(123, 12): 'worker', (124, 13): 'Thread 13'}, labels)
        self.assertCountEqual(labels, [(event['pid'], event['tid']) for event in events
                                      if event['name'] == 'thread_sort_index'])
        self.assertEqual([(123, 12), (124, 13)],
                         [(event['pid'], event['tid']) for event in events if event['ph'] == 'X'])

    def test_naming_calls_only_add_their_own_process_thread_pairs(self):
        rows = [(123, 12, 'Event', '42', '17', 'first', 10), (124, 13, 'Device', '0', '17', 'second', 11)]
        headers = MsprofTxViewer.get_time_timeline_header([], resource_names=rows)
        self.assertEqual({(123, 12), (124, 13)}, {(pid, tid) for kind, pid, tid, _ in headers if kind == 'thread_name'})

    def test_mixed_tx_and_resource_headers_share_only_observed_tracks(self):
        records = [MsprofTxDto(pid=123, tid=12), MsprofTxExDto(pid=124, tid=13)]
        rows = [(123, 12, 'Event', '42', '17', 'event', 10), (125, 14, 'Device', '0', '17', 'device', 11)]
        headers = MsprofTxViewer.get_time_timeline_header(records, {(123, 13): 'unused'}, rows)
        self.assertCountEqual([123, 124, 125], [pid for kind, pid, _, _ in headers if kind == 'process_name'])
        for header in ('thread_name', 'thread_sort_index'):
            self.assertCountEqual([(123, 12), (124, 13), (125, 14)],
                                  [(pid, tid) for kind, pid, tid, _ in headers if kind == header])

    def test_resource_names_without_marks_in_both_host_timelines(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        host = Path(directory.name) / 'host'
        (host / 'sqlite').mkdir(parents=True)
        (host / 'timeline').mkdir()
        timestamp = 1700000000123456789
        uint64_max = str(2 ** 64 - 1)
        rows = [
            (123, 99, 1, 0, '12', '0', 'worker', timestamp, None, None),
            (123, 12, 3, 1, '1000', '0', 'stream', timestamp, 0, 9),
            (123, 12, 2, 0, '0', '0', 'process_name', timestamp, None, None),
            (123, 12, 4, 1, uint64_max, '0', 'ready', timestamp, None, None),
            (123, 12, 5, 0, '42', '0', 'default', timestamp, None, None),
            (123, 12, 5, 0, '42', uint64_max, 'domain', timestamp, None, None),
            (123, 12, 7, 1, uint64_max, '0', 'initial', timestamp, None, None),
            (123, 12, 7, 1, uint64_max, '0', 'renamed', timestamp + 1, None, None),
            (123, 12, 6, 1, '1', '0', 'unsupported', timestamp, None, None),
            (123, 12, 2, 1, '2', '0', 'invalid device identifier', timestamp, None, None),
        ]
        with MstxResourceNameModel(str(host), DBNameConstant.DB_MSPROFTX,
                                   [DBNameConstant.TABLE_MSTX_RESOURCE_NAME]) as model:
            model.flush(rows)

        timeline = MsprofTimeline()
        self.addCleanup(timeline.init_export_data)
        params = {'project': str(host), 'export_type': 'timeline', 'export_dump_folder': 'timeline'}
        reports = []
        with mock.patch.multiple(MsProfExportDataUtils, init_cfg_finished=False, cfg_parser=None), \
                mock.patch.object(MstxResourceNameModel, 'load', wraps=MstxResourceNameModel.load) as load, \
                mock.patch('msinterface.msprof_export_data.PipelineOverlapViewer.get_timeline_data', return_value=[]), \
                mock.patch.object(ProfilingScene(), 'is_all_export', return_value=True), \
                mock.patch.object(timeline, '_iteration_time', (1700000001000000, float('inf'))):
            # Simulate a stale device window starting after the host's naming calls.
            timeline.init_export_data(str(host))
            for kind in ('msprof_tx', 'msprof'):
                result = json.loads(MsProfExportDataUtils.export_data(dict(params, data_type=kind)))
                self.assertEqual(result['status'], 0, result)
                reports.append(json.loads(Path(result['data'][0]).read_text()))
            load.assert_called_once_with(str(host))

        layer = TraceViewHeaderConstant.LAYER_INFO_MAP[TraceViewHeaderConstant.PROCESS_MSPROFTX]
        caller_pid = TraceViewManager.get_format_pid(123, layer)
        for report in reports:
            self.assertEqual(['worker'], [e['args']['name'] for e in report if e['name'] == 'thread_name'])
            events = [e for e in report if e['ph'] == 'X']
            types = ['Device', 'Event', 'Category', 'Category', 'Context', 'Context']
            self.assertEqual(len(types), len(events))
            self.assertEqual(['1700000000123456.789'] * 5 + ['1700000000123456.790'], [e['ts'] for e in events])
            for event, row, kind in zip(events, rows[2:8], types):
                resource_id, domain_hash, name = row[4:7]
                self.assertEqual(f'MSTX {kind}: {name}', event['name'])
                self.assertEqual((caller_pid, 12, 0), (event['pid'], event['tid'], event['dur']))
                self.assertEqual({'event_type': 'resource_name', 'resource_type': kind, 'resource_name': name,
                                  'resource_id': resource_id, 'domain_hash': domain_hash}, event['args'])

        summary = MsProfExportDataUtils._get_msproftx_data(self.configs, dict(params, export_type='summary'))
        self.assertEqual(MsvpConstant.MSVP_EMPTY_DATA, summary)
        timeline.init_export_data(str(host.parent / 'device_0'))
        self.assertEqual([], timeline.get_host_tx_names()[1])

    def test_get_timeline_data_return_valid_data_with_get_data_from_model(self):
        expect_timeline_data = [
            OrderedDict([(self.TRACE_HEADER_NAME, 'process_name'), (self.TRACE_HEADER_PID, 0),
                         (self.TRACE_HEADER_TID, 0),
                         (self.TRACE_HEADER_ARGS, OrderedDict([('name', 'MsprofTx')])), (self.TRACE_HEADER_PH, 'M')]),
            OrderedDict([(self.TRACE_HEADER_NAME, 'thread_name'), (self.TRACE_HEADER_PID, 0),
                         (self.TRACE_HEADER_TID, 0),
                         (self.TRACE_HEADER_ARGS, OrderedDict([('name', 'Thread 0')])), (self.TRACE_HEADER_PH, 'M')]),
            OrderedDict([(self.TRACE_HEADER_NAME, 'thread_sort_index'), (self.TRACE_HEADER_PID, 0),
                         (self.TRACE_HEADER_TID, 0),
                         (self.TRACE_HEADER_ARGS, OrderedDict([('sort_index', 0)])), (self.TRACE_HEADER_PH, 'M')]),
            OrderedDict([(self.TRACE_HEADER_NAME, self.TEST_MSPROF_TX_MSG), (self.TRACE_HEADER_PID, 0),
                         (self.TRACE_HEADER_TID, 0), ('ts', '10.010'), ('dur', 0.01),
                         (self.TRACE_HEADER_ARGS,
                          OrderedDict([('Category', '1'), ('Payload_type', 0), ('Payload_value', 0),
                                       ('Message_type', 0), ('event_type', 'marker')])), (self.TRACE_HEADER_PH, 'X')]),
            OrderedDict([(self.TRACE_HEADER_NAME, self.TEST_MSPROF_TX_MSG), (self.TRACE_HEADER_PID, 0),
                         (self.TRACE_HEADER_TID, 0), ('ts', '10.020'), ('dur', 0.0),
                         (self.TRACE_HEADER_ARGS,
                          OrderedDict([('mark_id', 0), ('event_type', 'marker_ex'), ('domain', 'domain')])),
                         (self.TRACE_HEADER_PH, 'X')])
        ]
        msproftx_dto = MsprofTxDto()
        msproftx_dto.pid = 0
        msproftx_dto.tid = 0
        msproftx_dto.category = 1
        msproftx_dto.event_type = 'marker'
        msproftx_dto.payload_type = 0
        msproftx_dto.start_time = 10
        msproftx_dto.end_time = 20
        msproftx_dto.message_type = 0
        msproftx_dto.message = self.TEST_MSPROF_TX_MSG
        msproftx_dto.dur_time = 10
        msproftx_ex_dto = MsprofTxExDto()
        msproftx_ex_dto.pid = 0
        msproftx_ex_dto.tid = 0
        msproftx_ex_dto.event_type = 'marker_ex'
        msproftx_ex_dto.start_time = 20
        msproftx_ex_dto.dur_time = 0
        msproftx_ex_dto.mark_id = 0
        msproftx_ex_dto.domain = "domain"
        msproftx_ex_dto.message = self.TEST_MSPROF_TX_MSG
        with mock.patch('msmodel.msproftx.msproftx_model.MsprofTxModel.get_timeline_data',
                        return_value=[msproftx_dto]), \
            mock.patch('msmodel.msproftx.msproftx_model.MsprofTxExModel.get_timeline_data',
                       return_value=[msproftx_ex_dto]):
            viewer = MsprofTxViewer(self.configs, self.params)
            self.assertEqual(viewer.get_timeline_data(), expect_timeline_data)
            mixed = viewer.get_timeline_data(resource_names=[(0, 0, 'Category', '1', '0', 'work', 12345)])
            self.assertEqual(mixed[:-1], expect_timeline_data)
            self.assertEqual('MSTX Category: work', mixed[-1]['name'])

    def test_get_device_summary_data_return_valid_data_with_get_device_summary_from_model(self):
        with mock.patch('msmodel.msproftx.msproftx_model.MsprofTxExModel.get_device_data',
                        return_value=[(0, 1, 0, 0, 0), (1, 2, 0, 0, 10)]):
            check = MsprofTxViewer(self.configs, self.params)
            res = check.get_device_summary_data()
            self.assertEqual(res, (self.MSPROFTX_DEVICE_HEADERS,
                                   [(0, '10.010\t', '10.010\t'), (1, '10.020\t', '10.120\t')], 2))

    def test_get_device_summary_data_return_empty_data_with_get_none_device_summary_from_model(self):
        with mock.patch('msmodel.msproftx.msproftx_model.MsprofTxExModel.get_device_data',
                        return_value=[]):
            check = MsprofTxViewer(self.configs, self.params)
            res = check.get_device_summary_data()
            self.assertEqual(res, (self.MSPROFTX_DEVICE_HEADERS, [], 0))

    def test_get_device_timeline_data_return_empty_data_with_get_none_device_data_from_model(self):
        with mock.patch('msmodel.msproftx.msproftx_model.MsprofTxExModel.get_device_data',
                        reture_value=[]):
            check = MsprofTxViewer(self.configs, self.params)
            res = check.get_device_timeline_data()
            self.assertEqual(res, [])

    def test_get_device_timeline_data_return_valid_data_with_get_device_data_from_model(self):
        expected_trace_data = [
            OrderedDict([
                (self.TRACE_HEADER_NAME, 'process_name'),
                (self.TRACE_HEADER_PID, 1000), (self.TRACE_HEADER_TID, 0),
                (self.TRACE_HEADER_ARGS, OrderedDict([
                    (self.TRACE_HEADER_NAME, 'Task Scheduler')])),
                (self.TRACE_HEADER_PH, 'M')
            ]),
            OrderedDict([
                (self.TRACE_HEADER_NAME, 'thread_name'),
                (self.TRACE_HEADER_PID, 1000), (self.TRACE_HEADER_TID, 0),
                (self.TRACE_HEADER_ARGS, OrderedDict([
                    (self.TRACE_HEADER_NAME, 'Stream 0')])),
                (self.TRACE_HEADER_PH, 'M')
            ]),
            OrderedDict([
                (self.TRACE_HEADER_NAME, 'thread_sort_index'),
                (self.TRACE_HEADER_PID, 1000), (self.TRACE_HEADER_TID, 0),
                (self.TRACE_HEADER_ARGS, OrderedDict([('sort_index', 0)])),
                (self.TRACE_HEADER_PH, 'M')
            ]),
            OrderedDict([
                (self.TRACE_HEADER_NAME, Constant.NA), (self.TRACE_HEADER_PID, 1000),
                (self.TRACE_HEADER_TID, 0), ('ts', '431145779385.630'), ('dur', 0.0),
                (self.TRACE_HEADER_ARGS, {'Physic Stream Id': 0, 'Task Id': 0}),
                (self.TRACE_HEADER_PH, 'X')]),
            {
                self.TRACE_HEADER_NAME: 'MsTx_0', self.TRACE_HEADER_PH: 'f', 'id': '0',
                'ts': '431145779385.630', 'cat': 'MsTx', self.TRACE_HEADER_PID: 1000,
                'tid': 0, 'bp': 'e'
            }
        ]
        with mock.patch('msmodel.msproftx.msproftx_model.MsprofTxExModel.get_device_data') as MockMsprofTxExModel:
            MockMsprofTxExModel.return_value = [[0, 43114577937563, 0, 0, 0]]
            check = MsprofTxViewer(self.configs, self.params)
            res = check.get_device_timeline_data()
            self.assertEqual(res, expected_trace_data)

if __name__ == '__main__':
    unittest.main()
