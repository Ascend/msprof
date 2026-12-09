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
"""从 UT 构建日志统计重复编译，判断共享 OBJECT 库的写法是否被破坏。

输入：`make -j32` 的完整日志（2>&1）。
输出：总编译调用、产品源码编译/唯一文件/冗余率、单文件编译次数 Top N。

退出码：0 = 在阈值内；1 = 超过阈值；2 = 无法读取日志或没有识别到产品编译记录。
"""

import argparse
import json
import re
import sys
from collections import Counter
from pathlib import Path

BUILD_RE = re.compile(r"Building CXX object (?:.*?/)?CMakeFiles/[\w.\-]+\.dir/(.+\.(?:cpp|cc|cxx))\.(?:o|obj)\s*$")
REPO_SOURCE_RE = re.compile(r"(?:^|/)(analysis/csrc/.+|test/msprof_cpp/.+)$")


def normalize_source(raw):
    """把对象文件路径归一成仓库相对路径；无法归一时返回 None。"""
    match = REPO_SOURCE_RE.search(raw)
    if match:
        return match.group(1)
    if raw.startswith("test/"):
        return raw
    return None


def scan(path):
    total = 0
    unmatched = 0
    product = Counter()
    test_sources = 0
    third_party = 0
    with open(path, "r", encoding="utf-8", errors="replace") as handle:
        for line in handle:
            if "Building CXX object" not in line:
                continue
            match = BUILD_RE.search(line.replace("\\", "/"))
            if not match:
                unmatched += 1
                continue
            total += 1
            rel = normalize_source(match.group(1))
            if rel is not None and rel.startswith("analysis/csrc/"):
                product[rel] += 1
            elif rel is not None and rel.startswith("test/"):
                test_sources += 1
            else:
                third_party += 1
    return total, unmatched, product, test_sources, third_party


def main(argv=None):
    parser = argparse.ArgumentParser(description="统计 UT 构建日志里的重复编译")
    parser.add_argument("log", help="make 日志文件")
    parser.add_argument("--max-redundant-pct", type=float, default=10.0, help="产品源码冗余率上限（百分比，默认 10）")
    parser.add_argument("--max-file-compiles", type=int, default=3, help="单个文件被编译次数上限（默认 3）")
    parser.add_argument("--top", type=int, default=10, help="打印重复最多的文件数")
    parser.add_argument("--json", action="store_true", help="以 JSON 输出")
    args = parser.parse_args(argv)

    log_path = Path(args.log)
    if not log_path.is_file():
        print("日志不存在: %s" % log_path)
        return 2

    total, unmatched, product, test_sources, third_party = scan(log_path)
    product_invocations = sum(product.values())
    unique = len(product)
    redundant = product_invocations - unique
    redundant_pct = (100.0 * redundant / product_invocations) if product_invocations else 0.0
    duplicated = [(count, name) for name, count in product.items() if count > 1]
    duplicated.sort(reverse=True)
    max_compiles = max(product.values(), default=0)
    ut_compiles = product_invocations + test_sources

    problems = []
    if not total:
        problems.append("日志里没有匹配的 'Building CXX object' 记录，请检查构建日志格式。")
    elif not product_invocations:
        problems.append("日志里没有识别到产品源码编译记录，请使用完整的干净 UT 构建日志。")
    if product_invocations and redundant_pct > args.max_redundant_pct:
        problems.append("产品源码冗余率 %.1f%% 超过上限 %.1f%%" % (redundant_pct, args.max_redundant_pct))
    if max_compiles > args.max_file_compiles:
        problems.append("单文件最多被编译 %d 次，超过上限 %d" % (max_compiles, args.max_file_compiles))

    result = {
        "ok": not problems,
        "ut_compiles": ut_compiles,
        "product_compiles": product_invocations,
        "test_source_compiles": test_sources,
        "third_party_compiles": third_party,
        "unique_product_files": unique,
        "redundant_compiles": redundant,
        "redundant_pct": round(redundant_pct, 1),
        "unmatched_lines": unmatched,
        "max_file_compiles": max_compiles,
        "top_duplicated": [{"file": name, "compiles": count} for count, name in duplicated[: args.top]],
        "problems": problems,
    }

    if args.json:
        print(json.dumps(result, ensure_ascii=False, indent=2))
    else:
        print("UT 相关编译    : %d（产品源码 %d + 测试源码 %d）" % (ut_compiles, product_invocations, test_sources))
        print("产品源码编译    : %d 次 / %d 个唯一文件" % (product_invocations, unique))
        print("冗余编译        : %d 次（%.1f%%，上限 %.1f%%）" % (redundant, redundant_pct, args.max_redundant_pct))
        print("第三方编译      : %d 次（gtest、mockcpp 等）" % third_party)
        if unmatched:
            print("未识别编译行    : %d 行（格式不匹配，不计入统计）" % unmatched)
        if duplicated:
            print("重复 Top %d：" % min(args.top, len(duplicated)))
            for count, name in duplicated[: args.top]:
                print("  %2d 次  %s" % (count, name))
        else:
            print("没有文件被重复编译。")
        if problems:
            print("判定：不通过")
            for item in problems:
                print("  - %s" % item)
        else:
            print("判定：通过（阈值内）")

    if not product_invocations:
        return 2
    return 0 if not problems else 1


if __name__ == "__main__":
    sys.exit(main())
