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
from unittest import mock

from common_func.ai_stack_data_check_manager import AiStackDataCheckManager
from common_func.system_data_check_manager import SystemDataCheckManager
from common_func.platform.chip_manager import ChipManager
from framework.config_data_parsers import ConfigDataParsers
from msconfig.cpp_pipeline_capability_config import DEFAULT_CAPABILITY_REGISTRY, DataPosition
from profiling_bean.prof_enum.chip_model import ChipModel
from profiling_bean.prof_enum.data_tag import DataTag


class TestTaskPmuNativeOwnership(unittest.TestCase):
    SUPPORTED = (ChipModel.CHIP_V4_1_0, ChipModel.CHIP_V6_1_0)
    CHIPS = SUPPORTED + (ChipModel.CHIP_V6_1_1, ChipModel.CHIP_V6_2_0, ChipModel.CHIP_V1_1_1)

    def test_summary_ownership_uses_native_scene_without_chip_limit(self):
        for chip in self.CHIPS:
            for native in (False, True):
                for manager, method in (
                    (SystemDataCheckManager, "contain_soc_pmu_data"),
                    (AiStackDataCheckManager, "contain_l2_cache_data"),
                ):
                    with self.subTest(chip=chip, native=native, method=method), \
                            mock.patch.object(ChipManager(), "chip_id", chip), \
                            mock.patch.object(manager, "check_export_with_so", return_value=native), \
                            mock.patch.object(manager, "check_data_exist", return_value=True) as raw:
                        owned_by_cpp = native
                        self.assertEqual(getattr(manager, method)("unused", 0), not owned_by_cpp)
                        self.assertEqual(raw.call_count, 0 if owned_by_cpp else 1)

    def test_parser_and_calculator_ownership_has_same_chip_boundary(self):
        for chip in self.CHIPS:
            with self.subTest(chip=chip), mock.patch.object(ChipManager(), "chip_id", chip):
                for section in ("SocPmuParser", "SocPmuCalculator", "L2CacheParser", "L2CacheCalculator"):
                    self.assertEqual(
                        ConfigDataParsers._load_can_cpp_parse_or_calculate_device_data(section),
                        chip in self.SUPPORTED,
                    )

    def test_full_cpp_registry_admits_both_raw_tags_only_for_supported_chips(self):
        registry = DEFAULT_CAPABILITY_REGISTRY.supported_tags_by_chip
        for chip in self.CHIPS:
            tags = registry.get(chip, {}).get(DataPosition.DEVICE, frozenset())
            for tag in (DataTag.SOC_PMU.name, DataTag.L2CACHE.name):
                self.assertEqual(tag in tags, chip in self.SUPPORTED)
