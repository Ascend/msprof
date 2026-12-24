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
from argparse import Namespace
from unittest import mock

from common_func.msprof_exception import ProfException
from common_func.platform.chip_manager import ChipManager
from msinterface.msprof_import import ImportCommand

NAMESPACE = 'msinterface.msprof_import'
# PROF 目录发现逻辑已迁移至并行规划模块，目录迭代相关 patch 需指向新位置。
PLAN_NAMESPACE = 'msinterface.prof_parallel_plan'


class TestImportCommand(unittest.TestCase):
    def test_process_should_warn_when_all_children_are_invalid(self):
        command = ImportCommand(Namespace(collection_path="test"))
        with mock.patch(NAMESPACE + '.check_path_valid'), \
                mock.patch.object(command, '_process_sub_dirs'), \
                mock.patch(NAMESPACE + '.warn') as warning:
            command.process()

        warning.assert_called_once_with(
            command.FILE_NAME,
            f'The path "{command.collection_path}" does not contain valid profiling data.'
        )

    def test_process_sub_dirs_should_skip_invalid_child_and_process_valid_child(self):
        args = Namespace(collection_path="test")
        command = ImportCommand(args)
        with mock.patch(PLAN_NAMESPACE + '.DataCheckManager.iter_valid_profiling_sub_paths',
                        return_value=[('device_0', 'valid/device_0', True)]), \
                mock.patch.object(command, '_start_parse') as start_parse:
            command._process_sub_dirs()

        self.assertEqual(command.valid_data_count, 1)
        start_parse.assert_called_once()

    def test_process_sub_dirs_should_propagate_profiling_data_parse_error(self):
        command = ImportCommand(Namespace(collection_path="test"))
        expected_error = ProfException(ProfException.PROF_INVALID_DATA_ERROR)
        with mock.patch(PLAN_NAMESPACE + '.DataCheckManager.iter_valid_profiling_sub_paths',
                        return_value=[('device_0', 'valid/device_0', True)]), \
                mock.patch.object(command, '_start_parse', side_effect=expected_error), \
                self.assertRaises(ProfException) as context:
            command._process_sub_dirs()

        self.assertIs(context.exception, expected_error)

    def test_do_import(self):
        result_dir = '123'
        args_dic = {"collection_path": "test"}
        args = Namespace(**args_dic)
        with mock.patch(NAMESPACE + '.ConfigMgr.read_sample_config', return_value=True), \
                mock.patch(NAMESPACE + '.analyze_collect_data'):
            key = ImportCommand(args)
            key.do_import(result_dir)
        with mock.patch(NAMESPACE + '.ConfigMgr.read_sample_config', return_value=True), \
                mock.patch(NAMESPACE + '.analyze_collect_data'):
            key = ImportCommand(args)
            key.do_import(result_dir)

    @mock.patch(NAMESPACE + '.try_full_cpp_pipeline', return_value=False)
    def test_process(self, _pipeline):
        with mock.patch(NAMESPACE + '.check_path_valid'):
            args_dic = {"collection_path": "test"}
            args = Namespace(**args_dic)
            with mock.patch(NAMESPACE + '.ImportCommand._parse_data'), \
                    mock.patch(PLAN_NAMESPACE + '.DataCheckManager.iter_valid_profiling_sub_paths',
                               return_value=[('host', 'host', True)]), \
                    mock.patch('os.path.join', return_value=True), \
                    mock.patch('os.path.realpath', return_value='home\\process'), \
                    mock.patch('msinterface.msprof_c_interface.dump_device_data'), \
                    mock.patch('os.listdir', return_value=['123']):
                ChipManager().chip_id = 5
                key = ImportCommand(args)
                key.process()
                with mock.patch(PLAN_NAMESPACE + '.DataCheckManager.iter_valid_profiling_sub_paths', return_value=[]), \
                        mock.patch(NAMESPACE + '.warn'), \
                        mock.patch('os.listdir', return_value=['123']):
                    key = ImportCommand(args)
                    with mock.patch(NAMESPACE + '.warn') as warning:
                        key.process()
                    warning.assert_any_call(
                        key.FILE_NAME,
                        f'The path "{key.collection_path}" does not contain valid profiling data.'
                    )


if __name__ == '__main__':
    unittest.main()
