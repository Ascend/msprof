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

import importlib
import logging
import os
import sys

from common_func.config_mgr import ConfigMgr
from common_func.info_conf_reader import InfoConfReader
from common_func.ms_multi_process import run_in_subprocess
from common_func.platform.chip_manager import ChipManager
from common_func.profiling_scene import ProfilingScene
from common_func.cpp_enable_scene import DeviceParseScene, ExportDBScene
from common_func.file_manager import check_so_valid

SO_DIR = os.path.join(os.path.dirname(__file__), "..", "lib64")

MSPROF_OK = 0
MSPROF_ERROR = 1
MSPROF_INVALID_PARAM = 101

# Keep aligned with csrc/application/pipeline/pipeline_flags.h; checked by test_msprof_c_interface.py.
# Local constants keep this module importable when the optional native module is unavailable.
MSPROF_PIPELINE_CANN_TRACE = 0x01
MSPROF_PIPELINE_DEVICE_DATA = 0x02
MSPROF_PIPELINE_DB = 0x04
MSPROF_PIPELINE_TIMELINE = 0x08
MSPROF_PIPELINE_SUMMARY = 0x10


def _dump_cann_trace(project_path: str):
    sys.path.append(os.path.realpath(SO_DIR))
    logging.info("Data will be parsed by msprof_analysis.so!")
    msprof_analysis_module = importlib.import_module("msprof_analysis")
    msprof_analysis_module.parser.dump_cann_trace(project_path)


def _dump_device_data(device_path: str):
    sys.path.append(os.path.realpath(SO_DIR))
    logging.info("Device Data will be parsed by msprof_analysis.so!")
    msprof_analysis_module = importlib.import_module("msprof_analysis")
    status = msprof_analysis_module.parser.dump_device_data(os.path.dirname(device_path))
    if status != MSPROF_OK:
        logging.warning("Dump device data failed, path: %s, status: %s.", device_path, status)


def _export_with_pipeline(project_path: str, flags: int, report_json_path: str):
    status = _run_pipeline(project_path, flags, reports_json=report_json_path or None)
    if status != MSPROF_OK:
        logging.warning("Export by msprof_analysis.so failed, flags: %s, status is %s.", hex(flags), status)


def _run_pipeline(prof_path: str, flags: int, cann_trace_path=None, device_path=None, reports_json=None) -> int:
    so_path = os.path.join(os.path.realpath(SO_DIR), "msprof_analysis.so")
    if not check_so_valid(so_path):
        logging.warning("There is no msprof_analysis.so available!")
        return MSPROF_ERROR
    sys.path.append(os.path.realpath(SO_DIR))
    try:
        msprof_analysis_module = importlib.import_module("msprof_analysis")
    except (ImportError, OSError):
        logging.warning("Load msprof_analysis.so failed!")
        return MSPROF_ERROR
    return msprof_analysis_module.parser.run_pipeline(prof_path, flags, cann_trace_path, device_path, reports_json)


def _export_platform(platform_uncore_trace: str, output_path: str):
    if not check_so_valid(os.path.join(SO_DIR, "platform_analysis.so")):
        logging.warning("There is no platform_analysis.so available!")
        return
    sys.path.append(os.path.realpath(SO_DIR))
    logging.info("Platform data will be exported by platform_analysis.so")
    platform_analysis_module = importlib.import_module("platform_analysis")
    platform_analysis_module.process_platform_data(platform_uncore_trace, output_path)


def dump_cann_trace(project_path: str):
    """
    调用host c化
    """
    run_in_subprocess(_dump_cann_trace, project_path)


def export_timeline(project_path: str, report_json_path: str = ""):
    """
    调用viewer C化导出timeline
    """
    run_in_subprocess(
        _export_with_pipeline,
        project_path,
        MSPROF_PIPELINE_TIMELINE | MSPROF_PIPELINE_DB,
        report_json_path,
    )


def export_summary(project_path: str, report_json_path: str = ""):
    """
    调用viewer C化导出summary
    """
    run_in_subprocess(
        _export_with_pipeline,
        project_path,
        MSPROF_PIPELINE_SUMMARY | MSPROF_PIPELINE_DB,
        report_json_path,
    )


def export_timeline_and_summary(project_path: str, report_json_path: str = ""):
    """
    调用viewer C化一次导出timeline和summary
    """
    run_in_subprocess(
        _export_with_pipeline,
        project_path,
        MSPROF_PIPELINE_TIMELINE | MSPROF_PIPELINE_SUMMARY | MSPROF_PIPELINE_DB,
        report_json_path,
    )


def run_pipeline(prof_path: str, flags: int, cann_trace_path=None, device_path=None, reports_json=None) -> int:
    """按 flags 串联执行 C 化处理流程并返回 C++ 侧状态码。"""
    return _run_pipeline(prof_path, flags, cann_trace_path, device_path, reports_json)


def dump_device_data(device_path: str) -> None:
    """
    调用device c化
    """
    chip_manager = ChipManager()
    if not (chip_manager.is_chip_v4() or chip_manager.is_chip_v6_1() or chip_manager.is_chip_v6_1_1()):
        logging.info("Do not support parsing by msprof_analysis.so!")
        return
    if ConfigMgr.is_ai_core_sample_based(device_path):
        logging.warning("Device Data in sample-based will not be parsed by msprof_analysis.so!")
        return
    all_export_flag = ProfilingScene().is_all_export() and InfoConfReader().is_all_export_version()
    if DeviceParseScene().is_cpp_enable() and all_export_flag:
        run_in_subprocess(_dump_device_data, device_path)
    else:
        logging.warning("Device Data will not be parsed by msprof_analysis.so!")
    return


def export_unified_db(project_path: str, report_json_path: str = ""):
    """
    调用统一db
    """
    if not ExportDBScene().is_cpp_enable():
        logging.warning("Does not support exporting the msprof.db!")
        return
    run_in_subprocess(_export_with_pipeline, project_path, MSPROF_PIPELINE_DB, report_json_path)


def export_platform(platform_uncore_trace: str, output_path: str):
    run_in_subprocess(_export_platform, platform_uncore_trace, output_path)
