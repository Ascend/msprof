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
from unittest import mock

from msmodel.dpu.dpu_task_model import DPUTaskViewModel


NAMESPACE = "msmodel.dpu.dpu_task_model"


class TestDPUTaskViewModel(unittest.TestCase):
    def test_get_dpu_hccl_task_data_should_filter_warmup_in_sql(self):
        model = DPUTaskViewModel.__new__(DPUTaskViewModel)
        model.cur = mock.Mock()
        with mock.patch(NAMESPACE + ".DBManager.judge_table_exist", return_value=True), \
                mock.patch(NAMESPACE + ".DBManager.fetch_all_data", return_value=[]) as fetch, \
                mock.patch(NAMESPACE + ".InfoConfReader") as reader:
            reader.return_value.trans_from_start_info_raw_time_into_host_cnt.return_value = 12345
            result = model.get_dpu_hccl_task_data(3)

        self.assertEqual([], result)
        sql = fetch.call_args[0][1]
        params = fetch.call_args[0][2]
        self.assertIn("npu_device_id = ?", sql)
        self.assertIn("end_time > ?", sql)
        self.assertIn("order by start_time", sql)
        self.assertEqual((3, 12345), params)

    def test_get_dpu_hccl_task_data_without_device_should_still_filter_warmup(self):
        model = DPUTaskViewModel.__new__(DPUTaskViewModel)
        model.cur = mock.Mock()
        with mock.patch(NAMESPACE + ".DBManager.judge_table_exist", return_value=True), \
                mock.patch(NAMESPACE + ".DBManager.fetch_all_data", return_value=[]) as fetch, \
                mock.patch(NAMESPACE + ".InfoConfReader") as reader:
            reader.return_value.trans_from_start_info_raw_time_into_host_cnt.return_value = 12345
            model.get_dpu_hccl_task_data()

        sql = fetch.call_args[0][1]
        params = fetch.call_args[0][2]
        self.assertNotIn("npu_device_id = ?", sql)
        self.assertIn("end_time > ?", sql)
        self.assertEqual((12345,), params)


if __name__ == "__main__":
    unittest.main()
