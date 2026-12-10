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
import json
import os
import shutil
import tempfile
import unittest
from datetime import datetime
from datetime import timezone
from unittest import mock

from common_func.constant import Constant
from common_func.ms_constant.number_constant import NumberConstant
from common_func.ms_constant.str_constant import StrConstant
from common_func.msprof_common import MsProfCommonConstant
from common_func.path_manager import PathManager
from common_func.profiling_scene import ProfilingScene
from common_func.file_slice_helper import FileSliceHelper
from common_func.profiling_scene import ExportMode
from msinterface.msprof_data_storage import MsprofDataStorage

NAMESPACE = 'msinterface.msprof_data_storage'


def create_msprof_json_data(path: str):
    if not os.path.exists(path):
        os.makedirs(path)
    device_path = os.path.join(path, "device_0")
    if not os.path.exists(device_path):
        os.mkdir(device_path)
    output = os.path.join(path, PathManager.MINDSTUDIO_PROFILER_OUTPUT)
    if not os.path.exists(output):
        os.mkdir(output)
    json_file = os.path.join(output, 'msprof_20250215160320.json')
    content = ('[{"name": "process_name", "pid": 1084473760, "tid": 0, "ph": "M", "args": {"name": "Ascend Hardware"}},'
               ' {"name": "process_labels", "pid": 1084473760, "tid": 0, "ph": "M", "args": {"labels": "NPU"}}, '
               '{"name": "process_sort_index", "pid": 1084473760, "tid": 0, "ph": "M", "args": {"sort_index": 13}},'
               ' {"name": "thread_name", "pid": 1084473760, "tid": 70001, "ph": "M", "args": {"name":'
               ' "Step Trace(Model ID:1)"}}, {"name": "thread_sort_index", "pid": 1084473760, "tid": 70001, "ph": "M",'
               ' "args": {"sort_index": 70001}}, {"name": "Reduce_1_0", "pid": 1084473760, "tid": 70001, "ts":'
               ' "1730943468310229.220", "dur": 2217.88, "ph": "X", "cat": "Reduce", "args": {"Iteration ID": 1,'
               ' "Reduce End 0": "1730943468312447100", "Reduce Start 0": "1730943468310229220"}}]')
    # 创建并打开文件，模式为 'w'（写入）
    with open(json_file, 'w') as file:
        # 写入内容到文件中
        file.write(content)


@mock.patch.object(MsprofDataStorage, 'SETTING', None)
class TestMsprofDataStorage(unittest.TestCase):

    def test_slice_data_list(self):
        data_list = [
            {'name': 'process_name', 'pid': 21532, 'tid': 0, 'args': {'name': 'AscendCL'}, 'ph': 'M'},
            {'name': 'thread_name', 'pid': 21532, 'tid': 26964, 'args': {'name': 'Thread 26964'}, 'ph': 'M'},
            {
                'name': 'aclrtMalloc', 'pid': 21532, 'tid': 21532, 'ts': 661374107216.124, 'dur': 94.977,
                'args': {'Mode': 'ACL_RTS', 'Process Id': 21532, 'Thread Id': 21532}, 'ph': 'X'
            },
            {
                'name': 'aclrtSetDevice', 'pid': 21532, 'tid': 21591, 'ts': 661374107249.786, 'dur': 19.988,
                'args': {'Mode': 'ACL_RTS', 'Process Id': 21532, 'Thread Id': 21591}, 'ph': 'X'
            }
        ]
        with mock.patch(NAMESPACE + '.MsprofDataStorage.read_slice_config', return_value=('on', 0, 0)):
            key = MsprofDataStorage()
            result = key.slice_data_list(data_list)
        self.assertEqual(len(result[1][0]), 4)
        data_list = [
            {'name': 'process_name', 'pid': 21532, 'tid': 0, 'args': {'name': 'AscendCL'}, 'ph': 'M'},
            {'name': 'thread_name', 'pid': 21532, 'tid': 26964, 'args': {'name': 'Thread 26964'}, 'ph': 'M'},
            {
                'name': 'aclrtMalloc', 'pid': 21532, 'tid': 21532, 'ts': 661374107216.124, 'dur': 94.977,
                'args': {'Mode': 'ACL_RTS', 'Process Id': 21532, 'Thread Id': 21532}, 'ph': 'X'
            },
            {
                'name': 'aclrtSetDevice', 'pid': 21532, 'tid': 21591, 'ts': 661374107249.786, 'dur': 19.988,
                'args': {'Mode': 'ACL_RTS', 'Process Id': 21532, 'Thread Id': 21591}, 'ph': 'X'
            }
        ]
        with mock.patch(NAMESPACE + '.MsprofDataStorage.read_slice_config', return_value=('on', 0, 0)), \
                mock.patch(NAMESPACE + '.MsprofDataStorage.get_slice_times', return_value=2):
            key = MsprofDataStorage()
            result = key.slice_data_list(data_list)
        self.assertEqual(len(result[1][0]), 3)

    def test_export_summary_data_1(self):
        headers = 2
        data = [2]
        params = {"export_format": "csv"}
        with mock.patch(NAMESPACE + '.FileSliceHelper.make_export_file_name', return_value="test_01_1"), \
                mock.patch(NAMESPACE + '.check_file_writable'), \
                mock.patch(NAMESPACE + '.FileSliceHelper.slice_and_dump_summary_data_as_csv', return_value=1) as dump_csv:
            key = MsprofDataStorage()
            result = key.export_summary_data(headers, data, params)
        dump_csv.assert_called_once_with()
        self.assertEqual(result, 1)

    def test_export_summary_data_2(self):
        headers = 1
        data = [1]
        params = {"export_format": "json"}
        with mock.patch(NAMESPACE + '.FileSliceHelper.make_export_file_name', return_value="test_0111"), \
                mock.patch(NAMESPACE + '.check_file_writable'), \
                mock.patch(NAMESPACE + '.create_json', return_value=1):
            key = MsprofDataStorage()
            result = key.export_summary_data(headers, data, params)
        self.assertEqual(result, 1)

    def test_export_summary_data_3(self):
        headers = None
        data = 2
        params = {"export_format": "1"}
        key = MsprofDataStorage()
        result = key.export_summary_data(headers, data, params)
        self.assertEqual(result, 2)

    def test_export_timeline_data_to_json_1(self):
        result = {'test1': 1, 'status': 2}
        params = {"data_type": 1}
        key = MsprofDataStorage()
        res = key.export_timeline_data_to_json(result, params)
        self.assertEqual(res, json.dumps(result))

    def test_export_timeline_data_to_json_2(self):
        result = {'test1': 1}
        params = {"data_type": 1}
        with mock.patch(NAMESPACE + '.FileSliceHelper.make_export_file_name', return_value=1), \
                mock.patch(NAMESPACE + '.check_file_writable'), \
                mock.patch('os.path.exists', return_value=True), \
                mock.patch('os.remove', return_value=True), \
                mock.patch('os.open', return_value=True), \
                mock.patch(NAMESPACE + '.MsprofDataStorage.clear_timeline_dir'), \
                mock.patch('common_func.path_manager.PathManager.get_device_count', return_value=2), \
                mock.patch(NAMESPACE + '.MsprofDataStorage.slice_data_list', return_value=(1, [1])), \
                mock.patch(NAMESPACE + '.FdOpen.__enter__', mock.mock_open(read_data='123')), \
                mock.patch(NAMESPACE + '.FdOpen.__exit__'), \
                mock.patch('os.fdopen', mock.mock_open(read_data='123')):
            key = MsprofDataStorage()
            res = key.export_timeline_data_to_json(result, params)
        params = {
            "data_type": 'str', "device_id": 1, "model_id": 1, "iter_id": 1,
            "export_type": "summary", "export_format": "json", "project": 123
        }
        with mock.patch(NAMESPACE + '.check_file_writable'), \
                mock.patch('os.path.exists', return_value=True), \
                mock.patch('os.remove', return_value=True), \
                mock.patch('os.open', return_value=True), \
                mock.patch(NAMESPACE + '.MsprofDataStorage.clear_timeline_dir'), \
                mock.patch('common_func.path_manager.PathManager.get_device_count', return_value=2), \
                mock.patch(NAMESPACE + '.MsprofDataStorage.slice_data_list', return_value=(1, [1])), \
                mock.patch(NAMESPACE + '.FdOpen.__enter__', mock.mock_open(read_data='123')), \
                mock.patch(NAMESPACE + '.FdOpen.__exit__'), \
                mock.patch('os.fdopen', mock.mock_open(read_data='123')):
            with mock.patch(NAMESPACE + '.PathManager.get_summary_dir', return_value="train"), \
                    mock.patch('os.path.join', return_value=True), \
                    mock.patch('common_func.utils.Utils.is_step_scene', return_value=True):
                key = MsprofDataStorage()
                result = key.export_timeline_data_to_json(result, params)
        self.assertEqual(res, '{"status": 0, "data": [1]}')
        self.assertEqual(result, '{"status": 0, "data": [true]}')

    def test_export_timeline_data_should_return_directly_when_input_contains_status(self):
        result = json.loads('{"status": "123"}')
        params = {"data_type": 2}
        with mock.patch(NAMESPACE + '.check_file_writable'), \
                mock.patch('os.path.exists', return_value=False):
            key = MsprofDataStorage()
            res = key.export_timeline_data_to_json(result, params)
        self.assertEqual(res, '{"status": "123"}')

    def test_export_timeline_data_to_json_4(self):
        result = None
        params = {"data_type": 3}
        key = MsprofDataStorage()
        res = key.export_timeline_data_to_json(result, params)
        self.assertEqual(res, '{"status": 2, "info": "Unable to get 3 data. Maybe the data is not collected, '
                              'or the data may fail to be analyzed."}')

    def test_read_slice_config(self):
        with mock.patch(NAMESPACE + '.check_file_writable'), \
                mock.patch('os.path.exists', return_value=True), \
                mock.patch('os.remove', return_value=True), \
                mock.patch('os.open', return_value=True), \
                mock.patch('os.fdopen', mock.mock_open(
                    read_data='{"slice_switch": "on","slice_file_size": 0,"slice_method": 0}')):
            key = MsprofDataStorage()
            res = key.read_slice_config()
            self.assertEqual(res, ('off', 0, 0))

    def test_timeline_dir(self):
        with mock.patch(NAMESPACE + '.PathManager.get_timeline_dir', return_value='test'), \
                mock.patch('os.listdir', return_value=['acl_0_0_1.json']), \
                mock.patch(NAMESPACE + '.check_file_writable'), \
                mock.patch('os.remove'):
            MsprofDataStorage.clear_timeline_dir({'data_type': 'acl'})

    def test_get_slice_times1(self):
        with mock.patch(NAMESPACE + '.logging.warning'):
            key = MsprofDataStorage()
            key.data_list = [{'test': 'test'} for _ in range(10000000)]
            key.tid_set = {i for i in range(100)}
            key.get_slice_times('a', 1)

    def test_get_slice_times2(self):
        with mock.patch(NAMESPACE + '.logging.warning'):
            key = MsprofDataStorage()
            key.data_list = []
            key.tid_set = {i for i in range(10000000)}
            key.get_slice_times('a', 1)

    def test_slice_msprof_json_for_so_with_empty_path(self):
        MsprofDataStorage.slice_msprof_json_for_so('', dict())

    def test_slice_msprof_json_for_so_with_size_lower_than_200(self):
        with mock.patch('os.path.getsize', return_value=100), \
                mock.patch(NAMESPACE + '.MsprofDataStorage.read_slice_config', return_value=('on', 0, 0)):
            MsprofDataStorage.slice_msprof_json_for_so("test", dict())

    def test_slice_msprof_json_for_so(self):
        tmp_dir = tempfile.mkdtemp()
        slice_dir = os.path.join(tmp_dir, "test_slice_for_so")
        params = {
            StrConstant.PARAM_RESULT_DIR: slice_dir,
            StrConstant.PARAM_EXPORT_DUMP_FOLDER: os.path.join(slice_dir, 'mindstudio_profiler_output'),
            StrConstant.PARAM_EXPORT_TYPE: MsProfCommonConstant.TIMELINE,
            StrConstant.PARAM_DATA_TYPE: 'msprof'
        }
        create_msprof_json_data(slice_dir)
        trace_file = os.path.join(slice_dir, 'mindstudio_profiler_output/msprof_20250215160320.json')
        with mock.patch('os.path.getsize', return_value=300), \
                mock.patch(NAMESPACE + '.MsprofDataStorage.read_slice_config', return_value=('on', 0, 0)):
            MsprofDataStorage.slice_msprof_json_for_so(trace_file, params)
        shutil.rmtree(tmp_dir)

    def test_max_json_file_size_should_reuse_shared_constant(self):
        # 原 20GB 的专用上限已改为复用通用读取上限
        self.assertEqual(Constant.MAX_READ_FILE_BYTES, MsprofDataStorage.MAX_JSON_FILE_SIZE)

    def test_slice_data_list_should_preserve_remainder_events_when_not_divisible(self):
        headers = [
            {'name': 'process_name', 'pid': 21532, 'tid': 0, 'args': {'name': 'AscendCL'}, 'ph': 'M'},
            {'name': 'thread_name', 'pid': 21532, 'tid': 1, 'args': {'name': 'Thread 1'}, 'ph': 'M'},
        ]
        events = [
            {'name': f'op_{idx}', 'pid': 21532, 'tid': 1, 'ts': 1000.0 + idx, 'dur': 5.0, 'ph': 'X'}
            for idx in range(10)
        ]
        # Reverse order to also verify timestamp sorting before remainder-preserving slicing.
        data_list = headers + list(reversed(events))
        with mock.patch(NAMESPACE + '.MsprofDataStorage.read_slice_config', return_value=('on', 0, 0)), \
                mock.patch(NAMESPACE + '.MsprofDataStorage.get_slice_times', return_value=3):
            storage = MsprofDataStorage()
            is_sliced, slices = storage.slice_data_list(data_list)

        self.assertTrue(is_sliced)
        self.assertEqual(len(slices), 3)
        body_counts = [len(s) - len(headers) for s in slices]
        self.assertEqual(body_counts, [4, 3, 3])
        reconstructed = []
        for s in slices:
            self.assertEqual(s[:len(headers)], headers)
            reconstructed.extend(s[len(headers):])
        self.assertEqual(reconstructed, events)

    def test_slice_data_list_should_keep_divisible_distribution_unchanged(self):
        headers = [
            {'name': 'process_name', 'pid': 100, 'tid': 0, 'args': {'name': 'AscendCL'}, 'ph': 'M'},
        ]
        events = [
            {'name': f'op_{idx}', 'pid': 100, 'tid': 1, 'ts': float(idx + 1), 'dur': 1.0, 'ph': 'X'}
            for idx in range(9)
        ]
        with mock.patch(NAMESPACE + '.MsprofDataStorage.read_slice_config', return_value=('on', 0, 0)), \
                mock.patch(NAMESPACE + '.MsprofDataStorage.get_slice_times', return_value=3):
            storage = MsprofDataStorage()
            is_sliced, slices = storage.slice_data_list(headers + events)

        self.assertTrue(is_sliced)
        self.assertEqual([len(s) for s in slices], [4, 4, 4])
        reconstructed = [item for s in slices for item in s[1:]]
        self.assertEqual(reconstructed, events)

    def test_slice_data_list_should_cap_slices_when_slice_count_exceeds_event_count(self):
        headers = [
            {'name': 'process_name', 'pid': 100, 'tid': 0, 'args': {'name': 'AscendCL'}, 'ph': 'M'},
        ]
        events = [
            {'name': f'op_{idx}', 'pid': 100, 'tid': 1, 'ts': float(idx + 1), 'dur': 1.0, 'ph': 'X'}
            for idx in range(3)
        ]
        with mock.patch(NAMESPACE + '.MsprofDataStorage.read_slice_config', return_value=('on', 0, 0)), \
                mock.patch(NAMESPACE + '.MsprofDataStorage.get_slice_times', return_value=5):
            storage = MsprofDataStorage()
            is_sliced, slices = storage.slice_data_list(headers + events)

        self.assertTrue(is_sliced)
        self.assertEqual(len(slices), 3)
        self.assertEqual([len(s) for s in slices], [2, 2, 2])
        reconstructed = [item for s in slices for item in s[1:]]
        self.assertEqual(reconstructed, events)

    def test_slice_data_list_should_not_slice_when_fewer_than_two_events(self):
        only_headers = [
            {'name': 'process_name', 'pid': 100, 'tid': 0, 'args': {'name': 'AscendCL'}, 'ph': 'M'},
        ]
        with mock.patch(NAMESPACE + '.MsprofDataStorage.read_slice_config', return_value=('on', 0, 0)), \
                mock.patch(NAMESPACE + '.MsprofDataStorage.get_slice_times', return_value=3):
            is_sliced, slices = MsprofDataStorage().slice_data_list(list(only_headers))
        self.assertFalse(is_sliced)
        self.assertEqual(slices, [only_headers])

        single_event = only_headers + [{'name': 'op_0', 'pid': 100, 'tid': 1, 'ts': 1.0, 'dur': 1.0, 'ph': 'X'}]
        with mock.patch(NAMESPACE + '.MsprofDataStorage.read_slice_config', return_value=('on', 0, 0)), \
                mock.patch(NAMESPACE + '.MsprofDataStorage.get_slice_times', return_value=3):
            is_sliced, slices = MsprofDataStorage().slice_data_list(list(single_event))
        self.assertFalse(is_sliced)
        self.assertEqual(slices, [single_event])

    def test_update_timeline_head_should_extract_leading_metadata_in_place(self):
        headers = [{'name': f'meta_{idx}', 'pid': 1, 'tid': idx, 'ph': 'M'} for idx in range(50)]
        events = [{'name': f'ev_{idx}', 'pid': 1, 'tid': 1, 'ts': float(idx + 1), 'ph': 'X'} for idx in range(100)]
        data_list = headers + events
        storage = MsprofDataStorage()
        storage.data_list = data_list
        storage._update_timeline_head()

        self.assertEqual(storage.timeline_head, headers)
        self.assertEqual(storage.data_list, events)
        self.assertIs(storage.data_list, data_list)

    def test_set_tid_should_deduplicate_pid_tid_pairs_before_formatting(self):
        storage = MsprofDataStorage()
        storage.data_list = [
            {'pid': 21532, 'tid': 0, 'ph': 'M'},
            {'pid': 21532, 'tid': 0, 'ph': 'M'},
            {'pid': 100, 'tid': 200, 'ph': 'X'},
            {'pid': '100', 'tid': '200', 'ph': 'X'},
            {'pid': 100, 'tid': 200, 'ph': 'X'},
            {'pid': 21532, 'tid': '', 'ph': 'X'},
            {'pid': '', 'tid': 99, 'ph': 'X'},
            {'tid': 99, 'ph': 'X'},
            {'pid': 21532, 'tid': 21532, 'ph': 'X'},
            {'pid': [1], 'tid': 2, 'ph': 'X'},
        ]
        storage.set_tid()
        self.assertEqual(storage.tid_set, {'21532-0', '100-200', '21532-21532', '[1]-2'})

    def test_slice_msprof_json_for_so_should_respect_mb_unit_when_below_limit(self):
        tmp_dir = tempfile.mkdtemp()
        try:
            slice_dir = os.path.join(tmp_dir, "test_slice_mb_unit")
            params = {
                StrConstant.PARAM_RESULT_DIR: slice_dir,
                StrConstant.PARAM_EXPORT_DUMP_FOLDER: os.path.join(slice_dir, 'mindstudio_profiler_output'),
                StrConstant.PARAM_EXPORT_TYPE: MsProfCommonConstant.TIMELINE,
                StrConstant.PARAM_DATA_TYPE: 'msprof',
            }
            create_msprof_json_data(slice_dir)
            trace_file = os.path.join(slice_dir, 'mindstudio_profiler_output', 'msprof_20250215160320.json')
            # 300 MB file vs 500 MB configured limit: must warn and skip slicing.
            with mock.patch('os.path.getsize', return_value=300 * 1024 * 1024), \
                    mock.patch(NAMESPACE + '.MsprofDataStorage.read_slice_config', return_value=('on', 500, 0)), \
                    mock.patch(NAMESPACE + '.warn') as mock_warn, \
                    mock.patch(NAMESPACE + '.FileOpen') as mock_file_open:
                MsprofDataStorage.slice_msprof_json_for_so(trace_file, params)

            mock_warn.assert_called_once()
            mock_file_open.assert_not_called()
            self.assertTrue(os.path.exists(trace_file))
        finally:
            shutil.rmtree(tmp_dir)

    def test_slice_msprof_json_for_so_should_slice_and_preserve_all_events_when_above_mb_limit(self):
        tmp_dir = tempfile.mkdtemp()
        try:
            slice_dir = os.path.join(tmp_dir, "test_slice_above_limit")
            output_dir = os.path.join(slice_dir, PathManager.MINDSTUDIO_PROFILER_OUTPUT)
            os.makedirs(os.path.join(slice_dir, "device_0"))
            os.makedirs(output_dir)
            trace_file = os.path.join(output_dir, 'msprof_20250215160320.json')
            headers = [
                {'name': 'process_name', 'pid': 10, 'tid': 0, 'ph': 'M', 'args': {'name': 'Ascend'}},
                {'name': 'thread_name', 'pid': 10, 'tid': 1, 'ph': 'M', 'args': {'name': 'Stream 1'}},
            ]
            events = [
                {'name': f'kernel_{idx}', 'pid': 10, 'tid': 1, 'ts': f'{1000 + idx}.5', 'dur': 2.0, 'ph': 'X'}
                for idx in range(5)
            ]
            with open(trace_file, 'w') as file:
                json.dump(headers + list(reversed(events)), file)

            params = {
                StrConstant.PARAM_RESULT_DIR: slice_dir,
                StrConstant.PARAM_EXPORT_DUMP_FOLDER: output_dir,
                StrConstant.PARAM_EXPORT_TYPE: MsProfCommonConstant.TIMELINE,
                StrConstant.PARAM_DATA_TYPE: 'msprof',
            }
            # 600 MB file vs 250 MB limit -> 1 + 600 // 250 = 3 slices for 5 events -> [2, 2, 1].
            with mock.patch('os.path.getsize', return_value=600 * 1024 * 1024), \
                    mock.patch(NAMESPACE + '.MsprofDataStorage.read_slice_config', return_value=('on', 250, 0)):
                MsprofDataStorage.slice_msprof_json_for_so(trace_file, params)

            self.assertFalse(os.path.exists(trace_file))
            slice_files = sorted(f for f in os.listdir(output_dir) if '_slice_' in f)
            self.assertEqual(len(slice_files), 3)
            reconstructed = []
            slice_body_sizes = []
            for file_name in slice_files:
                with open(os.path.join(output_dir, file_name), 'r') as fr:
                    loaded = json.load(fr)
                self.assertEqual(loaded[:len(headers)], headers)
                reconstructed.extend(loaded[len(headers):])
                slice_body_sizes.append(len(loaded) - len(headers))
            self.assertEqual(slice_body_sizes, [2, 2, 1])
            self.assertEqual(reconstructed, events)
        finally:
            shutil.rmtree(tmp_dir)

    def test_slice_msprof_json_for_so_should_keep_original_when_strategy_does_not_slice(self):
        tmp_dir = tempfile.mkdtemp()
        try:
            slice_dir = os.path.join(tmp_dir, "test_slice_not_needed")
            params = {
                StrConstant.PARAM_RESULT_DIR: slice_dir,
                StrConstant.PARAM_EXPORT_DUMP_FOLDER: os.path.join(slice_dir, PathManager.MINDSTUDIO_PROFILER_OUTPUT),
                StrConstant.PARAM_EXPORT_TYPE: MsProfCommonConstant.TIMELINE,
                StrConstant.PARAM_DATA_TYPE: 'msprof',
            }
            create_msprof_json_data(slice_dir)
            output_dir = os.path.join(slice_dir, PathManager.MINDSTUDIO_PROFILER_OUTPUT)
            trace_file = os.path.join(output_dir, 'msprof_20250215160320.json')
            with open(trace_file, 'rb') as fr:
                original_bytes = fr.read()
            with mock.patch('os.path.getsize', return_value=300 * 1024 * 1024), \
                    mock.patch(NAMESPACE + '.MsprofDataStorage.read_slice_config', return_value=('on', 0, 0)):
                MsprofDataStorage.slice_msprof_json_for_so(trace_file, params)

            self.assertTrue(os.path.exists(trace_file))
            with open(trace_file, 'rb') as fr:
                self.assertEqual(fr.read(), original_bytes)
            self.assertEqual([f for f in os.listdir(output_dir) if '_slice_' in f], [])
        finally:
            shutil.rmtree(tmp_dir)

    def test_get_slice_times_should_return_zero_in_o1_for_infeasible_row_count(self):
        storage = MsprofDataStorage()
        storage.data_list = [{'name': 'op', 'ts': 1.0}] * 100000
        # 6000 tracks => base loading time = 5.1 * 6000 / 1000 = 30.6 >= 30 (infeasible for both strategies).
        storage.tid_set = {f'1-{idx}' for idx in range(6000)}
        with mock.patch.object(FileSliceHelper, 'estimate_json_size') as mock_est:
            self.assertEqual(storage.get_slice_times(0, 0), 0)
            self.assertEqual(storage.get_slice_times(0, 1), 0)
        mock_est.assert_not_called()

    def test_get_slice_times_should_return_zero_for_infeasible_single_record_slice(self):
        storage = MsprofDataStorage()
        storage.data_list = [{'name': 'op'}] * 50000
        # 1960 tracks => base time = 9.996 (< 10), but coefficient = 1000 makes even 1 record >= 10s.
        storage.tid_set = {f'1-{idx}' for idx in range(1960)}
        infeasible_bytes = 50000 * 80 * 1000
        self.assertEqual(storage.get_slice_times(0, 1, device_count=1, data_size=infeasible_bytes), 0)

    def test_get_slice_times_binary_search_finds_minimal_feasible_slice_count(self):
        cases = [
            (200000, 1950, 1, 1, 200000 * 240),
            (1000000, 500, 1, 1, 1000000 * 400),
            (500000, 200, 0, 4, 500000 * 320),
        ]
        for list_len, row_cnt, method, dev_cnt, byte_size in cases:
            storage = MsprofDataStorage()
            storage.data_list = [{'a': 1}] * list_len
            storage.tid_set = set(range(row_cnt))
            slice_count = storage.get_slice_times(0, method, device_count=dev_cnt, data_size=byte_size)
            self.assertGreaterEqual(slice_count, 2)

            coeff = (byte_size + list_len * 80 - 1) // (list_len * 80)
            scale = 1 + dev_cnt // 2
            threshold = 10 if method == 1 else 30

            # slice_count must satisfy time_level < threshold
            len_ok = (list_len + slice_count - 1) // slice_count
            level_ok = storage._get_time_level(
                MsprofDataStorage._calculate_loading_time(row_cnt, len_ok * coeff) * scale
            )
            self.assertLess(level_ok, threshold)

            # slice_count - 1 must NOT satisfy time_level < threshold (proving exact minimality)
            len_prev = (list_len + (slice_count - 1) - 1) // (slice_count - 1)
            level_prev = storage._get_time_level(
                MsprofDataStorage._calculate_loading_time(row_cnt, len_prev * coeff) * scale
            )
            self.assertGreaterEqual(level_prev, threshold)

    def test_get_slice_times_size_limit_thresholds(self):
        storage = MsprofDataStorage()
        storage.data_list = [{'name': 'op', 'ts': idx} for idx in range(10)]
        storage.tid_set = {'1-1'}
        mb = 1024 * 1024
        self.assertEqual(storage.get_slice_times(200, 0, data_size=200 * mb), 0)
        self.assertEqual(storage.get_slice_times(200, 0, data_size=200 * mb + 1), 2)
        self.assertEqual(storage.get_slice_times(200, 0, data_size=201 * mb), 2)
        self.assertEqual(storage.get_slice_times(300, 0, data_size=300 * mb), 0)
        self.assertEqual(storage.get_slice_times(300, 0, data_size=300 * mb + 1), 2)
        self.assertEqual(storage.get_slice_times(300, 0, data_size=600 * mb), 2)
        self.assertEqual(storage.get_slice_times(300, 0, data_size=600 * mb + 1), 3)
        self.assertEqual(storage.get_slice_times(200, 0, data_size=650 * mb), 4)

    def test_get_slice_times_accounts_for_duplicated_header_at_exact_limit_multiples(self):
        storage = MsprofDataStorage()
        storage.timeline_head = [{'name': 'process_name', 'pid': 1, 'tid': 0, 'ph': 'M'}]
        storage.data_list = [{'name': 'op', 'ts': idx} for idx in range(10)]
        storage.tid_set = {'1-1'}
        mb = 1024 * 1024
        header_bytes = 1 * mb
        with mock.patch.object(FileSliceHelper, 'estimate_json_size', return_value=header_bytes):
            # Whole file <= limit still does not slice.
            self.assertEqual(storage.get_slice_times(200, 0, data_size=200 * mb), 0)
            # Exact multiples of 200 MB with a 1 MB header repeated per slice must add a slice
            # so each output slice stays within 200 MB (header + body / count <= 200 MB).
            for total_mb, expected_count in ((400, 3), (600, 4), (800, 5), (1000, 6)):
                count = storage.get_slice_times(200, 0, data_size=total_mb * mb)
                self.assertEqual(count, expected_count)
                per_slice_bytes = header_bytes + (total_mb * mb - header_bytes) / count
                self.assertLessEqual(per_slice_bytes, 200 * mb)

    def test_write_json_files_streaming_output_matches_json_dumps(self):
        tmp_dir = tempfile.mkdtemp()
        try:
            output_dir = os.path.join(tmp_dir, 'timeline')
            os.makedirs(output_dir)
            params = {
                StrConstant.PARAM_RESULT_DIR: tmp_dir,
                StrConstant.PARAM_EXPORT_DUMP_FOLDER: 'timeline',
                StrConstant.PARAM_EXPORT_TYPE: MsProfCommonConstant.TIMELINE,
                StrConstant.PARAM_DATA_TYPE: 'msprof',
            }
            slices = [
                [{'name': f'ev_{idx}', 'pid': 1, 'tid': 2, 'ts': idx} for idx in range(7)],
                [{'name': f'ev_{idx}', 'pid': 1, 'tid': 2, 'ts': idx} for idx in range(7, 13)],
            ]
            real_dumps = json.dumps
            with mock.patch.object(FileSliceHelper, 'JSON_STREAM_CHUNK_SIZE', 3), \
                    mock.patch.object(FileSliceHelper, 'get_current_time_str', return_value='20261205120000'), \
                    mock.patch('common_func.file_slice_helper.json.dumps', wraps=real_dumps) as mock_dumps:
                status, paths = MsprofDataStorage.write_json_files((True, slices), params, is_clear=False)

            self.assertEqual(status, 0)
            self.assertEqual(len(paths), 2)
            self.assertEqual([len(call.args[0]) for call in mock_dumps.call_args_list], [3, 3, 1, 3, 3])
            for path, expected in zip(paths, slices):
                with open(path, 'r') as fr:
                    raw = fr.read()
                self.assertEqual(raw, json.dumps(expected))
                self.assertEqual(json.loads(raw), expected)
        finally:
            shutil.rmtree(tmp_dir)

    def test_get_slice_times_estimates_json_size_in_multiple_chunks_dynamically(self):
        storage = MsprofDataStorage()
        storage.data_list = [{'name': f'ev_{idx}', 'pid': 1, 'tid': 2, 'ts': idx} for idx in range(7)]
        storage.tid_set = {'1-2'}
        real_dumps = json.dumps
        with mock.patch.object(FileSliceHelper, 'JSON_STREAM_CHUNK_SIZE', 3), \
                mock.patch('common_func.file_slice_helper.json.dumps', wraps=real_dumps) as mock_dumps:
            slice_count = storage.get_slice_times(0, 0, device_count=1, data_size=0)
        self.assertEqual(slice_count, 0)
        self.assertEqual([len(call.args[0]) for call in mock_dumps.call_args_list], [3, 3, 1])

    def test_write_json_files_cleans_up_all_slices_on_midstream_failure(self):
        tmp_dir = tempfile.mkdtemp()
        try:
            output_dir = os.path.join(tmp_dir, 'timeline')
            os.makedirs(output_dir)
            params = {
                StrConstant.PARAM_RESULT_DIR: tmp_dir,
                StrConstant.PARAM_EXPORT_DUMP_FOLDER: 'timeline',
                StrConstant.PARAM_EXPORT_TYPE: MsProfCommonConstant.TIMELINE,
                StrConstant.PARAM_DATA_TYPE: 'msprof',
            }
            slices = [
                [{'name': 'ok_0', 'pid': 1, 'tid': 2, 'ts': 1}],
                [{'name': 'ok_1', 'pid': 1, 'tid': 2, 'ts': 2}, {'bad': object()}],
            ]
            with mock.patch.object(FileSliceHelper, 'JSON_STREAM_CHUNK_SIZE', 1), \
                    mock.patch.object(FileSliceHelper, 'get_current_time_str', return_value='20261206120000'), \
                    mock.patch(NAMESPACE + '.logging.error') as mock_err:
                status, err = MsprofDataStorage.write_json_files((True, slices), params, is_clear=False)

            self.assertEqual(status, NumberConstant.ERROR)
            self.assertIsInstance(err, TypeError)
            self.assertEqual(mock_err.call_count, 1)
            self.assertEqual(os.listdir(output_dir), [])
        finally:
            shutil.rmtree(tmp_dir)


if __name__ == '__main__':
    unittest.main()
