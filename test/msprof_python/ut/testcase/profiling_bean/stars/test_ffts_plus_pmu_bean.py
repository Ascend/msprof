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

from msparser.v5.v5_stars_bean import V5StarsBean
from profiling_bean.stars.ffts_block_pmu import FftsBlockPmuBean
from profiling_bean.stars.ffts_pmu import FftsPmuBean


class TestFftsPlusPmuBean(unittest.TestCase):
    def test_instance_of_ffts_plus_pmu_bean(self):
        args = (
            617, 27603, 3, 2, 0, 6, 0, 55, 128, 0, 0, 1, 1, 642379,
            0, 28, 0, 28384, 0, 920, 209, 2584, 121, 2201803260082, 2201803277549
        )
        ffts_plus_pmu_bean = FftsBlockPmuBean(args)
        self.assertEqual([3, 2, 6, 0, 1, 27, 4, 1, 1, 642379,
                          (28, 0, 28384, 0, 920, 209, 2584, 121), (2201803260082, 2201803277549)],
                         [ffts_plus_pmu_bean.stream_id,
                          ffts_plus_pmu_bean.task_id,
                          ffts_plus_pmu_bean.subtask_type,
                          ffts_plus_pmu_bean.subtask_id,
                          ffts_plus_pmu_bean.core_type,
                          ffts_plus_pmu_bean.core_id,
                          ffts_plus_pmu_bean.ffts_type,
                          ffts_plus_pmu_bean.sub_block_id,
                          ffts_plus_pmu_bean.block_id,
                          ffts_plus_pmu_bean.total_cycle,
                          ffts_plus_pmu_bean.pmu_list,
                          ffts_plus_pmu_bean.time_list])
        self.assertTrue(ffts_plus_pmu_bean.is_aic_data())

    def test_instance_of_ffts_plus_pmu_bean_is_no_aic_data_should_return_false(self):
        args = (
            617, 27603, 3, 4, 0, 6, 0, 54, 81, 0, 0, 1, 1, 642379,
            0, 28, 0, 28384, 0, 920, 209, 2584, 121, 2201803260083, 2201803277550
        )
        ffts_plus_pmu_bean = FftsBlockPmuBean(args)
        self.assertEqual([3, 4, 6, 0, 0, 27, 2, 1, 1, 642379,
                          (28, 0, 28384, 0, 920, 209, 2584, 121), (2201803260083, 2201803277550)],
                         [ffts_plus_pmu_bean.stream_id,
                          ffts_plus_pmu_bean.task_id,
                          ffts_plus_pmu_bean.subtask_type,
                          ffts_plus_pmu_bean.subtask_id,
                          ffts_plus_pmu_bean.core_type,
                          ffts_plus_pmu_bean.core_id,
                          ffts_plus_pmu_bean.ffts_type,
                          ffts_plus_pmu_bean.sub_block_id,
                          ffts_plus_pmu_bean.block_id,
                          ffts_plus_pmu_bean.total_cycle,
                          ffts_plus_pmu_bean.pmu_list,
                          ffts_plus_pmu_bean.time_list])
        self.assertFalse(ffts_plus_pmu_bean.is_aic_data())

    def test_instance_of_ffts_plus_pmu_bean_is_ffts_mix_aic_data_should_return_true(self):
        args = (
            617, 27603, 3, 4, 0, 6, 0, 54, 128, 0, 0, 1, 1, 642379,
            0, 28, 0, 28384, 0, 920, 209, 2584, 121, 2201803260084, 2201803277551
        )
        ffts_plus_pmu_bean = FftsBlockPmuBean(args)
        self.assertEqual([3, 4, 6, 0, 0, 27, 4, 1, 1, 642379,
                          (28, 0, 28384, 0, 920, 209, 2584, 121), (2201803260084, 2201803277551)],
                         [ffts_plus_pmu_bean.stream_id,
                          ffts_plus_pmu_bean.task_id,
                          ffts_plus_pmu_bean.subtask_type,
                          ffts_plus_pmu_bean.subtask_id,
                          ffts_plus_pmu_bean.core_type,
                          ffts_plus_pmu_bean.core_id,
                          ffts_plus_pmu_bean.ffts_type,
                          ffts_plus_pmu_bean.sub_block_id,
                          ffts_plus_pmu_bean.block_id,
                          ffts_plus_pmu_bean.total_cycle,
                          ffts_plus_pmu_bean.pmu_list,
                          ffts_plus_pmu_bean.time_list])
        self.assertTrue(ffts_plus_pmu_bean.is_ffts_mix_aic_data())

    def test_subtask_type_masks_low_8_bits_for_ffts_and_block_pmu_beans(self):
        for raw_field, expected in [(0, 0), (6, 6), (8, 8), (14, 14), ((1 << 9) | 6, 6), (0xFFFF, 255)]:
            fields = [0] * 22
            fields[5] = raw_field
            fields[7] = 4 << 13
            bean = FftsPmuBean(fields)
            self.assertEqual(bean.subtask_type, expected)

            blk_fields = [0] * 25
            blk_fields[5] = raw_field
            blk_fields[8] = 4 << 5
            blk_bean = FftsBlockPmuBean(blk_fields)
            self.assertEqual(blk_bean.subtask_type, expected)

        fields = [0] * 22
        fields[5] = 8
        fields[7] = 4 << 13
        self.assertFalse(FftsPmuBean(fields).is_ffts_aic())

    def test_v5_stars_bean_task_type_masks_low_4_bits(self):
        for raw_field, expected in [
            (0, "AI_CORE"),
            (1, "AI_CPU"),
            (5, "MIX_AIV"),
            (9, "HCCL"),
            (11, "INVALID"),
            (0xF0 | 9, "HCCL"),
        ]:
            fields = [0] * 21
            fields[0] = raw_field
            self.assertEqual(V5StarsBean(fields).task_type, expected)
