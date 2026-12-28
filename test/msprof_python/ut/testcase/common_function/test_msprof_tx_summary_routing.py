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

"""Verify TX delivery at the Host/Device CSV merge boundary."""

import csv
import unittest
from contextlib import ExitStack
from multiprocessing.pool import ThreadPool
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest import mock

from common_func.msprof_common import MsProfCommonConstant
from common_func.path_manager import PathManager
from common_func.platform.chip_manager import ChipManager
from common_func.profiling_scene import ExportMode, ProfilingScene
from msinterface.msprof_output_summary import MsprofOutputSummary
from profiling_bean.prof_enum.chip_model import ChipModel


class TestMsprofTxSummaryRouting(unittest.TestCase):
    def setUp(self):
        self.addCleanup(ProfilingScene().set_mode, ProfilingScene().get_mode())
        work = TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.prof = Path(work.name)
        self.output = self.prof / PathManager.MINDSTUDIO_PROFILER_OUTPUT
        self.output.mkdir()
        for side, content in (
            ('host', 'Message,MarkId\ntrain,17\n'),
            ('device_0', 'Index,Start,End\n17,100,120\n'),
        ):
            folder = self.prof / side / 'summary'
            folder.mkdir(parents=True)
            (folder.parent / 'info.json').write_text('{}', encoding='utf-8')
            (folder / 'msprof_tx_1.csv').write_text(content, encoding='utf-8')

    def _export(self, mode, native=True, chip=ChipModel.CHIP_V4_1_0):
        ProfilingScene().set_mode(mode)
        with ExitStack() as stack:
            stack.enter_context(mock.patch('common_func.cpp_enable_scene.check_so_valid', return_value=native))
            stack.enter_context(mock.patch.object(ChipManager(), 'chip_id', chip))
            stack.enter_context(mock.patch('msinterface.msprof_output_summary.multiprocessing.Pool', ThreadPool))
            MsprofOutputSummary(str(self.prof)).export(MsProfCommonConstant.SUMMARY)

    def test_full_summary_preserves_only_the_native_tx_csv_and_merges_other_reports(self):
        native_tx = self.output / 'msprof_tx_2.csv'
        native_tx.write_text('native\n', encoding='utf-8')
        (self.prof / 'host/summary/other_1.csv').write_text('Count\n3\n', encoding='utf-8')
        self._export(ExportMode.ALL_EXPORT)
        self.assertEqual([native_tx], list(self.output.glob('msprof_tx*.csv')))
        self.assertEqual('native\n', native_tx.read_text(encoding='utf-8'))
        others = list(self.output.glob('other*.csv'))
        self.assertEqual(1, len(others))
        with others[0].open(encoding='utf-8-sig', newline='') as report:
            self.assertEqual([['host', '3']], list(csv.reader(report))[1:])

    def test_native_reports_excluding_tx_do_not_get_a_python_tx_csv(self):
        for chip in (ChipModel.CHIP_V4_1_0, ChipModel.CHIP_V6_1_1):
            with self.subTest(chip=chip):
                self._export(ExportMode.ALL_EXPORT, chip=chip)
                self.assertEqual([], list(self.output.glob('msprof_tx*.csv')))

    def test_partial_or_python_summary_matches_host_and_device_by_mark_id(self):
        cases = (
            (ExportMode.STEP_EXPORT, True, ChipModel.CHIP_V4_1_0),
            (ExportMode.GRAPH_EXPORT, True, ChipModel.CHIP_V4_1_0),
            (ExportMode.ALL_EXPORT, False, ChipModel.CHIP_V4_1_0),
            (ExportMode.ALL_EXPORT, True, ChipModel.CHIP_V3_1_0),
        )
        for mode, native, chip in cases:
            with self.subTest(mode=mode, native=native, chip=chip):
                self._export(mode, native, chip=chip)
                reports = list(self.output.glob('msprof_tx*.csv'))
                self.assertEqual(1, len(reports))
                with reports[0].open(encoding='utf-8-sig', newline='') as report:
                    self.assertEqual([['0', 'train', '100', '120']], list(csv.reader(report))[1:])
                reports[0].unlink()
