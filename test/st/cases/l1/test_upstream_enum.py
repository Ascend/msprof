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
"""L1：上游枚举对齐看护（dataType / dataFormat / moduleId）。

不采集性能数据、不占 NPU：实时拉取上游头文件，与本仓库 Python/C++ 两份枚举比对。
拉取或解析失败按失败上报（不静默跳过），避免快照过期后用例形同虚设。
"""

import pytest
from checkers.upstream_enum.base import UpstreamFetchError, UpstreamParseError, run_case
from checkers.upstream_enum.data_format import TestUpstreamEnumDataFormat
from checkers.upstream_enum.data_type import TestUpstreamEnumDataType
from checkers.upstream_enum.module_id import TestUpstreamEnumModuleId

_ENUM_CASES = [
    pytest.param("upstream_enum_data_type", TestUpstreamEnumDataType, id="data-type"),
    pytest.param("upstream_enum_data_format", TestUpstreamEnumDataFormat, id="data-format"),
    pytest.param("upstream_enum_module_id", TestUpstreamEnumModuleId, id="module-id"),
]


@pytest.mark.l1
@pytest.mark.upstream_enum
@pytest.mark.cpu_only
@pytest.mark.needs_network
@pytest.mark.parametrize("case_id,checker_class", _ENUM_CASES)
def test_upstream_enum_alignment(case_id, checker_class):
    try:
        run_case(checker_class)
    except (UpstreamFetchError, UpstreamParseError) as err:
        pytest.fail(
            f"{case_id} 上游枚举拉取/解析失败（需网络访问上游仓库）：{type(err).__name__}: {err}",
            pytrace=False,
        )
    except (AssertionError, ValueError, RuntimeError) as err:
        pytest.fail(f"{case_id} 上游枚举漂移：{err}", pytrace=False)
