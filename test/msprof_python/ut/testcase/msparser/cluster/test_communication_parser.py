#!/usr/bin/python3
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
from collections import defaultdict
from unittest import mock

import pytest

from common_func.constant import Constant
from common_func.info_conf_reader import InfoConfReader
from common_func.ms_constant.number_constant import NumberConstant
from common_func.ms_constant.str_constant import OpAnalysisType
from common_func.ms_constant.str_constant import OpBandWidthType
from common_func.ms_constant.str_constant import StrConstant
from common_func.msprof_exception import ProfException
from mscalculate.hccl.hccl_task import HcclTask
from msparser.cluster.communication_parser import CommunicationParser
from msparser.cluster.meta_parser import HcclAnalysisTool
from msparser.cluster.meta_parser import OpTaskBundle

NAMESPACE = 'msparser.cluster.communication_parser'


class Event:
    def __init__(self, hccl_name: str, *args):
        self.hccl_name = hccl_name
        self.op_name = 'hcom_allReduce_1'
        self.size = 1000 ** 2
        self.duration = 1000000
        self.transport_type = StrConstant.RDMA
        self.timestamp = 0
        self.bandwidth = 1
        self.rdma_type = args


class TestHcclAnalysisTool(unittest.TestCase):
    def test_get_value(self):
        ret = HcclAnalysisTool.get_value(1, 'none')
        self.assertEqual(ret, 1)

    def test_get_value_str(self):
        ret = HcclAnalysisTool.get_value('1', 'none')
        self.assertEqual(ret, 0)

    def test_get_value_none(self):
        ret = HcclAnalysisTool.get_value(None, 'none')
        self.assertEqual(ret, 0)

    def test_find_consecutive_payload_tasks_count(self):
        RDMA = 'RDMA'
        OP_NAME = 'hcom_allReduce__721_0_1'
        RDMASend = 'RDMASend'
        RDMA_SEND_PAYLOAD = 'RDMA_SEND_PAYLOAD'

        events = [
            HcclTask(op_name=OP_NAME, hccl_name=RDMASend, rdma_type=RDMA_SEND_PAYLOAD,
                         timestamp=63888072919960.61, duration=320.015625, transport_type=RDMA, task_id=1,
                         size=104857600,
                         bandwidth=-1),
            HcclTask(op_name=OP_NAME, hccl_name=RDMASend, rdma_type=RDMA_SEND_PAYLOAD,
                         timestamp=63888072919960.61, duration=320.015625, transport_type=RDMA, task_id=1,
                         size=104857600,
                         bandwidth=-1),
            HcclTask(op_name=OP_NAME, hccl_name=RDMASend, rdma_type=RDMA_SEND_PAYLOAD,
                         timestamp=63888072919960.61, duration=320.015625, transport_type=RDMA, task_id=1,
                         size=104857600,
                         bandwidth=-1),
        ]
        idx = 0
        payload_cnt = HcclAnalysisTool.find_consecutive_payload_tasks_count(events, idx)
        ans = 3
        self.assertAlmostEqual(payload_cnt, ans)


class TestCommunicationParser(unittest.TestCase):
    def test_run(self):
        with mock.patch(NAMESPACE + '.CommunicationParser.parse'), \
                mock.patch(NAMESPACE + '.CommunicationParser.combine'):
            CommunicationParser({}).run()

    def test_parse(self):
        with pytest.raises(ProfException) as err:
            CommunicationParser({}).parse()
        self.assertEqual(ProfException.PROF_INVALID_DATA_ERROR, err.value.code)

    def test_parse_ops(self):
        with mock.patch(NAMESPACE + '.CommunicationParser.op_bandwidth_parser'):
            hccl_data_ffts = [
                HcclTask(plane_id=0, hccl_name="0", duration=0, timestamp=0,
                         group_name="1", is_master=1)
            ]
            CommunicationParser({}).parse_ops(
                OpTaskBundle(tasks=hccl_data_ffts, op_name='hcom_broadcast__752_0_1'),
                'hcom_broadcast__752_0_1@9577302986659220752'
            )
        with pytest.raises(ProfException) as err:
            CommunicationParser({}).parse_ops(OpTaskBundle(), 'name')
        self.assertEqual(ProfException.PROF_INVALID_DATA_ERROR, err.value.code)

    def test_parse_ops_should_fill_invalid_detail_for_level0_without_tasks(self):
        bundle = OpTaskBundle(tasks=[], op_name='hcom_allReduce__1', start=1000000, end=3000000)
        parser = CommunicationParser({}, is_level0=True)
        with mock.patch.object(InfoConfReader(), 'trans_into_local_time', return_value=1000.0):
            parser.parse_ops(bundle, 'hcom_allReduce__1@group')

        rank_info = parser.op_info['hcom_allReduce__1@group']
        time_info = rank_info[StrConstant.COMMUNICATION_TIME_INFO]
        self.assertEqual(time_info[OpAnalysisType.START_TIME], 1000.0)
        self.assertAlmostEqual(time_info[OpAnalysisType.ELAPSE_TIME], 2.0)
        for key in (
            OpAnalysisType.TRANSIT_TIME,
            OpAnalysisType.WAIT_TIME,
            OpAnalysisType.SYNCHRONIZATION_TIME,
            OpAnalysisType.IDLE_TIME,
            OpAnalysisType.WAIT_TIME_RATIO,
            OpAnalysisType.SYNCHRONIZATION_TIME_RATIO,
        ):
            self.assertEqual(time_info[key], Constant.DEFAULT_INVALID_VALUE)
        self.assertEqual(rank_info[StrConstant.COMMUNICATION_BANDWIDTH_INFO], {})

    def test_run_should_keep_invalid_detail_and_empty_bandwidth_for_level0(self):
        bundle = OpTaskBundle(tasks=[], op_name='hcom_allReduce__1', start=0, end=2000000)
        parser = CommunicationParser({'hcom_allReduce__1@group': bundle}, is_level0=True)
        with mock.patch.object(InfoConfReader(), 'trans_into_local_time', return_value=0.0):
            result = parser.run()

        total_info = result[StrConstant.TOTAL]
        total_time = total_info[StrConstant.COMMUNICATION_TIME_INFO]
        self.assertAlmostEqual(total_time[OpAnalysisType.ELAPSE_TIME], 2.0)
        for key in (
            OpAnalysisType.TRANSIT_TIME,
            OpAnalysisType.WAIT_TIME,
            OpAnalysisType.SYNCHRONIZATION_TIME,
            OpAnalysisType.IDLE_TIME,
            OpAnalysisType.WAIT_TIME_RATIO,
            OpAnalysisType.SYNCHRONIZATION_TIME_RATIO,
        ):
            self.assertEqual(total_time[key], Constant.DEFAULT_INVALID_VALUE)
        self.assertEqual(total_info[StrConstant.COMMUNICATION_BANDWIDTH_INFO], {})

    def test_combine_ops_time_info_should_keep_invalid_detail_in_total(self):
        values = [
            OpAnalysisType.START_TIME,
            OpAnalysisType.ELAPSE_TIME,
            OpAnalysisType.TRANSIT_TIME,
            OpAnalysisType.WAIT_TIME,
            OpAnalysisType.SYNCHRONIZATION_TIME,
            OpAnalysisType.IDLE_TIME,
            OpAnalysisType.WAIT_TIME_RATIO,
            OpAnalysisType.SYNCHRONIZATION_TIME_RATIO,
        ]
        total = {key: 0 for key in values}
        valid_part = {key: 0 for key in values}
        valid_part[OpAnalysisType.ELAPSE_TIME] = 2.0
        valid_part[OpAnalysisType.TRANSIT_TIME] = 1.0
        invalid_part = {key: 0 for key in values}
        invalid_part[OpAnalysisType.ELAPSE_TIME] = 3.0
        invalid_part[OpAnalysisType.TRANSIT_TIME] = Constant.DEFAULT_INVALID_VALUE

        CommunicationParser.combine_ops_time_info(valid_part, total)
        CommunicationParser.combine_ops_time_info(invalid_part, total)
        # 无效值出现后，后续有效值不再把汇总值改回有效
        CommunicationParser.combine_ops_time_info(valid_part, total)

        self.assertEqual(total[OpAnalysisType.ELAPSE_TIME], 7.0)
        self.assertEqual(total[OpAnalysisType.TRANSIT_TIME], Constant.DEFAULT_INVALID_VALUE)
        self.assertEqual(total[OpAnalysisType.WAIT_TIME_RATIO], Constant.DEFAULT_INVALID_VALUE)
        self.assertEqual(total[OpAnalysisType.SYNCHRONIZATION_TIME_RATIO], Constant.DEFAULT_INVALID_VALUE)

    def test_op_time_parser(self):
        LOCAL = 'LOCAL'
        ROCE = 'ROCE'
        Notify_Wait = 'Notify_Wait'
        RDMASEND = 'RDMASend'
        OP_NAME = 'hcom_allReduce__721_0_1'
        RDMA_SEND_PAYLOAD = 'RDMA_SEND_PAYLOAD'
        RDMA = 'RDMA'
        # test ProfException when master_events is empty
        err_hccl_data_ffts = [
            HcclTask(plane_id=0, hccl_name="0", duration=0, timestamp=0,
                     group_name="1"),
            HcclTask(plane_id=2, hccl_name="0", duration=0, timestamp=0,
                     group_name="1")
        ]
        with pytest.raises(ProfException) as err:
            CommunicationParser({}).op_time_parser(err_hccl_data_ffts, OP_NAME, 0)
        self.assertEqual(ProfException.PROF_INVALID_DATA_ERROR, err.value.code)
        # RDMA payload span is transit; Notify_Wait before first transit is wait/sync
        # when all event's 'is_master' is 1
        events = [
            HcclTask(op_name='hcom_allReduce__721_0_1', hccl_name='Memcpy', rdma_type='INVALID_TYPE',
                     timestamp=63888072593921.055, duration=319959.1875, transport_type='SDMA', task_id=1,
                     size=209715200, bandwidth=0.65544359466158, link_type='ON_CHIP', is_master=1),
            HcclTask(op_name='hcom_allReduce__721_0_1', hccl_name='RDMASend', rdma_type='RDMA_SEND_NOTIFY',
                     timestamp=63888072915640.34, duration=320.0234375, transport_type='RDMA', task_id=1, size=4,
                     bandwidth=0.00001249908454, link_type=ROCE, is_master=1),
            HcclTask(op_name='hcom_allReduce__721_0_1', hccl_name=Notify_Wait, rdma_type='RDMA_PAYLOAD_PREPARE',
                     timestamp=63888072917700.47, duration=20, transport_type=LOCAL, task_id=1, size=0, bandwidth=0,
                     link_type='INVALID_TYPE', is_master=1),
            HcclTask(op_name='hcom_allReduce__721_0_1', hccl_name='RDMASend', rdma_type='RDMA_SEND_PAYLOAD',
                     timestamp=63888072919960.61, duration=320.015625, transport_type='RDMA', task_id=1, size=104857600,
                     bandwidth=24.28991694888519, link_type=ROCE, is_master=1),
            HcclTask(op_name='hcom_allReduce__721_0_1', hccl_name='RDMASend', rdma_type='RDMA_SEND_NOTIFY',
                     timestamp=63888072921720.71, duration=320.0234375, transport_type='RDMA', task_id=1, size=4,
                     bandwidth=0.00001249908454, link_type=ROCE, is_master=1),
            HcclTask(op_name='hcom_allReduce__721_0_1', hccl_name=Notify_Wait, rdma_type='RDMA_PAYLOAD_CHECK',
                     timestamp=63888072923480.82, duration=4310758.46875, transport_type=LOCAL, task_id=1, size=0,
                     bandwidth=0, link_type='INVALID_TYPE', is_master=1),
            HcclTask(op_name='hcom_allReduce__721_0_1', hccl_name='RDMASend', rdma_type='RDMA_SEND_NOTIFY',
                     timestamp=63888077234799.32, duration=320.0234375, transport_type='RDMA', task_id=1, size=4,
                     bandwidth=0.00001249908454, link_type=ROCE, is_master=1),
            HcclTask(op_name='hcom_allReduce__721_0_1', hccl_name=Notify_Wait, rdma_type='RDMA_PAYLOAD_ACK',
                     timestamp=63888077236859.445, duration=20, transport_type=LOCAL, task_id=1, size=0,
                     bandwidth=-1, link_type='INVALID_TYPE', is_master=1),
            HcclTask(op_name='hcom_allReduce__721_0_1', hccl_name='Memcpy', rdma_type='INVALID_TYPE',
                     timestamp=63888077238999.58, duration=160429.6171875, transport_type='SDMA', task_id=1,
                     size=104857600, bandwidth=0.65360500036255, link_type='ON_CHIP', is_master=1),
            HcclTask(op_name=OP_NAME, hccl_name=RDMASEND, rdma_type=RDMA_SEND_PAYLOAD,
                     timestamp=63888072919960.61, duration=320.015625, transport_type=RDMA, task_id=1,
                     size=104857600,
                     bandwidth=-1, is_master=1),
            HcclTask(op_name=OP_NAME, hccl_name=RDMASEND, rdma_type=RDMA_SEND_PAYLOAD,
                     timestamp=63888072919960.61, duration=320.015625, transport_type=RDMA, task_id=1,
                     size=104857600,
                     bandwidth=-1, is_master=1),
            HcclTask(op_name=OP_NAME, hccl_name=RDMASEND, rdma_type=RDMA_SEND_PAYLOAD,
                     timestamp=63888072919960.61, duration=320.015625, transport_type=RDMA, task_id=1,
                     size=104857600,
                     bandwidth=-1, is_master=1),
        ]

        op_start = min(event.timestamp for event in events)
        op_end = max(event.timestamp + event.duration for event in events)
        op_time_dict = CommunicationParser({}).op_time_parser(events, OP_NAME, op_end - op_start)
        self.assertAlmostEqual(op_time_dict["Transit Time(ms)"], 4.3169188359375)
        self.assertAlmostEqual(op_time_dict["Wait Time(ms)"], 0.00002)
        self.assertAlmostEqual(op_time_dict["Idle Time(ms)"], 0.48856930468750026)
        self.assertAlmostEqual(op_time_dict["Synchronization Time(ms)"], 0.00002)
        # this fixture has no wait after first transit, so wait/transit/idle still partition elapse
        self.assertAlmostEqual(op_time_dict["Transit Time(ms)"] + op_time_dict["Wait Time(ms)"] +
                               op_time_dict["Idle Time(ms)"], op_time_dict['Elapse Time(ms)'])

    def test_op_bandwidth_parser(self):
        RDMA = 'RDMA'
        SDMA = 'SDMA'
        LOCAL = 'LOCAL'
        ROCE = 'ROCE'
        Notify_Wait = 'Notify_Wait'
        RDMASEND = 'RDMASend'
        OP_NAME = 'hcom_allReduce__721_0_1'
        RDMA_SEND_PAYLOAD = 'RDMA_SEND_PAYLOAD'
        Bandwidth_GB_S = 'Bandwidth(GB/s)'
        Large_Packet_Ratio = 'Large Packet Ratio'
        Size_Distribution = 'Size Distribution'
        Transit_Size_MB = 'Transit Size(MB)'
        Transit_Time_ms = 'Transit Time(ms)'
        INVALID_TYPE = 'INVALID_TYPE'
        RESERVED = "RESERVED"
        expect_bandwidth_dict = {
            'HCCS': {
                Bandwidth_GB_S: 0,
                Large_Packet_Ratio: 0,
                Size_Distribution: defaultdict(lambda: [0, 0]),
                Transit_Size_MB: 0,
                Transit_Time_ms: 0
            },
            'PCIE': {
                Bandwidth_GB_S: 0,
                Large_Packet_Ratio: 0,
                Size_Distribution: defaultdict(lambda: [0, 0]),
                Transit_Size_MB: 0,
                Transit_Time_ms: 0
            },
            'SIO': {
                Bandwidth_GB_S: 0,
                Large_Packet_Ratio: 0,
                Size_Distribution: defaultdict(lambda: [0, 0]),
                Transit_Size_MB: 0,
                Transit_Time_ms: 0
            },
            'RDMA': {
                Bandwidth_GB_S: 24.2899,
                Large_Packet_Ratio: 1.0,
                Size_Distribution: {104.8576: [1, 4.3169188359375]},
                Transit_Size_MB: 104.8576,
                Transit_Time_ms: 4.3169188359375
            },
            SDMA: {
                Bandwidth_GB_S: 0,
                Large_Packet_Ratio: 0,
                Size_Distribution: defaultdict(lambda: [0, 0]),
                Transit_Size_MB: 0,
                Transit_Time_ms: 0
            },
            'UB': {
                Bandwidth_GB_S: 0,
                Large_Packet_Ratio: 0,
                Size_Distribution: defaultdict(lambda: [0, 0]),
                Transit_Size_MB: 0,
                Transit_Time_ms: 0
            },
        }

        events = [
            HcclTask(op_name='hcom_allReduce__721_0_1', hccl_name='Memcpy', rdma_type=INVALID_TYPE,
                     timestamp=63888072593921.055, duration=319959.1875, transport_type='SDMA', task_id=1,
                     size=209715200, bandwidth=0.65544359466158, link_type='ON_CHIP'),
            HcclTask(op_name='hcom_allReduce__721_0_1', hccl_name='RDMASend', rdma_type='RDMA_SEND_NOTIFY',
                     timestamp=63888072915640.34, duration=320.0234375, transport_type='RDMA', task_id=1, size=4,
                     bandwidth=0.00001249908454, link_type=ROCE),
            HcclTask(op_name='hcom_allReduce__721_0_1', hccl_name=Notify_Wait, rdma_type='RDMA_PAYLOAD_PREPARE',
                     timestamp=63888072917700.47, duration=20, transport_type=LOCAL, task_id=1, size=0, bandwidth=0,
                     link_type=INVALID_TYPE),
            HcclTask(op_name='hcom_allReduce__721_0_1', hccl_name='RDMASend', rdma_type='RDMA_SEND_PAYLOAD',
                     timestamp=63888072919960.61, duration=320.015625, transport_type='RDMA', task_id=1, size=104857600,
                     bandwidth=24.28991694888519, link_type=ROCE),
            HcclTask(op_name='hcom_allReduce__721_0_1', hccl_name='RDMASend', rdma_type='RDMA_SEND_NOTIFY',
                     timestamp=63888072921720.71, duration=320.0234375, transport_type='RDMA', task_id=1, size=4,
                     bandwidth=0.00001249908454, link_type=ROCE),
            HcclTask(op_name='hcom_allReduce__721_0_1', hccl_name=Notify_Wait, rdma_type='RDMA_PAYLOAD_CHECK',
                     timestamp=63888072923480.82, duration=4310758.46875, transport_type=LOCAL, task_id=1, size=0,
                     bandwidth=0, link_type=INVALID_TYPE),
            HcclTask(op_name='hcom_allReduce__721_0_1', hccl_name='RDMASend', rdma_type='RDMA_SEND_NOTIFY',
                     timestamp=63888077234799.32, duration=320.0234375, transport_type='RDMA', task_id=1, size=4,
                     bandwidth=0.00001249908454, link_type=ROCE),
            HcclTask(op_name='hcom_allReduce__721_0_1', hccl_name=Notify_Wait, rdma_type='RDMA_PAYLOAD_ACK',
                     timestamp=63888077236859.445, duration=20, transport_type=LOCAL, task_id=1, size=0,
                     bandwidth=-1, link_type=INVALID_TYPE),
            HcclTask(op_name='hcom_allReduce__721_0_1', hccl_name='Memcpy', rdma_type=INVALID_TYPE,
                     timestamp=63888077238999.58, duration=160429.6171875, transport_type='SDMA', task_id=1,
                     size=104857600, bandwidth=0.65360500036255, link_type='ON_CHIP'),
            HcclTask(op_name=OP_NAME, hccl_name=RDMASEND, rdma_type=RDMA_SEND_PAYLOAD,
                     timestamp=63888072919960.61, duration=320.015625, transport_type=RDMA, task_id=1,
                     size=104857600,
                     bandwidth=-1),
            HcclTask(op_name=OP_NAME, hccl_name=RDMASEND, rdma_type=RDMA_SEND_PAYLOAD,
                     timestamp=63888072919960.61, duration=320.015625, transport_type=RDMA, task_id=1,
                     size=104857600,
                     bandwidth=-1),
            HcclTask(op_name=OP_NAME, hccl_name=RDMASEND, rdma_type=RDMA_SEND_PAYLOAD,
                     timestamp=63888072919960.61, duration=320.015625, transport_type=RDMA, task_id=1,
                     size=104857600,
                     bandwidth=-1),
        ]
        op_bandwidth_dict = CommunicationParser({}).op_bandwidth_parser(events, OP_NAME)
        self.assertEqual(op_bandwidth_dict, expect_bandwidth_dict)
        mc2_events = [
            HcclTask(op_name='AllGatherMatmulMc2AicpuKernel_491_0_1', hccl_name='Memcpy', rdma_type=RESERVED,
                     timestamp=1832380406858.8928, duration=9680.193359375, transport_type=SDMA, task_id=1,
                     size=209715200, bandwidth=324.9654095962298, link_type=RESERVED)
        ]
        mc2_expect_bandwidth_dict = {
            'HCCS': {
                Bandwidth_GB_S: 0,
                Large_Packet_Ratio: 0,
                Size_Distribution: defaultdict(lambda: [0, 0]),
                Transit_Size_MB: 0,
                Transit_Time_ms: 0
            },
            'PCIE': {
                Bandwidth_GB_S: 0,
                Large_Packet_Ratio: 0,
                Size_Distribution: defaultdict(lambda: [0, 0]),
                Transit_Size_MB: 0,
                Transit_Time_ms: 0
            },
            'SIO': {
                Bandwidth_GB_S: 0,
                Large_Packet_Ratio: 0,
                Size_Distribution: defaultdict(lambda: [0, 0]),
                Transit_Size_MB: 0,
                Transit_Time_ms: 0
            },
            'RDMA': {
                Bandwidth_GB_S: 0,
                Large_Packet_Ratio: 0,
                Size_Distribution: defaultdict(lambda: [0, 0]),
                Transit_Size_MB: 0,
                Transit_Time_ms: 0
            },
            SDMA: {
                Bandwidth_GB_S: 21664.3606,
                Large_Packet_Ratio: 0,
                Size_Distribution: {209.7152: [1, 0.009680193359375]},
                Transit_Size_MB: 209.7152,
                Transit_Time_ms: 0.009680193359375
            },
            'UB': {
                Bandwidth_GB_S: 0,
                Large_Packet_Ratio: 0,
                Size_Distribution: defaultdict(lambda: [0, 0]),
                Transit_Size_MB: 0,
                Transit_Time_ms: 0
            },
        }
        op_bandwidth_dict = CommunicationParser({}).op_bandwidth_parser(
            mc2_events, 'AllGatherMatmulMc2AicpuKernel_491_0_1'
        )
        self.assertEqual(op_bandwidth_dict, mc2_expect_bandwidth_dict)

    def test_combine_time(self):
        com = CommunicationParser({})
        op_time = {
            "Communication Time Info": {
                "Elapse Time(ms)": 2,
                "Transit Time(ms)": 1,
                "Wait Time(ms)": 1,
                "Synchronization Time(ms)": 1,
                "Wait Time Ratio": 0.5,
                "Synchronization Time Ratio": 0.5,
            }
        }
        com.op_info = {"allReduce_1_1": dict(op_time), "allReduce_1_2": dict(op_time)}
        com.combine()
        total_t = com.op_info[StrConstant.TOTAL]["Communication Time Info"]
        self.assertEqual(total_t["Elapse Time(ms)"], 4)
        self.assertEqual(total_t["Transit Time(ms)"], 2)
        self.assertEqual(total_t["Wait Time(ms)"], 2)
        self.assertEqual(total_t["Synchronization Time(ms)"], 2)
        self.assertEqual(total_t["Wait Time Ratio"], 0.5)
        self.assertEqual(total_t["Synchronization Time Ratio"], 0.5)

    def test_combine_bandwidth(self):
        def _bw():
            return {
                "Communication Bandwidth Info": {
                    "RDMA": {"Transit Size(MB)": 1000, "Transit Time(ms)": 1000, "Bandwidth(GB/s)": 1, "Large Packet Ratio": 1.0, "Size Distribution": {20: [2, 2]}},
                    "HCCS": {"Transit Size(MB)": 1000, "Transit Time(ms)": 1000, "Bandwidth(GB/s)": 1, "Large Packet Ratio": 1.0, "Size Distribution": {20: [2, 2]}},
                    "SDMA": {"Transit Size(MB)": 1000, "Transit Time(ms)": 1000, "Bandwidth(GB/s)": 1, "Large Packet Ratio": 0, "Size Distribution": {}},
                }
            }

        com = CommunicationParser({})
        com.op_info = {"allReduce_1_1": _bw(), "allReduce_1_2": _bw()}
        com.combine()
        bw_total = com.op_info[StrConstant.TOTAL]["Communication Bandwidth Info"]
        self.assertEqual(bw_total["RDMA"]["Transit Size(MB)"], 2000)
        self.assertEqual(bw_total["RDMA"]["Transit Time(ms)"], 2000)
        self.assertEqual(bw_total["RDMA"]["Bandwidth(GB/s)"], 1.0)
        self.assertEqual(bw_total["RDMA"]["Large Packet Ratio"], 1)
        self.assertEqual(bw_total["RDMA"]["Size Distribution"][20], [4, 4])
        self.assertEqual(bw_total["SDMA"]["Transit Size(MB)"], 2000)
        self.assertEqual(bw_total["SDMA"]["Transit Time(ms)"], 2000)
        self.assertEqual(bw_total["SDMA"]["Bandwidth(GB/s)"], 1.0)

    def test_is_transit_ub_event(self):
        ub_event = HcclTask(
            hccl_name='Ub_Write_Or_Read', transport_type=StrConstant.UB, link_type=StrConstant.UB
        )
        self.assertTrue(HcclAnalysisTool.is_transit_ub_event(ub_event))
        inline_event = HcclTask(
            hccl_name='Ub_Inline_Write', transport_type=StrConstant.UB, link_type=StrConstant.UB
        )
        self.assertTrue(HcclAnalysisTool.is_transit_ub_event(inline_event))
        uboe_event = HcclTask(
            hccl_name='Ub_Write_Or_Read', transport_type=StrConstant.UB, link_type=StrConstant.UBOE
        )
        self.assertTrue(HcclAnalysisTool.is_transit_ub_event(uboe_event))
        name_mismatch = HcclTask(
            hccl_name='Memcpy', transport_type=StrConstant.UB, link_type=StrConstant.UB
        )
        self.assertFalse(HcclAnalysisTool.is_transit_ub_event(name_mismatch))
        transport_mismatch = HcclTask(
            hccl_name='Ub_Write_Or_Read', transport_type=StrConstant.SDMA, link_type=StrConstant.UB
        )
        self.assertFalse(HcclAnalysisTool.is_transit_ub_event(transport_mismatch))

    def test_op_time_parser_ub(self):
        events = [
            HcclTask(
                op_name='hcom_allReduce_ub', hccl_name='Ub_Write_Or_Read', rdma_type='RDMA_SEND_NOTIFY',
                timestamp=0, duration=1000000, transport_type=StrConstant.UB, size=1048576,
                link_type=StrConstant.UB, is_master=1
            ),
            HcclTask(
                op_name='hcom_allReduce_ub', hccl_name='Notify_Wait', timestamp=1000000, duration=2000000,
                is_master=1
            ),
        ]
        op_time_dict = CommunicationParser({}).op_time_parser(events, 'hcom_allReduce_ub', 4000000)
        self.assertAlmostEqual(op_time_dict["Transit Time(ms)"], 1.0)
        # Notify_Wait after the first transit still belongs to Wait(total); only the leading part is Synchronization
        self.assertAlmostEqual(op_time_dict["Wait Time(ms)"], 2.0)
        self.assertAlmostEqual(op_time_dict["Synchronization Time(ms)"], 0.0)
        self.assertAlmostEqual(op_time_dict["Idle Time(ms)"], 1.0)

    def test_op_time_parser_overlapping_notify_wait(self):
        events = [
            HcclTask(
                op_name='hcom_allReduce__0', hccl_name='Notify_Wait', timestamp=0, duration=1000000,
                is_master=1, plane_id=0
            ),
            HcclTask(
                op_name='hcom_allReduce__0', hccl_name='Memcpy', timestamp=1000000, duration=1000000,
                transport_type=StrConstant.SDMA, link_type=StrConstant.HCCS, is_master=1, plane_id=0
            ),
            HcclTask(
                op_name='hcom_allReduce__0', hccl_name='Notify_Wait', timestamp=500000, duration=1000000,
                is_master=1, plane_id=1
            ),
            HcclTask(
                op_name='hcom_allReduce__0', hccl_name='Memcpy', timestamp=1500000, duration=1000000,
                transport_type=StrConstant.SDMA, link_type=StrConstant.HCCS, is_master=1, plane_id=1
            ),
            HcclTask(
                op_name='hcom_allReduce__0', hccl_name='Notify_Wait', timestamp=0, duration=5000000,
                is_master=0, plane_id=2
            ),
        ]
        op_time_dict = CommunicationParser({}).op_time_parser(events, 'hcom_allReduce__0', 3000000)
        self.assertAlmostEqual(op_time_dict["Transit Time(ms)"], 1.5)
        # one-drop rule: the [1, 1.5]ms where plane1 waits while plane0 is in memcpy counts as transit,
        # so wait keeps only the Notify_Wait not covered by any transit -> [0, 1]ms = 1.0ms
        self.assertAlmostEqual(op_time_dict["Wait Time(ms)"], 1.0)
        # the remaining wait is entirely before the first transit, so it all falls into Synchronization
        self.assertAlmostEqual(op_time_dict["Synchronization Time(ms)"], 1.0)
        self.assertAlmostEqual(op_time_dict["Idle Time(ms)"], 0.5)
        self.assertAlmostEqual(op_time_dict["Elapse Time(ms)"], 3.0)
        self.assertAlmostEqual(op_time_dict["Transit Time(ms)"] + op_time_dict["Wait Time(ms)"] +
                               op_time_dict["Idle Time(ms)"], op_time_dict['Elapse Time(ms)'])

    def test_op_bandwidth_parser_ub(self):
        events = [
            HcclTask(
                op_name='hcom_allReduce_ub', hccl_name='Ub_Inline_Write', rdma_type='RDMA_SEND_NOTIFY',
                timestamp=0, duration=1000000, transport_type=StrConstant.UB, task_id=1, size=1048576,
                link_type=StrConstant.UB, plane_id=0
            ),
        ]
        op_bandwidth_dict = CommunicationParser({}).op_bandwidth_parser(events, 'hcom_allReduce_ub')
        self.assertAlmostEqual(op_bandwidth_dict[StrConstant.UB]["Transit Size(MB)"], 1.048576)
        self.assertAlmostEqual(op_bandwidth_dict[StrConstant.UB]["Transit Time(ms)"], 1.0)
        self.assertAlmostEqual(op_bandwidth_dict[StrConstant.UB]["Bandwidth(GB/s)"], 1.0486)
        self.assertEqual(op_bandwidth_dict[StrConstant.SDMA]["Transit Size(MB)"], 0)
        self.assertEqual(op_bandwidth_dict[StrConstant.SDMA]["Transit Time(ms)"], 0)

    def test_op_bandwidth_parser_uboe_counted_as_ub(self):
        events = [
            HcclTask(
                op_name='hcom_allReduce_ub', hccl_name='Ub_Write_Or_Read', rdma_type='RDMA_SEND_NOTIFY',
                timestamp=0, duration=1000000, transport_type=StrConstant.UB, task_id=1, size=1048576,
                link_type=StrConstant.UBOE, plane_id=0
            ),
        ]
        op_bandwidth_dict = CommunicationParser({}).op_bandwidth_parser(events, 'hcom_allReduce_ub')
        self.assertAlmostEqual(op_bandwidth_dict[StrConstant.UB]["Transit Size(MB)"], 1.048576)
        self.assertAlmostEqual(op_bandwidth_dict[StrConstant.UB]["Transit Time(ms)"], 1.0)
        self.assertEqual(op_bandwidth_dict[StrConstant.SDMA]["Transit Size(MB)"], 0)

    @staticmethod
    def _sec(start_ns, end_ns):
        return CommunicationParser._make_event_time_section(
            HcclTask(timestamp=start_ns, duration=end_ns - start_ns, is_master=1)
        )

    def _assert_sections(self, actual, expected):
        self.assertEqual(
            [(item.start_time, item.end_time) for item in actual],
            expected,
        )

    def test_subtract_sections_empty_remove(self):
        base = [self._sec(0, 10), self._sec(20, 30)]
        self._assert_sections(CommunicationParser._subtract_sections(base, []), [(0, 10), (20, 30)])

    def test_subtract_sections_remove_contains_base(self):
        base = [self._sec(10, 20)]
        remove = [self._sec(0, 30)]
        self._assert_sections(CommunicationParser._subtract_sections(base, remove), [])

    def test_subtract_sections_touching_boundary(self):
        # end_time == start_time is adjacent, not overlapping; wait [0,10] minus transit [10,20] stays [0,10]
        base = [self._sec(0, 10)]
        remove = [self._sec(10, 20)]
        self._assert_sections(CommunicationParser._subtract_sections(base, remove), [(0, 10)])

    def test_subtract_sections_wait_split_by_multiple_transit(self):
        base = [self._sec(0, 100)]
        remove = [self._sec(10, 20), self._sec(40, 50), self._sec(80, 90)]
        self._assert_sections(
            CommunicationParser._subtract_sections(base, remove),
            [(0, 10), (20, 40), (50, 80), (90, 100)],
        )

    def test_clip_sections_to_window_start_before_window(self):
        # memcpy [0, 2ms] clipped to window [1ms, 3ms] keeps [1, 2]; remaining 1ms of the 2ms elapse is idle
        events = [
            HcclTask(
                op_name='hcom_allReduce__clip', hccl_name='Memcpy', timestamp=0, duration=2000000,
                transport_type=StrConstant.SDMA, link_type=StrConstant.HCCS, is_master=1
            ),
        ]
        op_time_dict = CommunicationParser({}).op_time_parser(
            events, 'hcom_allReduce__clip', 2000000, window_start=1000000
        )
        self.assertAlmostEqual(op_time_dict["Transit Time(ms)"], 1.0)
        self.assertAlmostEqual(op_time_dict["Wait Time(ms)"], 0.0)
        self.assertAlmostEqual(op_time_dict["Idle Time(ms)"], 1.0)
        self.assertAlmostEqual(
            op_time_dict["Transit Time(ms)"] + op_time_dict["Wait Time(ms)"] + op_time_dict["Idle Time(ms)"],
            op_time_dict["Elapse Time(ms)"],
        )

    def test_clip_sections_to_window_entirely_outside(self):
        events = [
            HcclTask(
                op_name='hcom_allReduce__clip', hccl_name='Memcpy', timestamp=0, duration=1000000,
                transport_type=StrConstant.SDMA, link_type=StrConstant.HCCS, is_master=1
            ),
            HcclTask(
                op_name='hcom_allReduce__clip', hccl_name='Notify_Wait', timestamp=1000000, duration=1000000,
                is_master=1
            ),
        ]
        op_time_dict = CommunicationParser({}).op_time_parser(
            events, 'hcom_allReduce__clip', 2000000, window_start=5000000
        )
        self.assertAlmostEqual(op_time_dict["Transit Time(ms)"], 0.0)
        self.assertAlmostEqual(op_time_dict["Wait Time(ms)"], 0.0)
        self.assertAlmostEqual(op_time_dict["Idle Time(ms)"], 2.0)
        self.assertAlmostEqual(op_time_dict["Elapse Time(ms)"], 2.0)

    def test_parse_ops_window_identity(self):
        # production path: parse_ops always passes bundle.start as window_start
        tasks = [
            HcclTask(
                op_name='hcom_allReduce__win', hccl_name='Memcpy', timestamp=1000000, duration=1000000,
                transport_type=StrConstant.SDMA, link_type=StrConstant.HCCS, is_master=1
            ),
            HcclTask(
                op_name='hcom_allReduce__win', hccl_name='Notify_Wait', timestamp=2500000, duration=500000,
                is_master=1
            ),
        ]
        bundle = OpTaskBundle(tasks=tasks, op_name='hcom_allReduce__win', start=1000000, end=4000000)
        parser = CommunicationParser({})
        parser.parse_ops(bundle, 'hcom_allReduce__win')
        time_info = parser.op_info['hcom_allReduce__win'][StrConstant.COMMUNICATION_TIME_INFO]
        self.assertAlmostEqual(time_info["Transit Time(ms)"], 1.0)
        self.assertAlmostEqual(time_info["Wait Time(ms)"], 0.5)
        self.assertAlmostEqual(time_info["Idle Time(ms)"], 1.5)
        self.assertAlmostEqual(
            time_info["Transit Time(ms)"] + time_info["Wait Time(ms)"] + time_info["Idle Time(ms)"],
            time_info["Elapse Time(ms)"],
        )

    def test_op_time_parser_idle_excludes_non_wait_non_memcpy(self):
        """非 Notify_Wait、非 memcpy/RDMA payload 的任务不得计入 wait，否则 idle 会被吃成 0。"""
        events = [
            HcclTask(
                op_name='hcom_allReduce__idle', hccl_name='Memcpy', timestamp=0, duration=1000000,
                transport_type=StrConstant.SDMA, link_type=StrConstant.HCCS, is_master=1
            ),
            HcclTask(
                op_name='hcom_allReduce__idle', hccl_name='Notify_Record', timestamp=1000000, duration=2000000,
                is_master=1
            ),
            HcclTask(
                op_name='hcom_allReduce__idle', hccl_name='Notify_Wait', timestamp=3000000, duration=1000000,
                is_master=1
            ),
        ]
        op_time_dict = CommunicationParser({}).op_time_parser(events, 'hcom_allReduce__idle', 4000000)
        self.assertAlmostEqual(op_time_dict["Transit Time(ms)"], 1.0)
        self.assertAlmostEqual(op_time_dict["Wait Time(ms)"], 1.0)
        self.assertAlmostEqual(op_time_dict["Idle Time(ms)"], 2.0)
        self.assertAlmostEqual(
            op_time_dict["Transit Time(ms)"] + op_time_dict["Wait Time(ms)"] + op_time_dict["Idle Time(ms)"],
            op_time_dict["Elapse Time(ms)"],
        )

    def test_combine_ops_bandwidth_info_preserves_sdma_size_distribution(self):
        com = CommunicationParser({})
        com.op_info = {
            "mc2_op_1": {"Communication Bandwidth Info": {"SDMA": {"Transit Size(MB)": 100.0, "Transit Time(ms)": 10.0, "Bandwidth(GB/s)": 10.0, "Large Packet Ratio": 0, "Size Distribution": {100.0: [1, 10.0], 20.0: [2, 4.0]}}}},
            "mc2_op_2": {"Communication Bandwidth Info": {"SDMA": {"Transit Size(MB)": 50.0, "Transit Time(ms)": 5.0, "Bandwidth(GB/s)": 10.0, "Large Packet Ratio": 0, "Size Distribution": {100.0: [1, 5.0]}}}},
        }
        com.combine()
        sdma_total = com.op_info[StrConstant.TOTAL]["Communication Bandwidth Info"]["SDMA"]
        self.assertAlmostEqual(sdma_total["Transit Size(MB)"], 150.0)
        self.assertAlmostEqual(sdma_total["Transit Time(ms)"], 15.0)
        self.assertAlmostEqual(sdma_total["Bandwidth(GB/s)"], 10.0)
        self.assertEqual(sdma_total["Size Distribution"][100.0], [2, 15.0])
        self.assertEqual(sdma_total["Size Distribution"][20.0], [2, 4.0])

    def test_op_bandwidth_parser_and_combine_preserves_direct_sdma_without_double_count(self):
        parser = CommunicationParser({})
        hccs_ev = HcclTask(
            hccl_name='Memcpy', timestamp=0, duration=1000000, size=1000000,
            transport_type=StrConstant.SDMA, link_type=StrConstant.HCCS, plane_id=0,
        )
        reserved_ev = HcclTask(
            hccl_name='Memcpy', timestamp=1000000, duration=2000000, size=2000000,
            transport_type=StrConstant.SDMA, link_type='RESERVED', plane_id=0,
        )
        bw1 = parser.op_bandwidth_parser([hccs_ev, reserved_ev], 'op1')
        bw2 = parser.op_bandwidth_parser([reserved_ev], 'op2')
        parser.op_info = {
            'op1': {StrConstant.COMMUNICATION_BANDWIDTH_INFO: bw1},
            'op2': {StrConstant.COMMUNICATION_BANDWIDTH_INFO: bw2},
        }
        parser.combine()
        sdma_total = parser.op_info[StrConstant.TOTAL][StrConstant.COMMUNICATION_BANDWIDTH_INFO][StrConstant.SDMA]
        self.assertAlmostEqual(sdma_total['Transit Size(MB)'], 5.0)
        self.assertAlmostEqual(sdma_total['Transit Time(ms)'], 5.0)
        self.assertEqual(sdma_total['Size Distribution'][2.0], [2, 4.0])
        self.assertNotIn(1.0, sdma_total['Size Distribution'])

    def test_is_local_time_formats_start_timestamp_without_double_offset_for_l1_and_l0(self):
        from msmodel.cluster_info.communication_model import OpTaskData
        start_ns = 1797856448542620525
        end_ns = start_ns + 2_000_000
        expected_us = 1797856448542620.525
        with mock.patch.object(InfoConfReader(), "get_local_time_offset", return_value=123456.0):
            ev = HcclTask(
                hccl_name='Memcpy', timestamp=start_ns, duration=1_000_000, size=1000000,
                transport_type=StrConstant.SDMA, link_type=StrConstant.HCCS, plane_id=0, is_master=1,
            )
            l1_bundle = {'op1@grp': OpTaskData('op1', 'grp', start_ns, end_ns, [ev])}
            l1_res = CommunicationParser(l1_bundle, is_level0=False, is_local_time=True).run()
            self.assertAlmostEqual(
                l1_res['op1@grp'][StrConstant.COMMUNICATION_TIME_INFO][OpAnalysisType.START_TIME],
                expected_us,
                places=3,
            )
            l0_bundle = {'op1@grp': OpTaskData('op1', 'grp', start_ns, end_ns, [])}
            l0_res = CommunicationParser(l0_bundle, is_level0=True, is_local_time=True).run()
            self.assertAlmostEqual(
                l0_res['op1@grp'][StrConstant.COMMUNICATION_TIME_INFO][OpAnalysisType.START_TIME],
                expected_us,
                places=3,
            )
            legacy_res = CommunicationParser(l0_bundle, is_level0=True, is_local_time=False).run()
            self.assertGreater(
                legacy_res['op1@grp'][StrConstant.COMMUNICATION_TIME_INFO][OpAnalysisType.START_TIME],
                expected_us + 100000.0,
            )

    def test_rdma_bw_non_standard_transport_type_routes_to_rdma_without_keyerror(self):
        events = [
            HcclTask(
                hccl_name='RDMA_SEND', rdma_type=StrConstant.RDMA_SEND_PAYLOAD,
                transport_type='ROCE', timestamp=0, duration=1000, size=1000000, plane_id=0,
            ),
            HcclTask(
                hccl_name='RDMA_SEND', rdma_type='RDMA_SEND_NOTIFY',
                transport_type='ROCE', timestamp=1000, duration=500, size=0, plane_id=0,
            ),
            HcclTask(
                hccl_name='Notify_Wait', rdma_type='INVALID_TYPE',
                transport_type='ROCE', timestamp=1500, duration=500, size=0, plane_id=0,
            ),
        ]
        bw = CommunicationParser({}).op_bandwidth_parser(events, 'hcom_send__1')
        self.assertAlmostEqual(bw[StrConstant.RDMA][OpBandWidthType.TRANSIT_SIZE_MB], 1.0)
        self.assertNotIn("Bandwidth(Utilization)", bw[StrConstant.RDMA])

    def test_negative_sentinel_size_and_inverted_or_zero_sections_handled_cleanly(self):
        events = [
            HcclTask(
                hccl_name='Memcpy', timestamp=0, duration=1000000, size=-1,
                transport_type=StrConstant.SDMA, link_type=StrConstant.HCCS, plane_id=0, is_master=1,
            ),
        ]
        bw = CommunicationParser({}).op_bandwidth_parser(events, 'op1')
        self.assertEqual(bw[StrConstant.HCCS][OpBandWidthType.TRANSIT_SIZE_MB], 0.0)
        self.assertNotIn(-1e-06, bw[StrConstant.HCCS][OpBandWidthType.SIZE_DISTRIBUTION])

        # Inverted (duration < 0 clamped to 0) and zero-duration transit with window_start=None
        time_events = [
            HcclTask(
                hccl_name='Notify_Wait', timestamp=0, duration=2000,
                plane_id=0, is_master=1,
            ),
            HcclTask(
                hccl_name='Memcpy', timestamp=500, duration=0,
                transport_type=StrConstant.SDMA, link_type=StrConstant.HCCS, plane_id=0, is_master=1,
            ),
        ]
        res = CommunicationParser({}).op_time_parser(time_events, 'op1', 2000, window_start=None)
        self.assertEqual(res[OpAnalysisType.TRANSIT_TIME], 0.0)
        self.assertAlmostEqual(res[OpAnalysisType.WAIT_TIME], 0.002)
        self.assertAlmostEqual(res[OpAnalysisType.SYNCHRONIZATION_TIME], 0.002)
        self.assertAlmostEqual(res[OpAnalysisType.IDLE_TIME], 0.0)

        # Bad field types inside resolve_rdma_bandwidth_span must not raise TypeError
        bad_events = [
            HcclTask(hccl_name='p', rdma_type=StrConstant.RDMA_SEND_PAYLOAD, timestamp=None, duration=10, size="bad"),
            HcclTask(hccl_name='n', rdma_type='INVALID_TYPE', timestamp=20, duration=None, size=0),
        ]
        _, span = HcclAnalysisTool.resolve_rdma_bandwidth_span(bad_events, 0, 2, 'hcom_send__1')
        self.assertEqual(span[0], 0.0)
        self.assertAlmostEqual(span[1], 2e-5)

    def test_rdma_bounds_and_calc_bandwidth_guards(self):
        events = [
            HcclTask(hccl_name='p', rdma_type=StrConstant.RDMA_SEND_PAYLOAD, timestamp=10, duration=5, size=100),
            HcclTask(hccl_name='n', rdma_type='INVALID_TYPE', timestamp=20, duration=5, size=0),
        ]
        self.assertIsNone(HcclAnalysisTool.resolve_rdma_payload_span(events, 0, 3)[1])
        self.assertIsNone(HcclAnalysisTool.resolve_rdma_bandwidth_span(events, 0, 3, 'op')[1])
        self.assertEqual(HcclAnalysisTool.calc_bandwidth_gb_s(10.0, None), 0)
        self.assertEqual(HcclAnalysisTool.calc_bandwidth_gb_s(10.0, -1.0), 0)
        self.assertEqual(HcclAnalysisTool.calc_bandwidth_gb_s(10.0, 0), 0)

    def test_rdma_bandwidth_span_returns_next_idx_without_revisiting_closure(self):
        events = [
            HcclTask(
                hccl_name='RDMASend', rdma_type=StrConstant.RDMA_SEND_PAYLOAD,
                transport_type=StrConstant.RDMA, timestamp=0, duration=100,
                size=NumberConstant.COMM_BYTES_TO_MB, plane_id=0, is_master=1,
            ),
            HcclTask(
                hccl_name='RDMASend', rdma_type='RDMA_SEND_NOTIFY',
                transport_type=StrConstant.RDMA, timestamp=100, duration=50,
                size=0, plane_id=0, is_master=1,
            ),
            HcclTask(
                hccl_name='Memcpy', rdma_type='INVALID_TYPE',
                transport_type=StrConstant.SDMA, link_type=StrConstant.HCCS,
                timestamp=150, duration=1000000, size=NumberConstant.COMM_BYTES_TO_MB,
                plane_id=0, is_master=1,
            ),
        ]
        resume_idx, span_info = HcclAnalysisTool.resolve_rdma_bandwidth_span(
            events, 0, NumberConstant.RDMA_NO_BARRIER_TASK_NUM, 'hcom_send__1'
        )
        self.assertEqual(resume_idx, len(events))
        self.assertEqual(span_info[0], 1.0)

        parser = CommunicationParser({})
        bw_dict = HcclAnalysisTool.init_bandwidth_dict()
        calc_resume = parser._calculate_rdma_bw(
            bw_dict, events, 0, NumberConstant.RDMA_NO_BARRIER_TASK_NUM, 'hcom_send__1'
        )
        self.assertEqual(calc_resume, len(events))

        op_bw = parser.op_bandwidth_parser(events, 'hcom_send__1')
        self.assertEqual(op_bw[StrConstant.RDMA][OpBandWidthType.TRANSIT_SIZE_MB], 1.0)
        self.assertEqual(op_bw[StrConstant.SDMA][OpBandWidthType.TRANSIT_SIZE_MB], 0.0)
