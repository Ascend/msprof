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
import multiprocessing
import os

from common_func.common import call_sys_exit
from common_func.common import print_info
from common_func.cpp_pipeline_decision import CppPipelineDecisionRequest
from common_func.cpp_pipeline_decision import decide_cpp_pipeline
from common_func.msprof_common import prepare_log
from common_func.msprof_exception import ProfException
from msconfig.cpp_pipeline_capability_config import PipelineCommand
from msinterface import msprof_c_interface

FILE_NAME = os.path.basename(__file__)


class CppPipelineRunner:
    """Translate an approved request to the native parser.run_pipeline interface."""

    def run(self, request: CppPipelineDecisionRequest) -> None:
        """Isolate native context per collection and propagate execution failure."""
        process = multiprocessing.Process(target=self._run, args=(request,))
        process.start()
        try:
            process.join()
        except KeyboardInterrupt:
            process.terminate()
            process.join()
            raise
        if process.exitcode != 0:
            raise ProfException(
                ProfException.PROF_INVALID_DATA_ERROR,
                "Full C pipeline failed for %s (process exit code %s)." % (request.collection_path, process.exitcode),
            )

    def _run(self, request: CppPipelineDecisionRequest) -> None:
        flags = 0
        if request.host_path and not self._has_sqlite_data(request.host_path):
            flags |= msprof_c_interface.MSPROF_PIPELINE_CANN_TRACE
        if request.device_paths and not all(self._has_sqlite_data(path) for path in request.device_paths):
            flags |= msprof_c_interface.MSPROF_PIPELINE_DEVICE_DATA
        if request.command == PipelineCommand.EXPORT:
            # "all" 一次产出 timeline 与 summary，db 由下方统一 db 缺失判断补充。
            flags |= {
                "db": msprof_c_interface.MSPROF_PIPELINE_DB,
                "timeline": msprof_c_interface.MSPROF_PIPELINE_TIMELINE,
                "summary": msprof_c_interface.MSPROF_PIPELINE_SUMMARY,
                "all": msprof_c_interface.MSPROF_PIPELINE_TIMELINE | msprof_c_interface.MSPROF_PIPELINE_SUMMARY,
            }[request.command_type]
        if not self._has_unified_db(request.collection_path):
            flags |= msprof_c_interface.MSPROF_PIPELINE_DB
        if flags == 0:
            logging.info("Skip C pipeline: SQLite data and unified DB already exist for %s.", request.collection_path)
            return
        # DeviceContext consumes the parent PROF directory of this result path.
        device_path = request.device_paths[0] if request.device_paths else None
        status = msprof_c_interface.run_pipeline(
            request.collection_path,
            flags,
            request.host_path or None,
            device_path,
            request.reports_path or None,
        )
        if status != msprof_c_interface.MSPROF_OK:
            exit_code = (
                status
                if isinstance(status, int) and not isinstance(status, bool) and 1 <= status <= 125
                else msprof_c_interface.MSPROF_ERROR
            )
            call_sys_exit(exit_code)

    @staticmethod
    def _has_unified_db(collection_path: str) -> bool:
        """Match exported msprof_*.db files directly under the collection directory."""
        if not os.path.isdir(collection_path):
            return False
        with os.scandir(collection_path) as entries:
            return any(
                entry.name.startswith("msprof_") and entry.name.endswith(".db") and entry.is_file() for entry in entries
            )

    @staticmethod
    def _has_sqlite_data(result_path: str) -> bool:
        """Treat existing intermediate database files as parsed data."""
        sqlite_path = os.path.join(result_path, "sqlite")
        if not os.path.isdir(sqlite_path):
            return False
        with os.scandir(sqlite_path) as entries:
            return any(entry.name.endswith(".db") and entry.is_file() for entry in entries)


def _prepare_decision_log(result_path: str) -> None:
    if not result_path:
        return
    try:
        # Reuse one existing result log for the collection-wide decision.
        prepare_log(result_path)
    except (OSError, ProfException) as err:
        if logging.getLogger().hasHandlers():
            logging.warning("Skip decision log initialization for %s: %s", result_path, err)


def try_full_cpp_pipeline(request: CppPipelineDecisionRequest) -> bool:
    """Return False only for preflight rejection; raise on native execution failure."""
    result_path = request.host_path or (request.device_paths[0] if request.device_paths else "")
    _prepare_decision_log(result_path)
    decision = decide_cpp_pipeline(request)
    if not decision.can_run_in_cpp:
        reason_codes = ",".join(issue.reason_code for issue in decision.issues) or "unknown"
        reasons = "; ".join(
            "%s: %s details=%s" % (issue.reason_code, issue.message, dict(issue.details)) for issue in decision.issues
        )
        message = "Full C pipeline is unavailable for %s; fall back to the existing flow: %s" % (
            request.collection_path,
            reasons,
        )
        logging.info(message)
        print_info(FILE_NAME, "Full C pipeline is unavailable (%s); fall back to the existing flow." % reason_codes)
        return False
    logging.info("Run full C pipeline for %s.", request.collection_path)
    print_info(FILE_NAME, "Run full C pipeline.")
    try:
        CppPipelineRunner().run(request)
    except (OSError, ProfException):
        logging.exception("Full C pipeline failed for %s.", request.collection_path)
        raise
    logging.info("Full C pipeline completed for %s.", request.collection_path)
    print_info(FILE_NAME, "Full C pipeline completed.")
    return True
