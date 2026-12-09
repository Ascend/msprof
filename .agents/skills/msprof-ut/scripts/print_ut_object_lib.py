#!/usr/bin/env python3
# -*- coding: utf-8 -*-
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
"""生成“按目录建 OBJECT 库”的 CMake 片段。

用法：
    python3 .agents/skills/msprof-ut/scripts/print_ut_object_lib.py analysis/csrc/domain/services/parser
    python3 .agents/skills/msprof-ut/scripts/print_ut_object_lib.py analysis/csrc/domain/services/parser PARSER_SOURCES

输出三段：顶层 analysis_ut/CMakeLists.txt 里的 GLOB + add_library、模块里要写的 list(APPEND)。
"""

import argparse
import re
import sys
from pathlib import Path


REPO_ROOT = Path(__file__).resolve().parents[4]


def library_name(rel):
    return "utobj_" + re.sub(r"[^A-Za-z0-9_]", "_", rel)


def main(argv=None):
    parser = argparse.ArgumentParser(description="打印共享 OBJECT 库的 CMake 片段")
    parser.add_argument("rel", help="相对仓库根的目录，例如 analysis/csrc/infrastructure/utils")
    parser.add_argument("var", nargs="?", default="SOURCES", help="模块里使用的变量名，默认 SOURCES")
    args = parser.parse_args(argv)

    rel = args.rel.strip().strip("/")
    if not rel.startswith("analysis/"):
        print("目录需要以 analysis/ 开头，当前是: %s" % rel)
        return 2
    if not re.fullmatch(r"[A-Za-z0-9_./-]+", rel) or ".." in rel.split("/"):
        print("目录格式不受支持: %s" % rel)
        return 2

    directory = REPO_ROOT / rel
    if not any(source.is_file() for source in directory.glob("*.cpp")):
        print("目录不存在或不含 .cpp 文件: %s" % rel)
        return 2

    name = library_name(rel)
    print("# 1) 加到 test/msprof_cpp/analysis_ut/CMakeLists.txt")
    print('file(GLOB %s_SRCS "${TOP_DIR}/%s/*.cpp")' % (name, rel))
    print("add_library(%s OBJECT ${%s_SRCS})" % (name, name))
    print("")
    print("# 2) 模块 CMakeLists.txt 里引用（变量名按模块现有风格调整）")
    print("list(APPEND %s $<TARGET_OBJECTS:%s>)" % (args.var, name))
    print("")
    print("# 如果树上已有 ut_use_sources helper，上面两段可以合并为：")
    print("ut_use_sources(%s %s)" % (args.var, rel))
    return 0


if __name__ == "__main__":
    sys.exit(main())
