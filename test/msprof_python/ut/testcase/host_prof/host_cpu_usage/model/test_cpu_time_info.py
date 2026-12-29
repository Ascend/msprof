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

from host_prof.host_cpu_usage.model.cpu_time_info import CpuTimeInfo


class TestCpuTimeInfo(unittest.TestCase):

    @staticmethod
    def _stat_line(comm="a b"):
        fields = " ".join(str(i) for i in range(3, 40))
        return f"0 ({comm}) S {fields}"

    def test_comm_with_spaces_keeps_stat_fields_aligned(self):
        for comm in ("(worker pool)", "(worker) pool)", "foo)bar"):
            with self.subTest(comm=comm):
                info = CpuTimeInfo(self._stat_line(comm))
                self.assertEqual((info.pid, info.tid, info.utime, info.stime, info.cpu_no), (0, 3, 13, 14, 38))

    def test_pid(self):
        check = CpuTimeInfo(self._stat_line())
        result_pid = check.pid
        result_tid = check.tid
        result_utime = check.utime
        result_stime = check.stime
        result_cpu_no = check.cpu_no
        self.assertEqual(result_pid, 0)
        self.assertEqual(result_tid, 3)
        self.assertEqual(result_utime, 13)
        self.assertEqual(result_stime, 14)
        self.assertEqual(result_cpu_no, 38)

    def test_missing_closing_parenthesis_raises_value_error(self):
        for line in (
            "0 worker pool S 3 4 5",
            "0 a b " + " ".join(str(i) for i in range(3, 40)),
            self._stat_line().replace(")", ""),
        ):
            with self.subTest(line=line):
                with self.assertRaises(ValueError):
                    CpuTimeInfo(line)


if __name__ == '__main__':
    unittest.main()
