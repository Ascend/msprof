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
import copy
import json
import logging
import os
import tempfile
import unittest
from unittest import mock

import pytest

from analyzer.base_communication_analyzer import BaseCommunicationAnalyzer
from analyzer.base_communication_analyzer import dump_analyze_json
from analyzer.communication_analyzer import CommunicationAnalyzer
from analyzer.communication_dataset_loader import DeviceCommDataset
from analyzer.communication_dataset_loader import _get_local_collect_start_ns
from analyzer.communication_dataset_loader import load_device_dataset
from common_func.db_name_constant import DBNameConstant
from common_func.info_conf_reader import InfoConfReader
from common_func.ms_constant.str_constant import OpAnalysisType
from common_func.ms_constant.str_constant import StrConstant
from common_func.msprof_exception import ProfException
from msmodel.cluster_info.communication_model import OpTaskData
from msparser.cluster.meta_parser import OpTaskBundle

NAMESPACE = 'analyzer.communication_analyzer'
BASE_NAMESPACE = 'analyzer.base_communication_analyzer'
LOADER_NAMESPACE = 'analyzer.communication_dataset_loader'


class Event:
    def __init__(self, hccl_name: str, timestamp: int):
        self.hccl_name = hccl_name
        self.op_name = 'hcom_allReduce__1'
        self.group_name = 'group_name'
        self.size = 1000 ** 2
        self.duration = 10
        self.plane_id = 0
        self.iteration = 0
        self.transport_type = StrConstant.RDMA
        self.timestamp = timestamp
        self.src_rank = 0
        self.dst_rank = 1


class _DummyAnalyzer(BaseCommunicationAnalyzer):
    def __init__(self, collection_path, export_type):
        super().__init__(collection_path, export_type)
        self.dumped = []

    def analyze_dataset(self, dataset: DeviceCommDataset) -> dict:
        return {'analyzed': list(dataset.op_bundles.keys())}

    def dump_result(self, prof_dir: str, output_result: dict, op_group_map: dict = None) -> None:
        self.dumped.append((prof_dir, output_result))


class TestCommunicationAnalyzer(unittest.TestCase):
    collection_path = 'test'
    expected_data = {
        'op_name@group_name': {
            "Communication Time Info": {
                "Start Timestamp(us)": 0,
                "Elapse Time(ms)": 2,
                "Transit Time(ms)": 1,
                "Wait Time(ms)": 0.5,
                "Synchronization Time(ms)": 0.5,
                "Idle Time(ms)": 0,
            },
            "Communication Bandwidth Info": {
                "RDMA": {
                    "Transit Size(MB)": 0,
                    "Transit Time(ms)": 0,
                    "Bandwidth(GB/s)": 0,
                    "Size Distribution": {},
                },
                "UB": {
                    "Transit Size(MB)": 1,
                    "Transit Time(ms)": 1,
                    "Bandwidth(GB/s)": 1,
                    "Size Distribution": {1.0: [1, 1.0]},
                },
            },
        }
    }

    def setUp(self):
        root = logging.getLogger()
        self._orig_handlers = list(root.handlers)
        self._orig_level = root.level
        info = InfoConfReader()
        self._orig_info_dict = copy.deepcopy(info.__dict__)
        info._sample_json = {}

    def tearDown(self):
        root = logging.getLogger()
        for handler in list(root.handlers):
            if handler not in self._orig_handlers and isinstance(handler, logging.FileHandler):
                handler.close()
        root.handlers = self._orig_handlers
        root.setLevel(self._orig_level)
        info = InfoConfReader()
        info.__dict__.clear()
        info.__dict__.update(self._orig_info_dict)

    def test_base_process_warns_when_no_valid_device_paths(self):
        analyzer = _DummyAnalyzer(self.collection_path, 'text')
        with mock.patch(BASE_NAMESPACE + '.discover_prof_device_roots', return_value=[]), \
                mock.patch(BASE_NAMESPACE + '.warn') as warning:
            analyzer.process()
        warning.assert_called_once_with(
            analyzer.FILE_NAME,
            f'The path "{analyzer.collection_path}" does not contain valid profiling data.',
        )

    def test_base_process_propagates_error(self):
        analyzer = _DummyAnalyzer(self.collection_path, 'text')
        expected_error = ProfException(ProfException.PROF_INVALID_DATA_ERROR)
        with tempfile.TemporaryDirectory() as tmp:
            prof_dir = os.path.join(tmp, 'valid')
            roots = [(prof_dir, [os.path.join(prof_dir, 'device_0')])]
            with mock.patch(BASE_NAMESPACE + '.discover_prof_device_roots', return_value=roots), \
                    mock.patch(BASE_NAMESPACE + '.prepare_log'), \
                    mock.patch(BASE_NAMESPACE + '.LoadInfoManager.load_info'), \
                    mock.patch(LOADER_NAMESPACE + '.load_device_dataset', side_effect=expected_error), \
                    self.assertRaises(ProfException) as context:
                analyzer.process()
        self.assertIs(context.exception, expected_error)

    def test_dump_analyze_json_success_and_error_paths(self):
        with tempfile.TemporaryDirectory() as tmp:
            with mock.patch(BASE_NAMESPACE + '.print_msg') as pm:
                dump_analyze_json(tmp, 'out.json', 'communication data', {'k': 1})
            self.assertEqual(json.loads(pm.call_args[0][0])['status'], 0)
            out_path = os.path.join(tmp, 'analyze', 'out.json')
            self.assertTrue(os.path.exists(out_path))
            with open(out_path, 'r', encoding='utf-8') as f:
                self.assertEqual(json.load(f), {'k': 1})
            with mock.patch(BASE_NAMESPACE + '.create_json_for_dict', return_value=json.dumps({'status': 1})), \
                    mock.patch(BASE_NAMESPACE + '.print_msg') as pm_err:
                dump_analyze_json(tmp, 'out.json', 'communication data', {'k': 1})
            err_payload = json.loads(pm_err.call_args[0][0])
            self.assertEqual(err_payload['status'], 1)
            self.assertIn('communication data generation failed', err_payload['info'])

    def test_load_device_dataset_missing_returns_none_and_analyzer_logs_once_with_path(self):
        from analyzer.base_communication_analyzer import analyze_prof_dir

        with tempfile.TemporaryDirectory() as tmp:
            dev = os.path.join(tmp, 'device_0')
            os.makedirs(os.path.join(dev, 'sqlite'))
            self.assertIsNone(load_device_dataset(dev, False))
            with mock.patch(BASE_NAMESPACE + '.prepare_log'), \
                    mock.patch(BASE_NAMESPACE + '.LoadInfoManager.load_info'), \
                    mock.patch(BASE_NAMESPACE + '.logging.warning') as log_warn:
                analyze_prof_dir(tmp, [dev], [CommunicationAnalyzer(tmp, 'text')], 'test.py')
            log_warn.assert_called_once()
            self.assertIn(dev, log_warn.call_args.args)
            self.assertIn('communication', log_warn.call_args.args)

    def test_load_device_dataset_returns_fresh_bundles_per_device(self):
        events = [Event(StrConstant.RDMA_SEND, 0)]
        InfoConfReader()._start_info = {'collectionTimeBegin': 0}
        InfoConfReader()._end_info = {}
        with tempfile.TemporaryDirectory() as tmp:
            devs = []
            for name in ('device_0', 'device_1'):
                dev = os.path.join(tmp, name)
                os.makedirs(os.path.join(dev, 'sqlite'))
                with open(os.path.join(dev, 'sqlite', 'hccl_single_device.db'), 'w', encoding='utf-8') as f:
                    f.write('')
                devs.append(dev)
            with mock.patch(LOADER_NAMESPACE + ".CommunicationModel.check_db", return_value=True), \
                    mock.patch(
                        LOADER_NAMESPACE + ".CommunicationModel.get_all_events_from_db",
                        side_effect=[
                            {(1, 0): OpTaskData(op_name='op1', group_name='g1', tasks=events)},
                            {(2, 0): OpTaskData(op_name='op2', group_name='g2', tasks=events)},
                        ],
                    ):
                ds1 = load_device_dataset(devs[0], False)
                ds2 = load_device_dataset(devs[1], False)

        self.assertEqual(list(ds1.op_bundles.keys()), ['op1@g1'])
        self.assertEqual(list(ds2.op_bundles.keys()), ['op2@g2'])

    def test_analyze_dataset_should_raise_exception_when_dataset_empty(self):
        analyzer = CommunicationAnalyzer(self.collection_path, 'text')
        empty_ds = DeviceCommDataset(False, {})
        with pytest.raises(ProfException) as err:
            analyzer.analyze_dataset(empty_ds)
        self.assertEqual(ProfException.PROF_INVALID_DATA_ERROR, err.value.code)

    def test_load_device_dataset_should_raise_exception_when_no_hccl_data(self):
        InfoConfReader()._start_info = {'collectionTimeBegin': 0}
        InfoConfReader()._end_info = {}
        with mock.patch(LOADER_NAMESPACE + ".os.path.exists", return_value=True), \
                mock.patch(LOADER_NAMESPACE + ".CommunicationModel.check_db", return_value=True), \
                mock.patch(LOADER_NAMESPACE + ".CommunicationModel.get_all_events_from_db", return_value={}), \
                pytest.raises(ProfException) as err:
            load_device_dataset(os.path.join(self.collection_path, "device_1"), False)
        self.assertEqual(ProfException.PROF_INVALID_DATA_ERROR, err.value.code)

    def test_load_device_dataset_should_raise_exception_when_no_hccl_table(self):
        InfoConfReader()._start_info = {'collectionTimeBegin': 0}
        InfoConfReader()._end_info = {}
        with mock.patch(LOADER_NAMESPACE + ".os.path.exists", return_value=True), \
                mock.patch(LOADER_NAMESPACE + ".CommunicationModel.check_db", return_value=False), \
                pytest.raises(ProfException) as err:
            load_device_dataset(os.path.join(self.collection_path, "device_1"), False)
        self.assertEqual(ProfException.PROF_INVALID_CONNECT_ERROR, err.value.code)

    def test_dump_result_should_flush_db_only_when_export_type_is_db(self):
        with mock.patch(BASE_NAMESPACE + ".check_path_valid"), \
                mock.patch(BASE_NAMESPACE + ".dump_analyze_json") as dump_json, \
                mock.patch(BASE_NAMESPACE + ".CommunicationAnalyzerModel.flush_communication_data_to_db") as flush_db:
            analyzer = CommunicationAnalyzer(self.collection_path, 'db')
            analyzer.dump_result(self.collection_path, self.expected_data)

        dump_json.assert_not_called()
        flush_db.assert_called_once_with(self.expected_data, op_group_map=None)

    def test_dump_result_should_write_json_and_db_when_export_type_is_text(self):
        with mock.patch(BASE_NAMESPACE + ".check_path_valid"), \
                mock.patch(BASE_NAMESPACE + ".dump_analyze_json") as dump_json, \
                mock.patch(BASE_NAMESPACE + ".CommunicationAnalyzerModel.flush_communication_data_to_db") as flush_db:
            analyzer = CommunicationAnalyzer(self.collection_path, 'text')
            analyzer.dump_result(self.collection_path, self.expected_data)

        dump_json.assert_called_once_with(
            self.collection_path, 'communication.json', 'communication data', self.expected_data
        )
        flush_db.assert_called_once_with(self.expected_data, op_group_map=None)

    def test_load_device_dataset_should_use_ops_data_when_prof_level0(self):
        InfoConfReader()._start_info = {'collectionTimeBegin': 0}
        InfoConfReader()._end_info = {}
        model = mock.MagicMock()
        model.__enter__.return_value = model
        model.get_all_ops_from_db.return_value = {
            (1, 1): OpTaskData(op_name='hcom_allReduce__1', group_name='group_name', start=0, end=2000000),
        }
        with mock.patch(LOADER_NAMESPACE + '.os.path.exists', return_value=True), \
                mock.patch(LOADER_NAMESPACE + '.CommunicationModel', return_value=model):
            dataset = load_device_dataset(os.path.join(self.collection_path, "device_1"), True)

        model.get_all_ops_from_db.assert_called_once()
        model.get_all_events_from_db.assert_not_called()
        self.assertTrue(dataset.is_level0)
        self.assertIn('hcom_allReduce__1@group_name', dataset.op_bundles)

    def test_load_device_dataset_should_raise_exception_when_no_ops_in_level0(self):
        InfoConfReader()._start_info = {'collectionTimeBegin': 0}
        InfoConfReader()._end_info = {}
        model = mock.MagicMock()
        model.__enter__.return_value = model
        model.get_all_ops_from_db.return_value = {}
        with mock.patch(LOADER_NAMESPACE + '.os.path.exists', return_value=True), \
                mock.patch(LOADER_NAMESPACE + '.CommunicationModel', return_value=model), \
                pytest.raises(ProfException) as err:
            load_device_dataset(os.path.join(self.collection_path, "device_1"), True)
        self.assertEqual(ProfException.PROF_INVALID_DATA_ERROR, err.value.code)

    def test_load_device_dataset_msprof_db_error_and_skip_statuses(self):
        def _make_model(connected=True, has_tables=True):
            m = mock.MagicMock()
            m.__enter__.return_value = m
            m.conn = object() if connected else None
            m.cur = object() if connected else None
            m.has_required_tables.return_value = has_tables
            m.get_all_ops_from_db.return_value = {}
            m.get_all_events_from_db.return_value = {}
            return m

        with tempfile.TemporaryDirectory() as tmp:
            dev = os.path.join(tmp, 'device_1')
            os.makedirs(dev)
            open(os.path.join(tmp, 'msprof_20261221.db'), 'wb').close()
            InfoConfReader()._start_info = {'collectionTimeBegin': 0}
            InfoConfReader()._end_info = {}
            for model in (_make_model(has_tables=False), _make_model(connected=False, has_tables=False)):
                with mock.patch(LOADER_NAMESPACE + '.MsprofCommunicationModel', return_value=model):
                    self.assertIsNone(load_device_dataset(dev, False))

            # Invalid/missing device_id in info.json must skip unified DB cleanly.
            InfoConfReader()._info_json = {}
            with mock.patch(LOADER_NAMESPACE + '.MsprofCommunicationModel', return_value=_make_model()), \
                    mock.patch(LOADER_NAMESPACE + '.logging.warning'):
                self.assertIsNone(load_device_dataset(dev, False))

            InfoConfReader()._info_json = {'devices': '1'}
            with mock.patch(LOADER_NAMESPACE + '.MsprofCommunicationModel', return_value=_make_model()), \
                    pytest.raises(ProfException) as err:
                load_device_dataset(dev, True)
            self.assertEqual(err.value.code, ProfException.PROF_INVALID_DATA_ERROR)

    def test_get_local_collect_start_ns_handles_invalid_and_edge_values(self):
        for raw in (None, '', 'N/A', '-100', 'bad_ts', 'NaN', 'Inf'):
            InfoConfReader()._start_info = {'collectionTimeBegin': raw}
            InfoConfReader()._end_info = {}
            self.assertEqual(_get_local_collect_start_ns(), 0, msg=repr(raw))
        InfoConfReader()._start_info = {'collectionTimeBegin': '1234.5'}
        self.assertEqual(_get_local_collect_start_ns(), 1234500)

    def test_communication_analyzer_forwards_flat_bundles_and_is_local_time(self):
        bundle = {'op1@grp': OpTaskData('op1', 'grp', 1000, 2000, [Event(StrConstant.RDMA_SEND, 1000)])}
        ds = DeviceCommDataset(is_level0=True, op_bundles=bundle, is_local_time=True)
        analyzer = CommunicationAnalyzer('/tmp', 'text')
        with mock.patch('analyzer.communication_analyzer.CommunicationParser') as parser_cls:
            parser_cls.return_value.run.return_value = {}
            analyzer.analyze_dataset(ds)
        args, kwargs = parser_cls.call_args
        self.assertIs(args[0], bundle)
        self.assertTrue(kwargs['is_local_time'])

    def test_group_name_containing_at_sign_preserved_in_db(self):
        import sqlite3
        with tempfile.TemporaryDirectory() as tmp:
            bundle = OpTaskBundle(op_name='hcom_allReduce__1', group_name='dp@node0', start=0, end=10, tasks=[])
            ds = DeviceCommDataset(is_level0=True, op_bundles={'hcom_allReduce__1@dp@node0': bundle})
            analyzer = CommunicationAnalyzer(tmp, 'db')
            res = {
                'hcom_allReduce__1@dp@node0': {
                    StrConstant.COMMUNICATION_TIME_INFO: {OpAnalysisType.START_TIME: 1.0, OpAnalysisType.ELAPSE_TIME: 2.0},
                    StrConstant.COMMUNICATION_BANDWIDTH_INFO: {},
                }
            }
            analyzer.dump_result(tmp, res, op_group_map=ds.build_op_group_map())
            conn = sqlite3.connect(os.path.join(tmp, 'analyze', DBNameConstant.DB_COMMUNICATION_ANALYZER))
            try:
                rows = conn.execute('SELECT hccl_op_name, group_name FROM CommAnalyzerTime').fetchall()
            finally:
                conn.close()
            self.assertEqual(rows, [('hcom_allReduce__1', 'dp@node0')])

    def test_base_process_multi_prof_skips_empty_and_continues(self):
        with tempfile.TemporaryDirectory() as tmp:
            p1 = os.path.join(tmp, 'PROF_001')
            p2 = os.path.join(tmp, 'PROF_002')
            os.makedirs(os.path.join(p1, 'device_0'))
            os.makedirs(os.path.join(p2, 'device_0'))
            seen = []

            def fake_analyze(prof_dir, _dev_paths, _analyzers, _fname):
                seen.append(prof_dir)
                if prof_dir == p1:
                    raise ProfException(ProfException.PROF_INVALID_DATA_ERROR)

            with mock.patch(
                BASE_NAMESPACE + '.discover_prof_device_roots',
                return_value=[(p1, [os.path.join(p1, 'device_0')]), (p2, [os.path.join(p2, 'device_0')])],
            ), mock.patch(BASE_NAMESPACE + '.analyze_prof_dir', side_effect=fake_analyze), mock.patch(
                BASE_NAMESPACE + '.warn'
            ) as warn_mock:
                CommunicationAnalyzer(tmp, 'text').process()
            self.assertEqual(seen, [p1, p2])
            self.assertTrue(any('PROF_001' in call.args[1] for call in warn_mock.call_args_list))
