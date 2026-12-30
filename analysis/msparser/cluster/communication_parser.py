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
from decimal import Decimal
from decimal import InvalidOperation

from common_func.constant import Constant
from common_func.info_conf_reader import InfoConfReader
from common_func.ms_constant.number_constant import NumberConstant
from common_func.ms_constant.str_constant import OpAnalysisType
from common_func.ms_constant.str_constant import OpBandWidthType
from common_func.ms_constant.str_constant import StrConstant
from common_func.msprof_exception import ProfException
from common_func.msprof_object import CustomizedNamedtupleFactory
from common_func.section_calculator import SectionCalculator
from msparser.cluster.meta_parser import HcclAnalysisTool
from msparser.cluster.meta_parser import OP_TIME_FIELDS
from profiling_bean.db_dto.time_section_dto import TimeSectionDto

_TimeSection = CustomizedNamedtupleFactory.generate_named_tuple_from_dto(TimeSectionDto, [])


class CommunicationParser:
    """
    single-device communication data parser
    """

    _USTONS_DEC = Decimal(NumberConstant.USTONS)
    _US_QUANTIZE = Decimal('0.000')

    def __init__(self: any, events_data, is_level0: bool = False, is_local_time: bool = False) -> None:
        self.op_events_dict = events_data
        self.op_info = {}
        self.is_level0 = is_level0
        self.is_local_time = is_local_time

    @staticmethod
    def combine_size_distribution(part_dist_dict: dict, total_dist_dict: dict):
        for size, size_info in part_dist_dict.items():
            total_dist_dict[size][0] += size_info[0]
            total_dist_dict[size][1] += size_info[1]

    @staticmethod
    def combine_ops_time_info(part_dict: dict, total_dict: dict, finalize: bool = True):
        no_accumulative_list = (
            OpAnalysisType.WAIT_TIME_RATIO,
            OpAnalysisType.SYNCHRONIZATION_TIME_RATIO,
            OpAnalysisType.START_TIME,
        )
        invalid = Constant.DEFAULT_INVALID_VALUE
        for key, value in part_dict.items():
            if key in no_accumulative_list:
                continue
            total_value = total_dict.get(key)
            if total_value is None or total_value == invalid:
                # 汇总值已不可用，后续有效值不再累加
                continue
            if value is None or value == invalid:
                # level0 未采集该指标，汇总值同样填默认无效值
                total_dict[key] = invalid
                continue
            total_dict[key] += value
        if finalize:
            HcclAnalysisTool.update_time_ratio(total_dict, StrConstant.TOTAL)

    @staticmethod
    def get_communication_bandwidth_info_type(event):
        """
        只适用于transport_type为SDMA且event.name为"Memcpy"，"Reduce_Inline"，
        对应communication.json里面的"Communication Bandwidth Info"的key值，目前有6种：HCCS，PCIE，SIO，SDMA，RDMA，UB，
        其中，SDMA的数据为PCIE, HCCS, SIO的和；UB单独统计，不并入SDMA
        """
        if event.link_type == StrConstant.HCCS_SW:
            return StrConstant.HCCS  # HCCS_SW, 特殊的HCCS
        if event.link_type in (StrConstant.PCIE, StrConstant.HCCS, StrConstant.SIO):
            return event.link_type
        return StrConstant.SDMA  # 如果link_type上报了RESERVED或者出现INVALID_TYPE，归为SDMA

    @staticmethod
    def _finalize_bandwidth_info(total_dict: dict) -> None:
        for transport_type in StrConstant.TRANSIT_TYPE:
            if transport_type == StrConstant.SDMA:
                sdma = total_dict[StrConstant.SDMA]
                sdma[OpBandWidthType.BANDWIDTH_GB_S] = HcclAnalysisTool.calc_bandwidth_gb_s(
                    sdma[OpBandWidthType.TRANSIT_SIZE_MB],
                    sdma[OpBandWidthType.TRANSIT_TIME_MS],
                )
            else:
                HcclAnalysisTool.analyze_bandwidth_info(total_dict, transport_type)

    def run(self: any) -> dict:
        self.parse()
        self.combine()
        return self.op_info

    def parse(self):
        self.op_info = {}
        for hccl_name, bundle in self.op_events_dict.items():
            self.parse_ops(bundle, hccl_name)
        if not self.op_info:
            logging.error("Fail to get op_info in Communication Parser")
            raise ProfException(ProfException.PROF_INVALID_DATA_ERROR)

    def parse_ops(self: any, bundle, hccl_name: str) -> None:
        """
        time and link info parser for every hccl operator
        """
        if not bundle.tasks:
            if not self.is_level0:
                logging.error("Fail to get events info for %s, communication parser is interrupted", hccl_name)
                raise ProfException(ProfException.PROF_INVALID_DATA_ERROR)
            # level0 未采集 task 明细，只输出算子级时间信息
            self.op_info[hccl_name] = {
                StrConstant.COMMUNICATION_TIME_INFO: self._op_level_time_info(bundle),
                StrConstant.COMMUNICATION_BANDWIDTH_INFO: {},
            }
            return
        op_duration = max(0, bundle.end - bundle.start)
        time_info = self.op_time_parser(bundle.tasks, bundle.op_name, op_duration, bundle.start)
        time_info[OpAnalysisType.START_TIME] = self._format_start_time(bundle.start)
        # choose all stream for Bandwidth analysis parser
        bw_info = self.op_bandwidth_parser(bundle.tasks, bundle.op_name)
        self.op_info[hccl_name] = {
            StrConstant.COMMUNICATION_TIME_INFO: time_info,
            StrConstant.COMMUNICATION_BANDWIDTH_INFO: bw_info,
        }

    def _format_start_time(self, start_ns) -> float:
        if start_ns is None:
            return 0.0
        try:
            if self.is_local_time:
                return float((Decimal(str(start_ns)) / self._USTONS_DEC).quantize(self._US_QUANTIZE))
            return float(InfoConfReader().trans_into_local_time(start_ns))
        except (InvalidOperation, ValueError, TypeError):
            logging.warning("Invalid op start timestamp %r; defaulting Start Timestamp(us) to 0.0.", start_ns)
            return 0.0

    def _op_level_time_info(self, bundle) -> dict:
        """level0 只有算子级数据，细分耗时和 ratio 无采集来源，填默认无效值 -1"""
        time_info = {key: Constant.DEFAULT_INVALID_VALUE for key in OP_TIME_FIELDS}
        time_info[OpAnalysisType.START_TIME] = self._format_start_time(bundle.start)
        time_info[OpAnalysisType.ELAPSE_TIME] = max(0, bundle.end - bundle.start) / NumberConstant.NS_TO_MS
        return time_info

    def combine(self):
        """
        conclude all hccl ops to 'total ops' in O(N + M)
        """
        total_dict = {}
        for hccl_name, op_dict in self.op_info.items():
            if hccl_name == StrConstant.TOTAL:
                continue
            self.combine_ops_info(op_dict, total_dict, finalize=False)
        time_dict = total_dict.get(StrConstant.COMMUNICATION_TIME_INFO)
        if time_dict:
            HcclAnalysisTool.update_time_ratio(time_dict, StrConstant.TOTAL)
        bw_dict = total_dict.get(StrConstant.COMMUNICATION_BANDWIDTH_INFO)
        if bw_dict:
            self._finalize_bandwidth_info(bw_dict)
        self.op_info[StrConstant.TOTAL] = total_dict

    def combine_ops_info(self, rank_dict: dict, total_ops_dict: dict, finalize: bool = True):
        for com_info, com_info_dict in rank_dict.items():
            if com_info == StrConstant.COMMUNICATION_TIME_INFO:
                if com_info not in total_ops_dict:
                    total_ops_dict[com_info] = HcclAnalysisTool.init_dict(OP_TIME_FIELDS)
                self.combine_ops_time_info(com_info_dict, total_ops_dict[com_info], finalize=finalize)
            elif com_info == StrConstant.COMMUNICATION_BANDWIDTH_INFO:
                if not com_info_dict:
                    # level0 无带宽数据，保持空字典
                    total_ops_dict.setdefault(com_info, {})
                    continue
                if not total_ops_dict.get(com_info):
                    total_ops_dict[com_info] = HcclAnalysisTool.init_bandwidth_dict()
                self.combine_ops_bandwidth_info(com_info_dict, total_ops_dict[com_info], finalize=finalize)

    def combine_ops_bandwidth_info(self: any, part_dict: dict, total_dict: dict, finalize: bool = True) -> None:
        add_list = (OpBandWidthType.TRANSIT_TIME_MS, OpBandWidthType.TRANSIT_SIZE_MB)
        for transport_type, part_transport_dict in part_dict.items():
            for bandwidth_msg, value in part_transport_dict.items():
                if bandwidth_msg in add_list:
                    total_dict[transport_type][bandwidth_msg] += value
                elif bandwidth_msg == OpBandWidthType.SIZE_DISTRIBUTION:
                    self.combine_size_distribution(value, total_dict[transport_type][bandwidth_msg])
        if finalize:
            self._finalize_bandwidth_info(total_dict)

    def op_time_parser(self: any, events: list, op_name: str, duration: int, window_start=None) -> dict:
        """
        Parse communication time by a wall-clock one-drop partition of the master-stream slices:
        - any instant covered by a transit slice (SDMA/UB memcpy, RDMA payload span) counts as transit;
        - otherwise an instant covered by a Notify_Wait counts as wait;
        - wait before the first transit is also reported separately as synchronization;
        - idle is elapse minus transit and wait, so transit + wait + idle == elapse.
        A task is attributed to this op when its end time falls inside the op window, so a busy slice
        may start before the window opens; only the part inside the window counts for this op.
        """
        op_time_dict = HcclAnalysisTool.init_dict(OP_TIME_FIELDS)
        master_events = [event for event in events if event.is_master == 1]
        if not master_events:
            logging.error("Fail to get master events info, communication parser is interrupted")
            raise ProfException(ProfException.PROF_INVALID_DATA_ERROR)
        duration = max(0, duration)
        rdma_transit_op_num = HcclAnalysisTool.get_rdma_transit_op_num(op_name)
        transit_sections = []
        wait_sections = []
        for plane_tasks in HcclAnalysisTool.group_tasks_by_plane(master_events).values():
            # keep the plane's original (logical) task order: RDMA payload-group detection depends on the
            # adjacency of consecutive payload tasks, so a timestamp reorder must not be applied here
            plane_transit, plane_wait = self._collect_plane_time_sections(plane_tasks, op_name, rdma_transit_op_num)
            transit_sections.extend(plane_transit)
            wait_sections.extend(plane_wait)
        elapse_ms = duration / NumberConstant.NS_TO_MS
        # 生产侧按"任务结束时间落在 op 窗口内即归属该 op"上报，wait/transit 切片可能开始于窗口之外。
        # busy 只统计落在 [window_start, window_end] 内的部分（窗外部分归相邻区间/前序 op），
        # 保证 transit + wait + idle == elapse 且 idle >= 0。无窗口信息时仍丢弃零时长与倒置区间。
        if window_start is not None:
            window_end = window_start + duration
            transit_sections = self._clip_sections_to_window(transit_sections, window_start, window_end)
            wait_sections = self._clip_sections_to_window(wait_sections, window_start, window_end)
        else:
            transit_sections = [s for s in transit_sections if s.end_time > s.start_time]
            wait_sections = [s for s in wait_sections if s.end_time > s.start_time]
        merged_transit = SectionCalculator.merge_continuous_intervals(transit_sections)
        merged_wait = SectionCalculator.merge_continuous_intervals(wait_sections)
        transit_ns = self._sections_duration_ns(merged_transit)
        op_time_dict[OpAnalysisType.TRANSIT_TIME] = transit_ns / NumberConstant.NS_TO_MS
        # one-drop rule: each wall-clock instant is owned by exactly one category. When any plane is in
        # transit (memcpy) at an instant, that instant counts as transit, so the wait time is the union of
        # Notify_Wait intervals with the transit-covered parts removed.
        effective_wait = self._subtract_sections(merged_wait, merged_transit)
        wait_ns = self._sections_duration_ns(effective_wait)
        op_time_dict[OpAnalysisType.WAIT_TIME] = wait_ns / NumberConstant.NS_TO_MS
        if merged_transit:
            first_transit = merged_transit[0].start_time
            sync_ns = sum(
                min(s.end_time, first_transit) - s.start_time for s in effective_wait if s.start_time < first_transit
            )
        else:
            sync_ns = wait_ns
        op_time_dict[OpAnalysisType.SYNCHRONIZATION_TIME] = sync_ns / NumberConstant.NS_TO_MS
        op_time_dict[OpAnalysisType.ELAPSE_TIME] = elapse_ms
        # merged_transit and effective_wait are strictly disjoint and partition the busy union.
        op_time_dict[OpAnalysisType.IDLE_TIME] = (duration - transit_ns - wait_ns) / NumberConstant.NS_TO_MS
        HcclAnalysisTool.update_time_ratio(op_time_dict, op_name)
        return op_time_dict

    def _collect_plane_time_sections(self, plane_tasks: list, op_name: str, rdma_transit_op_num: int) -> tuple:
        transit_sections = []
        wait_sections = []
        idx = 0
        while idx < len(plane_tasks):
            event = plane_tasks[idx]
            if HcclAnalysisTool.is_transit_sdma_event(event) or HcclAnalysisTool.is_transit_ub_event(event):
                transit_sections.append(self._make_event_time_section(event))
            elif HcclAnalysisTool.is_rdma_payload_event(event):
                idx, group = HcclAnalysisTool.resolve_rdma_payload_span(plane_tasks, idx, rdma_transit_op_num)
                if group is None:
                    logging.warning(
                        "Time calculation abnormal. Index out of range, missing closure tasks. op_name:%s", op_name
                    )
                elif group.end_ns > group.start_ns:
                    transit_sections.append(_TimeSection(start_time=group.start_ns, end_time=group.end_ns))
                continue
            elif event.hccl_name == StrConstant.NOTIFY_WAIT:
                wait_sections.append(self._make_event_time_section(event))
            idx += 1
        return transit_sections, wait_sections

    @staticmethod
    def _make_event_time_section(event):
        start_time = HcclAnalysisTool.get_value(event.timestamp, "timestamp")
        duration = HcclAnalysisTool.get_value(event.duration, "duration", non_negative=True)
        return _TimeSection(start_time=start_time, end_time=start_time + duration)

    @staticmethod
    def _sections_duration_ns(sections: list) -> float:
        return sum((item.end_time - item.start_time) for item in sections)

    @staticmethod
    def _clip_sections_to_window(sections: list, window_start, window_end) -> list:
        """Keep only the part of each section inside [window_start, window_end]; drop empty ones."""
        clipped = []
        for section in sections:
            start_time = max(section.start_time, window_start)
            end_time = min(section.end_time, window_end)
            if end_time > start_time:
                clipped.append(section.replace(start_time=start_time, end_time=end_time))
        return clipped

    @staticmethod
    def _subtract_sections(base_sections: list, remove_sections: list) -> list:
        """Keep the parts of base_sections not covered by remove_sections.

        Both inputs must be merged (sorted, non-overlapping) continuous intervals, in nanoseconds.
        Two pointers only move forward, so the scan is O(n + m).
        """
        if not remove_sections:
            return base_sections
        remaining = []
        remove_idx = 0
        n_remove = len(remove_sections)
        for section in base_sections:
            cursor = section.start_time
            while remove_idx < n_remove and remove_sections[remove_idx].end_time <= cursor:
                remove_idx += 1
            while remove_idx < n_remove and remove_sections[remove_idx].start_time < section.end_time:
                remove_section = remove_sections[remove_idx]
                if remove_section.start_time > cursor:
                    remaining.append(section.replace(start_time=cursor, end_time=remove_section.start_time))
                cursor = max(cursor, remove_section.end_time)
                if cursor >= section.end_time:
                    break
                remove_idx += 1
            if cursor < section.end_time:
                remaining.append(section.replace(start_time=cursor, end_time=section.end_time))
        return remaining

    def op_bandwidth_parser(self, events: list, op_name: str) -> dict:
        """
        Bandwidth info parser
        """
        op_bandwidth_dict = HcclAnalysisTool.init_bandwidth_dict()
        rdma_transit_op_num = HcclAnalysisTool.get_rdma_transit_op_num(op_name)
        for plane_id_tasks in HcclAnalysisTool.group_tasks_by_plane(events).values():
            idx = 0
            while idx < len(plane_id_tasks):
                event = plane_id_tasks[idx]
                if HcclAnalysisTool.is_transit_sdma_event(event):
                    self._update_event_bw(op_bandwidth_dict, event, self.get_communication_bandwidth_info_type(event))
                elif HcclAnalysisTool.is_transit_ub_event(event):
                    self._update_event_bw(op_bandwidth_dict, event, StrConstant.UB)
                elif HcclAnalysisTool.is_rdma_payload_event(event):
                    idx = self._calculate_rdma_bw(op_bandwidth_dict, plane_id_tasks, idx, rdma_transit_op_num, op_name)
                    continue
                idx += 1
        for transport_type in StrConstant.TRANSIT_TYPE:
            if transport_type == StrConstant.SDMA:
                HcclAnalysisTool.combine_sdma_info(op_bandwidth_dict)
            else:
                HcclAnalysisTool.analyze_bandwidth_info(op_bandwidth_dict, transport_type)
        return op_bandwidth_dict

    @staticmethod
    def _update_event_bw(op_bandwidth_dict: dict, event, bandwidth_info_type: str) -> None:
        size_mb, time_ms = HcclAnalysisTool.get_event_size_and_time(event)
        HcclAnalysisTool.update_bandwidth_record(op_bandwidth_dict, bandwidth_info_type, size_mb, time_ms)

    def _calculate_rdma_bw(self, op_bandwidth_dict, plane_id_tasks, idx, rdma_transit_op_num, op_name):
        event = plane_id_tasks[idx]
        resume_idx, span = HcclAnalysisTool.resolve_rdma_bandwidth_span(
            plane_id_tasks, idx, rdma_transit_op_num, op_name
        )
        if span is None:
            return resume_idx
        if event.transport_type != StrConstant.RDMA:
            logging.warning(
                "RDMA payload task has unexpected transport_type=%r in op %s; accounting under RDMA.",
                event.transport_type,
                op_name,
            )
        HcclAnalysisTool.update_bandwidth_record(op_bandwidth_dict, StrConstant.RDMA, span[0], span[1])
        return resume_idx
