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
from unittest import mock

import pytest

from common_func.ms_constant.number_constant import NumberConstant
from common_func.ms_constant.str_constant import CommunicationMatrixInfo
from common_func.ms_constant.str_constant import StrConstant
from common_func.msprof_exception import ProfException
from mscalculate.hccl.hccl_task import HcclTask
from msmodel.cluster_info.communication_model import OpTaskData
from msparser.cluster.communication_matrix_parser import CommunicationMatrixParser
from msparser.cluster.communication_matrix_parser import MatrixDataType
from msparser.cluster.meta_parser import OpTaskBundle

NAMESPACE = 'msparser.cluster.communication_matrix_parser'


class Event:
    def __init__(self, transport_type: str, hccl_name: str):
        self.local_rank = 0
        self.remote_rank = 1
        self.op_name = 'hcom_allReduce_1'
        self.hccl_name = hccl_name
        self.size = 1000 ** 2
        self.duration = 1000000
        self.transport_type = transport_type
        self.timestamp = 0
        self.bandwidth = 1
        self.rdma_type = 'INVALID_TYPE'
        self.link_type = StrConstant.HCCS
        self.plane_id = 0


class TestCommunicationMatrixParser(unittest.TestCase):
    link_info1 = {
        "0-1": [StrConstant.HCCS, 1, 1],
        "0-7": [StrConstant.RDMA, 10, 10],
    }
    link_info2 = {
        "0-1": [StrConstant.HCCS, 0.5, 0.5],
        "0-7": [StrConstant.RDMA, 10.5, 10.5],
        "0-4": [StrConstant.PCIE, 1, 1],
    }

    def test_run(self):
        with mock.patch(NAMESPACE + '.CommunicationMatrixParser.parse'),                 mock.patch(NAMESPACE + '.CommunicationMatrixParser.combine'),                 mock.patch(NAMESPACE + '.CommunicationMatrixParser.convert'):
            self.assertEqual(CommunicationMatrixParser({}).run(), {})

    def test_parse(self):
        with pytest.raises(ProfException) as err:
            CommunicationMatrixParser({}).parse()
        self.assertEqual(ProfException.PROF_INVALID_DATA_ERROR, err.value.code)

    def test_parse_sdma(self):
        parser = CommunicationMatrixParser({})
        parser.parse_ops(OpTaskBundle(tasks=[Event(StrConstant.SDMA, 'Memcpy')], op_name='hcom_allReduce_1'), 'op_name')
        self.assertEqual(parser.op_info['op_name']['0-1'][MatrixDataType.TRANS_SIZE], 1.0)

    def test_parse_rdma(self):
        events = [
            Event(StrConstant.RDMA, StrConstant.RDMA_SEND),
            Event(StrConstant.RDMA, StrConstant.RDMA_SEND),
            Event(StrConstant.RDMA, StrConstant.NOTIFY_WAIT),
            Event(StrConstant.RDMA, StrConstant.RDMA_SEND),
            Event(StrConstant.RDMA, StrConstant.NOTIFY_WAIT),
        ]
        events[0].rdma_type = 'RDMA_SEND_PAYLOAD'
        parser = CommunicationMatrixParser({})
        parser.parse_ops(OpTaskBundle(tasks=events, op_name='hcom_allReduce_1'), 'op_name')
        self.assertEqual(parser.op_info['op_name']['0-1'][MatrixDataType.TRANS_TIME], 1)

    def test_combine(self):
        parser = CommunicationMatrixParser({})
        parser.op_info = {'hccl_name1': self.link_info1, 'hccl_name2': self.link_info2}
        parser.combine()
        ret = parser.op_info[StrConstant.TOTAL]
        self.assertEqual(ret['0-1'][MatrixDataType.TRANSPORT_TYPE], StrConstant.HCCS)
        self.assertEqual(ret['0-1'][MatrixDataType.TRANS_SIZE], 1.5)
        self.assertEqual(ret['0-7'][MatrixDataType.TRANS_TIME], 20.5)
        self.assertEqual(ret['0-4'][MatrixDataType.TRANS_SIZE], 1)

    def test_convert(self):
        parser = CommunicationMatrixParser({})
        parser.op_info = {'hccl_name1': dict(self.link_info1), 'hccl_name2': dict(self.link_info2)}
        parser.convert()
        self.assertEqual(
            parser.op_info['hccl_name1']['0-1'],
            {
                CommunicationMatrixInfo.TRANSPORT_TYPE: StrConstant.HCCS,
                CommunicationMatrixInfo.TRANSIT_SIZE_MB: 1,
                CommunicationMatrixInfo.TRANSIT_TIME_MS: 1,
                CommunicationMatrixInfo.BANDWIDTH_GB_S: 1.0,
            },
        )
        self.assertEqual(parser.op_info['hccl_name2']['0-4'][CommunicationMatrixInfo.BANDWIDTH_GB_S], 1.0)

    def test_parse_ub_and_uboe(self):
        for link_type in (StrConstant.UB, StrConstant.UBOE):
            ev = Event(StrConstant.UB, 'Ub_Write_Or_Read')
            ev.link_type = link_type
            parser = CommunicationMatrixParser({})
            parser.parse_ops(OpTaskBundle(tasks=[ev], op_name='hcom_allReduce_1'), 'op_name')
            link_value = parser.op_info['op_name']['0-1']
            self.assertEqual(link_value[MatrixDataType.TRANSPORT_TYPE], StrConstant.UB)
            self.assertEqual(link_value[MatrixDataType.TRANS_SIZE], 1.0)
            self.assertEqual(link_value[MatrixDataType.TRANS_TIME], 1.0)

    def test_parse_local_on_chip_memcpy_and_reduce_inline(self):
        memcpy_ev = Event(StrConstant.LOCAL, 'Memcpy')
        reduce_ev = Event(StrConstant.LOCAL, 'Reduce_Inline')
        for ev in (memcpy_ev, reduce_ev):
            ev.link_type = StrConstant.ON_CHIP
            ev.remote_rank = 0
        parser = CommunicationMatrixParser({})
        parser.parse_ops(OpTaskBundle(tasks=[memcpy_ev, reduce_ev], op_name='hcom_allReduce_1'), 'op_name@g')
        link_value = parser.op_info['op_name@g']['0-0']
        self.assertEqual(link_value[MatrixDataType.TRANSPORT_TYPE], StrConstant.LOCAL)
        self.assertEqual(link_value[MatrixDataType.TRANS_SIZE], 2.0)
        self.assertEqual(link_value[MatrixDataType.TRANS_TIME], 2.0)

    def test_parse_ignores_aiv_kernel_local_on_chip(self):
        aiv_ev = Event(StrConstant.LOCAL, 'AivKernel')
        aiv_ev.link_type = StrConstant.ON_CHIP
        aiv_ev.remote_rank = 0
        parser = CommunicationMatrixParser({})
        parser.parse_ops(OpTaskBundle(tasks=[aiv_ev], op_name='hcom_allReduce_1'), 'op_name@g')
        self.assertEqual(parser.op_info['op_name@g'], {})

    def test_parse_local_ub_hccs_mixed_and_hccs_sw(self):
        local_ev = Event(StrConstant.LOCAL, 'Memcpy')
        local_ev.link_type = 'RESERVED'
        local_ev.remote_rank = 0
        ub_ev = Event(StrConstant.UB, 'Ub_Write_Or_Read')
        ub_ev.link_type = StrConstant.UB
        ub_ev.remote_rank = 2
        hccs_ev = Event(StrConstant.SDMA, 'Reduce_Inline')
        hccs_ev.link_type = StrConstant.HCCS_SW
        hccs_ev.remote_rank = 3
        parser = CommunicationMatrixParser({})
        parser.parse_ops(OpTaskBundle(tasks=[local_ev, ub_ev, hccs_ev], op_name='hcom_allReduce_1'), 'op_name@g')
        links = parser.op_info['op_name@g']
        self.assertEqual(links['0-0'][MatrixDataType.TRANSPORT_TYPE], StrConstant.LOCAL)
        self.assertEqual(links['0-2'][MatrixDataType.TRANSPORT_TYPE], StrConstant.UB)
        self.assertEqual(links['0-3'][MatrixDataType.TRANSPORT_TYPE], StrConstant.HCCS)

    def test_parse_skips_negative_or_invalid_ranks(self):
        bad_cases = [(-1, 1), (0, -1), (None, 1), ('0', 1), (0xFFFFFFFF, 1)]
        bad_events = []
        for local_r, remote_r in bad_cases:
            ev = Event(StrConstant.SDMA, 'Memcpy')
            ev.local_rank = local_r
            ev.remote_rank = remote_r
            bad_events.append(ev)
        on_chip_ff = Event(StrConstant.LOCAL, 'Memcpy')
        on_chip_ff.link_type = StrConstant.ON_CHIP
        on_chip_ff.local_rank = 2
        on_chip_ff.remote_rank = 0xFFFFFFFF
        parser = CommunicationMatrixParser({})
        parser.parse_ops(
            OpTaskBundle(tasks=bad_events + [on_chip_ff], op_name='hcom_allReduce_1'), 'op_name@g'
        )
        self.assertEqual(list(parser.op_info['op_name@g'].keys()), ['2-2'])

    def test_convert_link_info_skips_bad_keys(self):
        for bad_key in ('badkey', '0-1-2', '-', '-1', '0-'):
            self.assertEqual(CommunicationMatrixParser.convert_link_info(bad_key, [StrConstant.HCCS, 1.0, 1.0]), {})
        parser = CommunicationMatrixParser({})
        parser.op_info = {
            'op@g': {
                'badkey': [StrConstant.HCCS, 1.0, 1.0],
                '0-1': [StrConstant.HCCS, 1.0, 1.0],
            }
        }
        parser.convert()
        self.assertEqual(list(parser.op_info['op@g'].keys()), ['0-1'])
        self.assertEqual(parser.op_info['op@g']['0-1'][CommunicationMatrixInfo.BANDWIDTH_GB_S], 1.0)

    def test_run_is_idempotent_and_invalid_link_rdma_skips_entire_burst(self):
        events = [
            HcclTask(
                hccl_name='RDMA_SEND', rdma_type=StrConstant.RDMA_SEND_PAYLOAD,
                transport_type=StrConstant.RDMA, local_rank=-1, remote_rank=1,
                timestamp=0, duration=100, size=100, plane_id=0,
            ),
            HcclTask(
                hccl_name='RDMA_SEND', rdma_type=StrConstant.RDMA_SEND_PAYLOAD,
                transport_type=StrConstant.RDMA, local_rank=0, remote_rank=1,
                timestamp=100, duration=100, size=200, plane_id=0,
            ),
            HcclTask(
                hccl_name='RDMA_SEND', rdma_type='RDMA_SEND_NOTIFY',
                transport_type=StrConstant.RDMA, local_rank=0, remote_rank=1,
                timestamp=200, duration=50, size=0, plane_id=0,
            ),
            HcclTask(
                hccl_name='Notify_Wait', rdma_type='INVALID_TYPE',
                transport_type=StrConstant.RDMA, local_rank=0, remote_rank=1,
                timestamp=250, duration=50, size=0, plane_id=0,
            ),
            HcclTask(
                hccl_name='Memcpy', rdma_type='INVALID_TYPE',
                transport_type=StrConstant.SDMA, link_type=StrConstant.HCCS,
                local_rank=0, remote_rank=1, timestamp=300, duration=1000, size=1000, plane_id=0,
            ),
        ]
        parser = CommunicationMatrixParser({'hcom_send__1@grp': OpTaskData('hcom_send__1', 'grp', 0, 1500, events)})
        first = parser.run()
        second = parser.run()
        self.assertEqual(first, second)
        links = first['hcom_send__1@grp']
        self.assertEqual(list(links.keys()), ['0-1'])
        self.assertEqual(links['0-1'][CommunicationMatrixInfo.TRANSPORT_TYPE], StrConstant.HCCS)

    def test_rdma_matrix_returns_next_idx_without_revisiting_closure(self):
        events = [
            HcclTask(
                hccl_name='RDMASend', rdma_type=StrConstant.RDMA_SEND_PAYLOAD,
                transport_type=StrConstant.RDMA, local_rank=0, remote_rank=1,
                timestamp=0, duration=100, size=NumberConstant.COMM_BYTES_TO_MB, plane_id=0,
            ),
            HcclTask(
                hccl_name='RDMASend', rdma_type='RDMA_SEND_NOTIFY',
                transport_type=StrConstant.RDMA, local_rank=0, remote_rank=1,
                timestamp=100, duration=50, size=0, plane_id=0,
            ),
            HcclTask(
                hccl_name='Memcpy', rdma_type='INVALID_TYPE',
                transport_type=StrConstant.SDMA, link_type=StrConstant.HCCS,
                local_rank=0, remote_rank=1, timestamp=150, duration=1000000,
                size=NumberConstant.COMM_BYTES_TO_MB, plane_id=0,
            ),
        ]
        parser = CommunicationMatrixParser({'hcom_send__1@grp': OpTaskData('hcom_send__1', 'grp', 0, 1500, events)})
        link_info = {}
        resume_idx = parser._calculate_rdma_bw_matrix(
            link_info, events, 0, NumberConstant.RDMA_NO_BARRIER_TASK_NUM, 'hcom_send__1'
        )
        self.assertEqual(resume_idx, len(events))

        result = parser.run()
        links = result['hcom_send__1@grp']
        self.assertEqual(list(links.keys()), ['0-1'])
        self.assertEqual(links['0-1'][CommunicationMatrixInfo.TRANSPORT_TYPE], StrConstant.RDMA)
        self.assertEqual(links['0-1'][CommunicationMatrixInfo.TRANSIT_SIZE_MB], 1.0)
