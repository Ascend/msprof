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

import unittest

from common_func.connection_id_pool import ConnectionCategory
from common_func.connection_id_pool import ConnectionIdPool


class TestConnectionIdPool(unittest.TestCase):
    def test_get_connection_id_for_general_should_shift_conn_id(self):
        self.assertEqual(str(5 << 32), ConnectionIdPool.get_connection_id(ConnectionCategory.GENERAL, 5))

    def test_get_connection_id_for_msproftx_should_keep_conn_id(self):
        self.assertEqual("123", ConnectionIdPool.get_connection_id(ConnectionCategory.MSPROF_TX, 123))

    def test_get_connection_id_for_dpu_should_join_op_iter_and_notify_id(self):
        self.assertEqual(
            "5000-2-70000",
            ConnectionIdPool.get_connection_id(ConnectionCategory.DPU_HCCL, 5000, 2, 70000),
        )
        self.assertEqual(
            "5000-2-70000",
            ConnectionIdPool.get_connection_id(ConnectionCategory.DPU_HCCL, 5000, 2, "70000"),
        )

    def test_parse_dpu_notify_id_should_accept_only_range_inner_values(self):
        self.assertEqual(0x10000, ConnectionIdPool.parse_dpu_notify_id(0x10000))
        self.assertEqual(0xFFFFFFFF, ConnectionIdPool.parse_dpu_notify_id("4294967295"))
        self.assertEqual(70000, ConnectionIdPool.parse_dpu_notify_id(" 70000 "))
        for notify_id in (0, 200, 65535, 4294967296, -1):
            self.assertIsNone(ConnectionIdPool.parse_dpu_notify_id(notify_id))

    def test_parse_dpu_notify_id_should_reject_non_numeric_values(self):
        for notify_id in (None, True, "", "N/A", "70000abc"):
            self.assertIsNone(ConnectionIdPool.parse_dpu_notify_id(notify_id))


if __name__ == "__main__":
    unittest.main()
