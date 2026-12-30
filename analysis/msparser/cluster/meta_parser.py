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
from collections import defaultdict
from collections import namedtuple
from dataclasses import dataclass
from dataclasses import field

from common_func.constant import Constant
from common_func.ms_constant.number_constant import NumberConstant
from common_func.ms_constant.str_constant import OpAnalysisType
from common_func.ms_constant.str_constant import OpBandWidthType
from common_func.ms_constant.str_constant import StrConstant

RdmaPayloadGroup = namedtuple("RdmaPayloadGroup", ("payload_cnt", "start_ns", "end_ns"))

OP_TIME_FIELDS = (
    OpAnalysisType.START_TIME,
    OpAnalysisType.ELAPSE_TIME,
    OpAnalysisType.TRANSIT_TIME,
    OpAnalysisType.WAIT_TIME,
    OpAnalysisType.SYNCHRONIZATION_TIME,
    OpAnalysisType.IDLE_TIME,
    OpAnalysisType.WAIT_TIME_RATIO,
    OpAnalysisType.SYNCHRONIZATION_TIME_RATIO,
)

OP_BANDWIDTH_FIELDS = (
    OpBandWidthType.TRANSIT_SIZE_MB,
    OpBandWidthType.TRANSIT_TIME_MS,
    OpBandWidthType.BANDWIDTH_GB_S,
    OpBandWidthType.LARGE_PACKET_RATIO,
    OpBandWidthType.SIZE_DISTRIBUTION,
)


@dataclass
class OpTaskBundle:
    """按 op 聚合的通信数据：op 侧字段(op_name/group_name/start/end) + 归属该 op 的 task 列表"""

    op_name: str = Constant.NA
    start: int = Constant.DEFAULT_VALUE
    end: int = Constant.DEFAULT_VALUE
    tasks: list = field(default_factory=list)
    group_name: str = Constant.NA


def merge_op_task(op_name_dict: dict, op_name: str, op_task) -> None:
    """把一个 op_task(OpTaskData) 合并进按 op_name 归组的 OpTaskBundle 字典"""
    bundle = op_name_dict.get(op_name)
    if bundle is None:
        bundle = OpTaskBundle(
            op_name=op_task.op_name,
            group_name=getattr(op_task, 'group_name', Constant.NA),
            start=op_task.start,
            end=op_task.end,
        )
        op_name_dict[op_name] = bundle
    else:
        bundle.start = min(bundle.start, op_task.start)
        bundle.end = max(bundle.end, op_task.end)
    bundle.tasks.extend(op_task.tasks)


class HcclAnalysisTool:
    """
    support hccl parse
    """

    MessageSizeThreshold = {
        StrConstant.RDMA: NumberConstant.RDMA_MESSAGE_SIZE_THRESHOLD,
        StrConstant.HCCS: NumberConstant.HCCS_MESSAGE_SIZE_THRESHOLD,
        StrConstant.PCIE: NumberConstant.PCIE_MESSAGE_SIZE_THRESHOLD,
        StrConstant.SIO: NumberConstant.SIO_MESSAGE_SIZE_THRESHOLD,
        StrConstant.UB: NumberConstant.UB_MESSAGE_SIZE_THRESHOLD,
    }

    @classmethod
    def get_value(cls: any, value: any, value_msg: str, non_negative: bool = False) -> float:
        """Convert value to a number; non_negative clamps negative sentinel values to 0."""
        if isinstance(value, (int, float)):
            if non_negative and value < 0:
                return 0
            return value
        if isinstance(value, str):
            logging.warning('%s is a string, not a int or float, please check', value_msg)
        if value is None:
            logging.warning('%s is a None value, please check', value_msg)
        return 0

    @staticmethod
    def is_transit_sdma_event(event) -> bool:
        return (
            event.hccl_name in StrConstant.SDMA_TRANSIT_ITEMS
            and event.transport_type == StrConstant.SDMA
            and event.link_type != StrConstant.ON_CHIP
        )

    @staticmethod
    def is_matrix_sdma_or_local_event(event) -> bool:
        return (
            event.transport_type in (StrConstant.SDMA, StrConstant.LOCAL)
            and event.hccl_name in StrConstant.SDMA_TRANSIT_ITEMS
        )

    @staticmethod
    def is_transit_ub_event(event) -> bool:
        return (
            event.hccl_name in StrConstant.UB_TRANSIT_ITEMS
            and event.transport_type in StrConstant.UB_TYPES
            and event.link_type in StrConstant.UB_TYPES
        )

    @staticmethod
    def is_rdma_payload_event(event) -> bool:
        return event.rdma_type == StrConstant.RDMA_SEND_PAYLOAD

    @staticmethod
    def parse_link_key(link_key: str) -> tuple:
        if not link_key:
            return None, None
        parts = link_key.split("-")
        if len(parts) != 2 or not all(parts):
            return None, None
        return parts[0], parts[1]

    @classmethod
    def calc_bandwidth_gb_s(cls, size_mb: float, time_ms: float) -> float:
        if time_ms is None or time_ms <= 0:
            return 0
        return round(
            (size_mb / NumberConstant.COMM_MB_TO_GB) / (time_ms / NumberConstant.CONVERSION_TIME),
            4,
        )

    @classmethod
    def find_consecutive_payload_tasks_count(cls: any, events: list, idx: int) -> int:
        count = 0
        while idx < len(events) and events[idx].rdma_type == StrConstant.RDMA_SEND_PAYLOAD:
            idx += 1
            count += 1
        return count

    @classmethod
    def _build_rdma_group(cls, events: list, idx: int, payload_cnt: int, rdma_transit_op_num: int):
        last_idx = idx + payload_cnt + rdma_transit_op_num - 2
        if payload_cnt <= 0 or last_idx >= len(events):
            return None
        first_ts = cls.get_value(events[idx].timestamp, 'timestamp')
        last_event = events[last_idx]
        last_ts = cls.get_value(last_event.timestamp, 'timestamp')
        last_dur = cls.get_value(last_event.duration, 'duration', non_negative=True)
        return RdmaPayloadGroup(payload_cnt, first_ts, max(first_ts, last_ts + last_dur))

    @classmethod
    def resolve_rdma_payload_span(cls, events: list, idx: int, rdma_transit_op_num: int) -> tuple:
        """Scan payload run once and return (resume_idx, RdmaPayloadGroup | None)."""
        payload_cnt = cls.find_consecutive_payload_tasks_count(events, idx)
        group = cls._build_rdma_group(events, idx, payload_cnt, rdma_transit_op_num)
        resume_idx = idx + payload_cnt if group is None else idx + payload_cnt + rdma_transit_op_num - 1
        return resume_idx, group

    @classmethod
    def _calc_group_size_and_time(cls, events: list, idx: int, group) -> tuple:
        saved_size = sum(
            cls.get_value(events[i].size, 'size', non_negative=True) for i in range(idx, idx + group.payload_cnt)
        )
        return saved_size / NumberConstant.COMM_BYTES_TO_MB, (group.end_ns - group.start_ns) / NumberConstant.NS_TO_MS

    @classmethod
    def resolve_rdma_bandwidth_span(cls, events: list, idx: int, rdma_transit_op_num: int, op_name: str) -> tuple:
        """Resolve an RDMA payload group for bandwidth stats; return (resume_idx, (size_mb, time_ms) | None)."""
        resume_idx, group = cls.resolve_rdma_payload_span(events, idx, rdma_transit_op_num)
        if group is None:
            logging.warning(
                "Bandwidth calculation abnormal. Index out of range, missing closure tasks. op_name:%s", op_name
            )
            return resume_idx, None
        return resume_idx, cls._calc_group_size_and_time(events, idx, group)

    @classmethod
    def get_rdma_transit_op_num(cls, op_name: str) -> int:
        lowered = (op_name or '').lower()
        if 'send' in lowered or 'receive' in lowered:
            return NumberConstant.RDMA_NO_BARRIER_TASK_NUM
        return NumberConstant.RDMA_WITH_BARRIER_TASK_NUM

    @staticmethod
    def group_tasks_by_plane(events: list) -> dict:
        task_dict = defaultdict(list)
        for task in events:
            task_dict[task.plane_id].append(task)
        return task_dict

    @classmethod
    def get_event_size_and_time(cls, event) -> tuple:
        size_mb = cls.get_value(event.size, "size", non_negative=True) / NumberConstant.COMM_BYTES_TO_MB
        time_ms = cls.get_value(event.duration, "duration", non_negative=True) / NumberConstant.NS_TO_MS
        return size_mb, time_ms

    @classmethod
    def init_dict(cls: any, keys: list) -> dict:
        return {key: 0 for key in keys}

    @classmethod
    def init_bandwidth_dict(cls) -> dict:
        dic = {}
        for trans_type in StrConstant.TRANSIT_TYPE:
            dic[trans_type] = cls.init_dict(OP_BANDWIDTH_FIELDS)
            dic[trans_type][OpBandWidthType.SIZE_DISTRIBUTION] = defaultdict(lambda: [0, 0])
        return dic

    @classmethod
    def update_time_ratio(cls: any, op_time_dict: dict, op_name: str) -> None:
        invalid = Constant.DEFAULT_INVALID_VALUE
        transit_time = op_time_dict.get(OpAnalysisType.TRANSIT_TIME)
        ratio_specs = (
            (OpAnalysisType.WAIT_TIME, OpAnalysisType.WAIT_TIME_RATIO, "Wait Time"),
            (OpAnalysisType.SYNCHRONIZATION_TIME, OpAnalysisType.SYNCHRONIZATION_TIME_RATIO, "Synchronization Time"),
        )
        for time_key, ratio_key, label in ratio_specs:
            metric_time = op_time_dict.get(time_key)
            if metric_time in (None, invalid) or transit_time in (None, invalid):
                # level0 未采集细分耗时，ratio 同样填默认无效值
                op_time_dict[ratio_key] = invalid
                continue
            try:
                op_time_dict[ratio_key] = round(metric_time / (metric_time + transit_time), 4)
            except ZeroDivisionError as err:
                logging.warning('%s Transit Time and %s is 0 %s', op_name, label, err)

    @classmethod
    def update_bandwidth_record(
        cls: any, bandwidth_dict: dict, bandwidth_info_type: str, size: float, dur: float
    ) -> None:
        bandwidth_dict[bandwidth_info_type][OpBandWidthType.TRANSIT_SIZE_MB] += size
        bandwidth_dict[bandwidth_info_type][OpBandWidthType.TRANSIT_TIME_MS] += dur
        bandwidth_dict[bandwidth_info_type][OpBandWidthType.SIZE_DISTRIBUTION][size][0] += 1
        bandwidth_dict[bandwidth_info_type][OpBandWidthType.SIZE_DISTRIBUTION][size][1] += dur

    @classmethod
    def combine_sdma_info(cls: any, bandwidth_dict: dict) -> None:
        sdma = bandwidth_dict[StrConstant.SDMA]
        for sub_type in (StrConstant.HCCS, StrConstant.PCIE, StrConstant.SIO):
            sdma[OpBandWidthType.TRANSIT_SIZE_MB] += bandwidth_dict[sub_type][OpBandWidthType.TRANSIT_SIZE_MB]
            sdma[OpBandWidthType.TRANSIT_TIME_MS] += bandwidth_dict[sub_type][OpBandWidthType.TRANSIT_TIME_MS]
        sdma[OpBandWidthType.BANDWIDTH_GB_S] = cls.calc_bandwidth_gb_s(
            sdma[OpBandWidthType.TRANSIT_SIZE_MB],
            sdma[OpBandWidthType.TRANSIT_TIME_MS],
        )

    @classmethod
    def analyze_bandwidth_info(cls: any, bandwidth_dict: dict, transport_type: str) -> None:
        record = bandwidth_dict[transport_type]
        record[OpBandWidthType.BANDWIDTH_GB_S] = cls.calc_bandwidth_gb_s(
            record[OpBandWidthType.TRANSIT_SIZE_MB],
            record[OpBandWidthType.TRANSIT_TIME_MS],
        )
        packet_num = 0
        large_packet_num = 0
        threshold = cls.MessageSizeThreshold.get(transport_type, 0)
        for size, size_info in record[OpBandWidthType.SIZE_DISTRIBUTION].items():
            if size > threshold:
                large_packet_num += size_info[0]
            packet_num += size_info[0]
        if packet_num > 0:
            record[OpBandWidthType.LARGE_PACKET_RATIO] = round(large_packet_num / packet_num, 4)

    @classmethod
    def is_valid_link(cls: any, event) -> bool:
        local_rank = event.local_rank
        remote_rank = event.remote_rank
        if not isinstance(local_rank, int) or not isinstance(remote_rank, int):
            return False
        src_rank_valid = 0 <= local_rank != Constant.ILLEGAL_RANK
        dst_rank_valid = remote_rank >= 0
        return src_rank_valid and dst_rank_valid
