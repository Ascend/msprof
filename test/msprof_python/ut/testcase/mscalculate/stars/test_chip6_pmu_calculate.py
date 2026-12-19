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

# coding=utf-8
"""
function:
Copyright Huawei Technologies Co., Ltd. 2025-2025. All rights reserved.
"""
import struct
import unittest
from unittest import TestCase
from unittest import mock

from common_func.constant import Constant
from common_func.info_conf_reader import InfoConfReader
from common_func.msprof_exception import ProfException
from common_func.platform.chip_manager import ChipManager
from common_func.profiling_scene import ExportMode
from common_func.profiling_scene import ProfilingScene
from constant.constant import CONFIG
from mscalculate.stars.chip6_pmu_calculator import Chip6PmuCalculator
from mscalculate.stars.chip6_pmu_calculator import get_real_core_time_begin_for_early_start
from msparser.data_struct_size_constant import StructFmt
from profiling_bean.prof_enum.chip_model import ChipModel
from profiling_bean.prof_enum.data_tag import DataTag
from profiling_bean.stars.pmu_bean_v6 import PmuBeanV6

NAMESPACE = 'mscalculate.stars.chip6_pmu_calculator'


class TestChip6PmuCalculator(TestCase):
    file_list = {DataTag.FFTS_PMU: ['ffts_profile.data.0.slice_0']}

    def setUp(self):
        ProfilingScene().init('')
        ProfilingScene().set_mode(ExportMode.GRAPH_EXPORT)

    def tearDown(self):
        ProfilingScene().set_mode(ExportMode.ALL_EXPORT)

    def test_ms_run_should_be_success_when_mode_is_sample_based(self):
        with mock.patch("common_func.config_mgr.ConfigMgr.read_sample_config",
                        return_value={"ai_core_profiling_mode": "sample-based",
                                      "aiv_profiling_mode": "sample-based"}):
            check = Chip6PmuCalculator(self.file_list, CONFIG)
            check.ms_run()

    def test_ms_run_should_be_success_when_mode_is_task_based(self):
        with mock.patch("common_func.config_mgr.ConfigMgr.read_sample_config",
                        return_value={"ai_core_profiling_mode": "task-based", "aiv_profiling_mode": "task-based"}), \
                mock.patch(NAMESPACE + '.Chip6PmuCalculator.calculate'), \
                mock.patch(NAMESPACE + '.Chip6PmuCalculator.parse'), \
                mock.patch(NAMESPACE + '.Chip6PmuCalculator.init_params'), \
                mock.patch(NAMESPACE + '.Chip6PmuCalculator.save'):
            check = Chip6PmuCalculator(self.file_list, CONFIG)
            check.ms_run()

    def test_calculate_should_be_success_when_by_iter_no_table(self):
        with mock.patch("common_func.config_mgr.ConfigMgr.read_sample_config", return_value={}), \
                mock.patch(NAMESPACE + '.Utils.get_scene', return_value=Constant.STEP_INFO), \
                mock.patch("os.path.exists", return_value=True), \
                mock.patch("os.remove"), \
                mock.patch("msmodel.interface.base_model.BaseModel.init"), \
                mock.patch("msmodel.interface.base_model.BaseModel.finalize"), \
                mock.patch("msmodel.interface.base_model.BaseModel.create_table"), \
                mock.patch(NAMESPACE + '.HwtsIterModel.check_db', return_value=True), \
                mock.patch(NAMESPACE + '.HwtsIterModel.check_table', return_value=False):
            check = Chip6PmuCalculator(self.file_list, CONFIG)
            check.calculate()

    def test_calculate_by_iter_should_be_success_when_table_exist_and_save(self):
        with mock.patch("common_func.config_mgr.ConfigMgr.read_sample_config", return_value={}), \
                mock.patch(NAMESPACE + '.Utils.get_scene', return_value=Constant.STEP_INFO), \
                mock.patch("os.path.exists", return_value=True), \
                mock.patch("os.remove"), \
                mock.patch("msmodel.interface.base_model.BaseModel.init"), \
                mock.patch("msmodel.interface.base_model.BaseModel.finalize"), \
                mock.patch("msmodel.interface.base_model.BaseModel.create_table"), \
                mock.patch(NAMESPACE + '.HwtsIterModel.check_db', return_value=True), \
                mock.patch(NAMESPACE + '.HwtsIterModel.check_table', return_value=True), \
                mock.patch(NAMESPACE + '.HwtsIterModel.get_task_offset_and_sum', return_value=[0, 100]), \
                mock.patch(NAMESPACE + '.PathManager.get_data_file_path'), \
                mock.patch('os.path.getsize', return_value=1280), \
                mock.patch(NAMESPACE + '.FileCalculator.prepare_process',
                           return_value=b'\xe8\x01\xd3k\x0b\x00\x02\x00\x00\x00\x00\x00\x00\x00\x00\x00\x01\x00\x00'
                                        b'\x00\x00\x80\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x1ek1\x00\x00\x00\x00'
                                        b'\x00\xff\xff\xff\xff\xff\xff\xff\xff\x97+\x00\x00\x00\x00\x00\x00\x00\x00'
                                        b'\x00\x00\x00\x00\x00\x00\x16\x8a\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00'
                                        b'\x00\x00\x00\x00`\x00\x00\x00\x00\x00\x00\x00\x95Z.\x00\x00\x00\x00\x00'
                                        b'\x976\x00\x00\x00\x00\x00\x00\xb4\n\x00\x00\x00\x00\x00\x00\x05\x19+'
                                        b'\xafH\x03\x00\x00\xe9"+\xafH\x03\x00\x00'), \
                mock.patch(NAMESPACE + ".V6PmuModel.create_table"), \
                mock.patch(NAMESPACE + '.V6PmuModel.flush'):
            check = Chip6PmuCalculator(self.file_list, CONFIG)
            InfoConfReader()._info_json = {'DeviceInfo': [{'aic_frequency': 1500, 'hwts_frequency': 1000}],
                                           "devices": "0"}
            check._core_num_dict = {'aic': 30, 'aiv': 0}
            check._block_num = {'2-2': [22, 22]}
            check._freq = 1500
            check.parse()
            check.calculate()
            check.save()

    def test_save_should_be_success_when_is_mix_needed_is_true(self):
        ProfilingScene().set_mode(ExportMode.ALL_EXPORT)
        with mock.patch("common_func.config_mgr.ConfigMgr.read_sample_config", return_value={}), \
                mock.patch(NAMESPACE + '.Utils.get_scene', return_value=Constant.SINGLE_OP), \
                mock.patch("os.path.exists", return_value=True), \
                mock.patch("os.remove"), \
                mock.patch("msmodel.interface.base_model.BaseModel.init"), \
                mock.patch("msmodel.interface.base_model.BaseModel.finalize"), \
                mock.patch("msmodel.interface.base_model.BaseModel.create_table"), \
                mock.patch(NAMESPACE + '.HwtsIterModel.check_db', return_value=True), \
                mock.patch(NAMESPACE + '.HwtsIterModel.check_table', return_value=True), \
                mock.patch(NAMESPACE + '.HwtsIterModel.get_task_offset_and_sum', return_value=[0, 100]), \
                mock.patch(NAMESPACE + '.PathManager.get_data_file_path'), \
                mock.patch(NAMESPACE + ".FileOpen"), \
                mock.patch(NAMESPACE + ".FileOpen.file_reader.read"), \
                mock.patch('common_func.file_manager.check_path_valid'), \
                mock.patch('os.path.getsize', return_value=1280), \
                mock.patch('framework.offset_calculator.OffsetCalculator.pre_process',
                           return_value=b'\xe8\x01\xd3k\x0b\x00\x02\x00\x00\x00\x00\x00\x00\x00\x00\x00\x01\x00\x00'
                                        b'\x00\x00\x80\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x1ek1\x00\x00\x00\x00'
                                        b'\x00\xff\xff\xff\xff\xff\xff\xff\xff\x97+\x00\x00\x00\x00\x00\x00\x00\x00'
                                        b'\x00\x00\x00\x00\x00\x00\x16\x8a\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00'
                                        b'\x00\x00\x00\x00`\x00\x00\x00\x00\x00\x00\x00\x95Z.\x00\x00\x00\x00\x00'
                                        b'\x976\x00\x00\x00\x00\x00\x00\xb4\n\x00\x00\x00\x00\x00\x00\x05\x19+'
                                        b'\xafH\x03\x00\x00\xe9"+\xafH\x03\x00\x00'), \
                mock.patch(NAMESPACE + ".V6PmuModel.create_table"), \
                mock.patch(NAMESPACE + '.V6PmuModel.flush'):
            InfoConfReader()._info_json = {
                "drvVersion": InfoConfReader().ALL_EXPORT_VERSION,
                "devices": "0",
                "DeviceInfo": [{'aic_frequency': 1500, 'hwts_frequency': 1000}],
            }
            mixCalcute = Chip6PmuCalculator(self.file_list, CONFIG)
            mixCalcute._core_num_dict = {'aic': 30, 'aiv': 0}
            mixCalcute._block_num = {'2-2': [22, 22]}
            mixCalcute._freq = 1500
            mixCalcute.parse()
            mixCalcute.calculate()
            mixCalcute._is_mix_needed = True
            mixCalcute.save()
            InfoConfReader()._info_json = {}

    def test_get_pmu_decode_data_when_pmu_ov_is_1_then_return_empty(self):
        data_byte = b'\xa8\x03\xd3k\x03\x00 \x04\x00\x00\x00\x00\x00\x00\x00\x00\x00\x04\x00\x00' \
                    b'\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00g%\x03:\x01\x00\x00\x00' \
                    b'\x10L\\\x00\x01\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\xf8G\x00' \
                    b'\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x006b\xdc\x13\x00\x00\x00\x00' \
                    b'\x0b\xf6:\x00\x00\x00\x00\x00A\xdc\x919\x00\x00\x00\x00\x02\x00\x00\x00\x00' \
                    b'\x00\x00\x00\xa9\xa5\x07\x00\x00\x00\x00\x00:\x04\xd1\xc2\x0b\x00\x00\x007' \
                    b'\xf8!\xcf\x0b\x00\x00\x00'
        with mock.patch("common_func.config_mgr.ConfigMgr.read_sample_config", return_value={}), \
                mock.patch("os.path.exists", return_value=True):
            check = Chip6PmuCalculator(self.file_list, CONFIG)
            check._get_pmu_decode_data(data_byte)
            self.assertEqual(check._data_list_dict, {})

    def test_calculate_should_be_success_when_all_file(self):
        with mock.patch("common_func.config_mgr.ConfigMgr.read_sample_config", return_value={}), \
                mock.patch(NAMESPACE + '.Utils.get_scene', return_value=Constant.SINGLE_OP), \
                mock.patch(NAMESPACE + '.PathManager.get_data_file_path'), \
                mock.patch(NAMESPACE + '.FileOpen'), \
                mock.patch('os.path.getsize', return_value=128), \
                mock.patch(NAMESPACE + '.OffsetCalculator.pre_process',
                           return_value=b'\xe8\x01\xd3k\x0b\x00\x02\x00\x00\x00\x00\x00\x00\x00\x00\x00\x01\x00\x00'
                                        b'\x00\x00\x80\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x1ek1\x00\x00\x00\x00'
                                        b'\x00\xff\xff\xff\xff\xff\xff\xff\xff\x97+\x00\x00\x00\x00\x00\x00\x00\x00'
                                        b'\x00\x00\x00\x00\x00\x00\x16\x8a\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00'
                                        b'\x00\x00\x00\x00`\x00\x00\x00\x00\x00\x00\x00\x95Z.\x00\x00\x00\x00\x00'
                                        b'\x976\x00\x00\x00\x00\x00\x00\xb4\n\x00\x00\x00\x00\x00\x00\x05\x19+\xafH'
                                        b'\x03\x00\x00\xe9"+\xafH\x03\x00\x00'):
            check = Chip6PmuCalculator(self.file_list, CONFIG)
            check.calculate()

    def test_calculate_when_table_exist_then_do_not_execute(self):
        with mock.patch("common_func.config_mgr.ConfigMgr.read_sample_config", return_value={}), \
                mock.patch(NAMESPACE + '.Utils.get_scene', return_value=Constant.SINGLE_OP), \
                mock.patch('common_func.db_manager.DBManager.check_tables_in_db', return_value=True), \
                mock.patch('logging.info'):
            check = Chip6PmuCalculator(self.file_list, CONFIG)
            check._parse_all_file = mock.Mock()
            check.calculate()
            check._parse_all_file.assert_not_called()

    def test_save_do_not_execute_when_no_data(self):
        with mock.patch("common_func.config_mgr.ConfigMgr.read_sample_config", return_value={}), \
                mock.patch(NAMESPACE + '.logging.error'):
            check = Chip6PmuCalculator(self.file_list, CONFIG)
            check.save()

    def test_calculate_should_get_four_block_and_one_context_when_is_blocked(self):
        context_task = [
            PmuBeanV6([
                41, 27603, 3, 0, 0, 6, 1, 37, 128, 0, 0, 0, 21, 324486, 0, 28, 0, 21339, 0, 817, 129, 2684, 118, 0,
                2201803181719, 2201803202168]),
        ]
        block_task = [
            PmuBeanV6([
                41, 27603, 3, 0, 0, 6, 1, 37, 128, 0, 0, 0, 21, 324486, 0, 28, 0, 21339, 0, 817, 129, 2684, 118, 0,
                2201803181719, 2201803202168]),
            PmuBeanV6([
                105, 27603, 3, 0, 0, 6, 1, 43, 128, 0, 0, 1, 22, 324504, 0, 28, 0, 21265, 0, 741, 126, 2679, 124, 0,
                2201803181719, 2201803202175]),
            PmuBeanV6([
                169, 27603, 3, 0, 0, 6, 1, 45, 1, 0, 0, 0, 23, 324872, 0, 28, 0, 22183, 0, 866, 139, 2672, 117, 0,
                2201803181719, 2201803202197]),
            PmuBeanV6([
                233, 27603, 3, 0, 0, 6, 1, 47, 1, 0, 0, 1, 23, 324850, 0, 28, 0, 21295, 0, 968, 150, 2668, 117, 0,
                2201803181719, 2201803202198]),
        ]
        InfoConfReader()._info_json = {"DeviceInfo": [{'aic_frequency': 1500, 'hwts_frequency': 1000}]}
        with mock.patch("common_func.config_mgr.ConfigMgr.read_sample_config", return_value={}), \
                mock.patch(NAMESPACE + '.Chip6PmuCalculator.get_config_params', return_value=None), \
                mock.patch('profiling_bean.stars.pmu_bean_v6.PmuBeanV6.is_mix_data', return_value=True):
            check = Chip6PmuCalculator(self.file_list, CONFIG)
            check.init_params()
            check._data_list_dict['block_task'] = block_task
            check._data_list_dict['context_task'] = context_task
            check._freq = 1000
            check.get_block_pmu_data()
            pmu_data_list = check.calculate_mix_pmu_list()
            check.save()
            self.assertEqual(1, len(pmu_data_list))
            self.assertEqual(4, len(check.block_pmu_data))

    def test_calculate_should_get_four_block_and_one_context_when_is_not_block(self):
        context_task = [
            PmuBeanV6([
                41, 27603, 3, 0, 0, 6, 1, 37, 128, 0, 0, 0, 21, 324486, 0, 28, 0, 21339, 0, 817, 129, 2684, 118, 0,
                2201803181719, 2201803202168]),
        ]
        block_task = []
        InfoConfReader()._info_json = {"DeviceInfo": [{'aic_frequency': 1500, 'hwts_frequency': 1000}]}
        with mock.patch("common_func.config_mgr.ConfigMgr.read_sample_config", return_value={}), \
                mock.patch(NAMESPACE + '.Chip6PmuCalculator.get_config_params', return_value=None), \
                mock.patch('profiling_bean.stars.pmu_bean_v6.PmuBeanV6.is_mix_data', return_value=True):
            check = Chip6PmuCalculator(self.file_list, CONFIG)
            check.init_params()
            check._data_list_dict['block_task'] = block_task
            check._data_list_dict['context_task'] = context_task
            check._freq = 1000
            check.get_block_pmu_data()
            pmu_data_list = check.calculate_mix_pmu_list()
            self.assertEqual(1, len(pmu_data_list))
            self.assertEqual(0, len(check.block_pmu_data))

    def test_calculate_v6_aicore_time_when_is_not_block_and_is_mix(self):
        context_task = [
            PmuBeanV6([
                41, 27603, 3, 0, 1111, 6, 15, 37, 128, 0, 0, 0, 21, 324486, 0, 28, 0, 21339, 0, 817, 129, 2684, 118, 0,
                2201803181719, 2201803202168]),
            PmuBeanV6([
                41, 27603, 3, 0, 1111, 6, 14, 37, 128, 0, 0, 0, 21, 324486, 0, 28, 0, 21339, 0, 817, 129, 2684, 118, 0,
                2201803181719, 2201803202168]),
        ]
        InfoConfReader()._info_json = {"DeviceInfo": [{'aic_frequency': 1500, 'hwts_frequency': 1000}]}
        with mock.patch("common_func.config_mgr.ConfigMgr.read_sample_config", return_value={}), \
                mock.patch(NAMESPACE + '.Chip6PmuCalculator.get_config_params', return_value=None):
            check = Chip6PmuCalculator(self.file_list, CONFIG)
            check.init_params()
            check._data_list_dict['context_task'] = context_task
            check._freq = 1000
            pmu_data_list = check.calculate_mix_pmu_list()
            self.assertEqual(1, len(pmu_data_list))
            self.assertAlmostEqual(20.45, pmu_data_list[0].aic_total_time)
            self.assertEqual(1111, pmu_data_list[0].aic_total_cycle)

    def test_calculate_v6_aicore_time_when_is_block_and_is_mix(self):
        context_task = [
            PmuBeanV6([
                41, 27603, 3, 0, 1111, 6, 15, 37, 128, 0, 0, 0, 21, 324486, 0, 28, 0, 21339, 0, 817, 129, 2684, 118, 0,
                2201803181719, 2201803202168]),
            PmuBeanV6([
                41, 27603, 3, 0, 1111, 6, 14, 37, 128, 0, 0, 0, 21, 324486, 0, 28, 0, 21339, 0, 817, 129, 2684, 118, 0,
                2201803181719, 2201803202168]),
        ]
        block_task = [
            PmuBeanV6([
                41, 27603, 3, 0, 0, 6, 1, 37, 128, 0, 0, 0, 21, 324486, 0, 28, 0, 21339, 0, 817, 129, 2684, 118, 0,
                2201803181719, 2201803202168]),
            PmuBeanV6([
                105, 27603, 3, 0, 0, 6, 1, 43, 128, 0, 0, 1, 22, 324504, 0, 28, 0, 21265, 0, 741, 126, 2679, 124, 0,
                2201803181719, 2201803202175]),
            PmuBeanV6([
                169, 27603, 3, 0, 0, 6, 1, 45, 1, 0, 0, 0, 23, 324872, 0, 28, 0, 22183, 0, 866, 139, 2672, 117, 0,
                2201803181719, 2201803202197]),
            PmuBeanV6([
                233, 27603, 3, 0, 0, 6, 1, 47, 1, 0, 0, 1, 23, 324850, 0, 28, 0, 21295, 0, 968, 150, 2668, 117, 0,
                2201803181719, 2201803202198]),
        ]
        InfoConfReader()._info_json = {"DeviceInfo": [{'aic_frequency': 1500, 'hwts_frequency': 1000}]}
        with mock.patch("common_func.config_mgr.ConfigMgr.read_sample_config", return_value={}), \
                mock.patch(NAMESPACE + '.Chip6PmuCalculator.get_config_params', return_value=None):
            check = Chip6PmuCalculator(self.file_list, CONFIG)
            check.init_params()
            check._data_list_dict['context_task'] = context_task
            check._data_list_dict['block_task'] = block_task
            check._freq = 1000
            pmu_data_list = check.calculate_mix_pmu_list()
            check.get_block_pmu_data()
            self.assertEqual(1, len(pmu_data_list))
            self.assertAlmostEqual(20.45, pmu_data_list[0].aic_total_time)
            self.assertEqual(1111, pmu_data_list[0].aic_total_cycle)
            self.assertEqual(4, len(check.block_pmu_data))

    def test_calculate_mix_aic_slave_use_total_cycle(self):
        """MIX_AIC: 主核AIC用start-end，从核AIV用total_cycle计算，且两者不一样"""
        context_task = [
            # main: AIC(core_type=0), mst=1, mix=1, total_cycle=1000
            PmuBeanV6([0, 0, 3, 0, 1000, 6, 3, 0, 128, 0, 0, 0, 0, 0,
                       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1000000, 1020000]),
            # slave: AIV(core_type=1), mst=0, mix=1, total_cycle=5000
            PmuBeanV6([0, 0, 3, 0, 5000, 6, 2, 0, 129, 0, 0, 0, 0, 0,
                       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1000000, 3000000]),
        ]
        with mock.patch("common_func.config_mgr.ConfigMgr.read_sample_config", return_value={}), \
                mock.patch(NAMESPACE + '.Chip6PmuCalculator.get_config_params', return_value=None), \
                mock.patch.object(InfoConfReader(), 'duration_from_syscnt', return_value=25.0) as mock_dur, \
                mock.patch(NAMESPACE + '.Utils.cal_total_time', return_value=99.99) as mock_cal:
            check = Chip6PmuCalculator(self.file_list, CONFIG)
            check.init_params()
            check._data_list_dict['context_task'] = context_task
            check._freq = 1000
            check._block_num = {'block_num': {}, 'mix_block_num': {'3-3': [4]}, 'block_num_group': {}}
            check._core_num_dict = {'aic': 30, 'aiv': 3}
            pmu_data_list = check.calculate_mix_pmu_list()

            self.assertEqual(1, len(pmu_data_list))
            # 主核AIC: 使用duration_from_syscnt → 25.0
            self.assertAlmostEqual(25.0, pmu_data_list[0].aic_total_time)
            self.assertEqual(1000, pmu_data_list[0].aic_total_cycle)
            # 从核AIV: 使用total_cycle计算 → mocked为99.99, 与duration_from_syscnt结果25.0不同
            self.assertAlmostEqual(99.99, pmu_data_list[0].aiv_total_time)
            self.assertEqual(5000, pmu_data_list[0].aiv_total_cycle)
            # 从核调用cal_total_time(cycle, freq, block_num, core_num)
            mock_cal.assert_called_once_with(5000, 1000, 4, 3)
            # 主核调用duration_from_syscnt(delta)
            mock_dur.assert_called_once_with(20000)

    def test_calculate_mix_aiv_slave_aic_zero(self):
        """MIX_AIV: 主核AIV用start-end，从核AIC数据归零"""
        context_task = [
            # main: AIV(core_type=1), mst=1, mix=1, total_cycle=1000
            PmuBeanV6([0, 0, 4, 0, 1000, 6, 3, 0, 129, 0, 0, 0, 0, 0,
                       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2000000, 2020000]),
            # slave: AIC(core_type=0), mst=0, mix=1, total_cycle=5000
            PmuBeanV6([0, 0, 4, 0, 5000, 6, 2, 0, 128, 0, 0, 0, 0, 0,
                       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2000000, 5000000]),
        ]
        with mock.patch("common_func.config_mgr.ConfigMgr.read_sample_config", return_value={}), \
                mock.patch(NAMESPACE + '.Chip6PmuCalculator.get_config_params', return_value=None), \
                mock.patch.object(InfoConfReader(), 'duration_from_syscnt', return_value=30.0) as mock_dur, \
                mock.patch(NAMESPACE + '.Utils.cal_total_time') as mock_cal:
            check = Chip6PmuCalculator(self.file_list, CONFIG)
            check.init_params()
            check._data_list_dict['context_task'] = context_task
            check._freq = 1000
            check._block_num = {'block_num': {}, 'mix_block_num': {'4-4': [4]}, 'block_num_group': {}}
            check._core_num_dict = {'aic': 30, 'aiv': 3}
            pmu_data_list = check.calculate_mix_pmu_list()

            self.assertEqual(1, len(pmu_data_list))
            # 主核AIV: 使用duration_from_syscnt → 30.0
            self.assertAlmostEqual(30.0, pmu_data_list[0].aiv_total_time)
            self.assertEqual(1000, pmu_data_list[0].aiv_total_cycle)
            # 从核AIC: AIV主核场景下归零
            self.assertEqual(0, pmu_data_list[0].aic_total_time)
            self.assertEqual(5000, pmu_data_list[0].aic_total_cycle)
            # 从核不走total_cycle计算
            mock_cal.assert_not_called()
            mock_dur.assert_called_once_with(20000)

    def test_calculate_no_mix_aic_only(self):
        """非mix: 仅AIC数据，total_time来自start-end，AIV归零"""
        context_task = [
            # AIC(core_type=0), mst=1, mix=0
            PmuBeanV6([0, 0, 5, 0, 800, 6, 1, 0, 128, 0, 0, 0, 0, 0,
                       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1000000, 1015000]),
        ]
        with mock.patch("common_func.config_mgr.ConfigMgr.read_sample_config", return_value={}), \
                mock.patch(NAMESPACE + '.Chip6PmuCalculator.get_config_params', return_value=None), \
                mock.patch.object(InfoConfReader(), 'duration_from_syscnt', return_value=15.0) as mock_dur:
            check = Chip6PmuCalculator(self.file_list, CONFIG)
            check.init_params()
            check._data_list_dict['context_task'] = context_task
            check._freq = 1000
            check._block_num = {'block_num': {'5-5': [1]}, 'mix_block_num': {}, 'block_num_group': {}}
            check._core_num_dict = {'aic': 30, 'aiv': 3}
            pmu_data_list = check.calculate_mix_pmu_list()

            self.assertEqual(1, len(pmu_data_list))
            # AIC: 使用duration_from_syscnt → 15.0
            self.assertAlmostEqual(15.0, pmu_data_list[0].aic_total_time)
            self.assertEqual(800, pmu_data_list[0].aic_total_cycle)
            # 非mix无AIV数据
            self.assertEqual(0, pmu_data_list[0].aiv_total_time)
            self.assertEqual(0, pmu_data_list[0].aiv_total_cycle)
            mock_dur.assert_called_once_with(15000)

    def test_calculate_no_mix_aiv_only(self):
        """非mix: 仅AIV数据，total_time来自start-end，AIC归零"""
        context_task = [
            # AIV(core_type=1), mst=1, mix=0
            PmuBeanV6([0, 0, 6, 0, 600, 6, 1, 0, 129, 0, 0, 0, 0, 0,
                       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2000000, 2030000]),
        ]
        with mock.patch("common_func.config_mgr.ConfigMgr.read_sample_config", return_value={}), \
                mock.patch(NAMESPACE + '.Chip6PmuCalculator.get_config_params', return_value=None), \
                mock.patch.object(InfoConfReader(), 'duration_from_syscnt', return_value=30.0) as mock_dur:
            check = Chip6PmuCalculator(self.file_list, CONFIG)
            check.init_params()
            check._data_list_dict['context_task'] = context_task
            check._freq = 1000
            check._block_num = {'block_num': {'6-6': [1]}, 'mix_block_num': {}, 'block_num_group': {}}
            check._core_num_dict = {'aic': 30, 'aiv': 3}
            pmu_data_list = check.calculate_mix_pmu_list()

            self.assertEqual(1, len(pmu_data_list))
            # AIV: 使用duration_from_syscnt → 30.0
            self.assertAlmostEqual(30.0, pmu_data_list[0].aiv_total_time)
            self.assertEqual(600, pmu_data_list[0].aiv_total_cycle)
            # 非mix无AIC数据
            self.assertEqual(0, pmu_data_list[0].aic_total_time)
            self.assertEqual(0, pmu_data_list[0].aic_total_cycle)
            mock_dur.assert_called_once_with(30000)
            self.assertEqual(600, pmu_data_list[0].aiv_total_cycle)

    def test_calculate_no_mix_should_correct_overlapping_tasks_only_on_chip_v6_2(self):
        """同一组提前调度记录，仅在 ChipV6_2 上扣除等待时间"""
        context_task = [
            # AIC, stream 5, task 1, [1000, 2000]
            PmuBeanV6([0, 0, 5, 1, 800, 6, 1, 0, 128, 0, 0, 0, 0, 0,
                       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1000000, 2000000]),
            # AIC, stream 5, task 2, [1500, 2500]，被上一个task提前调度，真实的执行开始时间为2000
            PmuBeanV6([0, 0, 5, 2, 800, 6, 1, 0, 128, 0, 0, 0, 0, 0,
                       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1500000, 2500000]),
        ]
        with mock.patch("common_func.config_mgr.ConfigMgr.read_sample_config", return_value={}), \
                mock.patch(NAMESPACE + '.Chip6PmuCalculator.get_config_params', return_value=None), \
                mock.patch(NAMESPACE + '.Chip6PmuCalculator._get_pmu_value', return_value={}), \
                mock.patch.object(InfoConfReader(), 'time_from_syscnt', side_effect=lambda x: x), \
                mock.patch.object(InfoConfReader(), 'duration_from_syscnt', side_effect=lambda x: x) as mock_dur:
            check = Chip6PmuCalculator(self.file_list, CONFIG)
            check._data_list_dict['context_task'] = context_task
            check._freq = 1000
            check._block_num = {'block_num': {}, 'mix_block_num': {}, 'block_num_group': {}}
            check._core_num_dict = {'aic': 30, 'aiv': 3}
            for chip, expected_duration in (
                (ChipModel.CHIP_V6_2_0, 500000),
                (ChipModel.CHIP_V6_1_0, 1000000),
                (ChipModel.CHIP_V6_1_1, 1000000),
            ):
                with self.subTest(chip=chip), mock.patch.object(ChipManager(), 'chip_id', chip):
                    mock_dur.reset_mock()
                    pmu_data_list = check.calculate_mix_pmu_list()
                    self.assertEqual([1000000, expected_duration], [row.aic_total_time for row in pmu_data_list])
                    self.assertEqual([mock.call(1000000), mock.call(expected_duration)], mock_dur.call_args_list)

    def test_calculate_no_mix_should_keep_time_when_tasks_not_overlapped(self):
        """非mix: 同一条流上两个task不重叠时，执行时间保持原值"""
        context_task = [
            # AIC, stream 6, task 1, [1000, 2000]
            PmuBeanV6([0, 0, 6, 1, 800, 6, 1, 0, 128, 0, 0, 0, 0, 0,
                       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1000000, 2000000]),
            # AIC, stream 6, task 2, [3000, 4000]，与上一个task不重叠
            PmuBeanV6([0, 0, 6, 2, 800, 6, 1, 0, 128, 0, 0, 0, 0, 0,
                       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3000000, 4000000]),
        ]
        with mock.patch.object(ChipManager(), 'chip_id', ChipModel.CHIP_V6_2_0), \
                mock.patch("common_func.config_mgr.ConfigMgr.read_sample_config", return_value={}), \
                mock.patch(NAMESPACE + '.Chip6PmuCalculator.get_config_params', return_value=None), \
                mock.patch(NAMESPACE + '.Chip6PmuCalculator._get_pmu_value', return_value={}), \
                mock.patch.object(InfoConfReader(), 'time_from_syscnt', side_effect=lambda x: x), \
                mock.patch.object(InfoConfReader(), 'duration_from_syscnt', side_effect=lambda x: x) as mock_dur:
            check = Chip6PmuCalculator(self.file_list, CONFIG)
            check._data_list_dict['context_task'] = context_task
            check._freq = 1000
            check._block_num = {'block_num': {}, 'mix_block_num': {}, 'block_num_group': {}}
            check._core_num_dict = {'aic': 30, 'aiv': 3}
            pmu_data_list = check.calculate_mix_pmu_list()

            self.assertEqual(2, len(pmu_data_list))
            self.assertAlmostEqual(1000000, pmu_data_list[0].aic_total_time)
            self.assertAlmostEqual(1000000, pmu_data_list[1].aic_total_time)
            self.assertEqual([mock.call(1000000), mock.call(1000000)], mock_dur.call_args_list)

    def _make_context_records(self, windows, main_core=0, overflow_indices=()):
        """Decode 100 MHz context PMUs. A missing slave end denotes a non-MIX task."""
        def context(uid, start, end, flag, core):
            if len(packets) in overflow_indices:
                flag |= 4
            packets.append(struct.pack('=' + StructFmt.PMU_BLOCK_V6_2_0_FMT, 42, 0, uid & 0xffff, uid >> 16,
                                       4000, 6, flag, 0, core, 0, 0, 0, *([0] * 10), start * 100, end * 100))

        packets = []
        for uid, start, end, slave_end in windows:
            context(uid, start, end, 3 if slave_end is not None else 1, main_core)
            if slave_end is not None:
                context(uid, start + 1, slave_end, 2, 1 - main_core)
        with mock.patch.object(ChipManager(), 'chip_id', ChipModel.CHIP_V6_2_0), \
                mock.patch("common_func.config_mgr.ConfigMgr.read_sample_config", return_value={}):
            check = Chip6PmuCalculator(self.file_list, CONFIG)
            for packet in packets:
                check._get_pmu_decode_data(packet)
        self.assertEqual(len(overflow_indices), check._overflow_count)
        records = check._data_list_dict.get('context_task', [])
        for record in records:
            record.stream_id = 7
        return records

    def _calculate_context_records(self, records, chip=ChipModel.CHIP_V6_2_0, block_nums=(4,)):
        with mock.patch.object(ChipManager(), 'chip_id', chip), \
                mock.patch("common_func.config_mgr.ConfigMgr.read_sample_config", return_value={}), \
                mock.patch.object(Chip6PmuCalculator, '_get_pmu_value', return_value={}), \
                mock.patch.object(InfoConfReader(), 'time_from_syscnt', side_effect=float), \
                mock.patch.object(InfoConfReader(), 'get_freq', return_value=100000000):
            check = Chip6PmuCalculator(self.file_list, CONFIG)
            check._data_list_dict['context_task'] = records
            check._freq = 1000000000
            check._block_num = {'mix_block_num': {'65537-7': list(block_nums), '65538-7': [4]}}
            check._core_num_dict = {'aic': 24, 'aiv': 48}
            return check.calculate_mix_pmu_list()

    def test_serial_mix_executions_should_use_only_their_own_slave(self):
        windows = [
            (65537, 10, 20, 20), (65538, 30, 40, 40), (65537, 50, 60, 60), (65538, 70, 80, 80),
        ]
        for main_core, aic_time, aiv_time in ((0, 10, 1), (1, 0, 10)):
            with self.subTest(main_core=main_core):
                rows = self._calculate_context_records(self._make_context_records(windows, main_core))
                self.assertEqual([aic_time] * 4, [row.aic_total_time for row in rows])
                self.assertEqual([aiv_time] * 4, [row.aiv_total_time for row in rows])
                self.assertEqual([1000, 3000, 5000, 7000], [row.start_time for row in rows])
                self.assertEqual([2000, 4000, 6000, 8000], [row.timestamp for row in rows])

    def test_only_second_execution_should_be_corrected_for_repeated_uid(self):
        windows = [
            (65537, 10, 20, None), (65538, 30, 40, None), (65537, 50, 60, None), (65538, 55, 80, None),
        ]
        for main_core, field in enumerate(('aic_total_time', 'aiv_total_time')):
            with self.subTest(main_core=main_core):
                rows = self._calculate_context_records(self._make_context_records(windows, main_core))
                self.assertEqual([10, 10, 10, 20], [getattr(row, field) for row in rows])

    def test_successor_should_wait_for_the_slave_of_its_own_iteration(self):
        for main_core, field in enumerate(('aic_total_time', 'aiv_total_time')):
            for first_end, second_end in ((None, None), (42, 82)):
                with self.subTest(main_core=main_core, mix=first_end is not None):
                    windows = [
                        (65537, 10, 20, 25), (65538, 21, 40, first_end),
                        (65537, 50, 60, 63), (65538, 59, 80, second_end),
                    ]
                    rows = self._calculate_context_records(self._make_context_records(windows, main_core))
                    self.assertEqual([10, 15, 10, 17], [getattr(row, field) for row in rows])

    def test_candidate_at_or_after_main_end_should_keep_main_duration_and_delay_successor(self):
        for main_core, field in enumerate(('aic_total_time', 'aiv_total_time')):
            for previous_end in (25, 30):
                with self.subTest(main_core=main_core, previous_end=previous_end):
                    windows = [(65537, 10, 20, previous_end), (65538, 15, 25, 40), (65539, 35, 50, None)]
                    rows = self._calculate_context_records(self._make_context_records(windows, main_core))
                    self.assertEqual([10, 10, 10], [getattr(row, field) for row in rows])

    def test_mix_overflow_should_affect_only_the_corresponding_execution(self):
        windows = [(65537, 10, 20, 25), (65538, 21, 40, None), (65537, 50, 60, 63)]
        for overflow in ((0,), (1,), (0, 1)):
            with self.subTest(overflow=overflow):
                records = self._make_context_records(windows, overflow_indices=overflow)
                rows = self._calculate_context_records(records, block_nums=(2, 4))
                expected = [(2100, 15, 0), (5000, 10, 1)]
                if 0 not in overflow:
                    expected.insert(0, (1000, 10, 0))
                self.assertEqual(expected, [(r.start_time, r.aic_total_time, r.aiv_total_time) for r in rows])

    def test_mix_overflow_should_not_mask_missing_slave_of_same_uid(self):
        records = self._make_context_records([(65537, 10, 20, 25), (65537, 50, 60, 63)], overflow_indices=(1,))
        with self.assertRaises(ProfException) as error:
            self._calculate_context_records(records[:-1])
        self.assertIn('Missing slave', error.exception.message)

    def test_mix_slave_from_an_earlier_execution_should_raise_even_when_counts_match(self):
        _, slave1, main2, _ = self._make_context_records([(65537, 10, 20, 25), (65537, 50, 60, 63)])
        with self.assertRaises(ProfException) as error:
            self._calculate_context_records([slave1, main2])
        self.assertEqual(ProfException.PROF_INVALID_DATA_ERROR, error.exception.code)
        self.assertIn('ended before', error.exception.message)

    def test_incomplete_mix_pairs_should_raise_before_calculating_pmu_on_chip_v6_2(self):
        main1, slave1, main2, slave2 = self._make_context_records([
            (65537, 10, 20, 25), (65537, 50, 60, 63),
        ])
        _, other_slave = self._make_context_records([(65538, 30, 40, 42)])
        for missing, records in (
            ('slave', [main1]),
            ('slave', [main1, other_slave]),
            ('slave', [main1, main2, slave2]),
            ('main', [slave1]),
            ('main', [main1, slave1, slave2]),
        ):
            with self.subTest(missing=missing, count=len(records)), \
                    mock.patch.object(Chip6PmuCalculator, 'process_pmu_values') as process:
                with self.assertRaises(ProfException) as error:
                    self._calculate_context_records(records)
                self.assertEqual(ProfException.PROF_INVALID_DATA_ERROR, error.exception.code)
                self.assertIn('Missing ' + missing, error.exception.message)
                self.assertIn('stream_id=7', error.exception.message)
                self.assertIn('task_id=65537', error.exception.message)
                process.assert_not_called()

    def test_missing_mix_slave_should_keep_main_time_on_chip_v6_1(self):
        main = PmuBeanV6([42, 0, 1, 1, 4000, 6, 3, 0, 128, *([0] * 15), 1000, 2000])
        main.stream_id = 7
        for chip in (ChipModel.CHIP_V6_1_0, ChipModel.CHIP_V6_1_1):
            with self.subTest(chip=chip):
                rows = self._calculate_context_records([main], chip)
                self.assertEqual([10], [row.aic_total_time for row in rows])

    def test_get_real_core_time_begin_for_early_start_should_skip_unknown_stream(self):
        """host任务表中查不到stream（UINT16_MAX）时不参与提前调度判定"""
        data = [
            PmuBeanV6([0, 0, Constant.UINT16_MAX, 0, 800, 6, 1, 0, 128, 0, 0, 0, 0, 0,
                       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1000000, 2000000]),
            PmuBeanV6([0, 0, Constant.UINT16_MAX, 0, 800, 6, 1, 0, 128, 0, 0, 0, 0, 0,
                       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1500000, 2500000]),
        ]
        with mock.patch("common_func.config_mgr.ConfigMgr.read_sample_config", return_value={}), \
                mock.patch(NAMESPACE + '.Chip6PmuCalculator.get_config_params', return_value=None):
            check = Chip6PmuCalculator(self.file_list, CONFIG)
            self.assertEqual({}, check._get_real_core_time_begin_for_early_start([(main, None) for main in data]))

    def test_get_real_core_time_begin_for_early_start_should_keep_same_rule_as_cpp(self):
        """纯函数口径：同流前一条end晚于本条start才裁剪，且取较晚的end"""
        task_windows = [
            ("task1", 60, 1000, 2000),
            ("task2", 60, 1500, 2500),
            ("task3", 61, 1600, 2600),
        ]
        self.assertEqual({"task2": 2000}, get_real_core_time_begin_for_early_start(task_windows))
        self.assertEqual({}, get_real_core_time_begin_for_early_start([("task1", 60, 1000, 2000)]))


if __name__ == '__main__':
    unittest.main()
