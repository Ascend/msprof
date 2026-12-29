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
import os.path
import shutil
import sqlite3
import json
import tempfile
import unittest
from argparse import Namespace
from unittest import mock

import pytest

from common_func.ai_stack_data_check_manager import AiStackDataCheckManager
from common_func.common import error
from common_func.constant import Constant
from common_func.db_name_constant import DBNameConstant
from common_func.file_slice_helper import FileSliceHelper
from common_func.info_conf_reader import InfoConfReader
from common_func.ms_constant.number_constant import NumberConstant
from common_func.ms_constant.str_constant import StrConstant
from common_func.msprof_common import MsProfCommonConstant
from common_func.msprof_exception import ProfException
from common_func.path_manager import PathManager
from common_func.platform.chip_manager import ChipManager
from common_func.profiling_scene import ProfilingScene
from common_func.profiling_scene import ExportMode
from common_func.system_data_check_manager import SystemDataCheckManager
from msinterface.msprof_export import ExportCommand
from msparser.step_trace.ts_binary_data_reader.task_flip_bean import TaskFlip
from profiling_bean.prof_enum.chip_model import ChipModel
from profiling_bean.prof_enum.export_data_type import ExportDataType
from sqlite.db_manager import DBManager

NAMESPACE = 'msinterface.msprof_export'
# PROF 目录发现逻辑已迁移至并行规划模块，DataCheckManager 相关 patch 需指向新位置。
PLAN_NAMESPACE = 'msinterface.prof_parallel_plan'


def create_trace_db():
    create_ge_sql = "create table if not exists TaskInfo (device_id INTEGER," \
                    "model_name TEXT,model_id INTEGER,op_name TEXT,stream_id INTEGER," \
                    "task_id INTEGER,block_num INTEGER,op_state TEXT,task_type TEXT," \
                    "op_type TEXT,iter_id INTEGER,input_count INTEGER,input_formats TEXT," \
                    "input_data_types TEXT,input_shapes TEXT,output_count INTEGER," \
                    "output_formats TEXT,output_data_types TEXT,output_shapes TEXT)"
    insert_ge_sql = "insert into {} values (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)".format('TaskInfo')
    data = ((0, 'test', 1, 'model', 5, 3, 2, 'static', 'AI_CORE', 'trans_data',
             1, 1, '12', '1750', '1752', 0, 'test', 'test2', 'test3'),)
    db_manager = DBManager()
    res = db_manager.create_table("ge_info.db", create_ge_sql, insert_ge_sql, data)
    res[0].close()

    create_sql = "CREATE TABLE IF NOT EXISTS step_trace_data (index_id INT,model_id INT,step_start REAL," \
                 " step_end INT,iter_id INT,ai_core_num INT)"
    insert_sql = "insert into {} values (?,?,?,?,?,?)".format('step_trace_data')
    data = ((1, 1, 2, 3, 4, 5),)
    db_manager = DBManager()
    res = db_manager.create_table("step_trace.db", create_sql, insert_sql, data)
    res[0].close()

    return db_manager


def create_msprof_json_data(path: str):
    if not os.path.exists(path):
        os.makedirs(path)
    output = os.path.join(path, PathManager.MINDSTUDIO_PROFILER_OUTPUT)
    if not os.path.exists(output):
        os.mkdir(output)
    json_file = os.path.join(output, ('msprof_' + FileSliceHelper.get_current_time_str() + '.json'))
    tmp_dict = {
        "name": "Iteration 1",
        "pid": 1084473760,
        "tid": 70001,
        "ts": "1730943468307942.060",
        "dur": 4548.2,
        "ph": "X",
        "cat": "Iteration Time",
        "args": {
            "Iteration ID": 1,
            "FP Start": "1730943468310195.800",
            "BP End": "1730943468310216.360",
            "Iteration End": "1730943468312490.260",
            "Iteration Time(us)": 4548.2
        }
    }
    # 创建并打开文件，模式为 'w'（写入）
    with open(json_file, 'w') as file:
        # 写入内容到文件中
        json.dump([tmp_dict], file)


class DtoData:

    def __init__(self, *args):
        filed = args[0]
        self.iter_id = filed[0]
        self.model_id = filed[1]
        self.index_id = filed[2]


class TestExportCommand(unittest.TestCase):
    def test_ccu_summary_skips_only_the_csv_files_written_by_native_export(self):
        command = ExportCommand('summary', Namespace(collection_path='test'))
        types = (ExportDataType.CCU_MISSION, ExportDataType.CCU_CHANNEL,
                 ExportDataType.CCU_MISSION_LOOPGROUP, ExportDataType.CCU_MISSION_SETCKB)
        handlers = [item for item in command.EXPORT_HANDLE_MAP[MsProfCommonConstant.SUMMARY]
                    if item['export_type'] in types]
        command.EXPORT_HANDLE_MAP = {MsProfCommonConstant.SUMMARY: handlers}
        for chip, native, expected in (
            (ChipModel.CHIP_V6_1_0, True, ()),
            (ChipModel.CHIP_V6_1_1, False, types[:2]),
            (ChipModel.CHIP_V6_2_0, True, types[2:]),
            (ChipModel.CHIP_V6_2_0, False, types[1:]),
        ):
            with self.subTest(chip=chip, native=native), \
                    mock.patch.object(InfoConfReader(), 'get_device_list', return_value=['0']), \
                    mock.patch.object(ChipManager(), 'chip_id', chip), \
                    mock.patch('common_func.data_check_manager.DataCheckManager.check_export_with_so',
                               return_value=native), \
                    mock.patch('common_func.data_check_manager.DataCheckManager.check_data_exist', return_value=True), \
                    mock.patch('common_func.db_manager.DBManager.check_no_empty_tables_in_db', return_value=True):
                command._add_export_type('device_0')
                self.assertEqual(tuple(item['export_type'] for item in command.list_map['export_type_list']), expected)
                self.assertTrue(AiStackDataCheckManager.contain_ccu_mission_data('device_0', 0))

    def test_soc_pmu_summary_uses_native_data_check(self):
        for native in (True, False):
            with self.subTest(native=native):
                command = ExportCommand.__new__(ExportCommand)
                command.command_type = MsProfCommonConstant.SUMMARY
                command.list_map = {}
                item = {"export_type": ExportDataType.SOC_PMU,
                        "handler": SystemDataCheckManager.contain_soc_pmu_data}
                command.EXPORT_HANDLE_MAP = {MsProfCommonConstant.SUMMARY: [item]}
                with mock.patch.object(InfoConfReader(), "get_device_list", return_value=["0"]), \
                        mock.patch.object(SystemDataCheckManager, "check_export_with_so", return_value=native), \
                        mock.patch.object(SystemDataCheckManager, "check_data_exist", return_value=True) as check_data:
                    command._add_export_type("unused")
                self.assertEqual(command.list_map["export_type_list"], [] if native else [item])
                self.assertEqual(check_data.call_count, 0 if native else 1)

    def test_process_should_not_start_worker_when_all_children_are_empty(self):
        with tempfile.TemporaryDirectory() as root:
            os.mkdir(os.path.join(root, 'ordinary_dir'))
            command = ExportCommand('summary', Namespace(collection_path=root))
            with mock.patch(NAMESPACE + '.run_in_subprocess') as worker, \
                    mock.patch.object(command, '_try_full_cpp_pipeline', return_value=False) as cpp_pipeline, \
                    mock.patch(NAMESPACE + '.warn') as warning:
                command.process()

            worker.assert_not_called()
            cpp_pipeline.assert_not_called()
            self.assertEqual(command.valid_data_count, 0)
            warning.assert_any_call(
                command.FILE_NAME,
                f'The path "{command.collection_path}" does not contain valid profiling data.'
            )

    def test_process_sub_dirs_should_skip_empty_tables_after_valid_child(self):
        command = ExportCommand('summary', Namespace(collection_path='test'))
        # 根目录无合法成员：PROF_1 作为当前层 PROF 目录生成任务；ordinary_dir 非 PROF 前缀被忽略。
        def scan(path, *_args, **_kwargs):
            if path == command.collection_path:
                return [
                    ('PROF_1', os.path.join(command.collection_path, 'PROF_1'), False),
                    ('ordinary_dir', os.path.join(command.collection_path, 'ordinary_dir'), False),
                ]
            if path == os.path.join(command.collection_path, 'PROF_1'):
                return [('device_0', 'valid/device_0', True)]
            return []

        with mock.patch(PLAN_NAMESPACE + '.DataCheckManager.iter_valid_profiling_sub_paths', side_effect=scan), \
                mock.patch.object(command, '_try_full_cpp_pipeline', return_value=False) as cpp_pipeline, \
                mock.patch(NAMESPACE + '.run_in_subprocess') as worker:
            command._process_sub_dirs()

        self.assertEqual(command.valid_data_count, 1)
        cpp_pipeline.assert_called_once()
        worker.assert_called_once()
        self.assertEqual(worker.call_args.args[1]['device'], ['valid/device_0'])

    def test_process_should_warn_when_all_children_are_invalid(self):
        command = ExportCommand("summary", Namespace(collection_path="test"))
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
        command = ExportCommand("summary", args)
        with mock.patch(PLAN_NAMESPACE + '.DataCheckManager.iter_valid_profiling_sub_paths',
                        return_value=[('device_0', 'valid/device_0', True)]), \
                mock.patch(NAMESPACE + '.run_in_subprocess') as run_in_subprocess:
            command._process_sub_dirs()

        self.assertEqual(command.valid_data_count, 1)
        run_in_subprocess.assert_called_once()

    def test_process_sub_dirs_should_propagate_profiling_data_export_error(self):
        command = ExportCommand("summary", Namespace(collection_path="test"))
        expected_error = ProfException(ProfException.PROF_INVALID_DATA_ERROR)
        with mock.patch(PLAN_NAMESPACE + '.DataCheckManager.iter_valid_profiling_sub_paths',
                        return_value=[('device_0', 'valid/device_0', True)]), \
                mock.patch(NAMESPACE + '.run_in_subprocess', side_effect=expected_error), \
                self.assertRaises(ProfException) as context:
            command._process_sub_dirs()

        self.assertIs(context.exception, expected_error)


    def tearDown(self) -> None:
        _db_manager = DBManager()
        _db_manager.destroy(_db_manager.create_sql(DBNameConstant.DB_STEP_TRACE))
        _db_manager.destroy(_db_manager.create_sql(DBNameConstant.DB_TRACE))

    def test_add_export_type(self):
        args_dic = {"collection_path": "test", "iteration_id": 1, "model_id": None}
        args = Namespace(**args_dic)
        sample_config = {"llc_profiling": ""}
        with mock.patch(PLAN_NAMESPACE + ".DataCheckManager.check_data_exist", return_value=True), \
                mock.patch(NAMESPACE + ".ConfigMgr.read_sample_config", return_value=sample_config):
            test = ExportCommand("timeline", args)
            InfoConfReader()._sample_json = {"devices": '0'}
            test._add_export_type("")
        with mock.patch(PLAN_NAMESPACE + ".DataCheckManager.check_data_exist", return_value=True), \
                mock.patch(NAMESPACE + ".ConfigMgr.read_sample_config", return_value=sample_config):
            test = ExportCommand("summary", args)
            InfoConfReader()._sample_json = {"devices": '0'}
            test._add_export_type("")

    def test_hbm_summary_handler_follows_native_scene(self):
        summary_handlers = ExportCommand.EXPORT_HANDLE_MAP['summary']
        timeline_handlers = ExportCommand.EXPORT_HANDLE_MAP['timeline']
        summary_by_type = {item['export_type']: item['handler'] for item in summary_handlers}
        timeline_by_type = {item['export_type']: item['handler'] for item in timeline_handlers}
        self.assertEqual(summary_by_type[ExportDataType.HBM], SystemDataCheckManager.contain_hbm_summary_data)
        self.assertEqual(timeline_by_type[ExportDataType.HBM], SystemDataCheckManager.contain_hbm_data)

    def test_ub_and_llc_summary_handlers_follow_native_scene(self):
        summary_handlers = ExportCommand.EXPORT_HANDLE_MAP['summary']
        timeline_handlers = ExportCommand.EXPORT_HANDLE_MAP['timeline']
        summary_by_type = {item['export_type']: item['handler'] for item in summary_handlers}
        timeline_by_type = {item['export_type']: item['handler'] for item in timeline_handlers}
        self.assertEqual(summary_by_type[ExportDataType.UB], AiStackDataCheckManager.contain_ub_summary_data)
        self.assertEqual(timeline_by_type[ExportDataType.UB], AiStackDataCheckManager.contain_ub_data)
        self.assertEqual(summary_by_type[ExportDataType.LLC_READ_WRITE],
                         SystemDataCheckManager.contain_read_write_summary_data)
        self.assertEqual(timeline_by_type[ExportDataType.LLC_READ_WRITE],
                         SystemDataCheckManager.contain_read_write_data)

        for native_enabled in (True, False):
            with (self.subTest(native_enabled=native_enabled),
                  mock.patch.object(SystemDataCheckManager, 'check_export_with_so', return_value=native_enabled),
                  mock.patch.object(AiStackDataCheckManager, 'check_export_with_so', return_value=native_enabled),
                  mock.patch.object(SystemDataCheckManager, 'contain_read_write_data', return_value=True) as llc_data,
                  mock.patch.object(AiStackDataCheckManager, 'contain_ub_data', return_value=True) as ub_data):
                self.assertEqual(SystemDataCheckManager.contain_read_write_summary_data('device_0'),
                                 not native_enabled)
                self.assertEqual(AiStackDataCheckManager.contain_ub_summary_data('device_0'), not native_enabled)
                self.assertEqual(llc_data.called, not native_enabled)
                self.assertEqual(ub_data.called, not native_enabled)

    def test_start_view_exports_native_summary_when_enabled(self):
        for native_enabled in (True, False):
            with self.subTest(native_enabled=native_enabled):
                command = ExportCommand('summary', Namespace(collection_path='test'))
                with mock.patch.object(command, '_check_export_timeline_with_so', return_value=False), \
                        mock.patch.object(command, '_check_export_summary_with_so', return_value=native_enabled), \
                        mock.patch.object(command, '_view_data') as view_data, \
                        mock.patch(NAMESPACE + '.export_summary') as native_export, \
                        mock.patch(NAMESPACE + '.MsprofOutputSummary'):
                    command._start_view({'collection_path': 'test', 'device': ['test/device_0']})
                self.assertEqual(native_export.called, native_enabled)
                view_data.assert_any_call('test/device_0')

    def test_start_summary_view_should_skip_python_csv_export_when_reports_passed(self):
        command = ExportCommand('summary',
                                Namespace(collection_path='test', reports_path='test/reports.json'))
        path_table = {'collection_path': 'test', 'host': 'test/host', 'device': ['test/device_0']}
        with mock.patch.object(command, '_check_export_summary_with_so', return_value=True), \
                mock.patch.object(command, '_view_data') as view_data, \
                mock.patch(NAMESPACE + '.export_summary') as native_export, \
                mock.patch(NAMESPACE + '.MsprofOutputSummary') as output_summary:
            command._start_summary_view(path_table)
        # reports 同样传递给原生的 summary 导出
        native_export.assert_called_once_with('test', 'test/reports.json')
        # 原生 summary 已产出且按 reports 过滤，device 侧不再补导 Python CSV
        view_data.assert_called_once_with('test/host')
        output_summary.return_value.export.assert_called_once_with(MsProfCommonConstant.SUMMARY)

    def test_start_summary_view_should_keep_python_summary_export_without_reports(self):
        command = ExportCommand('summary', Namespace(collection_path='test'))
        path_table = {'collection_path': 'test', 'host': 'test/host', 'device': ['test/device_0']}
        with mock.patch.object(command, '_check_export_summary_with_so', return_value=True), \
                mock.patch.object(command, '_view_data') as view_data, \
                mock.patch(NAMESPACE + '.export_summary') as native_export, \
                mock.patch(NAMESPACE + '.MsprofOutputSummary') as output_summary:
            command._start_summary_view(path_table)
        native_export.assert_called_once_with('test', '')
        output_summary.return_value.export.assert_called_once_with(MsProfCommonConstant.SUMMARY)
        view_data.assert_any_call('test/device_0')

    def test_start_summary_view_should_fall_back_to_python_when_native_summary_unavailable(self):
        command = ExportCommand('summary',
                                Namespace(collection_path='test', reports_path='test/reports.json'))
        path_table = {'collection_path': 'test', 'host': 'test/host', 'device': ['test/device_0']}
        with mock.patch.object(command, '_check_export_summary_with_so', return_value=False), \
                mock.patch.object(command, '_view_data') as view_data, \
                mock.patch(NAMESPACE + '.export_summary') as native_export, \
                mock.patch(NAMESPACE + '.MsprofOutputSummary') as output_summary:
            command._start_summary_view(path_table)
        native_export.assert_not_called()
        view_data.assert_any_call('test/device_0')
        output_summary.return_value.export.assert_called_once_with(MsProfCommonConstant.SUMMARY)

    def test_add_export_type_should_return_timeline_list_map_when_current_dir_is_host_and_device_exists(self):
        result_dir = "./msprof/test/"
        args_dic = {'collection_path': 'test', 'iteration_id': 1, 'model_id': None}
        args = Namespace(**args_dic)
        sample_config = {'helper_profiling': ''}
        with mock.patch(PLAN_NAMESPACE + '.DataCheckManager.check_data_exist', return_value=True), \
                mock.patch(NAMESPACE + '.ConfigMgr.read_sample_config', return_value=sample_config), \
                mock.patch(NAMESPACE + '.ExportCommand._is_host_export', return_value=True), \
                mock.patch(NAMESPACE + '.AiStackDataCheckManager._is_device_exist', return_value=True), \
                mock.patch(NAMESPACE + '.AiStackDataCheckManager._check_output', return_value=True):
            test = ExportCommand('timeline', args)
            test.sample_config = {'devices': '64'}
            InfoConfReader()._sample_json = {"devices": '64'}
            test._add_export_type(result_dir + "host")
            self.assertGreater(len(test.list_map['export_type_list']), 0)

    def test_add_export_type_should_return_summary_list_map_when_current_dir_is_host_and_device_exists(self):
        result_dir = "./msprof/test/"
        args_dic = {'collection_path': 'test', 'iteration_id': 1, 'model_id': None}
        args = Namespace(**args_dic)
        InfoConfReader()._sample_json = {"devices": '64'}
        sample_config = {'helper_profiling': ''}
        with mock.patch(PLAN_NAMESPACE + '.DataCheckManager.check_data_exist', return_value=True), \
                mock.patch(NAMESPACE + '.ConfigMgr.read_sample_config', return_value=sample_config), \
                mock.patch(NAMESPACE + '.ExportCommand._is_host_export', return_value=True), \
                mock.patch(NAMESPACE + '.AiStackDataCheckManager._is_device_exist', return_value=True), \
                mock.patch(NAMESPACE + '.AiStackDataCheckManager._check_output', return_value=True):
            test = ExportCommand('summary', args)
            test.sample_config = {'devices': '64'}
            test._add_export_type(result_dir + "host")
            self.assertGreater(len(test.list_map['export_type_list']), 0)

    def test_add_export_type_should_return_timeline_list_map_when_current_dir_is_device_and_host_exist(self):
        result_dir = "./msprof/test/"
        args_dic = {'collection_path': 'test', 'iteration_id': 1, 'model_id': None}
        args = Namespace(**args_dic)
        sample_config = {'helper_profiling': ''}
        with mock.patch(PLAN_NAMESPACE + '.DataCheckManager.check_data_exist', return_value=True), \
                mock.patch(NAMESPACE + '.ConfigMgr.read_sample_config', return_value=sample_config), \
                mock.patch(NAMESPACE + '.ExportCommand._is_host_export', return_value=False), \
                mock.patch(NAMESPACE + '.AiStackDataCheckManager._is_device_exist', return_value=True), \
                mock.patch(NAMESPACE + '.AiStackDataCheckManager._check_output', return_value=True):
            test = ExportCommand('timeline', args)
            InfoConfReader()._sample_json = {"devices": '0'}
            test.sample_config = {'devices': '0'}
            test._add_export_type(result_dir + "device_0")
            self.assertGreater(len(test.list_map['export_type_list']), 0)

    def test_add_export_type_should_return_timeline_list_map_when_current_dir_is_host_but_device_vacant(self):
        result_dir = "./msprof/test/"
        args_dic = {'collection_path': 'test', 'iteration_id': 1, 'model_id': None}
        args = Namespace(**args_dic)
        sample_config = {'helper_profiling': ''}
        with mock.patch(PLAN_NAMESPACE + '.DataCheckManager.check_data_exist', return_value=True), \
                mock.patch(NAMESPACE + '.ConfigMgr.read_sample_config', return_value=sample_config), \
                mock.patch(NAMESPACE + '.ExportCommand._is_host_export', return_value=True), \
                mock.patch(NAMESPACE + '.AiStackDataCheckManager._is_device_exist', return_value=False), \
                mock.patch(NAMESPACE + '.AiStackDataCheckManager._check_output', return_value=True):
            test = ExportCommand('timeline', args)
            test.sample_config = {'devices': '64'}
            InfoConfReader()._sample_json = {"devices": '0'}
            test._add_export_type(result_dir + "host")
            self.assertGreater(len(test.list_map['export_type_list']), 0)

    def test_add_export_type_should_return_summary_list_map_when_current_dir_is_host_but_device_vacant(self):
        result_dir = "./msprof/test/"
        args_dic = {'collection_path': 'test', 'iteration_id': 1, 'model_id': None}
        args = Namespace(**args_dic)
        sample_config = {'helper_profiling': ''}
        with mock.patch(PLAN_NAMESPACE + '.DataCheckManager.check_data_exist', return_value=True), \
                mock.patch(NAMESPACE + '.ConfigMgr.read_sample_config', return_value=sample_config), \
                mock.patch(NAMESPACE + '.ExportCommand._is_host_export', return_value=True), \
                mock.patch(NAMESPACE + '.AiStackDataCheckManager._is_device_exist', return_value=False), \
                mock.patch(NAMESPACE + '.AiStackDataCheckManager._check_output', return_value=True):
            test = ExportCommand('summary', args)
            test.sample_config = {'devices': '64'}
            InfoConfReader()._sample_json = {"devices": '64'}
            test._add_export_type(result_dir + "host")
            self.assertGreater(len(test.list_map['export_type_list']), 0)

    def test_check_model_id_1(self):
        args_dic = {"collection_path": "test", "iteration_id": 2, "model_id": 1}
        args = Namespace(**args_dic)
        ProfilingScene().set_mode(ExportMode.GRAPH_EXPORT)
        with mock.patch(NAMESPACE + ".ExportCommand.get_model_id_set", return_value={1}), \
                mock.patch('common_func.profiling_scene.Utils.get_scene',
                           return_value="step_info"):
            ProfilingScene().init('')
            test = ExportCommand("timeline", args)
            test._check_model_id("")

    def test_check_model_id_2(self):
        db_manager = create_trace_db()
        args_dic = {"collection_path": "test", "iteration_id": 2, "model_id": None}
        args = Namespace(**args_dic)
        with mock.patch('common_func.profiling_scene.Utils.get_scene',
                        return_value="train"):
            ProfilingScene().init('')
            test = ExportCommand("timeline", args)
            test._check_model_id(db_manager.db_path + "/../")

    def test_check_model_id_should_return_error_without_model_ids_hccl(self):
        db_manager = create_trace_db()
        args_dic = {'collection_path': 'test', 'iteration_id': 2, 'model_id': 3}
        args = Namespace(**args_dic)
        model_ids_ge = {1}
        model_ids_step = {1}
        model_ids_hccl = set()
        with mock.patch(NAMESPACE + '.ExportCommand.get_model_id_set', return_value=model_ids_ge), \
                mock.patch(NAMESPACE + '.ExportCommand.get_model_id_set', return_value=model_ids_step), \
                mock.patch(NAMESPACE + '.ExportCommand.get_model_id_set', return_value=model_ids_hccl), \
                mock.patch('common_func.profiling_scene.Utils.get_scene', return_value='step_info'):
            ProfilingScene().init('')
            test = ExportCommand('timeline', args)
            with self.assertRaises(ProfException):
                test._check_model_id(db_manager.db_path + "/../")

    def test_check_model_id_should_return_2_with_model_ids_hccl(self):
        db_manager = create_trace_db()
        args_dic = {'collection_path': 'test', 'iteration_id': 2, 'model_id': 2}
        args = Namespace(**args_dic)
        model_ids_ge = {1}
        model_ids_step = {1}
        model_ids_hccl = {2}
        with mock.patch(NAMESPACE + '.ExportCommand.get_model_id_set', return_value=model_ids_ge), \
                mock.patch(NAMESPACE + '.ExportCommand.get_model_id_set', return_value=model_ids_step), \
                mock.patch(NAMESPACE + '.ExportCommand.get_model_id_set', return_value=model_ids_hccl), \
                mock.patch('common_func.profiling_scene.Utils.get_scene', return_value='step_info'):
            ProfilingScene().init('')
            test = ExportCommand('timeline', args)
            test._check_model_id(db_manager.db_path + "/../")
            self.assertEqual(test.list_map[test.MODEL_ID], 2)

    def test_check_model_id_should_return_error_with_unexpected_model_id(self):
        db_manager = create_trace_db()
        args_dic = {'collection_path': 'test', 'iteration_id': 2, 'model_id': 4}
        args = Namespace(**args_dic)
        model_ids_ge = {1}
        model_ids_step = {1}
        model_ids_hccl = {1}
        with mock.patch(NAMESPACE + '.ExportCommand.get_model_id_set', return_value=model_ids_ge), \
                mock.patch(NAMESPACE + '.ExportCommand.get_model_id_set', return_value=model_ids_step), \
                mock.patch(NAMESPACE + '.ExportCommand.get_model_id_set', return_value=model_ids_hccl), \
                mock.patch('common_func.profiling_scene.Utils.get_scene', return_value='step_info'):
            ProfilingScene().init('')
            test = ExportCommand('timeline', args)
            with self.assertRaises(ProfException):
                test._check_model_id(db_manager.db_path + "/../")

    def test_check_model_id_should_return_1_with_expected_model_id(self):
        db_manager = create_trace_db()
        args_dic = {'collection_path': 'test', 'iteration_id': 2, 'model_id': 1}
        args = Namespace(**args_dic)
        model_ids_ge = {1}
        model_ids_step = {1}
        model_ids_hccl = {1}
        with mock.patch(NAMESPACE + '.ExportCommand.get_model_id_set', return_value=model_ids_ge), \
                mock.patch(NAMESPACE + '.ExportCommand.get_model_id_set', return_value=model_ids_step), \
                mock.patch(NAMESPACE + '.ExportCommand.get_model_id_set', return_value=model_ids_hccl), \
                mock.patch('common_func.profiling_scene.Utils.get_scene', return_value='step_info'):
            ProfilingScene().init('')
            test = ExportCommand('timeline', args)
            test._check_model_id(db_manager.db_path + "/../")
            self.assertEqual(test.list_map[test.MODEL_ID], 1)

    def test_analyse_sample_config(self):
        args_dic = {"collection_path": "test", "iteration_id": 1, "model_id": 3}
        args = Namespace(**args_dic)
        with mock.patch(NAMESPACE + '.ConfigMgr.read_sample_config', return_value={}):
            test = ExportCommand("timeline", args)
            test._analyse_sample_config("")
        self.assertEqual(test.sample_config, {"export_mode": ExportMode.ALL_EXPORT})

    def test_analyse_data(self):
        args_dic = {"collection_path": "test", "iteration_id": 1, "model_id": 3}
        args = Namespace(**args_dic)
        with mock.patch(NAMESPACE + ".FileManager.is_analyzed_data", return_value=False), \
                mock.patch(NAMESPACE + ".analyze_collect_data"):
            test = ExportCommand("timeline", args)
            test._analyse_data("")

        with mock.patch(NAMESPACE + ".FileManager.is_analyzed_data", return_value=True), \
                mock.patch(NAMESPACE + ".print_info"):
            test = ExportCommand("timeline", args)
            test._analyse_data("")

    def test_check_index_id_range_1(self):
        args_dic = {"collection_path": "test", "iteration_id": 2, "model_id": None, "iteration_count": 1}
        args = Namespace(**args_dic)
        cur = mock.Mock()
        cur.execute.side_effect = sqlite3.Error
        with mock.patch(NAMESPACE + ".DBManager.destroy_db_connect"):
            test = ExportCommand("timeline", args)
            test._check_index_id("")

    def test__check_index_id_range_2(self):
        args_dic = {"collection_path": "test", "iteration_id": 1, "model_id": None, "iteration_count": 1}
        args = Namespace(**args_dic)
        with mock.patch(NAMESPACE + ".Utils.get_scene", return_value=Constant.SINGLE_OP):
            test = ExportCommand("timeline", args)
            test._check_index_id("")

    def test_check_index_id_given_invalid_iter_id_when_iter_id_less_than_zero_then_raise_exception(self):
        args_dic = {"collection_path": "test", "iteration_id": -1, "model_id": None, "iteration_count": 1}
        args = Namespace(**args_dic)
        ProfilingScene().set_mode(ExportMode.GRAPH_EXPORT)
        with mock.patch(NAMESPACE + ".TsTrackModel.get_index_range_with_model", return_value=[1, 3]):
            with pytest.raises(ProfException) as err:
                ProfilingScene()._scene = Constant.SINGLE_OP
                test = ExportCommand("timeline", args)
                test._check_index_id("")
            self.assertEqual(ProfException.PROF_INVALID_STEP_TRACE_ERROR, err.value.code)
        ProfilingScene().set_mode(ExportMode.ALL_EXPORT)

    def test_check_index_id_should_throw_exception_when_not_report_step_trace_in_step_export_mode(self):
        args_dic = {"collection_path": "test", "iteration_id": -1, "model_id": None, "iteration_count": 1}
        args = Namespace(**args_dic)
        ProfilingScene().set_mode(ExportMode.STEP_EXPORT)
        with mock.patch(NAMESPACE + ".TsTrackModel.get_index_range_with_model", return_value=[]):
            with pytest.raises(ProfException) as err:
                ProfilingScene()._scene = Constant.SINGLE_OP
                test = ExportCommand("timeline", args)
                test._check_index_id("")
            self.assertEqual(ProfException.PROF_INVALID_STEP_TRACE_ERROR, err.value.code)
        ProfilingScene().set_mode(ExportMode.ALL_EXPORT)

    def test_handle_export_data(self):
        args_dic = {"collection_path": "test", "iteration_id": 3, "model_id": 3, "iteration_count": 1}
        args = Namespace(**args_dic)
        result = {"status": 0, "data": [], "info": ""}
        with mock.patch(NAMESPACE + ".MsProfExportDataUtils.export_data"), \
                mock.patch(NAMESPACE + ".json.loads", return_value=result), \
                mock.patch(NAMESPACE + ".ExportCommand._print_export_info"):
            test = ExportCommand("timeline", args)
            test._handle_export_data("")

        result["status"] = 1
        with mock.patch(NAMESPACE + ".MsProfExportDataUtils.export_data"), \
                mock.patch(NAMESPACE + ".json.loads", return_value=result), \
                mock.patch(NAMESPACE + ".error"):
            test = ExportCommand("timeline", args)
            test._handle_export_data("")

        result["status"] = 2
        with mock.patch(NAMESPACE + ".MsProfExportDataUtils.export_data"), \
                mock.patch(NAMESPACE + ".json.loads", return_value=result), \
                mock.patch(NAMESPACE + ".warn"):
            test = ExportCommand("timeline", args)
            test._handle_export_data("")

    def test_print_export_info(self):
        args_dic = {"collection_path": "test", "iteration_id": 3, "model_id": 1, "iteration_count": 1}
        args = Namespace(**args_dic)
        params = {"data_type": "nic", "device_id": 0, "iter_id": 1}
        with mock.patch(NAMESPACE + '.print_info'):
            test = ExportCommand("timeline", args)
            test._print_export_info(params, [])

    def test_clear_dir_with_unset_clear_mode(self):
        args_dic = {"collection_path": "test", "iteration_id": 3, "model_id": 1, "iteration_count": 1}
        args = Namespace(**args_dic)
        test = ExportCommand("timeline", args)
        test._clear_dir([""])

    def test_clear_dir_with_set_clear_mode_false(self):
        args_dic = {
            "collection_path": "test",
            "iteration_id": 3,
            "model_id": 1,
            "iteration_count": 1,
            "clear_mode": False,
        }
        args = Namespace(**args_dic)
        test = ExportCommand("timeline", args)
        test._clear_dir([""])

    def test_clear_dir_with_set_clear_mode_True(self):
        args_dic = {
            "collection_path": "test",
            "iteration_id": 3,
            "model_id": 1,
            "iteration_count": 1,
            "clear_mode": True,
        }
        args = Namespace(**args_dic)
        test = ExportCommand("timeline", args)
        with mock.patch('os.path.exists', return_value=False):
            test._clear_dir([""])

        with mock.patch('os.path.exists', return_value=True), \
                mock.patch(NAMESPACE + '.check_dir_writable'), \
                mock.patch('shutil.rmtree'):
            test._clear_dir([""])

    def test_handle_export_without_set_clear_mode(self):
        args_dic = {"collection_path": "test", "iteration_id": 3, "model_id": 1}
        args = Namespace(**args_dic)
        with mock.patch(NAMESPACE + ".ExportCommand._export_data"):
            test = ExportCommand("timeline", args)
            test.list_map = {'export_type_list': ['acl'], 'devices_list': []}
            test._handle_export("")
            test.list_map = {'export_type_list': ['acl'], 'devices_list': [1]}
            test._handle_export("")

    def test_device_mstx_timeline_shares_final_stream_labels(self):
        from msinterface.msprof_data_storage import MsprofDataStorage
        from msinterface.msprof_export_data import MsProfExportDataUtils
        from msinterface.msprof_timeline import MsprofTimeline

        def task_events(*lanes):
            events = [{'name': 'process_name', 'ph': 'M', 'pid': 123, 'tid': 0, 'args': {'name': 'Task Scheduler'}}]
            for track, stream in lanes:
                events.extend([
                    {'name': 'thread_name', 'ph': 'M', 'pid': 123, 'tid': track, 'args': {'name': f'Stream {track}'}},
                    {'name': 'task', 'ph': 'X', 'pid': 123, 'tid': track, 'ts': 10, 'dur': 1,
                     'args': {'Physic Stream Id': stream}},
                ])
            return events

        outputs = {}

        def write_json(events, params):
            outputs[params[StrConstant.PARAM_DATA_TYPE]] = json.loads(json.dumps(events))
            return '{"status": 0}'

        handlers = {
            'task_time': '_get_task_time_data',
            'msprof_tx': '_get_msproftx_data',
            'msprof': '_get_bulk_data',
        }
        command = ExportCommand('timeline', Namespace(collection_path='test', iteration_id=3, model_id=1))
        timeline = MsprofTimeline()
        self.addCleanup(timeline.init_export_data)
        names = [
            (123, 99, 3, 1, '1000', '0', 'copy stream', 20, 0, 9),
            (123, 99, 3, 1, '1001', '0', 'second stream', 21, 0, 10),
        ]
        export_data = 'msinterface.msprof_export_data'
        overlap_viewer = mock.Mock()
        overlap_viewer.get_timeline_data.return_value = []

        def run_export(*types):
            outputs.clear()
            with mock.patch('msinterface.msprof_timeline.MstxResourceNameModel.load', return_value=names):
                timeline.init_export_data('test/device_0')
            command.list_map = {'export_type_list': [{'export_type': kind} for kind in types], 'devices_list': [0]}
            with mock.patch.object(MsProfExportDataUtils, 'init_cfg_finished', True), \
                    mock.patch.object(MsProfExportDataUtils, '_get_configs_with_data_type',
                                      side_effect=lambda kind: {'handler': handlers[kind]}), \
                    mock.patch.object(MsProfExportDataUtils, '_get_task_time_data',
                                      return_value=task_events((9, 9), (10, 11))), \
                    mock.patch(export_data + '.MsprofTxViewer.get_device_timeline_data',
                               return_value=task_events((9, 9), (10, 10))), \
                    mock.patch(export_data + '.PipelineOverlapViewer', return_value=overlap_viewer), \
                    mock.patch.object(MsprofDataStorage, 'export_timeline_data_to_json', side_effect=write_json), \
                    mock.patch.object(ProfilingScene(), 'is_all_export', return_value=True), \
                    mock.patch.object(InfoConfReader(), 'get_device_id', return_value='0'), \
                    mock.patch.object(timeline, '_iteration_time', (0, float('inf'))):
                command._handle_export('test/device_0')
            self.assertEqual([9, 10], [event['tid'] for event in outputs['msprof_tx'] if event['ph'] == 'X'])

        def labels(report):
            return {event['tid']: event['args']['name'] for event in outputs[report] if event['name'] == 'thread_name'}

        run_export(ExportDataType.TASK_TIME, ExportDataType.MSPROF_TX, ExportDataType.MSPROF)
        self.assertEqual(['task_time', 'msprof', 'msprof_tx'], list(outputs))
        self.assertEqual({9: 'copy stream', 10: 'Stream 10'}, labels('msprof'))
        self.assertEqual(labels('msprof'), labels('msprof_tx'))

        # The main file may be listed before either producer.
        run_export(ExportDataType.MSPROF, ExportDataType.MSPROF_TX, ExportDataType.TASK_TIME)
        self.assertEqual({9: 'copy stream', 10: 'Stream 10'}, labels('msprof'))
        self.assertEqual(labels('msprof'), labels('msprof_tx'))

        run_export(ExportDataType.MSPROF_TX)
        self.assertEqual(['msprof_tx'], list(outputs))
        self.assertEqual({9: 'copy stream', 10: 'second stream'}, labels('msprof_tx'))

        # A failed combined report must not discard the already collected standalone data.
        overlap_viewer.get_timeline_data.side_effect = ProfException(ProfException.PROF_INVALID_DATA_ERROR)
        run_export(ExportDataType.TASK_TIME, ExportDataType.MSPROF_TX, ExportDataType.MSPROF)
        self.assertEqual(['task_time', 'msprof_tx'], list(outputs))
        self.assertEqual({9: 'copy stream', 10: 'Stream 10'}, labels('msprof_tx'))

    def test_deferred_tx_write_failure_is_reported_once_and_stops_remaining_writes(self):
        from msinterface.msprof_data_storage import MsprofDataStorage
        from msinterface.msprof_timeline import MsprofTimeline

        command = ExportCommand('timeline', Namespace(collection_path='capture'))
        command.list_map = {'export_type_list': []}
        failure = ProfException(ProfException.PROF_INVALID_DATA_ERROR)
        pending = [([{'pid': 123}], {'device_id': device}) for device in (0, 1)]
        with mock.patch.object(MsprofTimeline(), 'pending_exports', return_value=pending), \
                mock.patch.object(MsprofDataStorage, 'export_timeline_data_to_json', side_effect=failure) as write, \
                mock.patch.object(command, '_report_export_exception') as report:
            command._handle_export('capture/device_0')
        write.assert_called_once_with(*pending[0])
        report.assert_called_once_with(failure, 'capture/device_0')

    def test_handle_export_set_clear_mode_false(self):
        args_dic = {"collection_path": "test", "iteration_id": 3, "model_id": 1, "clear_mode": False}
        args = Namespace(**args_dic)
        with mock.patch(NAMESPACE + ".ExportCommand._export_data"):
            test = ExportCommand("timeline", args)
            test.list_map = {'export_type_list': ['acl'], 'devices_list': []}
            test._handle_export("")
            test.list_map = {'export_type_list': ['acl'], 'devices_list': [1]}
            test._handle_export("")

    def test_handle_export_set_clear_mode_true_clear_data_and_sqlite(self):
        args_dic = {"collection_path": "test", "iteration_id": 3, "model_id": 1, "clear_mode": True}
        args = Namespace(**args_dic)
        with mock.patch(NAMESPACE + ".ExportCommand._export_data"), \
                mock.patch('os.path.exists', return_value=True), \
                mock.patch('os.path.join', return_value='JOB/device_0'), \
                mock.patch(NAMESPACE + '.check_dir_writable'), \
                mock.patch('shutil.rmtree'):
            test = ExportCommand("timeline", args)
            test.list_map = {'export_type_list': ['acl'], 'devices_list': []}
            test._handle_export("")
            test.list_map = {'export_type_list': ['acl'], 'devices_list': [1]}
            test._handle_export("")

    def test_process(self):
        args_dic = {"collection_path": "test", "iteration_id": 3, "model_id": 1, "iteration_count": 1}
        args = Namespace(**args_dic)
        with mock.patch(NAMESPACE + '.check_path_valid'), \
                mock.patch('common_func.data_check_manager.get_path_dir', return_value=['device_0']), \
                mock.patch('common_func.msprof_common.check_path_valid'), \
                mock.patch.object(ExportCommand, '_try_full_cpp_pipeline', return_value=False), \
                mock.patch(NAMESPACE + '.run_in_subprocess'):
            with mock.patch(PLAN_NAMESPACE + '.DataCheckManager.contain_info_json_data', return_value=True):
                test = ExportCommand("summary", args)
                test.list_map["devices_list"] = ["1"]
                test.process()
                self.assertEqual(test.valid_data_count, 1)
            with mock.patch(PLAN_NAMESPACE + '.DataCheckManager.contain_info_json_data', return_value=False):
                test = ExportCommand("summary", args)
                test.list_map["devices_list"] = ["1"]
                with mock.patch(NAMESPACE + '.warn') as warning:
                    test.process()
                warning.assert_any_call(
                    test.FILE_NAME,
                    f'The path "{test.collection_path}" does not contain valid profiling data.'
                )
                self.assertEqual(test.valid_data_count, 0)

    def test_calculate_data_should_prepare_info_before_dispatch(self):
        command = ExportCommand('summary', Namespace(collection_path='test'))
        calls = mock.Mock()
        with mock.patch(NAMESPACE + '.prepare_and_load_info', calls.prepare), \
                mock.patch.object(command, '_update_list_map', calls.update), \
                mock.patch.object(command, '_get_sample_json', return_value={}), \
                mock.patch(NAMESPACE + '.FileDispatch') as dispatch:
            calls.attach_mock(dispatch.return_value.dispatch_calculator, 'calculate')
            command._calculate_data('test/device_0')
        self.assertEqual(calls.mock_calls, [mock.call.prepare('test/device_0'),
                                           mock.call.update('test/device_0'), mock.call.calculate()])

    def test_test_process_test_when_command_type_is_summary(self):
        original_mode = ProfilingScene().get_mode()
        self.addCleanup(ProfilingScene().set_mode, original_mode)

        def run_without_inherited_mode(func, *worker_args):
            self.assertEqual(len(worker_args), 1)
            ProfilingScene().set_mode(ExportMode.ALL_EXPORT)
            return func(*worker_args)

        def check_export_mode(*_args):
            self.assertEqual(ProfilingScene().get_mode(), expected_mode)

        cases = (
            (1, 3, ExportMode.GRAPH_EXPORT),
            (NumberConstant.INVALID_MODEL_ID, 3, ExportMode.STEP_EXPORT),
            (None, None, ExportMode.ALL_EXPORT),
        )
        for model_id, iteration_id, expected_mode in cases:
            with self.subTest(mode=expected_mode):
                args = Namespace(collection_path='test', model_id=model_id, iteration_id=iteration_id, iteration_count=1)
                ProfilingScene().set_mode(expected_mode)
                with mock.patch(NAMESPACE + '.check_path_valid'), \
                        mock.patch('common_func.data_check_manager.get_path_dir', return_value=['device_0']), \
                        mock.patch('common_func.msprof_common.check_path_valid'), \
                        mock.patch(NAMESPACE + '.ExportCommand._start_parse', side_effect=check_export_mode) as start_parse, \
                        mock.patch(NAMESPACE + '.ExportCommand._start_calculate', side_effect=check_export_mode) as calculate, \
                        mock.patch(NAMESPACE + '.ExportCommand._start_view', side_effect=check_export_mode) as start_view, \
                        mock.patch.object(ExportCommand, '_try_full_cpp_pipeline', return_value=False), \
                        mock.patch(NAMESPACE + '.init_log'), \
                        mock.patch(NAMESPACE + '.LoadInfoManager.load_info') as load_info, \
                        mock.patch(NAMESPACE + '.run_in_subprocess', side_effect=run_without_inherited_mode):
                    with mock.patch(PLAN_NAMESPACE + '.DataCheckManager.contain_info_json_data', return_value=True):
                        test = ExportCommand("summary", args)
                        test.list_map["devices_list"] = ["1"]
                        test.process()
                        self.assertEqual(test.valid_data_count, 1)
                        if expected_mode == ExportMode.ALL_EXPORT:
                            load_info.assert_not_called()
                        else:
                            load_info.assert_called_once_with(os.path.join(test.collection_path, 'device_0'))
                        start_parse.assert_called_once()
                        calculate.assert_called_once()
                        start_view.assert_called_once()

    def test_process_when_command_type_is_summary_in_cluster(self):
        args_dic = {"collection_path": "test"}
        args = Namespace(**args_dic)
        with mock.patch(NAMESPACE + '.check_path_valid'), \
                mock.patch(PLAN_NAMESPACE + '.DataCheckManager.iter_valid_profiling_sub_paths',
                           side_effect=[[('PROF_1', 'test/PROF_1', False)],
                                        [('device_0', 'test/PROF_1/device_0', True)]]), \
                mock.patch(NAMESPACE + '.run_in_subprocess'):
            test = ExportCommand("summary", args)
            test.process()
            self.assertEqual(test.valid_data_count, 1)

    def test_test_process_test_when_command_type_is_db(self):
        args_dic = {"collection_path": "test"}
        args = Namespace(**args_dic)
        with mock.patch(NAMESPACE + '.check_path_valid'), \
                mock.patch(PLAN_NAMESPACE + '.DataCheckManager.iter_valid_profiling_sub_paths',
                           return_value=[('host', 'host', True)]), \
                mock.patch(NAMESPACE + '.ExportCommand._start_parse'), \
                mock.patch(NAMESPACE + '.ExportCommand._start_calculate'), \
                mock.patch(NAMESPACE + '.LoadInfoManager.load_info'):
            # 无法调用so
            test = ExportCommand("db", args)
            test.process()
            with mock.patch('os.path.isfile', return_value=True), \
                    mock.patch('os.path.islink', return_value=False), \
                    mock.patch('os.access', return_value=True), \
                    mock.patch('common_func.file_manager.is_other_writable', return_value=False), \
                    mock.patch('common_func.file_manager.check_path_owner', return_value=True), \
                    mock.patch('msinterface.msprof_c_interface.run_in_subprocess'), \
                    mock.patch('importlib.import_module'):
                # 调用so
                test = ExportCommand("db", args)
                test.process()

    def test_process_when_command_type_is_timeline(self):
        args_dic = {"collection_path": "test"}
        args = Namespace(**args_dic)
        with mock.patch(NAMESPACE + '.check_path_valid'), \
                mock.patch(PLAN_NAMESPACE + '.DataCheckManager.iter_valid_profiling_sub_paths',
                           return_value=[('host', 'host', False)]):
            # 无info_json
            test = ExportCommand("timeline", args)
            with mock.patch(NAMESPACE + '.warn') as warning:
                test.process()
            warning.assert_any_call(
                test.FILE_NAME,
                f'The path "{test.collection_path}" does not contain valid profiling data.'
            )
            self.assertEqual(test.valid_data_count, 0)
            with mock.patch(PLAN_NAMESPACE + '.DataCheckManager.iter_valid_profiling_sub_paths',
                            return_value=[('host', 'host', True)]), \
                    mock.patch('common_func.msprof_common.prepare_log'), \
                    mock.patch('framework.file_dispatch.FileDispatch.dispatch_calculator'), \
                    mock.patch(NAMESPACE + '.LoadInfoManager.load_info'), \
                    mock.patch(NAMESPACE + '.ExportCommand._analyse_sample_config'), \
                    mock.patch(NAMESPACE + '.ExportCommand._analyse_data'), \
                    mock.patch(NAMESPACE + '.ExportCommand._add_export_type'), \
                    mock.patch(NAMESPACE + '.ExportCommand._handle_export'), \
                    mock.patch('msinterface.msprof_output_summary.MsprofOutputSummary.export'), \
                    mock.patch('common_func.config_mgr.ConfigMgr.is_ai_core_sample_based'), \
                    mock.patch('common_func.db_manager.DBManager.check_tables_in_db', return_value=False), \
                    mock.patch('importlib.import_module'):
                InfoConfReader()._info_json = {"drvVersion": InfoConfReader().ALL_EXPORT_VERSION}
                InfoConfReader()._sample_json = {"devices": "5"}
                ProfilingScene().set_mode(ExportMode.ALL_EXPORT)
                # 支持 so 解析
                test = ExportCommand("timeline", args)
                test.process()
            InfoConfReader()._info_json = {}
            InfoConfReader()._sample_json = {}

    def test_start_view_should_switch_command_type_for_each_deliverable(self):
        args = Namespace(collection_path="test")
        test = ExportCommand("all", args)
        observed = []

        # 只替换 view 阶段的产出动作，保留 command_type 切换与复位逻辑。
        def record(device_path):
            observed.append((device_path, test.command_type))

        path_table = {
            'collection_path': 'test',
            StrConstant.HOST_PATH: 'test/host',
            StrConstant.DEVICE_PATH: ['test/device_0'],
        }
        with mock.patch.object(test, '_view_data', side_effect=record), \
                mock.patch(NAMESPACE + '.ExportCommand._check_export_timeline_with_so', return_value=False), \
                mock.patch(NAMESPACE + '.ExportCommand._check_export_summary_with_so', return_value=False), \
                mock.patch('msinterface.msprof_output_summary.MsprofOutputSummary.export') as export_mock:
            test._start_view(path_table)

        # 每个 pass 内：host 一次 + 每个 device 一次，且各 pass 使用自己的 command_type
        per_pass = 1 + len(path_table[StrConstant.DEVICE_PATH])
        self.assertEqual(len(observed), 2 * per_pass)
        self.assertEqual(
            [item[1] for item in observed],
            [MsProfCommonConstant.TIMELINE] * per_pass + [MsProfCommonConstant.SUMMARY] * per_pass,
        )
        self.assertEqual(
            [call.args[0] for call in export_mock.call_args_list],
            [MsProfCommonConstant.TIMELINE, MsProfCommonConstant.SUMMARY],
        )
        # pass 结束后恢复原 command_type，避免污染后续 PROF 任务
        self.assertEqual(test.command_type, MsProfCommonConstant.ALL)

    def test_start_view_should_restore_command_type_when_pass_raises(self):
        args = Namespace(collection_path="test")
        test = ExportCommand("all", args)
        path_table = {
            'collection_path': 'test',
            StrConstant.HOST_PATH: 'test/host',
            StrConstant.DEVICE_PATH: ['test/device_0'],
        }

        # 第一个 pass 抛异常时，finally 仍须把 command_type 复位成 all。
        with mock.patch.object(test, '_view_data', side_effect=ProfException(ProfException.PROF_INVALID_DATA_ERROR)):
            with self.assertRaises(ProfException):
                test._start_view(path_table)

        self.assertEqual(test.command_type, MsProfCommonConstant.ALL)

    def test_start_summary_view_should_cover_every_device(self):
        args = Namespace(collection_path="test")
        test = ExportCommand("all", args)
        seen = []

        def record(device_path):
            seen.append((device_path, test.command_type))

        path_table = {
            'collection_path': 'test',
            StrConstant.HOST_PATH: 'test/host',
            StrConstant.DEVICE_PATH: ['test/device_0', 'test/device_1'],
        }
        with mock.patch.object(test, '_view_data', side_effect=record), \
                mock.patch(NAMESPACE + '.ExportCommand._check_export_summary_with_so', return_value=False), \
                mock.patch('msinterface.msprof_output_summary.MsprofOutputSummary.export') as export_mock:
            test._start_summary_view(dict(path_table))

        # 按 host + 全部 device 逐个执行，且整体使用本次交付件的 command_type
        self.assertEqual(
            [item[0] for item in seen],
            ['test/host', 'test/device_0', 'test/device_1'],
        )
        self.assertEqual([item[1] for item in seen], [MsProfCommonConstant.SUMMARY] * 3)
        export_mock.assert_called_once_with(MsProfCommonConstant.SUMMARY)

    def test_start_all_view_should_export_timeline_and_summary_in_one_cpp_call(self):
        args = Namespace(collection_path="test")
        test = ExportCommand("all", args)
        path_table = {
            'collection_path': 'test',
            StrConstant.HOST_PATH: 'test/host',
            StrConstant.DEVICE_PATH: ['test/device_0'],
        }
        observed = []

        def timeline_ready(_):
            observed.append(test.command_type)
            return True

        def summary_ready():
            observed.append(test.command_type)
            return True

        # 两件交付物都支持 C 导出时只调一次 C 导出，summary pass 不再重复导出
        with mock.patch.object(test, '_view_data') as view_data, \
                mock.patch.object(test, '_check_export_timeline_with_so', side_effect=timeline_ready), \
                mock.patch.object(test, '_check_export_summary_with_so', side_effect=summary_ready), \
                mock.patch(NAMESPACE + '.ProfilingScene') as scene, \
                mock.patch(NAMESPACE + '.export_timeline_and_summary') as merged_export, \
                mock.patch(NAMESPACE + '.export_timeline') as timeline_export, \
                mock.patch(NAMESPACE + '.export_summary') as summary_export, \
                mock.patch.object(test, '_check_and_split_json_trace') as split_mock, \
                mock.patch.object(test, '_write_output_readme') as readme_mock, \
                mock.patch('msinterface.msprof_output_summary.MsprofOutputSummary.export'):
            scene.return_value.is_all_export.return_value = True
            test._start_view(path_table)

        merged_export.assert_called_once_with('test', '')
        timeline_export.assert_not_called()
        summary_export.assert_not_called()
        split_mock.assert_called_once_with('test')
        # README 由 summary 汇总统一写，这里不再额外补写
        readme_mock.assert_not_called()
        # host 视图按交付物各一次（timeline pass 的产物不参与合并，属于既有行为）
        self.assertEqual(
            [call.args[0] for call in view_data.call_args_list],
            ['test/host', 'test/host', 'test/device_0'],
        )
        # 判定只做一次且始终用真实 command_type，不需要临时切换
        self.assertEqual(observed, [MsProfCommonConstant.ALL, MsProfCommonConstant.ALL])
        self.assertEqual(test.command_type, MsProfCommonConstant.ALL)

    def test_start_all_view_should_fall_back_to_separate_export_when_summary_unsupported(self):
        args = Namespace(collection_path="test")
        test = ExportCommand("all", args)
        path_table = {
            'collection_path': 'test',
            StrConstant.HOST_PATH: 'test/host',
            StrConstant.DEVICE_PATH: ['test/device_0'],
        }

        # summary 不支持 C 导出时，timeline 仍独立导出，summary 走 C 以外的既有流程
        with mock.patch.object(test, '_view_data'), \
                mock.patch.object(test, '_check_export_timeline_with_so', return_value=True), \
                mock.patch.object(test, '_check_export_summary_with_so', return_value=False), \
                mock.patch(NAMESPACE + '.ProfilingScene') as scene, \
                mock.patch(NAMESPACE + '.export_timeline_and_summary') as merged_export, \
                mock.patch(NAMESPACE + '.export_timeline') as timeline_export, \
                mock.patch(NAMESPACE + '.export_summary') as summary_export, \
                mock.patch.object(test, '_check_and_split_json_trace'), \
                mock.patch.object(test, '_write_output_readme') as readme_mock, \
                mock.patch('msinterface.msprof_output_summary.MsprofOutputSummary.export'):
            scene.return_value.is_all_export.return_value = True
            test._start_view(path_table)

        merged_export.assert_not_called()
        timeline_export.assert_called_once_with('test', '')
        summary_export.assert_not_called()
        # timeline 由 C 导出后 Python 侧不再汇总，README 需要在此补写
        readme_mock.assert_called_once_with('test')

    def test_start_all_view_should_keep_single_cpp_export_when_timeline_unsupported(self):
        args = Namespace(collection_path="test")
        test = ExportCommand("all", args)
        path_table = {
            'collection_path': 'test',
            StrConstant.HOST_PATH: 'test/host',
            StrConstant.DEVICE_PATH: ['test/device_0'],
        }

        # timeline 不支持 C 导出时不做合并，summary 仍按原路径只导出一次
        with mock.patch.object(test, '_view_data'), \
                mock.patch.object(test, '_check_export_timeline_with_so', return_value=False), \
                mock.patch.object(test, '_check_export_summary_with_so', return_value=True), \
                mock.patch(NAMESPACE + '.ProfilingScene') as scene, \
                mock.patch(NAMESPACE + '.export_timeline_and_summary') as merged_export, \
                mock.patch(NAMESPACE + '.export_timeline') as timeline_export, \
                mock.patch(NAMESPACE + '.export_summary') as summary_export, \
                mock.patch.object(test, '_check_and_split_json_trace'), \
                mock.patch('msinterface.msprof_output_summary.MsprofOutputSummary.export'):
            scene.return_value.is_all_export.return_value = True
            test._start_view(path_table)

        merged_export.assert_not_called()
        timeline_export.assert_not_called()
        summary_export.assert_called_once_with('test', '')

    def test_start_all_view_should_skip_python_csv_export_when_merged_with_reports(self):
        args = Namespace(collection_path="test", reports_path="test/reports.json")
        test = ExportCommand("all", args)
        path_table = {
            'collection_path': 'test',
            StrConstant.HOST_PATH: 'test/host',
            StrConstant.DEVICE_PATH: ['test/device_0'],
        }

        # 合并导出已产出 summary，传 reports 时与单交付件一致：不再叠加 Python 侧 CSV
        with mock.patch.object(test, '_view_data') as view_data, \
                mock.patch.object(test, '_check_export_timeline_with_so', return_value=True), \
                mock.patch.object(test, '_check_export_summary_with_so', return_value=True), \
                mock.patch(NAMESPACE + '.ProfilingScene') as scene, \
                mock.patch(NAMESPACE + '.export_timeline_and_summary'), \
                mock.patch(NAMESPACE + '.export_timeline'), \
                mock.patch(NAMESPACE + '.export_summary'), \
                mock.patch.object(test, '_check_and_split_json_trace'), \
                mock.patch.object(test, '_write_output_readme'), \
                mock.patch('msinterface.msprof_output_summary.MsprofOutputSummary.export'):
            scene.return_value.is_all_export.return_value = True
            test._start_view(path_table)

        # 两个 pass 各跑一次 host 视图，device 视图因 reports 被跳过
        self.assertEqual([call.args[0] for call in view_data.call_args_list], ['test/host', 'test/host'])

    def test_timeline_reloads_names_when_reexporting_the_same_capture(self):
        from msinterface.msprof_timeline import MsprofTimeline

        command = ExportCommand('timeline', Namespace(collection_path='capture'))
        paths = {'collection_path': 'capture', 'host': 'capture/host', 'device': ['capture/device_0']}
        timeline = MsprofTimeline()
        self.addCleanup(timeline.init_export_data)
        with mock.patch.object(command, '_view_data', side_effect=timeline.init_export_data), \
                mock.patch.object(command, '_check_export_timeline_with_so', return_value=False), \
                mock.patch(NAMESPACE + '.MsprofOutputSummary') as summary, \
                mock.patch('msinterface.msprof_timeline.MstxResourceNameModel.load', return_value=[]) as load:
            command._start_view(paths)
            summary.return_value.export.side_effect = ProfException(ProfException.PROF_INVALID_DATA_ERROR)
            with self.assertRaises(ProfException):
                command._start_view(paths)
            summary.return_value.export.side_effect = None
            command._start_view(paths)
        self.assertEqual([mock.call(os.path.realpath('capture/host'))] * 3, load.call_args_list)

    def test_start_view_should_export_host_view_when_timeline_stays_in_python(self):
        command = ExportCommand(MsProfCommonConstant.TIMELINE, Namespace(collection_path="test"))
        path_table = {'collection_path': 'test', 'host': 'test/host', 'device': ['test/device_0']}
        with mock.patch.object(command, '_view_data') as view_data, \
                mock.patch.object(command, '_check_export_timeline_with_so', return_value=False), \
                mock.patch(NAMESPACE + '.ProfilingScene') as scene, \
                mock.patch(NAMESPACE + '.export_timeline') as timeline_export, \
                mock.patch(NAMESPACE + '.MsprofOutputSummary') as output_summary:
            scene.return_value.is_all_export.return_value = True
            command._start_view(path_table)
        timeline_export.assert_not_called()
        # host 与 #662 之前一致：在交付物分支之外只跑一次，随后是 device 视图
        self.assertEqual(
            [call.args[0] for call in view_data.call_args_list],
            ['test/host', 'test/device_0'],
        )
        output_summary.return_value.export.assert_called_once_with(MsProfCommonConstant.TIMELINE)

    def test_finish_cpp_output_should_write_readme_and_split_json(self):
        cases = (
            (MsProfCommonConstant.TIMELINE, True, True),
            (MsProfCommonConstant.SUMMARY, True, False),
            (MsProfCommonConstant.ALL, True, True),
            (MsProfCommonConstant.DB, False, False),
        )
        for command_type, expect_readme, expect_split in cases:
            with self.subTest(command_type=command_type):
                command = ExportCommand(command_type, Namespace(collection_path="test"))
                with mock.patch.object(command, '_write_output_readme') as readme_mock, \
                        mock.patch.object(command, '_check_and_split_json_trace') as split_mock:
                    command._finish_cpp_output({'collection_path': 'test'})
                self.assertEqual(readme_mock.called, expect_readme)
                self.assertEqual(split_mock.called, expect_split)

    def test_execute_prof_task_should_finish_cpp_output_when_full_pipeline_used(self):
        command = ExportCommand(MsProfCommonConstant.TIMELINE, Namespace(collection_path="test"))
        path_table = {'collection_path': 'test', 'host': 'test/host', 'device': ['test/device_0']}
        with mock.patch(NAMESPACE + '.HostPlatformAnalysis'), \
                mock.patch.object(command, '_try_full_cpp_pipeline', return_value=True), \
                mock.patch.object(command, '_finish_cpp_output') as finish_mock, \
                mock.patch(NAMESPACE + '.run_in_subprocess') as subprocess_mock:
            command._execute_prof_task(path_table)
        finish_mock.assert_called_once_with(path_table)
        subprocess_mock.assert_not_called()

    def test_execute_prof_task_should_use_python_flow_when_pipeline_unavailable(self):
        command = ExportCommand(MsProfCommonConstant.TIMELINE, Namespace(collection_path="test"))
        path_table = {'collection_path': 'test', 'host': 'test/host', 'device': ['test/device_0']}
        with mock.patch(NAMESPACE + '.HostPlatformAnalysis'), \
                mock.patch.object(command, '_try_full_cpp_pipeline', return_value=False), \
                mock.patch.object(command, '_finish_cpp_output') as finish_mock, \
                mock.patch(NAMESPACE + '.run_in_subprocess') as subprocess_mock:
            command._execute_prof_task(path_table)
        finish_mock.assert_not_called()
        subprocess_mock.assert_called_once_with(command._process_data, path_table)

    def test_handle_export_raise_profexception_0(self) -> None:
        args_dic = {"collection_path": "test", "iteration_id": 3, "model_id": 1, "iteration_count": 1}
        args = Namespace(**args_dic)
        test = ExportCommand("summary", args)
        test._handle_export('test')

    def test_handle_export_raise_profexception_1(self) -> None:
        args_dic = {"collection_path": "test", "iteration_id": 3, "model_id": 1, "iteration_count": 1}
        args = Namespace(**args_dic)
        test = ExportCommand("summary", args)
        test._handle_export('test')

    def test_handle_export_raise_profexception_2(self) -> None:
        args_dic = {"collection_path": "test", "iteration_id": 3, "model_id": 1, "iteration_count": 1}
        args = Namespace(**args_dic)
        test = ExportCommand("summary", args)
        test._handle_export('test')

    def test_handle_export_raise_profexception_3(self) -> None:
        args_dic = {"collection_path": "test", "iteration_id": 3, "model_id": 1, "iteration_count": 1}
        args = Namespace(**args_dic)
        with mock.patch(NAMESPACE + '.ExportCommand._export_data', side_effect=ProfException(2, 'test', error)):
            test = ExportCommand("summary", args)
            test.list_map = {'export_type_list': [1]}
            test._handle_export('test')

    def test_handle_export_raise_profexception_4(self) -> None:
        args_dic = {"collection_path": "test", "iteration_id": 3, "model_id": 1, "iteration_count": 1}
        args = Namespace(**args_dic)
        with mock.patch(NAMESPACE + '.ExportCommand._export_data', side_effect=ProfException(2)):
            test = ExportCommand("summary", args)
            test.list_map = {'export_type_list': [1]}
            test._handle_export('test')

    def test_handle_export_raise_profexception_5(self) -> None:
        args_dic = {"collection_path": "test", "iteration_id": 3, "model_id": 1, "iteration_count": 1}
        args = Namespace(**args_dic)
        test = ExportCommand("summary", args)
        test.list_map = {'export_type_list': [1]}
        test._handle_export('test')

    def test_handle_export_raise_profexception_6(self) -> None:
        InfoConfReader()._info_json = {}
        args_dic = {"collection_path": "test", "iteration_id": 3, "model_id": 1, "iteration_count": 1}
        args = Namespace(**args_dic)
        with mock.patch('os.path.exists', return_value=True), \
                mock.patch('common_func.msprof_common.check_dir_writable'), \
                mock.patch('common_func.msprof_common.check_free_memory'), \
                mock.patch('os.listdir', return_value=['test']):
            test = ExportCommand("summary", args)
            test.list_map = {'export_type_list': [1]}
            test._handle_export('test')

    def test__check_all_report_should_exit_when_chip_v1_1(self) -> None:
        args_dic = {"collection_path": "test", "iteration_id": None, "model_id": None, "iteration_count": None}
        args = Namespace(**args_dic)
        with mock.patch('common_func.common.error'), \
                mock.patch('sys.exit'), \
                mock.patch('msmodel.interface.base_model.BaseModel.check_table', return_value=True):
            test = ExportCommand("summary", args)
            test._check_all_report("./")

    def test__get_min_model_id_should_return_when_match_set_not_empty(self) -> None:
        model_match_set = {1, 2}
        args_dic = {"collection_path": "test", "iteration_id": None, "model_id": None, "iteration_count": None}
        args = Namespace(**args_dic)
        res = ExportCommand("summary", args)._get_min_model_id(model_match_set)
        self.assertEqual(1, res)

    def test__get_min_model_id_should_throw_exception_when_match_set_is_empty(self) -> None:
        args_dic = {"collection_path": "test", "iteration_id": None, "model_id": None, "iteration_count": None}
        args = Namespace(**args_dic)
        with pytest.raises(ProfException) as err:
            ExportCommand("summary", args)._get_min_model_id(set())
        self.assertEqual(ProfException.PROF_INVALID_PARAM_ERROR, err.value.code)

    def test__check_all_report_should_exit_when_not_support_unique_id_but_step_export(self) -> None:
        args_dic = {"collection_path": "test", "iteration_id": None, "model_id": None, "iteration_count": None}
        InfoConfReader()._info_json = {"drvVersion": 0}
        ProfilingScene().set_mode(ExportMode.STEP_EXPORT)
        args = Namespace(**args_dic)
        with mock.patch('common_func.common.error'), \
                mock.patch('msmodel.interface.base_model.BaseModel.check_table', return_value=True), \
                mock.patch('sys.exit'):
            test = ExportCommand("summary", args)
            test._check_all_report("./")
        InfoConfReader()._info_json = {"drvVersion": InfoConfReader().ALL_EXPORT_VERSION}
        ProfilingScene().set_mode(ExportMode.ALL_EXPORT)

    def test__check_all_report_should_exit_when_support_unique_id_but_step_export(self) -> None:
        args_dic = {"collection_path": "test", "iteration_id": None, "model_id": None, "iteration_count": None}
        InfoConfReader()._info_json = {"drvVersion": InfoConfReader().ALL_EXPORT_VERSION}
        ProfilingScene().set_mode(ExportMode.STEP_EXPORT)
        ChipManager().chip_id = 5
        args = Namespace(**args_dic)
        with mock.patch('common_func.common.error'), \
                mock.patch('msmodel.interface.base_model.BaseModel.check_table', return_value=True), \
                mock.patch('sys.exit'):
            test = ExportCommand("summary", args)
            test._check_all_report("./")
        InfoConfReader()._info_json = {"drvVersion": InfoConfReader().ALL_EXPORT_VERSION}
        ProfilingScene().set_mode(ExportMode.ALL_EXPORT)

    def test__check_all_report_should_sys_exit_when_not_all_export_but_single_op_mode(self):
        ProfilingScene().set_mode(ExportMode.GRAPH_EXPORT)
        ProfilingScene()._scene = "single_op"
        ChipManager().chip_id = 2
        args_dic = {"collection_path": "test", "iteration_id": None, "model_id": None, "iteration_count": None}
        args = Namespace(**args_dic)
        with mock.patch('common_func.common.error'), \
                mock.patch('sys.exit'):
            test = ExportCommand("summary", args)
            test._check_all_report("./")
        ProfilingScene().set_mode(ExportMode.ALL_EXPORT)

    def test__check_all_report_should_pass_check_when_host_flip_and_device_flip_are_empty(self):
        InfoConfReader()._info_json = {"drvVersion": InfoConfReader().ALL_EXPORT_VERSION}
        ChipManager().chip_id = 2
        args_dic = {"collection_path": "test", "iteration_id": None, "model_id": None, "iteration_count": None}
        args = Namespace(**args_dic)
        test = ExportCommand("summary", args)
        test._check_all_report("./")

    def test__check_all_report_should_sys_exit_when_host_flip_and_device_flip_is_not_consistent(self):
        host_flip = [
            TaskFlip(1, 413412444, 2, 1),
            TaskFlip(1, 413412445, 2, 2),
            TaskFlip(1, 413412446, 2, 3),
            TaskFlip(1, 413412447, 2, 65535),
        ]
        device_flip = [
            TaskFlip(1, 413412444, 2, 1),
            TaskFlip(1, 413412445, 2, 2),
            TaskFlip(1, 413412446, 2, 4),
            TaskFlip(1, 413412447, 2, 65535),
        ]
        InfoConfReader()._info_json = {"drvVersion": InfoConfReader().ALL_EXPORT_VERSION}
        ChipManager().chip_id = 2
        args_dic = {"collection_path": "test", "iteration_id": None, "model_id": None, "iteration_count": None}
        args = Namespace(**args_dic)
        with mock.patch('common_func.common.error'), \
                mock.patch('sys.exit'), \
                mock.patch('os.path.exists', return_value=True), \
                mock.patch('msmodel.interface.base_model.BaseModel.get_all_data', return_value=host_flip), \
                mock.patch('msmodel.step_trace.ts_track_model.TsTrackModel.get_task_flip_data',
                           return_value=device_flip):
            test = ExportCommand("summary", args)
            test._check_all_report("./")

    def test__check_all_report_should_sys_exit_when_host_flip_and_device_flip_num_is_not_same(self):
        host_flip = [
            TaskFlip(1, 413412444, 2, 1),
            TaskFlip(1, 413412445, 2, 2),
            TaskFlip(1, 413412446, 2, 3),
            TaskFlip(1, 413412447, 2, 65535),
        ]
        device_flip = [
            TaskFlip(1, 413412444, 2, 1),
            TaskFlip(1, 413412445, 2, 2),
            TaskFlip(1, 413412446, 2, 3),
        ]
        InfoConfReader()._info_json = {"drvVersion": InfoConfReader().ALL_EXPORT_VERSION}
        ChipManager().chip_id = 2
        args_dic = {"collection_path": "test", "iteration_id": None, "model_id": None, "iteration_count": None}
        args = Namespace(**args_dic)
        with mock.patch('common_func.common.error'), \
                mock.patch('sys.exit'), \
                mock.patch('os.path.exists', return_value=True), \
                mock.patch('msmodel.interface.base_model.BaseModel.get_all_data', return_value=host_flip), \
                mock.patch('msmodel.step_trace.ts_track_model.TsTrackModel.get_task_flip_data',
                           return_value=device_flip):
            test = ExportCommand("summary", args)
            test._check_all_report("./")
        InfoConfReader()._info_json = {}

    def test__multiprocessing_handle_export_data_raise_profexception(self) -> None:
        args_dic = {"collection_path": "test", "iteration_id": 3, "model_id": 1, "iteration_count": 1}
        args = Namespace(**args_dic)
        for exception in [ProfException(13, "data exceed limit"), ProfException(2)]:
            with mock.patch(NAMESPACE + '.ExportCommand._process_init'), \
                    mock.patch(NAMESPACE + '.ExportCommand._handle_export_output_data', side_effect=exception):
                test = ExportCommand("summary", args)
                event = {'export_type': ExportDataType.TASK_TIME}
                test._multiprocessing_handle_export_data(event, "test", "summary")

    def test__start_view_export_db_should_pass_reports(self) -> None:
        path_table = {"collection_path": "test", "host": "test/host", "device": ["test/device_0"]}
        args = Namespace(collection_path="test", reports_path="test/reports.json")
        with mock.patch(NAMESPACE + '.export_unified_db') as db_export:
            test = ExportCommand(MsProfCommonConstant.DB, args)
            test._start_view(path_table)
        db_export.assert_called_once_with('test', 'test/reports.json')

    def test__start_view_export_timeline_with_so(self) -> None:
        path_table = {"collection_path": "test", "host": "test/host", "device": ["test/device_0"]}
        args_dic = {"collection_path": "test", "iteration_id": None, "model_id": None, "iteration_count": None}
        args = Namespace(**args_dic)
        with mock.patch(NAMESPACE + '.ExportCommand._handle_export'), \
                mock.patch('framework.load_info_manager.LoadInfoManager.load_info'), \
                mock.patch(NAMESPACE + '.ExportCommand._update_list_map'), \
                mock.patch(NAMESPACE + '.ExportCommand._add_export_type'), \
                mock.patch(NAMESPACE + '.ExportCommand._check_export_timeline_with_so', return_value=True), \
                mock.patch('importlib.import_module'):
            test = ExportCommand("timeline", args)
            test._start_view(path_table)

    def test__start_view_export_summary_with_so(self) -> None:
        path_table = {"collection_path": "./", "host": "./host", "device": ["./device_0"]}
        args_dic = {"collection_path": "./", "iteration_id": None, "model_id": None, "iteration_count": None}
        args = Namespace(**args_dic)
        with mock.patch(NAMESPACE + '.ExportCommand._handle_export'), \
                mock.patch('framework.load_info_manager.LoadInfoManager.load_info'), \
                mock.patch(NAMESPACE + '.ExportCommand._update_list_map'), \
                mock.patch(NAMESPACE + '.ExportCommand._add_export_type'), \
                mock.patch(NAMESPACE + '.ExportCommand._check_export_summary_with_so', return_value=True), \
                mock.patch(NAMESPACE + '.ExportCommand._check_export_timeline_with_so', return_value=False), \
                mock.patch('importlib.import_module'), \
                mock.patch('msinterface.msprof_output_summary.MsprofOutputSummary.export'):
            test = ExportCommand("summary", args)
            test._start_view(path_table)

    def test__check_and_split_json_trace(self) -> None:
        tmp_dir = tempfile.mkdtemp()
        test_dir = os.path.join(tmp_dir, "test_export_so")
        create_msprof_json_data(test_dir)
        args_dic = {"collection_path": "test_export_so", "iteration_id": None, "model_id": None,
                    "iteration_count": None}
        args = Namespace(**args_dic)
        test = ExportCommand("timeline", args)
        test._check_and_split_json_trace(test_dir)
        shutil.rmtree(tmp_dir)


if __name__ == '__main__':
    unittest.main()
