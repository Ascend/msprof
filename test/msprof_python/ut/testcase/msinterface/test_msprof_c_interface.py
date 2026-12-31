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

import re
import unittest
from pathlib import Path
from unittest import mock

from msinterface import msprof_c_interface
from msinterface.msprof_c_interface import _dump_cann_trace
from msinterface.msprof_c_interface import _dump_device_data
from msinterface.msprof_c_interface import _export_with_pipeline
from msinterface.msprof_c_interface import run_pipeline
from msinterface.msprof_c_interface import MSPROF_ERROR
from msinterface.msprof_c_interface import MSPROF_INVALID_PARAM
from msinterface.msprof_c_interface import MSPROF_OK
from msinterface.msprof_c_interface import MSPROF_PIPELINE_DB
from msinterface.msprof_c_interface import MSPROF_PIPELINE_DEVICE_DATA
from msinterface.msprof_c_interface import MSPROF_PIPELINE_SUMMARY
from msinterface.msprof_c_interface import MSPROF_PIPELINE_TIMELINE

NAMESPACE = 'msinterface.msprof_c_interface'


class TestMsprofCInterface(unittest.TestCase):

    def test_pipeline_flags_match_native_header(self):
        header = Path(msprof_c_interface.__file__).resolve().parents[1] / "csrc/application/pipeline/pipeline_flags.h"
        declarations = re.findall(
            r"constexpr\s+int\s+(PIPELINE_\w+)\s*=\s*(0[xX][0-9a-fA-F]+|\d+)\s*;",
            header.read_text(encoding="utf-8"),
        )
        native_flags = {name: int(value, 0) for name, value in declarations}
        python_flags = {
            name[len("MSPROF_"):]: value
            for name, value in vars(msprof_c_interface).items()
            if name.startswith("MSPROF_PIPELINE_")
        }
        self.assertTrue(native_flags, "No native pipeline flag declarations found")
        self.assertEqual(python_flags, native_flags)

    def test_dump_cann_trace(self):
        with mock.patch('importlib.import_module'):
            _dump_cann_trace("")

    def test_dump_device_data(self):
        analysis_module = mock.Mock()
        analysis_module.parser.dump_device_data.return_value = MSPROF_OK
        with mock.patch('importlib.import_module', return_value=analysis_module):
            _dump_device_data("/tmp/PROF_0/device_0")
        analysis_module.parser.dump_device_data.assert_called_once_with("/tmp/PROF_0")

    def test_dump_device_data_logs_warning_when_native_fails(self):
        analysis_module = mock.Mock()
        analysis_module.parser.dump_device_data.return_value = MSPROF_ERROR
        with mock.patch('importlib.import_module', return_value=analysis_module):
            with self.assertLogs(level='WARNING') as logs:
                _dump_device_data("/tmp/PROF_0/device_0")
        self.assertTrue(any("Dump device data failed" in line for line in logs.output))

    def test_export_unified_db(self):
        analysis_module = mock.Mock()
        analysis_module.parser.run_pipeline.return_value = MSPROF_OK
        with mock.patch(NAMESPACE + '.check_so_valid', return_value=True), \
                mock.patch('importlib.import_module', return_value=analysis_module):
            _export_with_pipeline('/tmp/PROF_0', MSPROF_PIPELINE_DB, '/tmp/reports.json')
        # db 导出同样把 reports 透传，是否参与过滤由 C 侧选择逻辑决定
        analysis_module.parser.run_pipeline.assert_called_once_with(
            '/tmp/PROF_0',
            MSPROF_PIPELINE_DB,
            None,
            None,
            '/tmp/reports.json',
        )

    def test_export_timeline(self):
        analysis_module = mock.Mock()
        analysis_module.parser.run_pipeline.return_value = MSPROF_OK
        with mock.patch(NAMESPACE + '.check_so_valid', return_value=True), \
                mock.patch('importlib.import_module', return_value=analysis_module):
            _export_with_pipeline('/tmp/PROF_0', MSPROF_PIPELINE_TIMELINE | MSPROF_PIPELINE_DB, '/tmp/reports.json')
        analysis_module.parser.run_pipeline.assert_called_once_with(
            '/tmp/PROF_0',
            MSPROF_PIPELINE_TIMELINE | MSPROF_PIPELINE_DB,
            None,
            None,
            '/tmp/reports.json',
        )

    def test_export_summary(self):
        analysis_module = mock.Mock()
        analysis_module.parser.run_pipeline.return_value = MSPROF_OK
        with mock.patch(NAMESPACE + '.check_so_valid', return_value=True), \
                mock.patch('importlib.import_module', return_value=analysis_module):
            _export_with_pipeline('/tmp/PROF_0', MSPROF_PIPELINE_SUMMARY | MSPROF_PIPELINE_DB, '')
        # 不传 reports 时不带 reports 参数，保持既有 summary 行为
        analysis_module.parser.run_pipeline.assert_called_once_with(
            '/tmp/PROF_0',
            MSPROF_PIPELINE_SUMMARY | MSPROF_PIPELINE_DB,
            None,
            None,
            None,
        )

    def test_run_pipeline(self):
        analysis_module = mock.Mock()
        analysis_module.parser.run_pipeline.return_value = MSPROF_OK
        with mock.patch(NAMESPACE + '.check_so_valid', return_value=True), \
                mock.patch('importlib.import_module', return_value=analysis_module):
            ret = run_pipeline('/tmp/PROF_0', MSPROF_PIPELINE_DEVICE_DATA)
        self.assertEqual(ret, MSPROF_OK)
        analysis_module.parser.run_pipeline.assert_called_once_with(
            '/tmp/PROF_0', MSPROF_PIPELINE_DEVICE_DATA, None, None, None)

    def test_run_pipeline_returns_parser_error_code(self):
        analysis_module = mock.Mock()
        analysis_module.parser.run_pipeline.return_value = MSPROF_INVALID_PARAM
        with mock.patch(NAMESPACE + '.check_so_valid', return_value=True), \
                mock.patch('importlib.import_module', return_value=analysis_module):
            self.assertEqual(run_pipeline('', MSPROF_PIPELINE_DEVICE_DATA), MSPROF_INVALID_PARAM)

    def test_run_pipeline_returns_error_when_so_is_invalid(self):
        with mock.patch(NAMESPACE + '.check_so_valid', return_value=False), \
                mock.patch('importlib.import_module') as import_module:
            self.assertEqual(run_pipeline('/tmp/PROF_0', MSPROF_PIPELINE_DEVICE_DATA), MSPROF_ERROR)
        import_module.assert_not_called()

    def test_run_pipeline_returns_error_when_module_load_fails(self):
        with mock.patch(NAMESPACE + '.check_so_valid', return_value=True), \
                mock.patch('importlib.import_module', side_effect=ImportError):
            self.assertEqual(run_pipeline('/tmp/PROF_0', MSPROF_PIPELINE_DEVICE_DATA), MSPROF_ERROR)

    def test_export_timeline_and_summary_should_use_one_pipeline_call(self):
        analysis_module = mock.Mock()
        analysis_module.parser.run_pipeline.return_value = MSPROF_OK
        with mock.patch(NAMESPACE + '.check_so_valid', return_value=True), \
                mock.patch('importlib.import_module', return_value=analysis_module):
            _export_with_pipeline(
                '/tmp/PROF_0',
                MSPROF_PIPELINE_TIMELINE | MSPROF_PIPELINE_SUMMARY | MSPROF_PIPELINE_DB,
                '/tmp/reports.json',
            )
        # timeline、summary 与 db 在同一次 C 导出内完成，reports 同时作用于两件交付物
        analysis_module.parser.run_pipeline.assert_called_once_with(
            '/tmp/PROF_0',
            MSPROF_PIPELINE_TIMELINE | MSPROF_PIPELINE_SUMMARY | MSPROF_PIPELINE_DB,
            None,
            None,
            '/tmp/reports.json',
        )

    def test_export_timeline_and_summary_should_omit_empty_reports(self):
        analysis_module = mock.Mock()
        analysis_module.parser.run_pipeline.return_value = MSPROF_OK
        with mock.patch(NAMESPACE + '.check_so_valid', return_value=True), \
                mock.patch('importlib.import_module', return_value=analysis_module):
            _export_with_pipeline(
                '/tmp/PROF_0',
                MSPROF_PIPELINE_TIMELINE | MSPROF_PIPELINE_SUMMARY | MSPROF_PIPELINE_DB,
                '',
            )
        analysis_module.parser.run_pipeline.assert_called_once_with(
            '/tmp/PROF_0',
            MSPROF_PIPELINE_TIMELINE | MSPROF_PIPELINE_SUMMARY | MSPROF_PIPELINE_DB,
            None,
            None,
            None,
        )

    def test_dump_device_data_allows_task_based_custom_pmu_and_skips_sample_based(self):
        chip_mgr = mock.Mock()
        chip_mgr.is_chip_v4.return_value = True
        scene = mock.Mock()
        scene.is_all_export.return_value = True
        info_conf = mock.Mock()
        info_conf.is_all_export_version.return_value = True
        with (
            mock.patch(NAMESPACE + '.ChipManager', return_value=chip_mgr),
            mock.patch(NAMESPACE + '.ConfigMgr.is_ai_core_sample_based', return_value=False),
            mock.patch(NAMESPACE + '.ProfilingScene', return_value=scene),
            mock.patch(NAMESPACE + '.InfoConfReader', return_value=info_conf),
            mock.patch(NAMESPACE + '.DeviceParseScene.is_cpp_enable', return_value=True),
            mock.patch(NAMESPACE + '.run_in_subprocess') as run_sub,
        ):
            msprof_c_interface.dump_device_data('/tmp/PROF_0/device_0')
        run_sub.assert_called_once_with(_dump_device_data, '/tmp/PROF_0/device_0')

        with (
            mock.patch(NAMESPACE + '.ChipManager', return_value=chip_mgr),
            mock.patch(NAMESPACE + '.ConfigMgr.is_ai_core_sample_based', return_value=True),
            mock.patch(NAMESPACE + '.ProfilingScene', return_value=scene),
            mock.patch(NAMESPACE + '.InfoConfReader', return_value=info_conf),
            mock.patch(NAMESPACE + '.DeviceParseScene.is_cpp_enable', return_value=True),
            mock.patch(NAMESPACE + '.run_in_subprocess') as run_sub,
        ):
            msprof_c_interface.dump_device_data('/tmp/PROF_0/device_0')
        run_sub.assert_not_called()

    def test_dump_device_data_supports_chip_v6_1_1(self):
        chip_mgr = mock.Mock()
        chip_mgr.is_chip_v4.return_value = False
        chip_mgr.is_chip_v6_1.return_value = False
        chip_mgr.is_chip_v6_1_1.return_value = True
        scene = mock.Mock()
        scene.is_all_export.return_value = True
        info_conf = mock.Mock()
        info_conf.is_all_export_version.return_value = True
        with (
            mock.patch(NAMESPACE + '.ChipManager', return_value=chip_mgr),
            mock.patch(NAMESPACE + '.ConfigMgr.is_ai_core_sample_based', return_value=False),
            mock.patch(NAMESPACE + '.ProfilingScene', return_value=scene),
            mock.patch(NAMESPACE + '.InfoConfReader', return_value=info_conf),
            mock.patch(NAMESPACE + '.DeviceParseScene.is_cpp_enable', return_value=True),
            mock.patch(NAMESPACE + '.run_in_subprocess') as run_sub,
        ):
            msprof_c_interface.dump_device_data('/tmp/PROF_0/device_0')
        run_sub.assert_called_once_with(_dump_device_data, '/tmp/PROF_0/device_0')
