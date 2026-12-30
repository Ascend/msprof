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
import os
import shutil

from analyzer.base_communication_analyzer import analyze_prof_dir
from analyzer.base_communication_analyzer import run_for_collection
from analyzer.communication_analyzer import CommunicationAnalyzer
from analyzer.communication_matrix_analyzer import CommunicationMatrixAnalyzer
from common_func.common import warn
from common_func.file_manager import check_dir_writable
from common_func.msprof_common import get_path_dir
from common_func.path_manager import PathManager


class AnalyzeCommand:
    """
    The class for handle analyze command.
    """

    FILE_NAME = os.path.basename(__file__)
    ANALYZE_HANDLERS = (
        (CommunicationAnalyzer.RULE_NAME, CommunicationAnalyzer),
        (CommunicationMatrixAnalyzer.RULE_NAME, CommunicationMatrixAnalyzer),
    )
    SUPPORTED_RULES = tuple(rule for rule, _ in ANALYZE_HANDLERS)

    def __init__(self: any, args: any) -> None:
        self.collection_path = os.path.realpath(args.collection_path)
        self.rule = args.rule
        self.export_type = getattr(args, "export_type", 'text')
        self.clear_mode = getattr(args, "clear_mode", False)

    def process(self: any) -> None:
        raw_rule = self.rule or ''
        requested = {rule.strip() for rule in raw_rule.split(',') if rule.strip()}
        known_rules = set(self.SUPPORTED_RULES)
        analyzers = [
            analyzer_cls(self.collection_path, self.export_type)
            for rule, analyzer_cls in self.ANALYZE_HANDLERS
            if rule in requested
        ]
        if not analyzers:
            warn(self.FILE_NAME, f'Invalid analyze rule "{raw_rule}".')
            return
        for unknown_rule in sorted(requested - known_rules):
            warn(self.FILE_NAME, f'Invalid analyze rule "{unknown_rule}".')
        prof_roots = run_for_collection(
            self.collection_path,
            self.FILE_NAME,
            lambda prof_dir, device_paths: self._execute_prof_dir(prof_dir, device_paths, analyzers),
        )
        if prof_roots:
            self._clear_dir([prof_dir for prof_dir, _ in prof_roots])

    def _execute_prof_dir(self, prof_dir: str, device_paths: list, analyzers: list) -> None:
        """Per-PROF execution seam (future C++ PipelineCommand.ANALYZE dispatch attaches here)."""
        analyze_prof_dir(prof_dir, device_paths, analyzers, self.FILE_NAME)

    def _clear_dir(self, prof_dirs: list) -> None:
        if not self.clear_mode:
            return
        for prof_dir in prof_dirs:
            for sub_dir in sorted(get_path_dir(prof_dir, skip_invalid=True), reverse=True):
                sql_dir = PathManager.get_sql_dir(os.path.join(prof_dir, sub_dir))
                if os.path.isdir(sql_dir):
                    check_dir_writable(sql_dir)
                    shutil.rmtree(sql_dir)
