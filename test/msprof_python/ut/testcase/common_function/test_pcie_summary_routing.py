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

"""PCIe Summary follows the existing report checks without suppressing Timeline."""
import unittest
from unittest import mock

from common_func.msprof_common import MsProfCommonConstant
from common_func.ms_constant.str_constant import StrConstant
from common_func.info_conf_reader import InfoConfReader
from common_func.cpp_enable_scene import ExportSummaryScene
from common_func.system_data_check_manager import SystemDataCheckManager
from msinterface.msprof_export import ExportCommand, ExportDataType


class TestPcieSummaryRouting(unittest.TestCase):
    def test_summary_format_selects_native_csv_or_python_json(self):
        pcie_entry = next(entry for entry in ExportCommand.EXPORT_HANDLE_MAP[MsProfCommonConstant.SUMMARY]
                          if entry['export_type'] == ExportDataType.PCIE)
        for export_format in (StrConstant.EXPORT_JSON, StrConstant.EXPORT_CSV):
            command = ExportCommand.__new__(ExportCommand)
            command.command_type = MsProfCommonConstant.SUMMARY
            command.export_format = export_format
            command.reports_path = ''
            command.list_map = {}
            with self.subTest(export_format=export_format), mock.patch.object(
                ExportCommand, 'EXPORT_HANDLE_MAP', {MsProfCommonConstant.SUMMARY: [pcie_entry]}
            ), mock.patch.object(ExportSummaryScene, 'is_cpp_enable', return_value=True), mock.patch.object(
                SystemDataCheckManager, 'check_export_with_so', return_value=True
            ), mock.patch.object(SystemDataCheckManager, 'check_data_exist', return_value=True), mock.patch.object(
                InfoConfReader(), 'get_device_list', return_value=[0]
            ), mock.patch.object(command, '_view_host'), mock.patch.object(
                command, '_view_devices', side_effect=lambda _: command._add_export_type('device_0')
            ), mock.patch('msinterface.msprof_export.export_summary') as native_export, mock.patch(
                'msinterface.msprof_export.MsprofOutputSummary'
            ) as output:
                command._start_summary_view({'collection_path': 'PROF_test'})
                if export_format == StrConstant.EXPORT_JSON:
                    native_export.assert_not_called()
                    self.assertEqual(len(command.list_map['export_type_list']), 1)
                    self.assertEqual(command.list_map['export_type_list'][0]['handler'],
                                     SystemDataCheckManager.contain_pcie_data)
                else:
                    native_export.assert_called_once_with('PROF_test', '')
                    self.assertEqual(command.list_map['export_type_list'], [])
                output.assert_called_once_with('PROF_test', export_format)
                output.return_value.export.assert_called_once_with(MsProfCommonConstant.SUMMARY)
                self.assertEqual(pcie_entry['handler'], SystemDataCheckManager.contain_pcie_summary_data)

    def test_native_summary_keeps_timeline_data_check(self):
        manager = SystemDataCheckManager
        with mock.patch.object(manager, 'check_export_with_so', return_value=True), mock.patch.object(
            manager, 'check_data_exist', return_value=True
        ):
            self.assertFalse(manager.contain_pcie_summary_data('device_0'))
            self.assertTrue(manager.contain_pcie_data('device_0'))

    def test_python_fallback_keeps_data_presence_semantics(self):
        manager = SystemDataCheckManager
        with mock.patch.object(manager, 'check_export_with_so', return_value=False):
            for present in (True, False):
                with self.subTest(present=present), mock.patch.object(manager, 'check_data_exist', return_value=present):
                    self.assertEqual(manager.contain_pcie_summary_data('device_0'), present)

    def test_existing_export_map_separates_summary_and_timeline(self):
        handlers = ExportCommand.EXPORT_HANDLE_MAP
        self.assertIn(SystemDataCheckManager.contain_pcie_summary_data,
                      [entry['handler'] for entry in handlers[MsProfCommonConstant.SUMMARY]])
        self.assertIn(SystemDataCheckManager.contain_pcie_data,
                      [entry['handler'] for entry in handlers[MsProfCommonConstant.TIMELINE]])
