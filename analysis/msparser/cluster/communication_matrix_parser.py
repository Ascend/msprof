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

import logging
from enum import IntEnum

from common_func.constant import Constant
from common_func.ms_constant.str_constant import CommunicationMatrixInfo
from common_func.ms_constant.str_constant import StrConstant
from common_func.msprof_exception import ProfException
from msparser.cluster.meta_parser import HcclAnalysisTool


class MatrixDataType(IntEnum):
    TRANSPORT_TYPE = 0
    TRANS_SIZE = 1
    TRANS_TIME = 2


class CommunicationMatrixParser:
    """
    single-device communication matrix data parser
    """

    def __init__(self: any, events_data) -> None:
        self.op_events_dict = events_data
        self.op_info = {}

    @staticmethod
    def _accumulate_link(link_info: dict, link_key: str, trans_type, size_mb: float, time_ms: float) -> None:
        record = link_info.get(link_key)
        if record is None:
            link_info[link_key] = [trans_type, size_mb, time_ms]
            return
        record[MatrixDataType.TRANSPORT_TYPE] = trans_type
        record[MatrixDataType.TRANS_SIZE] += size_mb
        record[MatrixDataType.TRANS_TIME] += time_ms

    @staticmethod
    def convert_link_info(link_key: str, link_value: list) -> dict:
        local_rank, _remote_rank = HcclAnalysisTool.parse_link_key(link_key)
        if local_rank is None:
            logging.error("Invalid communication matrix link key: %s", link_key)
            return {}
        return {
            CommunicationMatrixInfo.TRANSPORT_TYPE: link_value[MatrixDataType.TRANSPORT_TYPE],
            CommunicationMatrixInfo.TRANSIT_SIZE_MB: link_value[MatrixDataType.TRANS_SIZE],
            CommunicationMatrixInfo.TRANSIT_TIME_MS: link_value[MatrixDataType.TRANS_TIME],
            CommunicationMatrixInfo.BANDWIDTH_GB_S: HcclAnalysisTool.calc_bandwidth_gb_s(
                link_value[MatrixDataType.TRANS_SIZE],
                link_value[MatrixDataType.TRANS_TIME],
            ),
        }

    @staticmethod
    def get_link_key(event):
        remote_rank = event.local_rank if int(event.remote_rank) == Constant.ILLEGAL_RANK else event.remote_rank
        return f"{event.local_rank}-{remote_rank}"

    @staticmethod
    def get_communication_matrix_transport_type(event):
        """
        只适用于transport_type为SDMA或LOCAL且event.name为"Memcpy"，"Reduce_Inline"，
        对应communication_matrix.json里面的"{src_rank}-{dst_rank}"的Transport Type字段，
        该字段暂时不会影响可视化里面通信矩阵的呈现效果
        """
        if event.link_type == StrConstant.ON_CHIP or event.transport_type == StrConstant.LOCAL:
            return StrConstant.LOCAL  # 呈现为LOCAL
        if event.link_type == StrConstant.HCCS_SW:
            return StrConstant.HCCS  # HCCS_SW, 特殊的HCCS
        return event.link_type  # 上报RESERVED或者其他类型，也展示为实际link_type

    def run(self: any) -> dict:
        self.parse()
        self.combine()
        self.convert()
        return self.op_info

    def parse(self):
        self.op_info = {}
        for op_key, op_bundle in self.op_events_dict.items():
            self.parse_ops(op_bundle, op_key)
        if not self.op_info:
            logging.error("Fail to get op_info in Communication Matrix Parser")
            raise ProfException(ProfException.PROF_INVALID_DATA_ERROR)

    def parse_ops(self: any, bundle, hccl_name: str):
        events = bundle.tasks
        if not events:
            logging.error("Fail to get events data in Communication Matrix Parser")
            raise ProfException(ProfException.PROF_INVALID_DATA_ERROR)
        link_info = {}
        rdma_transit_op_num = HcclAnalysisTool.get_rdma_transit_op_num(bundle.op_name)
        for planeid_tasks in HcclAnalysisTool.group_tasks_by_plane(events).values():
            idx = 0
            while idx < len(planeid_tasks):
                event = planeid_tasks[idx]
                if not HcclAnalysisTool.is_valid_link(event):
                    if HcclAnalysisTool.is_rdma_payload_event(event):
                        idx, _ = HcclAnalysisTool.resolve_rdma_payload_span(planeid_tasks, idx, rdma_transit_op_num)
                        continue
                    idx += 1
                    continue
                if HcclAnalysisTool.is_matrix_sdma_or_local_event(event):
                    self._calculate_link_bw_matrix(link_info, event)
                elif HcclAnalysisTool.is_transit_ub_event(event):
                    self._calculate_link_bw_matrix(link_info, event, StrConstant.UB)
                elif HcclAnalysisTool.is_rdma_payload_event(event):
                    idx = self._calculate_rdma_bw_matrix(
                        link_info, planeid_tasks, idx, rdma_transit_op_num, bundle.op_name
                    )
                    continue
                idx += 1
        self.op_info[hccl_name] = link_info

    def combine(self):
        """
        conclude all hccl ops to 'total ops'
        """
        total_dict = {}
        for link_info in self.op_info.values():
            for link_key, link_value in link_info.items():
                self._accumulate_link(
                    total_dict,
                    link_key,
                    link_value[MatrixDataType.TRANSPORT_TYPE],
                    link_value[MatrixDataType.TRANS_SIZE],
                    link_value[MatrixDataType.TRANS_TIME],
                )
        self.op_info[StrConstant.TOTAL] = total_dict

    def convert(self):
        """
        convert op_info to json's format
        """
        for hccl_name, link_info in self.op_info.items():
            converted_links = {}
            for link_key, link_value in link_info.items():
                converted = self.convert_link_info(link_key, link_value)
                if converted:
                    converted_links[link_key] = converted
            self.op_info[hccl_name] = converted_links

    def _calculate_link_bw_matrix(self, link_info: dict, event, trans_type=None):
        if trans_type is None:
            trans_type = self.get_communication_matrix_transport_type(event)
        size_mb, time_ms = HcclAnalysisTool.get_event_size_and_time(event)
        self._accumulate_link(link_info, self.get_link_key(event), trans_type, size_mb, time_ms)

    def _calculate_rdma_bw_matrix(self, link_info: dict, events, idx, rdma_transit_op_num, op_name) -> int:
        resume_idx, span = HcclAnalysisTool.resolve_rdma_bandwidth_span(events, idx, rdma_transit_op_num, op_name)
        if span is None:
            return resume_idx
        event = events[idx]
        self._accumulate_link(link_info, self.get_link_key(event), event.transport_type, span[0], span[1])
        return resume_idx
