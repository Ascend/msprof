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

import logging
import os
from dataclasses import dataclass
from decimal import Decimal
from typing import Optional

from common_func.common import print_msg
from common_func.constant import Constant
from common_func.db_name_constant import DBNameConstant
from common_func.info_conf_reader import InfoConfReader
from common_func.ms_constant.number_constant import NumberConstant
from common_func.msprof_exception import ProfException
from common_func.path_manager import PathManager
from msmodel.cluster_info.communication_model import CommunicationModel
from msmodel.cluster_info.msprof_communication_model import MsprofCommunicationModel
from msparser.cluster.meta_parser import merge_op_task


@dataclass(frozen=True)
class DeviceCommDataset:
    """Communication dataset scoped to a single device directory."""

    is_level0: bool
    op_bundles: dict
    is_local_time: bool = False

    def build_op_group_map(self) -> dict:
        return {op_key: (bundle.op_name, bundle.group_name) for op_key, bundle in self.op_bundles.items()}


def _build_op_bundles(op_task_map: dict) -> dict:
    op_bundles = {}
    for op_task in op_task_map.values():
        op_key = f"{op_task.op_name}@{op_task.group_name}"
        merge_op_task(op_bundles, op_key, op_task)
    return op_bundles


def _get_local_collect_start_ns() -> int:
    """Convert local collection start time (us) to nanoseconds, or 0 if unavailable."""
    start_ts, _ = InfoConfReader().get_collect_time()
    if not start_ts or start_ts == Constant.NA:
        return 0
    try:
        ns_val = int(Decimal(str(start_ts)) * Decimal(NumberConstant.USTONS))
    except (ArithmeticError, ValueError, TypeError):
        logging.warning("Invalid collection start timestamp %r; defaulting lower bound to 0.", start_ts)
        return 0
    return max(0, ns_val)


def _load_from_msprof_db(msprof_db_path: str, device_path: str, is_level0: bool) -> Optional[DeviceCommDataset]:
    with MsprofCommunicationModel(msprof_db_path) as model:
        if not model.has_required_tables(is_level0=is_level0):
            return None
        raw_dev = InfoConfReader().get_device_id()
        if not raw_dev.isdigit():
            logging.warning(
                "Invalid device id %r for %s; skipping %s.",
                raw_dev,
                device_path,
                os.path.basename(msprof_db_path),
            )
            return None
        conditions = {
            'iter_start': _get_local_collect_start_ns(),
            'iter_end': NumberConstant.DEFAULT_END_TIME,
            'device_id': int(raw_dev),
        }
        op_task_map = model.get_all_ops_from_db(conditions) if is_level0 else model.get_all_events_from_db(conditions)
        if not op_task_map:
            raise ProfException(ProfException.PROF_INVALID_DATA_ERROR)
        return DeviceCommDataset(
            is_level0=is_level0,
            op_bundles=_build_op_bundles(op_task_map),
            is_local_time=True,
        )


def _load_from_single_device_db(device_path: str, is_level0: bool) -> DeviceCommDataset:
    with CommunicationModel(device_path) as model:
        start_ts, _ = InfoConfReader().get_collect_time()
        start_time_raw_timestamp = InfoConfReader().trans_from_local_time_into_dev_raw_time(start_ts)
        conditions = {
            'iter_start': start_time_raw_timestamp,
            'iter_end': NumberConstant.DEFAULT_END_TIME,
        }
        op_task_map = model.get_all_ops_from_db(conditions) if is_level0 else model.get_all_events_from_db(conditions)
        if not op_task_map:
            data_name = "hccl ops" if is_level0 else "hccl events"
            print_msg(
                f"Fail to get {data_name}, please check {DBNameConstant.DB_HCCL_SINGLE_DEVICE} from {device_path}"
            )
            raise ProfException(ProfException.PROF_INVALID_DATA_ERROR)
        op_bundles = _build_op_bundles(op_task_map)

    return DeviceCommDataset(
        is_level0=is_level0,
        op_bundles=op_bundles,
        is_local_time=False,
    )


def load_device_dataset(
    device_path: str,
    is_level0: bool,
    prof_dir: str = None,
) -> Optional[DeviceCommDataset]:
    """Load device communication dataset (msprof_*.db first, hccl_single_device.db fallback)."""
    resolved_prof_dir = prof_dir or os.path.realpath(os.path.join(device_path, '..'))
    msprof_db_path = PathManager.get_msprof_db_path(resolved_prof_dir)
    has_single_db = os.path.exists(PathManager.get_db_path(device_path, DBNameConstant.DB_HCCL_SINGLE_DEVICE))
    if msprof_db_path:
        msprof_db_name = os.path.basename(msprof_db_path)
        try:
            dataset = _load_from_msprof_db(msprof_db_path, device_path, is_level0)
            if dataset is not None:
                return dataset
            fallback_reason = "is unusable"
        except ProfException as err:
            if err.code != ProfException.PROF_INVALID_DATA_ERROR:
                raise
            if not has_single_db:
                data_name = "hccl ops" if is_level0 else "hccl events"
                print_msg(f"Fail to get {data_name}, please check {msprof_db_name} from {resolved_prof_dir}")
                raise
            fallback_reason = f"failed (code={err.code})"
        if has_single_db:
            logging.warning(
                "Falling back to %s for %s because %s %s.",
                DBNameConstant.DB_HCCL_SINGLE_DEVICE,
                device_path,
                msprof_db_name,
                fallback_reason,
            )
    if not has_single_db:
        return None
    return _load_from_single_device_db(device_path, is_level0)
