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

from analyzer.base_communication_analyzer import BaseCommunicationAnalyzer
from analyzer.communication_dataset_loader import DeviceCommDataset
from common_func.db_name_constant import DBNameConstant
from msparser.cluster.communication_parser import CommunicationParser


class CommunicationAnalyzer(BaseCommunicationAnalyzer):
    """
    single NPU communication data analyzer
    """

    FILE_NAME = os.path.basename(__file__)
    RULE_NAME = 'communication'
    OUTPUT_FILE_NAME = "communication.json"
    OUTPUT_ERR_LABEL = 'communication data'
    OUTPUT_DB_TABLES = (DBNameConstant.TABLE_COMM_ANALYZER_TIME, DBNameConstant.TABLE_COMM_ANALYZER_BAND)

    def analyze_dataset(self, dataset: DeviceCommDataset) -> dict:
        return CommunicationParser(
            dataset.op_bundles,
            dataset.is_level0,
            is_local_time=dataset.is_local_time,
        ).run()
