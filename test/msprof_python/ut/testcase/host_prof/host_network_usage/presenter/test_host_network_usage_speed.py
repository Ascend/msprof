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

from host_prof.host_network_usage.presenter.host_network_usage_presenter import (
    HostNetworkUsagePresenter,
    parse_net_stats,
)


class _FakeNetworkUsageModel:
    def __init__(self):
        self.rows = []

    def insert_single_data(self, row):
        self.rows.append(row)


def _run_network_usage(speeds, order):
    presenter = object.__new__(HostNetworkUsagePresenter)
    presenter.speeds = speeds
    presenter.cur_model = _FakeNetworkUsageModel()

    def net_line(intf, value):
        return " ".join([intf + ":", str(value), "0", "0", "0", "0", "0", "0", "0", str(value), "0", "0"])

    curr_data = {intf: parse_net_stats(net_line(intf, 1000)) for intf in order}
    last_data = {intf: parse_net_stats(net_line(intf, 0)) for intf in order}
    presenter.write_per_usage(2.0, curr_data, 1.0, last_data)
    return presenter.cur_model.rows


class TestNetworkUsageSpeed(unittest.TestCase):
    def test_write_per_usage_uses_total_interface_speed(self):
        expected = "36.363636"
        for order in (["eth0", "eth1"], ["eth1", "eth0"]):
            rows = _run_network_usage({"eth0": 10000, "eth1": 1000}, order)
            self.assertEqual(len(rows), 1)
            self.assertEqual(str(rows[0][2]), expected)

    def test_write_per_usage_accepts_float_interface_speed(self):
        rows = _run_network_usage({"eth0": 10000.0, "eth1": 1000.0}, ["eth0", "eth1"])
        self.assertEqual(len(rows), 1)
        self.assertEqual(str(rows[0][2]), "36.363636")

    def test_write_per_usage_skips_zero_total_speed(self):
        rows = _run_network_usage({"eth0": 0, "eth1": 0}, ["eth0", "eth1"])
        self.assertEqual(rows, [])


if __name__ == '__main__':
    unittest.main()
