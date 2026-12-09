#!/bin/bash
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

# C++ UT 覆盖率。全量 HTML 每次都会生成；加 diff 时额外做增量门槛。不与 Python 覆盖率合并。
#
# 用法（仓库根目录）：
#   bash scripts/generate_coverage_cpp.sh                 # 全量
#   bash scripts/generate_coverage_cpp.sh diff            # 全量 + 增量
#   bash scripts/generate_coverage_cpp.sh analysis        # 全量，cmake MODE=analysis
#   bash scripts/generate_coverage_cpp.sh analysis diff   # 上面两项组合，参数顺序不限
#
# 参数：
#   diff          在全量之外跑 diff-cover
#   analysis|all  传给 execute_cpp_test_case.sh 的 cmake MODE，默认 all
#
# 环境变量：
#   DIFF_BASE     增量比较基线，默认 origin/${targetBranch:-master}
#   FAIL_UNDER    增量行覆盖率门槛（百分比），默认 80
#   targetBranch  未设置 DIFF_BASE 时使用，默认 master
#
# 依赖：lcov >= 2.0、genhtml；diff 时还需要 lcov_cobertura、diff-cover
#
# 每次运行会清掉上次的报告和 *.gcda，再重新编译/跑 UT 并采集。
# 采集范围：utobj_*.dir、utfile_*.dir 和 *_utest.dir 下的 analysis/csrc。
# 增量范围：analysis/csrc 整棵树（含多层子目录）。
# 报告：
#   全量  test/build_llt/output/cpp_coverage/result
#   增量  test/build_llt/output/cpp_coverage/result/ut_incremental_coverage_report.html
#         test/build_llt/output/cpp_coverage/incremental.json

set -e
CUR_DIR=$(dirname "$(readlink -f "$0")")
TOP_DIR=$(readlink -f "${CUR_DIR}/..")
# Resolve the build dir so find(1) can search it. On WSL, test/build_llt is often
# a symlink onto ext4; find starting at the 9p path does not recurse into it.
BUILD_DIR=$(readlink -f "${TOP_DIR}/test/build_llt")
COV_DIR=${BUILD_DIR}/output/cpp_coverage
DIFF_BASE="${DIFF_BASE:-origin/${targetBranch:-master}}"
FAIL_UNDER="${FAIL_UNDER:-80}"
LCOV_MIN_MAJOR=2

DO_DIFF=0
UT_MODE=all
for arg in "$@"; do
    case "$arg" in
        diff) DO_DIFF=1 ;;
        analysis|all) UT_MODE=$arg ;;
    esac
done

check_lcov_version() {
    if ! command -v lcov >/dev/null 2>&1; then
        echo "ERROR: 未找到 lcov。本脚本需要 lcov >= ${LCOV_MIN_MAJOR}.0（使用 --omit-lines 与 --ignore-errors）。" >&2
        exit 1
    fi
    local raw major
    raw=$(lcov --version 2>&1 | head -1)
    major=$(echo "${raw}" | grep -oE '[0-9]+' | head -1)
    if [ -z "${major}" ] || [ "${major}" -lt "${LCOV_MIN_MAJOR}" ]; then
        echo "ERROR: lcov 版本不对：${raw}" >&2
        echo "       本脚本需要 lcov >= ${LCOV_MIN_MAJOR}.0，请升级后再跑。" >&2
        exit 1
    fi
    echo "lcov: ${raw}"
}

# These are the pre-2.0 rc spellings. lcov 2.x only warns and then ignores them,
# which is why branch data currently collapses to almost nothing. Incremental
# gate uses line coverage only.
LCOV_RC="--rc lcov_branch_coverage=1 --rc geninfo_no_exception_branch=1"

# lcov 2.x turns several things that used to be warnings into hard errors:
#   unused      - an -r pattern that matches nothing aborts the script
#   negative    - multithreaded gcov counters can report -1
#   range       - gcda/gcno line past current source (CRLF or a newer edit)
#   category    - genhtml UNK category from merged inconsistent records
# The rest is toolchain noise (system headers, mismatched/source revisions).
LCOV_IGN="--ignore-errors unused,negative,mismatch,deprecated,version,empty,inconsistent,source,count,range,category"

# Log statements are dropped from line coverage at collection time, so
# analysis/csrc is never rewritten.
OMIT_LINES='^[[:blank:]]*(INFO|ERROR|WARN|DEBUG|PRINT_|MAKE_SHARED)'

# Coverage can include headers outside the object file's source directory.
EXCLUDE_PATTERNS=(
    '*/usr/include/*'  # system headers (libstdc++, python3.x, ...)
    '*opensource*'     # vendored json / rapidjson
)

# Each shared object's counters are already accumulated across its UT executables.
# Capture its directory once. Separately compiled copies have distinct counters.
discover_coverage_dirs() {
    local target csrc
    while IFS= read -r -d '' target; do
        while IFS= read -r -d '' csrc; do
            if [ -n "$(find "${csrc}" -type f -name '*.gcda' -print -quit)" ]; then
                printf '%s\0' "${csrc}"
            fi
        done < <(find "${target}" -type d -path '*/analysis/csrc' -print0 -prune)
    done < <(find "${BUILD_DIR}" -type d \
        \( -name 'utobj_*.dir' -o -name 'utfile_*.dir' -o -name '*_utest.dir' \) -print0 -prune)
}

clean_previous_coverage() {
    echo "cleaning previous C++ coverage under ${BUILD_DIR}"
    rm -rf "${COV_DIR}"
    mkdir -p "${COV_DIR}"
    if [ -d "${BUILD_DIR}" ]; then
        # Drop last-run counters. *.gcno stays so make does not have to recompile.
        find "${BUILD_DIR}" -name '*.gcda' -type f -delete || true
        # run_llt_test is gated by *.timestamp; delete so make actually re-runs UTs.
        find "${BUILD_DIR}" -name '*.timestamp' -type f -delete || true
    fi
}

check_lcov_version
clean_previous_coverage

echo "building and running the UTs (MODE=${UT_MODE})"
bash "${CUR_DIR}/execute_cpp_test_case.sh" "${UT_MODE}"

coverage_dirs=()
while IFS= read -r -d '' coverage_dir; do
    coverage_dirs+=(-d "${coverage_dir}")
done < <(discover_coverage_dirs | sort -zu)

if [ ${#coverage_dirs[@]} -eq 0 ]; then
    echo "ERROR: no coverage data found under ${BUILD_DIR} after running the UTs" >&2
    exit 1
fi
echo "directories with coverage data: $((${#coverage_dirs[@]} / 2))"
coverage_info="${COV_DIR}/ut_report.info"
lcov -c "${coverage_dirs[@]}" -o "${coverage_info}" $LCOV_IGN $LCOV_RC --omit-lines "${OMIT_LINES}"
lcov -r "${coverage_info}" "${EXCLUDE_PATTERNS[@]}" -o "${coverage_info}" $LCOV_IGN $LCOV_RC
if ! grep -q '^SF:' "${coverage_info}"; then
    echo "ERROR: no source records in ${coverage_info}" >&2
    exit 1
fi
genhtml "${coverage_info}" -o "${COV_DIR}/result" --branch-coverage $LCOV_IGN
echo "full report: ${COV_DIR}/result"

if [ "${DO_DIFF}" -eq 1 ]; then
    lcov_cobertura "${coverage_info}" -o "${COV_DIR}/coverage.xml"
    (
        cd "${TOP_DIR}"
        diff-cover "${COV_DIR}/coverage.xml" \
            --compare-branch="${DIFF_BASE}" \
            --include 'analysis/csrc/**' \
            --html-report "${COV_DIR}/result/ut_incremental_coverage_report.html" \
            --json-report "${COV_DIR}/incremental.json" \
            --fail-under="${FAIL_UNDER}"
    )
    echo "cpp incremental vs ${DIFF_BASE} (fail-under ${FAIL_UNDER}%): ${COV_DIR}/result/ut_incremental_coverage_report.html"
fi
echo "report: ${COV_DIR}"
