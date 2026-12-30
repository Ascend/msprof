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
import logging
import os
import tempfile
import unittest
from unittest import mock

import pytest

from analyzer.communication_dataset_loader import DeviceCommDataset
from analyzer.communication_matrix_analyzer import CommunicationMatrixAnalyzer
from common_func.info_conf_reader import InfoConfReader
from common_func.msprof_exception import ProfException
from msparser.cluster.meta_parser import OpTaskBundle

BASE_NAMESPACE = 'analyzer.base_communication_analyzer'


class TestCommunicationMatrixAnalyzer(unittest.TestCase):
    collection_path = 'test'
    expected_data = {
        'hcom_allReduce__1@group_name': {
            '0-1': {
                'Transport Type': 'HCCS',
                'Transit Size(MB)': 1,
                'Transit Time(ms)': 1,
                'Bandwidth(GB/s)': 1,
            },
            '0-0': {
                'Transport Type': 'LOCAL',
                'Transit Size(MB)': 1,
                'Transit Time(ms)': 1,
                'Bandwidth(GB/s)': 1,
            },
        },
        'hcom_allReduce__2@group_name': {},
    }

    def setUp(self):
        root = logging.getLogger()
        self._orig_handlers = list(root.handlers)
        self._orig_level = root.level
        info = InfoConfReader()
        self._orig_info_dict = copy.deepcopy(info.__dict__)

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

    def test_analyze_dataset_returns_parser_dict_directly(self):
        bundles = {'hcom_allReduce__1@group_name': OpTaskBundle(op_name='hcom_allReduce__1', tasks=[object()])}
        ds = DeviceCommDataset(False, bundles)
        with mock.patch('analyzer.communication_matrix_analyzer.CommunicationMatrixParser') as parser_cls:
            parser_cls.return_value.run.return_value = self.expected_data
            result = CommunicationMatrixAnalyzer(self.collection_path, 'text').analyze_dataset(ds)
        parser_cls.assert_called_once_with(bundles)
        self.assertIs(result, self.expected_data)

    def test_process_skips_level0_without_calling_analyze_dataset(self):
        analyzer = CommunicationMatrixAnalyzer(self.collection_path, 'text')
        InfoConfReader()._sample_json = {'profLevel': 'l0'}
        with tempfile.TemporaryDirectory() as tmp:
            prof_dir = os.path.join(tmp, 'PROF_1')
            roots = [(prof_dir, [os.path.join(prof_dir, 'device_0')])]
            with mock.patch(BASE_NAMESPACE + '.discover_prof_device_roots', return_value=roots),                     mock.patch(BASE_NAMESPACE + '.prepare_log'),                     mock.patch(BASE_NAMESPACE + '.LoadInfoManager.load_info'),                     mock.patch('analyzer.communication_dataset_loader.load_device_dataset') as load_ds,                     mock.patch(BASE_NAMESPACE + '.warn') as warning:
                analyzer.process()
        load_ds.assert_not_called()
        warning.assert_called_once_with(
            analyzer.FILE_NAME, 'Analyze rule "communication_matrix" will do nothing in prof level 0.'
        )

    def test_analyze_dataset_should_raise_exception_when_dataset_empty_or_level0_no_tasks(self):
        analyzer = CommunicationMatrixAnalyzer(self.collection_path, 'text')
        for ds in (
            DeviceCommDataset(False, {}),
            DeviceCommDataset(True, {'op@g': OpTaskBundle(op_name='op', tasks=[])}),
        ):
            with pytest.raises(ProfException) as err:
                analyzer.analyze_dataset(ds)
            self.assertEqual(ProfException.PROF_INVALID_DATA_ERROR, err.value.code)

    def test_dump_result_should_flush_db_only_when_export_type_is_db(self):
        with mock.patch(BASE_NAMESPACE + ".check_path_valid"),                 mock.patch(BASE_NAMESPACE + ".dump_analyze_json") as dump_json,                 mock.patch(BASE_NAMESPACE + ".CommunicationAnalyzerModel.flush_communication_data_to_db") as flush_db:
            analyzer = CommunicationMatrixAnalyzer(self.collection_path, 'db')
            analyzer.dump_result(self.collection_path, self.expected_data)

        dump_json.assert_not_called()
        flush_db.assert_called_once_with(self.expected_data, op_group_map=None)
