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
import io
import json
import os
import shutil
import tempfile
import unittest
from datetime import datetime
from datetime import timezone
from unittest import mock

from common_func.ms_constant.str_constant import StrConstant
from common_func.constant import Constant
from common_func.file_slice_helper import FileSliceHelper
from common_func.profiling_scene import ProfilingScene
from common_func.profiling_scene import ExportMode

NAMESPACE = 'common_func.file_slice_helper'

PARAMS_SUMMARY = {
    StrConstant.PARAM_DATA_TYPE: "test",
    StrConstant.PARAM_EXPORT_TYPE: "summary",
    StrConstant.PARAM_EXPORT_FORMAT: "csv",
    StrConstant.PARAM_RESULT_DIR: "test",
    StrConstant.PARAM_EXPORT_DUMP_FOLDER: "summary"
}
PARAMS_TIMELINE = {
    StrConstant.PARAM_DATA_TYPE: "test",
    StrConstant.PARAM_EXPORT_TYPE: "timeline",
    StrConstant.PARAM_EXPORT_FORMAT: "csv",
    StrConstant.PARAM_RESULT_DIR: "test",
    StrConstant.PARAM_EXPORT_DUMP_FOLDER: "timeline"
}


class TestFileSliceHelper(unittest.TestCase):
    def test_set_header_when_normal_then_pass(self):
        check = FileSliceHelper(PARAMS_SUMMARY, [], [])
        check.set_header(["1"])

    def test_check_header_is_empty_when_empty_return_false(self):
        check = FileSliceHelper(PARAMS_SUMMARY, [], [])
        check.header = ["1"]
        self.assertFalse(check.check_header_is_empty())

    def test_check_header_is_empty_when_exist_return_true(self):
        check = FileSliceHelper(PARAMS_SUMMARY, [], [])
        self.assertTrue(check.check_header_is_empty())

    def test_insert_data_when_summary_then_pass(self):
        with mock.patch(NAMESPACE + '.FileSliceHelper.dump_csv_data'):
            check = FileSliceHelper(PARAMS_SUMMARY, [], [])
            check.insert_data(["1"])

    def test_insert_data_when_timeline_then_pass(self):
        with mock.patch(NAMESPACE + '.FileSliceHelper._pretreat_json_data'):
            check = FileSliceHelper(PARAMS_TIMELINE, [], [])
            check.insert_data(["1"])

    def test_dump_csv_data_when_force_then_pass(self):
        with mock.patch(NAMESPACE + '.FileSliceHelper.make_export_file_name'), \
                mock.patch(NAMESPACE + '.create_csv'):
            check = FileSliceHelper(PARAMS_SUMMARY, [], [])
            check.data_list = ["1"]
            check.dump_csv_data(force=True)

    def test_dump_csv_data_when_not_force_but_exceeded_limit_then_pass(self):
        with mock.patch(NAMESPACE + '.FileSliceHelper.make_export_file_name'), \
                mock.patch(NAMESPACE + '.create_csv'):
            check = FileSliceHelper(PARAMS_SUMMARY, [], [])
            check.data_list = ["1"] * 1000001
            check.dump_csv_data()

    def test_data_deduplication_when_exist_header_data_then_get_header(self):
        json_data = [{"name": "acl@qwer", "ph": "M"}, {"name": "abcd"}, {"name": "efgh"}]
        check = FileSliceHelper(PARAMS_TIMELINE, [], [])
        check._pretreat_json_data(json_data)
        self.assertEqual(check.data_list, [{"name": "abcd"}, {"name": "efgh"}])
        self.assertEqual(check.header, [{"name": "acl@qwer", "ph": "M"}])

    def test_data_deduplication_when_first_data_with_cann_then_return_all_data(self):
        json_data = [
            {"name": "acl@qwer", "args": {"connection_id": 1}},
            {"name": "abcd"}, {"name": "efgh"}
        ]
        check = FileSliceHelper(PARAMS_TIMELINE, [], [])
        check._pretreat_json_data(json_data)
        self.assertEqual(check.data_list, json_data)
        self.assertEqual(check.header, [])

    def test_data_deduplication_when_exist_data_with_cann_then_return_all_data(self):
        json_data = [
            {"name": "acl@qwer", "args": {"connection_id": 1}},
            {"name": "acl@yuio", "args": {"connection_id": 2}},
            {"name": "abcd"}, {"name": "efgh"}
        ]
        check = FileSliceHelper(PARAMS_TIMELINE, [], [])
        check.data_list = [{"name": "acl@1234"}]
        check.connection_id_set.add(2)
        check._pretreat_json_data(json_data)
        self.assertEqual(check.data_list,
                         [{"name": "acl@1234"},
                          {'args': {'connection_id': 1}, 'name': 'acl@qwer'},
                          {'name': 'abcd'}, {'name': 'efgh'}])
        self.assertEqual(check.header, [])

    def test_dump_json_data_when_force_then_pass(self):
        with mock.patch(NAMESPACE + '.FileSliceHelper.make_export_file_name'), \
                mock.patch(NAMESPACE + '.FileSliceHelper._create_json'):
            check = FileSliceHelper(PARAMS_TIMELINE, [], [])
            check.data_list = [{"1": 0}]
            check.dump_csv_data(force=True)

    def test_dump_json_data_when_not_force_but_exceeded_limit_then_pass(self):
        with mock.patch(NAMESPACE + '.FileSliceHelper.make_export_file_name'), \
                mock.patch(NAMESPACE + '.FileSliceHelper._create_json'):
            check = FileSliceHelper(PARAMS_TIMELINE, [], [])
            check.data_list = [{"1": 0}] * 3000000
            check.dump_json_data(0, is_need_slice=False)

    def test_create_json_when_normal_then_pass(self):
        with mock.patch(NAMESPACE + '.FdOpen.__enter__', mock.mock_open(read_data='123')), \
                mock.patch(NAMESPACE + '.FdOpen.__exit__'):
            check = FileSliceHelper(PARAMS_TIMELINE, [], [])
            check.data_list = [{"1": 0}]
            check._create_json("test")


    def test_make_export_file_name_should_return_csv_name_when_give_summary_json(self):
        params = {
            "data_type": "abc", "device_id": "0", "model_id": "1", "iter_id": "1",
            "export_type": "summary", "project": "",
            StrConstant.PARAM_EXPORT_DUMP_FOLDER: ""
        }
        with mock.patch(NAMESPACE + '.FileSliceHelper.get_export_prefix_file_name',
                        return_value="abc_0_1_1_slice_0_20230905200300"):
            unittest.TestCase().assertEqual(FileSliceHelper.make_export_file_name(params),
                                            "abc_0_1_1_slice_0_20230905200300.csv")


    def test_make_export_file_name_should_return_json_name_when_give_timeline_json(self):
        params = {
            "data_type": "abc", "device_id": "0", "model_id": "1", "iter_id": "1",
            "export_type": "timeline", "project": "",
            StrConstant.PARAM_EXPORT_DUMP_FOLDER: ""
        }
        with mock.patch(NAMESPACE + '.FileSliceHelper.get_export_prefix_file_name',
                        return_value="abc_0_1_1_slice_0_20230905200300"):
            unittest.TestCase().assertEqual(FileSliceHelper.make_export_file_name(params),
                                            "abc_0_1_1_slice_0_20230905200300.json")

    def test_get_current_time_str_should_return_success_when_input_data_is_valid(self):
        utc_time = datetime.now(tz=timezone.utc)
        current_time = utc_time.replace(tzinfo=timezone.utc).astimezone(tz=None)
        self.assertEqual(FileSliceHelper.get_current_time_str(), current_time.strftime('%Y%m%d%H%M%S'))

    def test_get_current_time_str_should_return_success_when_data_length_is_14(self):
        self.assertEqual(len(FileSliceHelper.get_current_time_str()), 14)

    def test_get_export_prefix_file_name_should_return_name_when_normal(self):
        params = {"data_type": "abc", "device_id": "0", "model_id": "1", "iter_id": "1"}
        ProfilingScene().init(" ")
        ProfilingScene()._scene = Constant.STEP_INFO
        ProfilingScene().set_mode(ExportMode.GRAPH_EXPORT)
        with mock.patch(NAMESPACE + '.FileSliceHelper.get_current_time_str', return_value="20230905200300"):
            self.assertEqual(FileSliceHelper.get_export_prefix_file_name(params, 0, True),
                            "abc_0_1_1_slice_0_20230905200300")
        ProfilingScene().set_mode(ExportMode.ALL_EXPORT)

    def test_make_export_file_name_should_return_json_name_when_give_summary_json(self):
        params = {
            "data_type": "abc", "device_id": "0", "model_id": "1", "iter_id": "1",
            "export_type": "summary", "export_format": "json", "project": "",
            StrConstant.PARAM_EXPORT_DUMP_FOLDER: ""
        }
        with mock.patch(NAMESPACE + '.FileSliceHelper.get_export_prefix_file_name',
                        return_value="abc_0_1_1_slice_0_20230905200300"):
            self.assertEqual(FileSliceHelper.make_export_file_name(params),
                            "abc_0_1_1_slice_0_20230905200300.json")

    def test_make_export_file_name_should_return_csv_name_when_give_summary_csv(self):
        params = {
            "data_type": "abc", "device_id": "0", "model_id": "1", "iter_id": "1",
            "export_type": "summary", "export_format": "csv", "project": "",
            StrConstant.PARAM_EXPORT_DUMP_FOLDER: ""
        }
        with mock.patch(NAMESPACE + '.FileSliceHelper.get_export_prefix_file_name',
                        return_value="abc_0_1_1_slice_0_20230905200300"):
            self.assertEqual(FileSliceHelper.make_export_file_name(params),
                            "abc_0_1_1_slice_0_20230905200300.csv")

    def test_estimate_json_size_matches_json_dumps_across_chunk_sizes(self):
        self.assertEqual(FileSliceHelper.estimate_json_size([]), len(json.dumps([])))
        sample = [
            {'name': 'process_name', 'pid': 1, 'tid': 0, 'ph': 'M', 'args': {'name': 'Ascend'}},
            {'name': 'op_a', 'pid': 1, 'tid': 2, 'ts': 123.45, 'dur': 6.7, 'args': {'k': 'v', 'n': [1, 2]}},
            {'name': 'op_unicode_中文', 'pid': 1, 'tid': 3, 'ts': 200.0, 'flag': True, 'extra': None},
        ] * 4
        expected = len(json.dumps(sample))
        for chunk_size in (1, 2, 3, 5, 12, 100):
            self.assertEqual(FileSliceHelper.estimate_json_size(sample, chunk_size=chunk_size), expected)

    def test_dump_json_sequences_streaming_matches_json_dumps_byte_for_byte(self):
        header = [
            {'name': 'process_name', 'pid': 1, 'tid': 0, 'ph': 'M'},
            {'name': 'thread_name', 'pid': 1, 'tid': 2, 'ph': 'M'},
        ]
        body = [{'name': f'ev_{idx}', 'pid': 1, 'tid': 2, 'ts': idx, 'ph': 'X'} for idx in range(7)]
        for seqs, expected_list in (
            (([], []), []),
            ((header, []), header),
            (([], body), body),
            ((header, body), header + body),
        ):
            expected_raw = json.dumps(expected_list)
            for chunk_size in (1, 2, 3, 5, 50):
                buf = io.StringIO()
                FileSliceHelper.dump_json_sequences(seqs, buf, chunk_size=chunk_size)
                self.assertEqual(buf.getvalue(), expected_raw)

    def test_dump_json_sequences_rejects_invalid_sequences_before_writing(self):
        for bad_input in ("abc", {"a": 1}, ([{"a": 1}], "abc"), ({"a": 1},)):
            buf = io.StringIO()
            with self.assertRaises(TypeError):
                FileSliceHelper.dump_json_sequences(bad_input, buf)
            self.assertEqual(buf.getvalue(), "")

    def test_dump_json_to_file_handles_list_and_non_list_payloads(self):
        for payload in (1, {'status': 0, 'items': [1, 2]}, [], [{'a': 1}, {'b': 2}, {'c': 3}]):
            buf = io.StringIO()
            FileSliceHelper.dump_json_to_file(payload, buf, chunk_size=2)
            self.assertEqual(buf.getvalue(), json.dumps(payload))

    def test_create_json_streams_header_and_data_to_real_file_byte_exact(self):
        tmp_dir = tempfile.mkdtemp()
        try:
            out_path = os.path.join(tmp_dir, 'streamed.json')
            header = [{'name': 'process_name', 'pid': 1, 'tid': 0, 'ph': 'M'}]
            data = [{'name': f'op_{idx}', 'pid': 1, 'tid': 1, 'ts': idx} for idx in range(7)]
            helper = FileSliceHelper(PARAMS_TIMELINE, header, data)
            real_dumps = json.dumps
            with mock.patch.object(FileSliceHelper, 'JSON_STREAM_CHUNK_SIZE', 2), \
                    mock.patch(NAMESPACE + '.json.dumps', wraps=real_dumps) as mock_dumps:
                helper._create_json(out_path)
            self.assertEqual([len(call.args[0]) for call in mock_dumps.call_args_list], [1, 2, 2, 2, 1])
            with open(out_path, 'r') as fr:
                content = fr.read()
            self.assertEqual(content, json.dumps(header + data))
            self.assertEqual(json.loads(content), header + data)
        finally:
            shutil.rmtree(tmp_dir)

    def test_json_streaming_resolves_chunk_size_dynamically_and_handles_invalid_values(self):
        items = [{'name': f'op_{idx}', 'ts': idx} for idx in range(5)]
        expected_raw = json.dumps(items)
        expected_size = len(expected_raw)
        real_dumps = json.dumps

        # Dynamic class constant resolution when chunk_size is omitted or None.
        with mock.patch.object(FileSliceHelper, 'JSON_STREAM_CHUNK_SIZE', 2):
            for explicit_arg in ((), (None,)):
                with mock.patch(NAMESPACE + '.json.dumps', wraps=real_dumps) as mock_dumps:
                    size = FileSliceHelper.estimate_json_size(items, *explicit_arg)
                self.assertEqual(size, expected_size)
                self.assertEqual([len(call.args[0]) for call in mock_dumps.call_args_list], [2, 2, 1])

                buf = io.StringIO()
                with mock.patch(NAMESPACE + '.json.dumps', wraps=real_dumps) as mock_dumps:
                    FileSliceHelper.dump_json_sequences((items,), buf, *explicit_arg)
                self.assertEqual(buf.getvalue(), expected_raw)
                self.assertEqual([len(call.args[0]) for call in mock_dumps.call_args_list], [2, 2, 1])

                buf = io.StringIO()
                with mock.patch(NAMESPACE + '.json.dumps', wraps=real_dumps) as mock_dumps:
                    FileSliceHelper.dump_json_to_file(items, buf, *explicit_arg)
                self.assertEqual(buf.getvalue(), expected_raw)
                self.assertEqual([len(call.args[0]) for call in mock_dumps.call_args_list], [2, 2, 1])

            # Invalid explicit chunk_size values fall back to FileSliceHelper.JSON_STREAM_CHUNK_SIZE.
            for bad_chunk in (0, -3, True, False, '2', 1.5):
                with mock.patch(NAMESPACE + '.json.dumps', wraps=real_dumps) as mock_dumps:
                    self.assertEqual(FileSliceHelper.estimate_json_size(items, chunk_size=bad_chunk), expected_size)
                self.assertEqual([len(call.args[0]) for call in mock_dumps.call_args_list], [2, 2, 1])

                buf = io.StringIO()
                with mock.patch(NAMESPACE + '.json.dumps', wraps=real_dumps) as mock_dumps:
                    FileSliceHelper.dump_json_to_file(items, buf, chunk_size=bad_chunk)
                self.assertEqual(buf.getvalue(), expected_raw)
                self.assertEqual([len(call.args[0]) for call in mock_dumps.call_args_list], [2, 2, 1])

        # Invalid class constant falls back safely to a positive default (4096).
        for bad_default in (None, 0, -4, True, False, 'bad', 2.5):
            with mock.patch.object(FileSliceHelper, 'JSON_STREAM_CHUNK_SIZE', bad_default):
                with mock.patch(NAMESPACE + '.json.dumps', wraps=real_dumps) as mock_dumps:
                    self.assertEqual(FileSliceHelper.estimate_json_size(items), expected_size)
                self.assertEqual([len(call.args[0]) for call in mock_dumps.call_args_list], [5])

                buf = io.StringIO()
                with mock.patch(NAMESPACE + '.json.dumps', wraps=real_dumps) as mock_dumps:
                    FileSliceHelper.dump_json_to_file(items, buf, chunk_size=None)
                self.assertEqual(buf.getvalue(), expected_raw)
                self.assertEqual([len(call.args[0]) for call in mock_dumps.call_args_list], [5])

    def test_pretreat_json_data_handles_missing_args_and_name(self):
        json_data = [
            {'name': 'acl@event', 'ph': 'X'},
            {'name': 'acl@dup', 'args': {'connection_id': 7}, 'ph': 'X'},
            {'name': 'acl@dup2', 'args': {'connection_id': 7}, 'ph': 'X'},
            {'ph': 'X'},
        ]
        helper = FileSliceHelper(PARAMS_TIMELINE, [], [])
        helper._pretreat_json_data(json_data)
        self.assertEqual(len(helper.data_list), 3)
        self.assertEqual(helper.data_list[0], {'name': 'acl@event', 'ph': 'X'})
        self.assertEqual(helper.data_list[1], {'name': 'acl@dup', 'args': {'connection_id': 7}, 'ph': 'X'})
        self.assertEqual(helper.data_list[2], {'ph': 'X'})

    def test_create_json_removes_partial_file_on_serialization_error(self):
        tmp_dir = tempfile.mkdtemp()
        try:
            target = os.path.join(tmp_dir, 'broken.json')
            helper = FileSliceHelper(PARAMS_TIMELINE, [{'ph': 'M', 'name': 'meta'}], [{'bad': object()}])
            with mock.patch('common_func.file_slice_helper.logging.error') as mock_err:
                helper._create_json(target)
            self.assertEqual(mock_err.call_count, 1)
            self.assertFalse(os.path.exists(target))
        finally:
            shutil.rmtree(tmp_dir)


if __name__ == '__main__':
    unittest.main()
