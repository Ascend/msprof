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
"""
AscendC 自定义算子工程构建器（替代原 matmul_*_basic_api.sh 中的 cmake+make）。

生产可执行 demo 供 msprof 采集（直调自定义 kernel）。
支持增量构建（已构建则跳过 cmake 阶段，仅必要时重编）。
"""

import os
import subprocess


class AscendCBuildError(RuntimeError):
    pass


def build_demo(sample_dir: str, build_dir: str = "", log_file: str = "",
               arch: str = "dav-2201") -> str:
    """
    在 sample_dir 下 cmake+make 构建，返回 demo 可执行路径。
    - sample_dir: 含 CMakeLists.txt 的样例工程目录
    - build_dir: 默认 sample_dir/build
    - log_file: 构建日志输出（默认 build.log 于 build_dir）
    """
    if not os.path.isdir(sample_dir):
        raise AscendCBuildError(f"样例目录不存在: {sample_dir}")
    build_dir = build_dir or os.path.join(sample_dir, "build")
    log_file = log_file or os.path.join(build_dir, "build.log")
    demo = os.path.join(build_dir, "demo")

    # 已构建（demo 存在）则跳过 cmake/make（增量）
    if os.path.isfile(demo):
        return demo

    os.makedirs(build_dir, exist_ok=True)
    os.makedirs(os.path.dirname(log_file) or ".", exist_ok=True)
    with open(log_file, "w") as log:
        # 显式指定样例源目录（不依赖 build_dir 相对 .. 假设），支持任意 build_dir
        _run(["cmake", f"-DCMAKE_ASC_ARCHITECTURES={arch}", sample_dir],
             build_dir, log, "cmake")
        _run(["make", "-j"], build_dir, log, "make")
        # 生成输入数据（生成于 build_dir/input，demo 以 build_dir 为 cwd 运行时读取）
        gen_script = os.path.join(sample_dir, "scripts", "gen_data.py")
        if os.path.isfile(gen_script):
            _run(["python3", gen_script], build_dir, log, "gen_data")

    if not os.path.isfile(demo):
        raise AscendCBuildError(f"构建完成但 demo 缺失: {demo}；查看 {log_file}")
    return demo


def _run(cmd: list, cwd: str, log, stage: str):
    try:
        subprocess.run(cmd, cwd=cwd, stdout=log, stderr=subprocess.STDOUT, check=True)
    except subprocess.CalledProcessError as e:
        raise AscendCBuildError(f"{stage} 失败(exit={e.returncode}): {' '.join(cmd)}")
