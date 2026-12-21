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
"""PTA 驱动的公共入口与单次运行的产物检查。"""

from pathlib import Path

from st_framework.collector import plog_profiling_errors
from st_framework.flows import collect_driver, python_script
from utils.db_check import DBManager
from utils.file_check import FileChecker
from utils.table_fields import TableFields

CORE_TABLES = (
    "AICORE_FREQ",
    "CANN_API",
    "ENUM_API_TYPE",
    "ENUM_HCCL_DATA_TYPE",
    "ENUM_HCCL_LINK_TYPE",
    "ENUM_HCCL_RDMA_TYPE",
    "ENUM_HCCL_TRANSPORT_TYPE",
    "ENUM_MODULE",
    "ENUM_MSTX_EVENT_TYPE",
    "HOST_INFO",
    "META_DATA",
    "NPU_INFO",
    "SESSION_TIME_INFO",
    "STRING_IDS",
    "TASK",
)
PROFILE_TABLES = CORE_TABLES + ("COMPUTE_TASK_INFO", "CONNECTION_IDS", "PYTORCH_API")
HOST_TABLES = PROFILE_TABLES + (
    "ENUM_MEMCPY_OPERATION",
    "CPU_USAGE",
    "HCCS",
    "HOST_MEM_USAGE",
    "NETDEV_STATS",
    "NIC",
    "PCIE",
    "ROCE",
    "STEP_TIME",
    "TASK_PMU_INFO",
)
MEMORY_TABLES = (
    "ACC_PMU",
    "HBM",
    "LLC",
    "MEMORY_RECORD",
    "NPU_MEM",
    "NPU_MODULE_MEM",
    "OP_MEMORY",
    "QOS",
    "SOC_BANDWIDTH_LEVEL",
)
TRACE_TABLES = HOST_TABLES + MEMORY_TABLES + ("MEMCPY_INFO",)


def run_pta(collector, lease, tmp_path, script, case_id, *args):
    """每个驱动在独立子进程内初始化 PTA，使用租约指定的可见卡。"""
    root = tmp_path / case_id
    cmd = python_script(collector, script, case_id, str(root), *args)
    result, _ = collect_driver(collector, lease, case_id, cmd, str(root))
    errors = plog_profiling_errors(result.plog)
    assert not errors, f"{result.plog}: {errors[:10]}"
    return root


def outputs(root, count=1):
    """返回所有本次解析结果。多 rank 和多窗口场景由调用者按内容关联。"""
    folders = sorted(Path(root).rglob("*_ascend_pt/ASCEND_PROFILER_OUTPUT"))
    assert len(folders) == count, f"{root}: expected {count} PTA outputs, got {folders}"
    for folder in folders:
        logs = list((folder.parent / "logs").glob("*.log"))
        assert logs, f"{folder.parent}: missing profiler logs"
        for log in logs:
            FileChecker.check_file_for_keyword(str(log), "error")
    return folders


def check_fields(db, fields):
    """校验每张表及其字段顺序。监控库使用独立的字段定义。"""
    FileChecker.check_file_exists(str(db))
    missing = set(fields).difference(DBManager.fetch_all_table_names(str(db)))
    assert not missing, f"{db}: missing tables {sorted(missing)}"
    for table, expected in fields.items():
        assert expected, f"Missing field specification for {table}"
        actual = DBManager.fetch_all_field_name_in_table(str(db), table)
        assert actual == expected, f"{db}: {table} expected {expected}, got {actual}"


def check_db(output, tables, rank=None):
    """检查单次采集或指定 rank 的 PTA 数据库。"""
    suffix = "" if rank is None else f"_{rank}"
    db = str(Path(output) / f"ascend_pytorch_profiler{suffix}.db")
    check_fields(db, {table: TableFields.get_fields(table) for table in tables})
    return db
