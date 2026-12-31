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
import unittest
from unittest import mock

from common_func.cpp_enable_scene import CannCalculatorScene, DeviceParseScene
from common_func.info_conf_reader import InfoConfReader
from common_func.platform.chip_manager import ChipManager
from common_func.profiling_scene import ProfilingScene
from framework.config_data_parsers import ConfigDataParsers
from msconfig.config_manager import ConfigManager
from profiling_bean.prof_enum.chip_model import ChipModel


class TestConfigDataParsers(unittest.TestCase):
    def test_soc_pmu_native_ownership_and_fallback(self):
        for chip in (ChipModel.CHIP_V4_1_0, ChipModel.CHIP_V6_1_0):
            for enabled in (False, True):
                with self.subTest(chip=chip, enabled=enabled), \
                        mock.patch.object(DeviceParseScene, "is_cpp_enable", return_value=enabled), \
                        mock.patch.object(CannCalculatorScene, "is_cpp_enable", return_value=False), \
                        mock.patch.object(InfoConfReader(), "get_device_list", return_value=["0"]), \
                        mock.patch.object(InfoConfReader(), "is_all_export_version", return_value=True), \
                        mock.patch.object(ProfilingScene(), "is_all_export", return_value=True), \
                        mock.patch.object(ChipManager(), "chip_id", chip):
                    names = self._parser_names(ConfigDataParsers.get_parsers(
                        ConfigManager.DATA_PARSERS, str(chip.value), True))
                    self.assertEqual("SocPmuParser" in names, not enabled)

    def test_ccu_and_tstrack_use_existing_device_scene_gates(self):
        for enabled, all_export, version, task in (
                (True, True, True, True), (False, True, True, True),
                (True, False, True, True), (True, True, False, True),
                (True, True, True, False)):
            with self.subTest(enabled=enabled, all_export=all_export, version=version, task=task), \
                    mock.patch.object(DeviceParseScene, "is_cpp_enable", return_value=enabled), \
                    mock.patch.object(CannCalculatorScene, "is_cpp_enable", return_value=False), \
                    mock.patch.object(InfoConfReader(), "get_device_list", return_value=["0"]), \
                    mock.patch.object(InfoConfReader(), "is_all_export_version", return_value=version), \
                    mock.patch.object(ProfilingScene(), "is_all_export", return_value=all_export), \
                    mock.patch.object(ChipManager(), "chip_id", ChipModel.CHIP_V6_1_0), \
                    mock.patch.object(ChipManager(), "is_chip_v4", return_value=False):
                names = self._parser_names(ConfigDataParsers.get_parsers(
                    ConfigManager.DATA_PARSERS, str(ChipModel.CHIP_V6_1_0.value), task))
                for name in ("CCUMissionParser", "CCUChannelParser", "TstrackParser"):
                    self.assertEqual(name in names, not (enabled and all_export and version and task))
                self.assertEqual("AicpuAddInfoParser" in names,
                                 not (enabled and all_export and version and task))

    def test_device_scene_whitelist_enables_supported_chips(self):
        self.assertIn(ChipModel.CHIP_V6_1_0, DeviceParseScene.SCENE_CHIP_WHITELIST)
        self.assertIn(ChipModel.CHIP_V4_1_0, DeviceParseScene.SCENE_CHIP_WHITELIST)
        self.assertNotIn(ChipModel.CHIP_V6_2_0, DeviceParseScene.SCENE_CHIP_WHITELIST)
        self.assertIn(ChipModel.CHIP_V6_1_1, DeviceParseScene.SCENE_CHIP_WHITELIST)

    def test_ccu_native_ownership_is_limited_to_v61(self):
        for chip in (ChipModel.CHIP_V4_1_0, ChipModel.CHIP_V6_1_0,
                     ChipModel.CHIP_V6_1_1, ChipModel.CHIP_V6_2_0):
            with self.subTest(chip=chip), mock.patch.object(ChipManager(), "chip_id", chip):
                for parser in ("CCUMissionParser", "CCUChannelParser"):
                    self.assertEqual(
                        ConfigDataParsers._load_can_cpp_parse_or_calculate_device_data(parser),
                        chip in (ChipModel.CHIP_V6_1_0, ChipModel.CHIP_V6_1_1))

    def test_v61_should_handle_device_parser_whitelist(self):
        parsers = ("CCUMissionParser", "CCUChannelParser", "ParsingUBData", "LowPowerParser",
                   "SocProfilerParser", "SioParser", "StarsChipTransParser", "StarsQosParser",
                   "NpuMemParser", "NpuModuleMemParser")
        for chip in (ChipModel.CHIP_V6_1_0, ChipModel.CHIP_V6_1_1, ChipModel.CHIP_V6_2_0):
            for parser in parsers:
                with self.subTest(chip=chip, parser=parser), \
                        mock.patch.object(ChipManager(), "chip_id", chip):
                    self.assertEqual(
                        ConfigDataParsers._load_can_cpp_parse_or_calculate_device_data(parser),
                        chip in (ChipModel.CHIP_V6_1_0, ChipModel.CHIP_V6_1_1))

    @staticmethod
    def _parser_names(parsers):
        return {
            parser.__name__
            for level_parsers in parsers.values()
            for parser in level_parsers
            if parser
        }

    def test_dpu_hccl_and_ge_follow_host_cpp_switch(self):
        for chip, parser in ((ChipModel.CHIP_V6_1_0, "DPUHcclInfoParser"),
                             (ChipModel.CHIP_V4_1_0, "GeLogicStreamParser")):
            for enabled in (True, False):
                with self.subTest(chip=chip, parser=parser, enabled=enabled), \
                        mock.patch.object(InfoConfReader(), "get_device_list", return_value=["64"]), \
                        mock.patch.object(CannCalculatorScene, "is_cpp_enable", return_value=enabled), \
                        mock.patch.object(DeviceParseScene, "is_cpp_enable", return_value=False):
                    names = self._parser_names(ConfigDataParsers.get_parsers(
                        ConfigManager.DATA_PARSERS, str(chip.value), False))
                    self.assertEqual(parser in names, not enabled)

    def test_get_parsers(self):
        InfoConfReader()._sample_json = {'devices': '0'}
        parsers = ConfigDataParsers.get_parsers(
            ConfigManager.DATA_CALCULATOR, str(ChipModel.CHIP_V3_1_0.value), False)
        self.assertIsInstance(parsers, dict)

    def test_load_can_cpp_parse_or_calculate_host_data(self):
        ret = ConfigDataParsers._load_can_cpp_parse_or_calculate_host_data("NpuMemParser")
        self.assertFalse(ret)
        ret = ConfigDataParsers._load_can_cpp_parse_or_calculate_host_data("HashDicParser")
        self.assertTrue(ret)
        ret = ConfigDataParsers._load_can_cpp_parse_or_calculate_host_data("CaptureStreamInfoParser")
        self.assertTrue(ret)
        ret = ConfigDataParsers._load_can_cpp_parse_or_calculate_host_data("Mc2CommInfoParser")
        self.assertTrue(ret)
        ret = ConfigDataParsers._load_can_cpp_parse_or_calculate_host_data("RuntimeOpInfoParser")
        self.assertTrue(ret)
        ret = ConfigDataParsers._load_can_cpp_parse_or_calculate_host_data("StaticOpMemParser")
        self.assertFalse(ret)
        ret = ConfigDataParsers._load_can_cpp_parse_or_calculate_host_data("StreamExpandSpecParser")
        self.assertTrue(ret)
        ret = ConfigDataParsers._load_can_cpp_parse_or_calculate_host_data("CCUAddInfoParser")
        self.assertTrue(ret)

    @mock.patch.object(DeviceParseScene, "is_cpp_enable", return_value=False)
    @mock.patch.object(CannCalculatorScene, "is_cpp_enable", return_value=False)
    def test_get_parsers_should_keep_capture_and_mc2_python_fallback_when_host_cpp_is_disabled(
            self, _host_cpp_enable, _device_cpp_enable):
        InfoConfReader()._sample_json = {'devices': str(64)}

        with mock.patch.object(ProfilingScene(), "is_all_export", return_value=False):
            parsers = ConfigDataParsers.get_parsers(
                ConfigManager.DATA_PARSERS, str(ChipModel.CHIP_V3_3_0.value), False)

        parser_names = self._parser_names(parsers)
        self.assertIn("CaptureStreamInfoParser", parser_names)
        self.assertIn("Mc2CommInfoParser", parser_names)
        self.assertIn("MsprofTxParser", parser_names)

    @mock.patch.object(DeviceParseScene, "is_cpp_enable", return_value=False)
    @mock.patch.object(CannCalculatorScene, "is_cpp_enable", return_value=True)
    def test_get_parsers_should_skip_capture_and_mc2_when_host_cpp_is_enabled(
            self, _host_cpp_enable, _device_cpp_enable):
        InfoConfReader()._sample_json = {'devices': str(64)}

        with mock.patch.object(ProfilingScene(), "is_all_export", return_value=False):
            parsers = ConfigDataParsers.get_parsers(
                ConfigManager.DATA_PARSERS, str(ChipModel.CHIP_V3_3_0.value), False)

        parser_names = self._parser_names(parsers)
        self.assertNotIn("CaptureStreamInfoParser", parser_names)
        self.assertNotIn("Mc2CommInfoParser", parser_names)
        self.assertNotIn("MsprofTxParser", parser_names)
        self.assertNotIn("RuntimeOpInfoParser", parser_names)
        self.assertIn("StaticOpMemParser", parser_names)

    def test_load_can_cpp_parse_or_calculate_device_data_should_return_true_when_given_in_whitelist(self):
        ChipManager().chip_id = ChipModel.CHIP_V4_1_0
        ret = ConfigDataParsers._load_can_cpp_parse_or_calculate_device_data("AscendTaskCalculator")
        self.assertTrue(ret)

    def test_hbm_and_netdev_native_ownership_matches_supported_chips(self):
        for chip in ChipModel:
            with self.subTest(chip=chip), mock.patch.object(ChipManager(), "chip_id", chip):
                expected_hbm = chip in (ChipModel.CHIP_V4_1_0, ChipModel.CHIP_V6_1_0, ChipModel.CHIP_V6_1_1)
                self.assertEqual(ConfigDataParsers._load_can_cpp_parse_or_calculate_device_data(
                    "ParsingHBMData"), expected_hbm)
                self.assertEqual(ConfigDataParsers._load_can_cpp_parse_or_calculate_device_data(
                    "NetDevStatsParser"), chip == ChipModel.CHIP_V4_1_0)

    def test_get_parsers_respects_hbm_and_netdev_chip_filters_and_device_cpp_gate(self):
        for chip in (ChipModel.CHIP_V4_1_0, ChipModel.CHIP_V6_1_0, ChipModel.CHIP_V6_1_1):
            for cpp_enabled in (False, True):
                with self.subTest(chip=chip, cpp_enabled=cpp_enabled), \
                        mock.patch.object(InfoConfReader(), "get_device_list", return_value=["0"]), \
                        mock.patch.object(ChipManager(), "chip_id", chip), \
                        mock.patch.object(CannCalculatorScene, "is_cpp_enable", return_value=False), \
                        mock.patch.object(DeviceParseScene, "is_cpp_enable", return_value=cpp_enabled), \
                        mock.patch.object(ProfilingScene(), "is_all_export", return_value=True), \
                        mock.patch.object(InfoConfReader(), "is_all_export_version", return_value=True):
                    parser_names = self._parser_names(ConfigDataParsers.get_parsers(
                        ConfigManager.DATA_PARSERS, str(chip.value), True))
                    self.assertEqual("ParsingHBMData" in parser_names, not cpp_enabled)
                    expected_netdev = chip == ChipModel.CHIP_V4_1_0 and not cpp_enabled
                    self.assertEqual("NetDevStatsParser" in parser_names, expected_netdev)

    def test_sysio_native_ownership_matches_supported_chips(self):
        for chip in ChipModel:
            with self.subTest(chip=chip), mock.patch.object(ChipManager(), "chip_id", chip):
                for parser in ("ParsingNicData", "ParsingRoceData"):
                    self.assertEqual(
                        ConfigDataParsers._load_can_cpp_parse_or_calculate_device_data(parser),
                        chip == ChipModel.CHIP_V4_1_0)

    def test_get_parsers_skips_sysio_when_device_cpp_enabled(self):
        for cpp_enabled in (False, True):
            with self.subTest(cpp_enabled=cpp_enabled), \
                    mock.patch.object(InfoConfReader(), "get_device_list", return_value=["0"]), \
                    mock.patch.object(ChipManager(), "chip_id", ChipModel.CHIP_V4_1_0), \
                    mock.patch.object(CannCalculatorScene, "is_cpp_enable", return_value=False), \
                    mock.patch.object(DeviceParseScene, "is_cpp_enable", return_value=cpp_enabled), \
                    mock.patch.object(ProfilingScene(), "is_all_export", return_value=True), \
                    mock.patch.object(InfoConfReader(), "is_all_export_version", return_value=True):
                parser_names = self._parser_names(ConfigDataParsers.get_parsers(
                    ConfigManager.DATA_PARSERS, str(ChipModel.CHIP_V4_1_0.value), True))
                self.assertEqual("ParsingNicData" in parser_names, not cpp_enabled)
                self.assertEqual("ParsingRoceData" in parser_names, not cpp_enabled)

    def test_load_can_cpp_parse_or_calculate_device_data_should_return_true_when_given_tstrack_parser(self):
        ChipManager().chip_id = ChipModel.CHIP_V4_1_0
        ret = ConfigDataParsers._load_can_cpp_parse_or_calculate_device_data("TstrackParser")
        self.assertTrue(ret)

    def test_load_can_cpp_parse_or_calculate_device_data_should_handle_tstrack_on_v610(self):
        for chip in (ChipModel.CHIP_V6_1_0, ChipModel.CHIP_V6_1_1):
            with self.subTest(chip=chip), mock.patch.object(ChipManager(), "chip_id", chip):
                self.assertEqual(ConfigDataParsers._load_can_cpp_parse_or_calculate_device_data("TstrackParser"),
                                 chip in (ChipModel.CHIP_V6_1_0, ChipModel.CHIP_V6_1_1))

    def test_device_cpp_should_handle_npu_memory_parsers_only_on_supported_chips(self):
        for chip, expected in ((ChipModel.CHIP_V4_1_0, True),
                               (ChipModel.CHIP_V6_1_0, True),
                               (ChipModel.CHIP_V6_1_1, True),
                               (ChipModel.CHIP_V6_2_0, False)):
            for parser in ("NpuMemParser", "NpuModuleMemParser"):
                with self.subTest(chip=chip, parser=parser), \
                        mock.patch.object(ChipManager(), "chip_id", chip):
                    self.assertEqual(
                        ConfigDataParsers._load_can_cpp_parse_or_calculate_device_data(parser), expected)

    def test_device_cpp_should_reject_parser_not_in_whitelist(self):
        with mock.patch.object(ChipManager(), "chip_id", ChipModel.CHIP_V4_1_0):
            self.assertFalse(ConfigDataParsers._load_can_cpp_parse_or_calculate_device_data("UnknownParser"))

    def test_load_can_cpp_parse_or_calculate_device_data_should_keep_chip_gate(self):
        ChipManager().chip_id = ChipModel.CHIP_V3_3_0
        self.assertFalse(ConfigDataParsers._load_can_cpp_parse_or_calculate_device_data("ParsingHBMData"))
        self.assertFalse(ConfigDataParsers._load_can_cpp_parse_or_calculate_device_data("NetDevStatsParser"))

    def test_llc_and_pcie_use_native_parser_with_device_scene_gates(self):
        for chip in (ChipModel.CHIP_V4_1_0, ChipModel.CHIP_V6_1_0):
            for so_valid, all_export, version, task in (
                    (True, True, True, True), (False, True, True, True),
                    (True, False, True, True), (True, True, False, True),
                    (True, True, True, False)):
                with self.subTest(chip=chip, so_valid=so_valid, all_export=all_export, version=version, task=task), \
                        mock.patch("common_func.cpp_enable_scene.check_so_valid", return_value=so_valid), \
                        mock.patch.object(CannCalculatorScene, "is_cpp_enable", return_value=False), \
                        mock.patch.object(InfoConfReader(), "get_device_list", return_value=["0"]), \
                        mock.patch.object(InfoConfReader(), "is_all_export_version", return_value=version), \
                        mock.patch.object(ProfilingScene(), "is_all_export", return_value=all_export), \
                        mock.patch.object(ChipManager(), "chip_id", chip):
                    names = self._parser_names(ConfigDataParsers.get_parsers(
                        ConfigManager.DATA_PARSERS, str(chip.value), task))
                    expected_python = not (so_valid and all_export and version and task)
                    self.assertEqual("NonMiniLLCParser" in names, expected_python)
                    self.assertEqual("ParsingPcieData" in names, expected_python)

    def test_get_parsers_should_keep_llc_and_pcie_on_unsupported_chips(self):
        for chip in (ChipModel.CHIP_V3_3_0, ChipModel.CHIP_V6_2_0):
            with self.subTest(chip=chip), \
                    mock.patch("common_func.cpp_enable_scene.check_so_valid", return_value=True), \
                    mock.patch.object(CannCalculatorScene, "is_cpp_enable", return_value=False), \
                    mock.patch.object(InfoConfReader(), "get_device_list", return_value=["0"]), \
                    mock.patch.object(InfoConfReader(), "is_all_export_version", return_value=True), \
                    mock.patch.object(ProfilingScene(), "is_all_export", return_value=True), \
                    mock.patch.object(ChipManager(), "chip_id", chip):
                names = self._parser_names(ConfigDataParsers.get_parsers(
                    ConfigManager.DATA_PARSERS, str(chip.value), True))
                self.assertIn("NonMiniLLCParser", names)
                self.assertIn("ParsingPcieData", names)

    def test_v61_native_routes_include_existing_persistence_inputs(self):
        native_parsers = (
            "ParsingHBMData", "NonMiniLLCParser", "SocPmuParser", "L2CacheParser",
            "ParsingPcieData", "LowPowerParser", "SocProfilerParser", "SioParser", "StarsChipTransParser",
            "StarsQosParser", "NpuMemParser", "NpuModuleMemParser",
        )
        for chip in (ChipModel.CHIP_V6_1_0, ChipModel.CHIP_V6_1_1):
            for parser in native_parsers:
                with self.subTest(chip=chip, parser=parser), mock.patch.object(ChipManager(), "chip_id", chip):
                    self.assertTrue(ConfigDataParsers._load_can_cpp_parse_or_calculate_device_data(parser))

    def test_load_can_cpp_parse_or_calculate_device_data_should_handle_ascend_tasks_for_v6_1(self):
        with mock.patch('framework.config_data_parsers.ChipManager') as chip_manager:
            chip_manager.return_value.chip_id = ChipModel.CHIP_V6_1_0
            chip_manager.return_value.is_chip_v4.return_value = False
            ret = ConfigDataParsers._load_can_cpp_parse_or_calculate_device_data("AscendTaskCalculator")
        self.assertTrue(ret)

    def test_v61_should_keep_python_parsers_without_cpp_persistence(self):
        for chip in (ChipModel.CHIP_V6_1_0, ChipModel.CHIP_V6_1_1):
            for parser in ("AccPmuParser", "InterSocParser"):
                with self.subTest(chip=chip, parser=parser), \
                        mock.patch.object(ChipManager(), "chip_id", chip):
                    self.assertFalse(ConfigDataParsers._load_can_cpp_parse_or_calculate_device_data(parser))

    def test_v610_should_handle_native_task_calculators_and_aicpu(self):
        for chip in (ChipModel.CHIP_V6_1_0, ChipModel.CHIP_V6_1_1):
            for parser in ("AscendTaskCalculator", "StarsLogCalCulator", "FftsPmuCalculator",
                           "HcclCalculator", "SubTaskCalculator", "FreqParser", "AicpuAddInfoParser", "KfcCalculator"):
                with self.subTest(chip=chip, parser=parser), \
                        mock.patch.object(ChipManager(), "chip_id", chip):
                    self.assertEqual(ConfigDataParsers._load_can_cpp_parse_or_calculate_device_data(parser),
                                     chip in (ChipModel.CHIP_V6_1_0, ChipModel.CHIP_V6_1_1))
