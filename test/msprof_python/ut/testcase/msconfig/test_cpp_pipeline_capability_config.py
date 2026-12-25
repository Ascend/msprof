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

import unittest

from msconfig.cpp_pipeline_capability_config import DEFAULT_CAPABILITY_REGISTRY
from msconfig.cpp_pipeline_capability_config import HOST_NETWORK_USAGE_TAG
from msconfig.cpp_pipeline_capability_config import HOST_PTHREAD_TAG
from msconfig.cpp_pipeline_capability_config import HOST_SYSCALL_TAG
from msconfig.cpp_pipeline_capability_config import V6_DEVICE_TAGS
from msconfig.cpp_pipeline_capability_config import V6_HOST_TAGS
from msconfig.cpp_pipeline_capability_config import DataPosition
from profiling_bean.prof_enum.chip_model import ChipModel


class TestHostSystemTags(unittest.TestCase):
    def test_v61_chip_uses_registered_v6_capabilities(self):
        chip_tags = DEFAULT_CAPABILITY_REGISTRY.supported_tags_by_chip[ChipModel.CHIP_V6_1_1]
        self.assertEqual(V6_HOST_TAGS, chip_tags[DataPosition.HOST])
        self.assertEqual(V6_DEVICE_TAGS, chip_tags[DataPosition.DEVICE])

    def test_host_system_tags_registered_for_full_c_chips(self):
        """
        host 网络与 OS Runtime 数据已由 C++ parser 解析，准入名单需要包含对应标签，
        否则带这些数据集的采集会被判定为 DATA_TAG_UNSUPPORTED 而回退混合流程。
        """
        for chip in (ChipModel.CHIP_V4_1_0, ChipModel.CHIP_V6_1_0, ChipModel.CHIP_V6_1_1):
            host_tags = DEFAULT_CAPABILITY_REGISTRY.supported_tags_by_chip[chip][DataPosition.HOST]
            for tag in (HOST_NETWORK_USAGE_TAG, HOST_SYSCALL_TAG, HOST_PTHREAD_TAG):
                self.assertIn(tag, host_tags, "%s 缺少 host 标签 %s" % (chip.name, tag))

    def test_host_system_tags_absent_from_device_tags(self):
        """
        host 采样数据只出现在 host 目录，device 位置不应声明这些标签。
        """
        for chip in (ChipModel.CHIP_V4_1_0, ChipModel.CHIP_V6_1_0, ChipModel.CHIP_V6_1_1):
            device_tags = DEFAULT_CAPABILITY_REGISTRY.supported_tags_by_chip[chip][DataPosition.DEVICE]
            for tag in (HOST_NETWORK_USAGE_TAG, HOST_SYSCALL_TAG, HOST_PTHREAD_TAG):
                self.assertNotIn(tag, device_tags)


if __name__ == '__main__':
    unittest.main()
