# -------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This file is part of the MindStudio project.
#
# MindStudio is licensed under Mulan PSL v2.
# You can use this software according to the terms and conditions of the Mulan PSL v2.
# You may obtain a copy of Mulan PSL v2 at:
#
#    http://license.coscl.org.cn/MulanPSL2
#
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
# EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
# MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
# See the Mulan PSL v2 for more details.
# -------------------------------------------------------------------------
"""用例共享的采集开关（单一来源，替代旧 shell 的 16 份重复开关串）。"""

# 训练场景全开关（旧 l0/l1 用例共用基线）
ALL_SWITCH_OPTS = (
    "--ascendcl=on --model-execution=on --runtime-api=on --task-time=on "
    "--ai-core=on --l2=on --aic-freq=100 --aicpu=on --sys-hardware-mem=on "
    "--sys-hardware-mem-freq=50 --sys-cpu-profiling=on --sys-cpu-freq=50 "
    "--sys-profiling=on --sys-sampling-freq=10 --sys-pid-profiling=on "
    "--sys-pid-sampling-freq=10 --sys-io-profiling=on --sys-io-sampling-freq=100 "
    "--sys-interconnection-profiling=on --sys-interconnection-freq=50 "
    "--dvpp-profiling=on --dvpp-freq=50"
)

# 系统级开关（--sys-devices=all：需全卡可见，配合 cards("all") 独占）
ALL_SYS_SWITCH_OPTS = (
    "--sys-period=10 --sys-devices=all --ai-core=on --aic-freq=100 "
    "--sys-hardware-mem=on --sys-hardware-mem-freq=50 --sys-cpu-profiling=on "
    "--sys-cpu-freq=50 --sys-profiling=on --sys-sampling-freq=10 "
    "--sys-pid-profiling=on --sys-pid-sampling-freq=10 --sys-io-profiling=on "
    "--sys-io-sampling-freq=100 --sys-interconnection-profiling=on "
    "--sys-interconnection-freq=50 --dvpp-profiling=on --dvpp-freq=50"
)

# AI Core 指标用例基线（mode/metric/llc 由参数追加）
AIC_METRICS_BASE_OPTS = (
    "--ascendcl=on --model-execution=on --runtime-api=on --task-time=on "
    "--ai-core=on --l2=on --aic-freq=100 --aicpu=on --sys-hardware-mem=on"
)

# 仅需 output 的默认采集（triton / acl_graph_and_triton* 场景）
DEFAULT_OPTS = ""

# DB-text 导出场景：采集一组常用开关，保证 mindstudio_profiler_output 下有可比的交付件集合
EXPORT_DB_TEXT_OPTS = (
    "--ascendcl=on --model-execution=on --runtime-api=on --task-time=on --ai-core=on --aicpu=on"
)

# level0 通信分析场景：仅采集通信大算子级信息（无 task 明细）
LEVEL0_COMM_ANALYZE_OPTS = "--task-time=l0"
