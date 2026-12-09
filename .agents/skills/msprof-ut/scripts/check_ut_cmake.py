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
"""静态检查 analysis_ut 的 CMake 是否仍会产生重复编译。

规则来自共享 OBJECT 库的写法：
- 产品源码目录通过 `utobj_*` OBJECT 库和 `$<TARGET_OBJECTS:...>` 引入；
- 不允许再用 `aux_source_directory(${TOP_DIR}/analysis/...)`；
- 单文件依赖必须走 `utfile_*` OBJECT 库，不允许在 target 源列表里内联
  `${TOP_DIR}/analysis/xxx.cpp`。

退出码：0 = 通过；1 = 有违规；3 = 尚未采用共享 OBJECT 库。
"""

import argparse
import json
import re
import sys
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent
REPO_ROOT = SCRIPT_DIR.parents[3]
UT_DIR = REPO_ROOT / "test" / "msprof_cpp" / "analysis_ut"

HELPER_RE = re.compile(r"function\s*\(\s*ut_use_sources\b")
OBJ_LIB_RE = re.compile(r"add_library\s*\(\s*utobj_|\$<TARGET_OBJECTS:\s*utobj_")
AUX_RE = re.compile(r'\baux_source_directory\s*\(\s*"?\$\{TOP_DIR\}/(analysis/[^)\s"]+)', re.IGNORECASE)
INLINE_RE = re.compile(r"\$\{TOP_DIR\}/(analysis/[^)\s\"']+\.cpp)")
UT_SOURCE_RE = re.compile(r"^\s*add_library\s*\(\s*utfile_")
GLOB_RE = re.compile(r"file\s*\(\s*GLOB")
SKIP_DIRS = {".git", "build_llt", "__pycache__"}


def iter_cmake_files(root):
    for path in sorted(root.rglob("*")):
        if not path.is_file():
            continue
        if path.suffix != ".cmake" and path.name != "CMakeLists.txt":
            continue
        if any(part in SKIP_DIRS for part in path.parts):
            continue
        yield path


def scan():
    files = list(iter_cmake_files(UT_DIR))
    baseline = False
    violations = []

    for path in files:
        try:
            text = path.read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
        # Remove standalone comments without changing the reported line numbers.
        text = re.sub(r"(?m)^[ \t]*#[^\n]*", "", text)
        for match in AUX_RE.finditer(text):
            violations.append(
                {
                    "file": path.relative_to(REPO_ROOT).as_posix(),
                    "line": text.count("\n", 0, match.start()) + 1,
                    "kind": "aux_source_directory",
                    "target": match.group(1),
                    "text": match.group().strip(),
                    "fix": "在 analysis_ut/CMakeLists.txt 复用或定义相应的 utobj_* OBJECT 库，"
                    "再用 list(APPEND <VAR> $<TARGET_OBJECTS:...>) 引用",
                }
            )

        in_utfile = False
        for lineno, line in enumerate(text.splitlines(), 1):
            if HELPER_RE.search(line) or OBJ_LIB_RE.search(line):
                baseline = True
            if in_utfile:
                if ")" in line:
                    in_utfile = False
                continue
            if UT_SOURCE_RE.match(line):
                if ")" not in line:
                    in_utfile = True
                continue
            # 库定义（含 file(GLOB) 目录模式）不是 target 的源列表，跳过
            if GLOB_RE.search(line) or "add_library(" in line:
                continue
            match = INLINE_RE.search(line)
            if match:
                violations.append(
                    {
                        "file": path.relative_to(REPO_ROOT).as_posix(),
                        "line": lineno,
                        "kind": "inline_single_file",
                        "target": match.group(1),
                        "text": line.strip(),
                        "fix": "在 analysis_ut/CMakeLists.txt 增加 utfile_* OBJECT 库并引用 $<TARGET_OBJECTS:...>",
                    }
                )

    return {"baseline_present": baseline, "files": len(files), "violations": violations}


def main(argv=None):
    parser = argparse.ArgumentParser(description="检查 analysis_ut CMake 的重复编译风险")
    parser.add_argument("--json", action="store_true", help="以 JSON 输出")
    parser.add_argument("--max-report", type=int, default=20, help="最多打印的违规条数")
    args = parser.parse_args(argv)

    result = scan()
    violations = result["violations"]
    summary = {
        "ok": result["baseline_present"] and not violations,
        "baseline_present": result["baseline_present"],
        "cmake_files": result["files"],
        "violations": len(violations),
    }

    hint = ""
    if not result["baseline_present"]:
        hint = (
            "当前树还没有共享 OBJECT 库的写法（utobj_* 或 ut_use_sources），"
            "先跟维护者确认是否已合入，再按 msprof-ut 的规则改。"
        )

    if args.json:
        payload = dict(summary)
        payload["details"] = violations
        if hint:
            payload["hint"] = hint
        print(json.dumps(payload, ensure_ascii=False, indent=2))
    else:
        print(
            "扫描 %d 个 CMake 文件，共享 OBJECT 库写法 %s"
            % (result["files"], "已存在" if result["baseline_present"] else "未找到")
        )
        if violations:
            print("发现 %d 处会产生重复编译的写法：" % len(violations))
            for item in violations[: args.max_report]:
                print("  [%s] %s:%d" % (item["kind"], item["file"], item["line"]))
                print("      当前: %s" % item["text"])
                print("      建议: %s" % item["fix"])
            if len(violations) > args.max_report:
                print("  …… 其余 %d 处省略" % (len(violations) - args.max_report))
        else:
            print("未发现违规写法。")

    if not result["baseline_present"] and not args.json:
        print(hint)
        return 3
    if not result["baseline_present"]:
        return 3
    return 0 if not violations else 1


if __name__ == "__main__":
    sys.exit(main())
