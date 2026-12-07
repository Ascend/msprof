#!/usr/bin/python3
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
import re
import unittest

from common_func.file_name_manager import get_file_name_pattern_match
from common_func.file_name_manager import get_l2_cache_compiles


class TestL2CacheFileNamePattern(unittest.TestCase):
    """L2 Cache 三个场景的文件名正则（slice / infer / training）应各自命中。"""

    def test_slice_file_matched(self):
        match = get_file_name_pattern_match("l2_cache.data.0.slice_0", *get_l2_cache_compiles())
        self.assertIsInstance(match, re.Match)

    def test_infer_file_matched(self):
        for name in ("l2_cache.data.0.1", "l2_cache.data.3.12"):
            with self.subTest(name=name):
                match = get_file_name_pattern_match(name, *get_l2_cache_compiles())
                self.assertIsInstance(match, re.Match)

    def test_training_file_matched(self):
        name = "l2_cache.data.0.dev.profiler_default_tag.1.slice_1"
        match = get_file_name_pattern_match(name, *get_l2_cache_compiles())
        self.assertIsInstance(match, re.Match)

    def test_unrelated_file_not_matched(self):
        match = get_file_name_pattern_match("llc.data.0.1", *get_l2_cache_compiles())
        self.assertNotIsInstance(match, re.Match)
