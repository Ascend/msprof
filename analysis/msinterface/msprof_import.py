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

from common_func.common import warn
from common_func.config_mgr import ConfigMgr
from common_func.cpp_pipeline_decision import CppPipelineDecisionRequest
from common_func.ms_constant.str_constant import StrConstant
from common_func.msprof_common import MsProfCommonConstant
from common_func.msprof_common import analyze_collect_data, prepare_and_load_info
from common_func.msprof_common import check_path_valid
from common_func.msprof_exception import ProfException
from msconfig.cpp_pipeline_capability_config import PipelineCommand
from msinterface.msprof_c_interface import dump_device_data
from msinterface.msprof_cpp_pipeline import try_full_cpp_pipeline
from msinterface.prof_parallel_plan import CommandOptions, ProfTaskCollector
from msinterface.prof_parallel_scheduler import schedule_prof_tasks


class ImportCommand:
    """
    The class for handle import command.
    """

    FILE_NAME = os.path.basename(__file__)

    def __init__(self: any, args: any) -> None:
        self.collection_path = os.path.realpath(args.collection_path)
        self.valid_data_count = 0

    @staticmethod
    def do_import(result_dir: str) -> None:
        """
        parse data from result dir
        :param result_dir: result dir
        :return: None
        """
        try:
            analyze_collect_data(result_dir, ConfigMgr.read_sample_config(result_dir))
        except ProfException:
            warn(
                MsProfCommonConstant.COMMON_FILE_NAME,
                'Analysis data in "%s" failed. Maybe the data is incomplete.' % result_dir,
            )

    def process(self: any) -> None:
        """
        command import command entry
        :return: None
        """
        check_path_valid(self.collection_path, False)
        self._process_parse()

    def _process_parse(self: any) -> None:
        check_path_valid(self.collection_path, False)
        self._process_sub_dirs()
        if not self.valid_data_count:
            warn(self.FILE_NAME, f'The path "{self.collection_path}" does not contain valid profiling data.')

    def _process_sub_dirs(self: any) -> None:
        """采集目录级收集与调度（不限目录名前缀，仅发现当前层）。"""
        options = self._build_command_options()
        discovery = ProfTaskCollector(self.FILE_NAME).collect(options)
        self.valid_data_count += discovery.valid_data_count
        schedule_prof_tasks(
            discovery.tasks,
            options,
            serial_runner=lambda task: self._execute_prof_task(task.to_path_table()),
            valid_count=discovery.valid_prof_count,
        )

    def _build_command_options(self: any) -> CommandOptions:
        return CommandOptions(
            input_root=self.collection_path,
            command='import',
            command_type=None,
            export_mode=None,
            model_id=None,
            iteration_id=None,
            iteration_count=0,
            reports_path='',
            clear_mode=False,
        )

    def _execute_prof_task(self, path_table: dict):
        """单个 PROF 的原执行链：计数只在父进程收集阶段进行。"""
        if not path_table.get(StrConstant.HOST_PATH) and not path_table.get(StrConstant.DEVICE_PATH):
            warn(self.FILE_NAME, 'Can not find any host or device path in dir("%s"). ' % self.collection_path)
            return
        # start parse
        request = CppPipelineDecisionRequest.from_path_table(
            PipelineCommand.IMPORT,
            None,
            path_table,
        )
        if try_full_cpp_pipeline(request):
            return
        self._start_parse(path_table)

    def _start_parse(self, path_table: dict):
        # host
        host_path = path_table.get(StrConstant.HOST_PATH)
        self._parse_data(host_path)
        # device
        for device_path in path_table.get(StrConstant.DEVICE_PATH):
            self._parse_data(device_path)
        # device 执行完后执行device c化
        dump_path = host_path if host_path else path_table.get(StrConstant.DEVICE_PATH)[0]
        dump_device_data(dump_path)

    def _parse_data(self, device_path: str):
        if not device_path:
            return
        prepare_and_load_info(device_path)
        self.do_import(device_path)
