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
"""交付件定位与诊断辅助。

采集产物目录结构（msprof / torch_npu.profiler 两种）：
- msprof:  ``<out>/PROF_*/mindstudio_profiler_output/*.csv``、``<out>/PROF_*/msprof_*.db``
- torch_npu.profiler: ``<out>/<hostname_pid_ts>_ascend_pt/PROF_*`` 或 ``ASCEND_PROFILER_OUTPUT``
"""

import glob
import json
import os
import sqlite3


def find_prof_container(path: str):
    """返回直接包含 PROF_* 的目录；兼容 torch_npu.profiler 的二级目录结构。

    校验方统一以 ``{prof_path}/PROF_*/...`` 定位交付件，因此这里返回 PROF_* 的父目录。
    """
    if not path or not os.path.isdir(path):
        return None
    if glob.glob(os.path.join(path, "PROF_*")):
        return path
    for sub_dir in sorted(glob.glob(os.path.join(path, "*"))):
        if os.path.isdir(sub_dir) and glob.glob(os.path.join(sub_dir, "PROF_*")):
            return sub_dir
    return None


def prof_dirs(prof_container: str) -> list:
    if not prof_container:
        return []
    return sorted(glob.glob(os.path.join(prof_container, "PROF_*")))


def output_dirs(prof_container: str) -> list:
    """mindstudio_profiler_output 目录列表（msprof 交付件所在处）。"""
    return sorted(glob.glob(os.path.join(prof_container, "PROF_*", "mindstudio_profiler_output")))


def db_paths(prof_container: str) -> list:
    return sorted(glob.glob(os.path.join(prof_container, "PROF_*", "msprof_*.db")))


def device_dir_names(prof_container: str) -> list:
    """采集产物中的 device_* 目录名（用于校验采集覆盖了哪些卡）。"""
    names = set()
    for prof_dir in prof_dirs(prof_container):
        for name in os.listdir(prof_dir):
            if name.startswith("device_"):
                names.add(name)
    return sorted(names)


def db_tables(db_path: str) -> set:
    try:
        conn = sqlite3.connect(f"file:{db_path}?mode=ro", uri=True)
    except sqlite3.Error:
        return set()
    try:
        rows = conn.execute("select name from sqlite_master where type='table' and name not like 'sqlite_%'")
        return {row[0] for row in rows}
    except sqlite3.Error:
        return set()
    finally:
        conn.close()


NETDEV_ERROR_SIGNATURES = (
    "Get NetDevStatsOriginalData data failed",
    "Format NetDevStats data error",
)


def netdev_only_missing(prof_container: str) -> bool:
    """是否「仅因 netdev 采集偶发落空」而缺交付件。

    判定需同时成立，避免掩盖真实回归：
    1) 存在 msprof_*.db 但缺少 NETDEV_STATS 表；
    2) 分析日志存在，且其中 [ERROR] 行全部来自 netdev 采集/格式化（无其它错误）。
    """
    if not prof_container:
        return False
    dbs = db_paths(prof_container)
    if not dbs:
        return False
    if any("NETDEV_STATS" in db_tables(db_path) for db_path in dbs):
        return False
    logs = sorted(glob.glob(os.path.join(prof_container, "PROF_*", "mindstudio_profiler_log", "msprof_analysis_*.log")))
    if not logs:
        return False
    for log_path in logs:
        try:
            with open(log_path, "r", encoding="utf-8", errors="ignore") as handle:
                text = handle.read()
        except OSError:
            continue
        for line in text.splitlines():
            if "[ERROR]" not in line:
                continue
            if not any(signature in line for signature in NETDEV_ERROR_SIGNATURES):
                return False
    return True


def dump_json(data, target_dir: str, name: str) -> str:
    os.makedirs(target_dir, exist_ok=True)
    path = os.path.join(target_dir, name)
    with open(path, "w", encoding="utf-8") as handle:
        json.dump(data, handle, ensure_ascii=False, indent=2)
    return path
