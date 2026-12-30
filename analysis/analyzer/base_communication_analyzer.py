# -------------------------------------------------------------------------
# This file is part of the MindStudio project.
# Copyright (c) 2026 Huawei Technologies Co.,Ltd.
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
import logging
import os
from abc import ABC
from abc import abstractmethod

from analyzer import communication_dataset_loader
from analyzer.communication_dataset_loader import DeviceCommDataset
from common_func.common import print_msg
from common_func.common import warn
from common_func.info_conf_reader import InfoConfReader
from common_func.ms_constant.number_constant import NumberConstant
from common_func.msprof_common import check_path_valid
from common_func.msprof_common import prepare_log
from common_func.msprof_exception import ProfException
from common_func.msvp_common import create_json_for_dict
from common_func.path_manager import PathManager
from framework.load_info_manager import LoadInfoManager
from msinterface.prof_parallel_plan import CommandOptions
from msinterface.prof_parallel_plan import ProfTaskCollector
from msmodel.cluster_info.communication_analyzer_model import CommunicationAnalyzerModel


def dump_analyze_json(prof_dir: str, output_file_name: str, err_label: str, output_result: dict) -> None:
    """Write analyzer result JSON under prof_dir/analyze and emit status message."""
    output_file_path = PathManager.get_analyze_result_path(prof_dir, output_file_name)
    result = create_json_for_dict(output_file_path, output_result)
    result_json = json.loads(result)
    if result_json["status"] == NumberConstant.SUCCESS:
        print_msg(result)
    else:
        print_msg(
            json.dumps(
                {
                    'status': NumberConstant.ERROR,
                    'info': (
                        f'{err_label} generation failed, maybe you can check the directory({prof_dir}) permissions.'
                    ),
                    'data': '',
                }
            )
        )


def analyze_prof_dir(prof_dir: str, device_paths: list, analyzers: list, file_name: str) -> None:
    """Analyze device directories under a PROF root; later device outputs overwrite earlier results."""
    prepare_log(PathManager.get_analyze_dir(prof_dir))
    analyzed_device_count = 0
    empty_error = None
    for device_path in device_paths:
        LoadInfoManager.load_info(device_path)
        is_level0 = InfoConfReader().is_level0()
        active = []
        for analyzer in analyzers:
            if is_level0 and not analyzer.LEVEL0_SUPPORTED:
                warn(file_name, f'Analyze rule "{analyzer.RULE_NAME}" will do nothing in prof level 0.')
                continue
            active.append(analyzer)
        if not active:
            continue
        try:
            dataset = communication_dataset_loader.load_device_dataset(
                device_path,
                is_level0,
                prof_dir=prof_dir,
            )
        except ProfException as err:
            if len(device_paths) > 1 and err.code == ProfException.PROF_INVALID_DATA_ERROR:
                empty_error = err
                continue
            raise
        if not dataset:
            rules = ", ".join(analyzer.RULE_NAME for analyzer in active)
            logging.warning(
                "No hccl data found under %s for rule(s) [%s]; please export first or check whether single device.",
                device_path,
                rules,
            )
            continue
        analyzed_device_count += 1
        if analyzed_device_count == 2:
            warn(
                file_name,
                f'Multiple device directories contain profiling data under "{prof_dir}"; '
                "later device output will overwrite earlier results.",
            )
        op_group_map = dataset.build_op_group_map()
        results = [(analyzer, analyzer.analyze_dataset(dataset)) for analyzer in active]
        for analyzer, result in results:
            analyzer.dump_result(prof_dir, result, op_group_map=op_group_map)

    if analyzed_device_count == 0 and empty_error is not None:
        raise empty_error


def discover_prof_device_roots(collection_path: str, file_name: str) -> list:
    """Reuse ProfTaskCollector to discover (prof_dir, device_paths) pairs containing device data."""
    options = CommandOptions(
        input_root=os.path.realpath(collection_path),
        command='analyze',
        command_type=None,
        export_mode=None,
        model_id=None,
        iteration_id=None,
        iteration_count=0,
        reports_path='',
        clear_mode=False,
    )
    discovery = ProfTaskCollector(file_name).collect(options)
    return [(task.prof_path, list(task.device_paths)) for task in discovery.tasks if task.device_paths]


def run_for_collection(collection_path: str, file_name: str, prof_executor) -> list:
    """Discover profiling roots, execute each PROF dir, skip empty dirs in batch, and return roots."""
    roots = discover_prof_device_roots(collection_path, file_name)
    if not roots:
        warn(file_name, f'The path "{collection_path}" does not contain valid profiling data.')
        return []
    for prof_dir, device_paths in roots:
        try:
            prof_executor(prof_dir, device_paths)
        except ProfException as err:
            if len(roots) > 1 and err.code == ProfException.PROF_INVALID_DATA_ERROR:
                warn(file_name, f'Skip "{prof_dir}" because no valid communication data was found.')
                continue
            raise
    return roots


class BaseCommunicationAnalyzer(ABC):
    """Shared contract for single-device communication analyzers."""

    FILE_NAME = os.path.basename(__file__)
    RULE_NAME = ''
    OUTPUT_FILE_NAME = ''
    OUTPUT_ERR_LABEL = ''
    OUTPUT_DB_TABLES = ()
    LEVEL0_SUPPORTED = True

    def __init__(self, collection_path: str, export_type: str) -> None:
        self.collection_path = collection_path
        self.export_type = export_type

    @abstractmethod
    def analyze_dataset(self, dataset: DeviceCommDataset) -> dict:
        """Pure computation converting a DeviceCommDataset into output dict."""

    def dump_result(self, prof_dir: str, output_result: dict, op_group_map: dict = None) -> None:
        """Persist analyzer output under prof_dir/analyze."""
        output_file_path = PathManager.get_analyze_dir(prof_dir)
        check_path_valid(output_file_path, True)
        if self.export_type == 'text':
            dump_analyze_json(prof_dir, self.OUTPUT_FILE_NAME, self.OUTPUT_ERR_LABEL, output_result)
        with CommunicationAnalyzerModel(output_file_path, list(self.OUTPUT_DB_TABLES)) as _model:
            _model.flush_communication_data_to_db(output_result, op_group_map=op_group_map)

    def process(self) -> None:
        """Discover profiling device directories and analyze each independently."""
        run_for_collection(
            self.collection_path,
            self.FILE_NAME,
            lambda prof_dir, device_paths: analyze_prof_dir(prof_dir, device_paths, [self], self.FILE_NAME),
        )
