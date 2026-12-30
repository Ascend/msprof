#!/usr/bin/env python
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
"""
function:
Copyright Huawei Technologies Co., Ltd. 2020-2021. All rights reserved.
"""
import os
import tempfile
import unittest
from argparse import Namespace, ArgumentTypeError
from contextlib import ExitStack
from pathlib import Path
from unittest import mock

from common_func.info_conf_reader import InfoConfReader
from common_func.profiling_scene import ExportMode
from common_func.profiling_scene import ProfilingScene
from msinterface.msprof_entrance import MsprofEntrance

NAMESPACE = 'msinterface.msprof_entrance'


class TestMsprofEntrance(unittest.TestCase):

    NO_INPUT_COMMAND_CASES = (
        (['import'], 'msinterface.msprof_import'),
        (['export', 'summary'], 'msinterface.msprof_export'),
        (['export', 'all'], 'msinterface.msprof_export'),
        (['query'], 'msinterface.msprof_query'),
        (['analyze', '--rule', 'communication'], 'msinterface.msprof_analyze'),
        (['analyze', '--rule', 'communication_matrix'], 'msinterface.msprof_analyze'),
    )

    def _assert_no_input_warning(self, root, arguments, namespace):
        warn_ns = 'analyzer.base_communication_analyzer' if arguments[0] == 'analyze' else namespace
        with mock.patch('sys.argv', ['msprof.py', *arguments, '-dir', root]), \
                mock.patch(warn_ns + '.warn') as warning, \
                mock.patch(NAMESPACE + '.error') as error:
            with self.assertRaises(SystemExit) as context:
                MsprofEntrance().main()
            self.assertEqual(context.exception.code, 0)
            error.assert_not_called()
            warning.assert_any_call(
                namespace.rsplit('.', 1)[-1] + '.py',
                f'The path "{os.path.realpath(root)}" does not contain valid profiling data.'
            )

    def test_main_should_warn_and_exit_zero_when_no_input_is_recognized(self):
        with tempfile.TemporaryDirectory() as root:
            os.mkdir(os.path.join(root, 'invalid_dir'))
            for arguments, namespace in self.NO_INPUT_COMMAND_CASES:
                with self.subTest(command=arguments):
                    self._assert_no_input_warning(root, arguments, namespace)

    def test_main_should_warn_and_exit_zero_when_only_child_is_inaccessible(self):
        real_listdir = os.listdir
        with tempfile.TemporaryDirectory() as root:
            invalid_path = os.path.join(root, 'invalid_dir')
            os.mkdir(invalid_path)

            def listdir_with_invalid_child(path):
                if os.path.realpath(path) == os.path.realpath(invalid_path):
                    raise PermissionError('invalid child directory')
                return real_listdir(path)

            for arguments, namespace in self.NO_INPUT_COMMAND_CASES:
                with self.subTest(command=arguments), \
                        mock.patch('os.listdir', side_effect=listdir_with_invalid_child) as scan:
                    self._assert_no_input_warning(root, arguments, namespace)
                    scan.assert_any_call(invalid_path)

    def test_query_parent_should_warn_without_error_when_info_is_in_grandchild(self):
        with tempfile.TemporaryDirectory() as root:
            device_path = Path(root, 'PROF_1', 'device_0')
            device_path.mkdir(parents=True)
            (device_path / 'info.json.0').write_text('{}', encoding='utf-8')
            with mock.patch('sys.argv', ['msprof.py', 'query', '-dir', root]), \
                    mock.patch('msinterface.msprof_query.warn') as warning, \
                    mock.patch(NAMESPACE + '.error') as error:
                with self.assertRaises(SystemExit) as context:
                    MsprofEntrance().main()
                self.assertEqual(context.exception.code, 0)
                error.assert_not_called()
                self.assertTrue(any('does not contain valid profiling data' in str(call)
                                    for call in warning.call_args_list))

    @classmethod
    def setUpClass(cls):
        if os.path.exists("test_entrance_dir"):
            import shutil
            shutil.rmtree("test_entrance_dir")
        os.makedirs("test_entrance_dir/subdir", exist_ok=True)

    @classmethod
    def tearDownClass(cls):
        import shutil
        shutil.rmtree("test_entrance_dir")

    def test_main(self):
        args = ["msprof_entrance.py", "query", "-dir", "test_entrance_dir"]
        collection_path = {"collection_path": "test_entrance_dir"}
        args_co = Namespace(**collection_path)
        with mock.patch('sys.argv', args), \
                mock.patch('argparse.ArgumentParser.parse_args', return_value=args_co), \
                mock.patch(NAMESPACE + '.QueryCommand.process'), \
                mock.patch(NAMESPACE + '.check_path_valid'), \
                mock.patch('sys.exit'):
            MsprofEntrance().main()

    def test_main_should_dispatch_all_commands_when_child_dir_cannot_be_scanned(self):
        command_cases = (
            (["import"], 'msinterface.msprof_import.ImportCommand._start_parse'),
            (["export", "summary"], 'msinterface.msprof_export.ExportCommand._start_parse'),
            (["query"], 'msinterface.msprof_query.QueryCommand._do_get_query_data'),
            (["analyze", "--rule", "communication"],
             'analyzer.communication_dataset_loader.load_device_dataset'),
        )
        real_listdir = os.listdir
        with tempfile.TemporaryDirectory() as root:
            device_path = os.path.join(root, 'device_0')
            invalid_path = os.path.join(root, 'invalid_dir')
            os.mkdir(device_path)
            os.mkdir(invalid_path)
            Path(device_path, 'info.json.0').write_text('{}', encoding='utf-8')

            def listdir_with_invalid_child(path):
                if os.path.realpath(path) == invalid_path:
                    raise PermissionError('invalid child directory')
                return real_listdir(path)

            for command_args, processing_path in command_cases:
                with self.subTest(command=command_args[0]), ExitStack() as stack:
                    stack.enter_context(mock.patch('sys.argv', ['msprof.py', *command_args, '-dir', root]))
                    scan = stack.enter_context(mock.patch('os.listdir', side_effect=listdir_with_invalid_child))
                    stack.enter_context(mock.patch('framework.load_info_manager.LoadInfoManager.load_info'))
                    stack.enter_context(mock.patch.object(InfoConfReader(), 'is_level0', return_value=False))
                    stack.enter_context(mock.patch('msinterface.msprof_export.run_in_subprocess',
                                                   side_effect=lambda func, *args: func(*args)))
                    stack.enter_context(mock.patch('msinterface.msprof_export.ExportCommand._start_calculate'))
                    stack.enter_context(mock.patch('msinterface.msprof_export.ExportCommand._start_view'))
                    processing = stack.enter_context(mock.patch(processing_path, return_value=[]))
                    with self.assertRaises(SystemExit) as context:
                        MsprofEntrance().main()
                    self.assertEqual(context.exception.code, 0)
                    scan.assert_any_call(invalid_path)
                    processing.assert_called_once()
                    if command_args[0] in ('import', 'export'):
                        self.assertEqual(processing.call_args.args[0]['device'], [device_path])
                    elif command_args[0] == 'analyze':
                        self.assertEqual(processing.call_args.args[0], device_path)
                    else:
                        processing.assert_called_once_with(device_path)

    def test_main_should_dispatch_all_export_command(self):
        """export all 与 export summary 走同一处理链，独立用例避免与批量用例的子用例数耦合。"""
        real_listdir = os.listdir
        with tempfile.TemporaryDirectory() as root:
            device_path = os.path.join(root, 'device_0')
            invalid_path = os.path.join(root, 'invalid_dir')
            os.mkdir(device_path)
            os.mkdir(invalid_path)
            Path(device_path, 'info.json.0').write_text('{}', encoding='utf-8')

            def listdir_with_invalid_child(path):
                if os.path.realpath(path) == invalid_path:
                    raise PermissionError('invalid child directory')
                return real_listdir(path)

            with ExitStack() as stack:
                stack.enter_context(mock.patch('sys.argv', ['msprof.py', 'export', 'all', '-dir', root]))
                scan = stack.enter_context(mock.patch('os.listdir', side_effect=listdir_with_invalid_child))
                stack.enter_context(mock.patch('framework.load_info_manager.LoadInfoManager.load_info'))
                stack.enter_context(mock.patch('msinterface.msprof_export.run_in_subprocess',
                                               side_effect=lambda func, *args: func(*args)))
                stack.enter_context(mock.patch('msinterface.msprof_export.ExportCommand._start_calculate'))
                stack.enter_context(mock.patch('msinterface.msprof_export.ExportCommand._start_view'))
                processing = stack.enter_context(
                    mock.patch('msinterface.msprof_export.ExportCommand._start_parse', return_value=[]))
                with self.assertRaises(SystemExit) as context:
                    MsprofEntrance().main()
                self.assertEqual(context.exception.code, 0)
                scan.assert_any_call(invalid_path)
                processing.assert_called_once()
                self.assertEqual(processing.call_args.args[0]['device'], [device_path])

    def test_reports_argument_is_accepted_by_every_export_subcommand(self):
        # -reports 需同时作用于 timeline、summary、db 与 all：
        # 回退路径下 summary/db 会各自单独调用，必须能接收该参数。
        parser = MsprofEntrance().construct_arg_parser()[0]
        for command_type in ('timeline', 'summary', 'db', 'all'):
            with self.subTest(command_type=command_type):
                parsed = parser.parse_args(['export', command_type, '-dir', 'dir', '-reports', 'reports.json'])
                self.assertEqual(parsed.reports_path, 'reports.json')

    def test_main_should_set_all_export_false_when_set_model_id_and_iteration_id(self):
        args = ["msprof.py", "export", "summary", "-dir", "test_entrance_dir", "--model-id", "1", "--iteration-id", "2"]
        with mock.patch('sys.argv', args), \
                mock.patch(NAMESPACE + '.check_path_valid'), \
                mock.patch(NAMESPACE + '.ExportCommand.process'), \
                mock.patch('sys.exit'):
            MsprofEntrance().main()
            self.assertFalse(ProfilingScene().is_all_export())

    def test_main_should_print_error_when_set_model_id_but_no_iteration_id(self):
        args = ["msprof.py", "export", "summary", "-dir", "test_entrance_dir", "--model-id", "1"]
        with mock.patch('sys.argv', args), \
                mock.patch('common_func.common.error'), \
                mock.patch(NAMESPACE + '.check_path_valid'), \
                mock.patch(NAMESPACE + '.ExportCommand.process'), \
                mock.patch('sys.exit'):
            MsprofEntrance().main()

    def test_main_should_raise_system_exit_when_no_argument(self):
        args = ["msprof.py"]
        with mock.patch('sys.argv', args), \
                mock.patch('common_func.common.error'), \
                mock.patch(NAMESPACE + '.check_path_valid'), \
                mock.patch(NAMESPACE + '.check_path_char_valid'), \
                mock.patch(NAMESPACE + '.ExportCommand.process'):
            with self.assertRaises(SystemExit):
                MsprofEntrance().main()

    def test_main_should_raise_system_exit_when_no_argument_with_export(self):
        args = ["msprof.py", "export"]
        with mock.patch('sys.argv', args), \
                mock.patch('common_func.common.error'), \
                mock.patch(NAMESPACE + '.check_path_valid'), \
                mock.patch(NAMESPACE + '.check_path_char_valid'), \
                mock.patch(NAMESPACE + '.ExportCommand.process'):
            with self.assertRaises(SystemExit):
                MsprofEntrance().main()

    def test_main_should_raise_system_exit_when_dir_len_is_over_1024(self):
        args = ["msprof.py", "export", "summary", "-dir", "t" * 1025]
        with mock.patch('sys.argv', args), \
                mock.patch('common_func.common.error'), \
                mock.patch(NAMESPACE + '.check_path_valid'), \
                mock.patch(NAMESPACE + '.check_path_char_valid'), \
                mock.patch(NAMESPACE + '.ExportCommand.process'):
            with self.assertRaises(SystemExit):
                MsprofEntrance().main()

    def test_main_should_success_when_analyze_args_is_valid(self):
        # 只能满足覆盖率要求，无法校验功能
        args = ["msprof.py", "analyze", "--rule", "communication", "--clear", "--type", "text", "-dir",
                "test_entrance_dir"]
        with mock.patch('sys.argv', args), \
                mock.patch(NAMESPACE + '.check_path_valid'), \
                mock.patch(NAMESPACE + '.ExportCommand.process'):
            with self.assertRaises(SystemExit):
                MsprofEntrance().main()

        args = [
            "msprof.py", "analyze", "--rule", "communication,communication_matrix",
            "--clear", "--type", "db", "-dir", "test_entrance_dir"
        ]
        with mock.patch('sys.argv', args), \
                mock.patch(NAMESPACE + '.check_path_valid'), \
                mock.patch(NAMESPACE + '.ExportCommand.process'):
            with self.assertRaises(SystemExit):
                MsprofEntrance().main()

    def test_set_export_mode(self):
        args_dic = {"collection_path": "test_entrance_dir", "iteration_id": 1, "model_id": 4294967295,
                    "iteration_count": None}
        InfoConfReader()._info_json = {"drvVersion": 0}
        ProfilingScene().set_mode(ExportMode.STEP_EXPORT)
        args = Namespace(**args_dic)
        with mock.patch('sys.argv', args):
            MsprofEntrance()._set_export_mode(args)

    def test_validate_analyze_rule_should_return_valid_str_when_str_is_valid(self):
        analyze_rule = "communication"
        self.assertEqual(analyze_rule, MsprofEntrance()._validate_analyze_rule(analyze_rule))

        analyze_rule = "communication_matrix"
        self.assertEqual(analyze_rule, MsprofEntrance()._validate_analyze_rule(analyze_rule))

        analyze_rule = "communication,communication_matrix"
        self.assertEqual(analyze_rule, MsprofEntrance()._validate_analyze_rule(analyze_rule))

    def test_validate_analyze_rule_should_raise_error_when_type_is_invalid(self):
        analyze_rule = "xxx,communication_matrix"
        with self.assertRaises(ArgumentTypeError):
            self.assertEqual(analyze_rule, MsprofEntrance()._validate_analyze_rule(analyze_rule))

        analyze_rule = "xxx"
        with self.assertRaises(ArgumentTypeError):
            self.assertEqual(analyze_rule, MsprofEntrance()._validate_analyze_rule(analyze_rule))

