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

from dataclasses import dataclass
from typing import FrozenSet, Mapping, Optional, Tuple

from profiling_bean.prof_enum.chip_model import ChipModel
from profiling_bean.prof_enum.data_tag import DataTag


class PipelineCommand:
    EXPORT = "export"
    IMPORT = "import"


class PipelineFeature:
    CLEAR_RAW_DATA = "clear_raw_data"
    PARTIAL_EXPORT = "partial_export"
    REPORTS_FILTER = "reports_filter"


class DataPosition:
    HOST = "host"
    DEVICE = "device"


FEATURE_REASON_CODES = {
    PipelineFeature.CLEAR_RAW_DATA: "CLEAR_UNSUPPORTED",
    PipelineFeature.PARTIAL_EXPORT: "EXPORT_SELECTION_UNSUPPORTED",
    PipelineFeature.REPORTS_FILTER: "REPORTS_FILTER_UNSUPPORTED",
}


@dataclass(frozen=True)
class CommandCapability:
    supported_formats: FrozenSet[Optional[str]]
    applicable_features: FrozenSet[str]
    supported_features: FrozenSet[str]


@dataclass(frozen=True)
class CapabilityRegistry:
    version: str
    command_capabilities: Mapping[Tuple[str, Optional[str]], CommandCapability]
    supported_tags_by_chip: Mapping[ChipModel, Mapping[str, FrozenSet[str]]]


TIMELINE_SUMMARY_FEATURES = frozenset({PipelineFeature.CLEAR_RAW_DATA, PipelineFeature.PARTIAL_EXPORT})
# 会产出 timeline 文件的导出命令额外支持 reports 过滤；timeline json 切片在 C 导出后由 Python
# 侧完成（见 msprof_export.ExportCommand._finish_cpp_output），不构成 C 流水线的准入限制。
TIMELINE_FEATURES = TIMELINE_SUMMARY_FEATURES | frozenset({PipelineFeature.REPORTS_FILTER})

# 仅声明 C 支持的命令选项，参数合法性由 Python 入口校验。
COMMAND_CAPABILITIES = {
    (PipelineCommand.EXPORT, "timeline"): CommandCapability(
        supported_formats=frozenset({None}),
        applicable_features=TIMELINE_FEATURES,
        supported_features=frozenset({PipelineFeature.REPORTS_FILTER}),
    ),
    (PipelineCommand.EXPORT, "summary"): CommandCapability(
        supported_formats=frozenset({"csv"}),
        applicable_features=TIMELINE_SUMMARY_FEATURES,
        supported_features=frozenset(),
    ),
    (PipelineCommand.EXPORT, "all"): CommandCapability(
        # all 一次产出 timeline、summary 与 db，是 timeline 与 summary 的合并导出。
        # summary 的适用特征被 timeline 覆盖、实际支持特征为空集，故合并后
        # 适用/支持特征与 timeline 完全一致，唯一差异是 summary 恒为 csv：
        # --format 仅为兼容保留，不参与选择，因此这里只声明 csv。
        supported_formats=frozenset({"csv"}),
        applicable_features=TIMELINE_FEATURES,
        supported_features=frozenset({PipelineFeature.REPORTS_FILTER}),
    ),
    (PipelineCommand.EXPORT, "db"): CommandCapability(
        supported_formats=frozenset({None}),
        applicable_features=frozenset(),
        supported_features=frozenset(),
    ),
    (PipelineCommand.IMPORT, None): CommandCapability(
        supported_formats=frozenset({None}),
        applicable_features=frozenset(),
        supported_features=frozenset(),
    ),
}

# Match enabled TreeBuildEventTypes/LookupEventTypes and HostTraceWorker dumpers.
# STATIC_OP_MEM remains disabled in both native entry points.
HOST_FTRACE_TAG = "HOST_FTRACE"
HOST_PMU_TAG = "HOST_PMU"
# host 系统采样数据：host 解析阶段由 C++ parser 直接落中间库
HOST_NETWORK_USAGE_TAG = "HOST_NETWORK_USAGE"
HOST_SYSCALL_TAG = "HOST_SYSCALL"
HOST_PTHREAD_TAG = "HOST_PTHREAD"

V4_HOST_TAGS = frozenset(
    {
        HOST_FTRACE_TAG,
        HOST_PMU_TAG,
        HOST_NETWORK_USAGE_TAG,
        HOST_SYSCALL_TAG,
        HOST_PTHREAD_TAG,
        DataTag.API_EVENT.name,
        DataTag.HASH_DICT.name,
        DataTag.TASK_TRACK.name,
        DataTag.MEMCPY_INFO.name,
        DataTag.HCCL_INFO.name,
        DataTag.TENSOR_ADD_INFO.name,
        DataTag.FUSION_ADD_INFO.name,
        DataTag.GRAPH_ADD_INFO.name,
        DataTag.NODE_BASIC_INFO.name,
        DataTag.NODE_ATTR_INFO.name,
        DataTag.CTX_ID.name,
        DataTag.HCCL_OP_INFO.name,
        DataTag.DPU_TASK_TRACK.name,
        DataTag.DPU_HCCL_TRACK.name,
        DataTag.GE_LOGIC_STREAM_INFO.name,
        DataTag.RUNTIME_OP_INFO.name,
        DataTag.CAPTURE_STREAM_INFO.name,
        DataTag.MC2_COMM_INFO.name,
        DataTag.STREAM_EXPAND.name,
        DataTag.CCU_TASK.name,
        DataTag.CCU_WAIT_SIGNAL.name,
        DataTag.CCU_GROUP.name,
        DataTag.MEMORY_OP.name,
    }
)

V4_DEVICE_TAGS = frozenset(
    {
        DataTag.STARS_LOG.name,
        DataTag.FFTS_PMU.name,
        DataTag.TS_TRACK.name,
        DataTag.AICPU_ADD_INFO.name,
        DataTag.LPM_INFO.name,
        DataTag.LLC.name,
        DataTag.SOC_PMU.name,
        DataTag.L2CACHE.name,
        DataTag.PCIE.name,
        DataTag.DVPP.name,
        DataTag.HBM.name,
        DataTag.NETDEV_STATS.name,
        DataTag.QOS.name,
        DataTag.SOC_PROFILER.name,
        DataTag.NPU_MEM.name,
        DataTag.NPU_MODULE_MEM.name,
    }
)

V6_HOST_TAGS = frozenset(
    {
        HOST_FTRACE_TAG,
        HOST_PMU_TAG,
        HOST_NETWORK_USAGE_TAG,
        HOST_SYSCALL_TAG,
        HOST_PTHREAD_TAG,
        DataTag.API_EVENT.name,
        DataTag.HASH_DICT.name,
        DataTag.TASK_TRACK.name,
        DataTag.MEMCPY_INFO.name,
        DataTag.HCCL_INFO.name,
        DataTag.TENSOR_ADD_INFO.name,
        DataTag.FUSION_ADD_INFO.name,
        DataTag.GRAPH_ADD_INFO.name,
        DataTag.NODE_BASIC_INFO.name,
        DataTag.NODE_ATTR_INFO.name,
        DataTag.CTX_ID.name,
        DataTag.HCCL_OP_INFO.name,
        DataTag.DPU_TASK_TRACK.name,
        DataTag.DPU_HCCL_TRACK.name,
        DataTag.GE_LOGIC_STREAM_INFO.name,
        DataTag.RUNTIME_OP_INFO.name,
        DataTag.CAPTURE_STREAM_INFO.name,
        DataTag.MC2_COMM_INFO.name,
        DataTag.STREAM_EXPAND.name,
        DataTag.CCU_TASK.name,
        DataTag.CCU_WAIT_SIGNAL.name,
        DataTag.CCU_GROUP.name,
        DataTag.MEMORY_OP.name,
    }
)


V6_DEVICE_TAGS = frozenset(
    {
        DataTag.STARS_LOG.name,
        DataTag.FFTS_PMU.name,
        DataTag.FREQ.name,
        DataTag.AICPU_ADD_INFO.name,
        DataTag.UB.name,
        DataTag.LLC.name,
        DataTag.SOC_PMU.name,
        DataTag.L2CACHE.name,
        DataTag.PCIE.name,
        DataTag.DVPP.name,
        DataTag.HBM.name,
        DataTag.CCU_MISSION.name,
        DataTag.CCU_CHANNEL.name,
        DataTag.SOC_PROFILER.name,
        DataTag.NPU_MEM.name,
        DataTag.NPU_MODULE_MEM.name,
        DataTag.TS_TRACK.name,
    }
)

# 当前全 C 流程仅放行 V4/V6_1_0，其他芯片待对应 SO 能力交付后再补充注册。
DEFAULT_CAPABILITY_REGISTRY = CapabilityRegistry(
    version="1.0",
    command_capabilities=COMMAND_CAPABILITIES,
    supported_tags_by_chip={
        ChipModel.CHIP_V4_1_0: {DataPosition.HOST: V4_HOST_TAGS, DataPosition.DEVICE: V4_DEVICE_TAGS},
        ChipModel.CHIP_V6_1_0: {DataPosition.HOST: V6_HOST_TAGS, DataPosition.DEVICE: V6_DEVICE_TAGS},
    },
)
