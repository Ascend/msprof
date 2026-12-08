#!/bin/bash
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
# test/st 统一入口（pytest 化）。保留旧接口：
#   bash run_all.sh [--level=l0|l1|l0,l1]
# 新增能力：
#   -m/--marker EXPR     追加 pytest marker 过滤（如 "hccl"、"not multi_card"）
#   -n/--jobs N          并行度（默认=卡池可用卡数；无 xdist 时退化为串行）
#   --devices LIST       限定参与卡池的卡（等价 MSPROF_ST_DEVICES=0,2,3；非法/越界直接报错）
#   --require-pass N     要求至少 N 个用例通过（默认取 MSPROF_ST_REQUIRE_PASS，未设置则为 1）
#   --allow-no-pass      等价 --require-pass 0（允许全部 skip；无卡/只想看 skip 原因时使用）
#   --keep-artifacts     保留通过用例的采集产物（默认仅保留失败用例）
#
# 产物：run_all_result.txt（逐用例 状态+耗时）、result/run_all_result.xml（JUnit）、
#       result/pytest_console.log（完整输出）、result/coverage_matrix.json。
set -u

RED='\e[0;31m'
GREEN='\e[0;32m'
YELLOW='\e[0;33m'
WHITE='\e[0;37m'
NC='\e[0m'

RUN_ALL_PATH="$(readlink -f "$0")"
ST_DIR="$(dirname "$RUN_ALL_PATH")"
export PYTHONPATH="${ST_DIR}${PYTHONPATH:+:$PYTHONPATH}"

result_file="${ST_DIR}/run_all_result.txt"
output_path="${ST_DIR}/result"
export MSPROF_ST_RESULT_DIR="$output_path"

LEVEL="l0"
MARKER=""
JOBS="${MSPROF_ST_JOBS:-}"
DEVICES="${MSPROF_ST_DEVICES:-}"
REQUIRE_PASS="${MSPROF_ST_REQUIRE_PASS:-1}"
KEEP_ARTIFACTS=0

usage() {
    sed -n '/^# test\/st 统一入口/,/^set -u/p' "$0" | sed 's/^# \{0,1\}//' | head -n -1
}

while [ $# -gt 0 ]; do
    case "$1" in
        --level=*) LEVEL="${1#*=}" ;;
        l0|l1|l0,l1) LEVEL="$1" ;;
        -m|--marker) shift; MARKER="${1:-}" ;;
        --marker=*) MARKER="${1#*=}" ;;
        -n|--jobs) shift; JOBS="${1:-}" ;;
        --jobs=*) JOBS="${1#*=}" ;;
        --devices=*) DEVICES="${1#*=}" ;;
        --require-pass) shift; REQUIRE_PASS="${1:-0}" ;;
        --require-pass=*) REQUIRE_PASS="${1#*=}" ;;
        --allow-no-pass) REQUIRE_PASS=0 ;;
        --keep-artifacts) KEEP_ARTIFACTS=1 ;;
        -h|--help) usage; exit 0 ;;
        *) echo -e "${YELLOW}[WARN] 忽略未知参数: $1${NC}" ;;
    esac
    shift
done

case "$LEVEL" in
    l0) LEVEL_EXPR="l0" ;;
    l1) LEVEL_EXPR="l1" ;;
    l0,l1) LEVEL_EXPR="l0 or l1" ;;
    *) echo -e "${RED}Error: --level 只能是 l0、l1 或 l0,l1${NC}"; exit 1 ;;
esac

if [ -n "$MARKER" ]; then
    MARKER_EXPR="(${LEVEL_EXPR}) and (${MARKER})"
else
    MARKER_EXPR="$LEVEL_EXPR"
fi

if [ -n "$DEVICES" ]; then
    export MSPROF_ST_DEVICES="$DEVICES"
fi

# 卡池配置显式校验：非法/越界时直接给出参数错误，而不是回落到全卡或等到子进程报错
if ! pool_error=$(python3 -c "
import sys
from st_framework import env
try:
    env.pool_devices()
except env.EnvError as err:
    sys.stderr.write(str(err))
    sys.exit(2)
" 2>&1); then
    echo -e "${RED}[ERROR] 卡池配置非法：${pool_error}${NC}"
    exit 2
fi

if ! python3 -m pytest --version >/dev/null 2>&1; then
    # CI 镜像可能未预置 pytest（workflow 的安装步骤在合入前不生效），这里兜底自装；
    # 离线环境可设 MSPROF_ST_NO_AUTO_INSTALL=1 跳过，随后给出明确安装提示并退出。
    if [ "${MSPROF_ST_NO_AUTO_INSTALL:-0}" != "1" ]; then
        echo -e "${YELLOW}[WARN] 当前环境缺少 pytest，尝试安装 ${ST_DIR}/requirements.txt ...${NC}"
        python3 -m pip install --quiet --disable-pip-version-check -r "${ST_DIR}/requirements.txt" 2>&1 | tail -5 || true
    fi
    if ! python3 -m pytest --version >/dev/null 2>&1; then
        echo -e "${RED}[ERROR] 当前 python 环境缺少 pytest。请先安装依赖：${NC}"
        echo -e "  python3 -m pip install -r ${ST_DIR}/requirements.txt"
        exit 2
    fi
fi

HAS_XDIST=$(python3 -c "import importlib.util; print(1 if importlib.util.find_spec('xdist') else 0)" 2>/dev/null || echo 0)
if [ -z "$JOBS" ]; then
    if [ "$HAS_XDIST" = "1" ]; then
        JOBS=$(python3 -c "from st_framework import env; print(max(1, len(env.pool_devices())))" 2>/dev/null || echo 1)
    else
        JOBS=1
    fi
fi
if [ "$HAS_XDIST" != "1" ] && [ "$JOBS" != "1" ]; then
    echo -e "${YELLOW}[WARN] 未安装 pytest-xdist，忽略 -n ${JOBS}，退化为串行${NC}"
    JOBS=1
fi

rm -rf -- "$output_path"
mkdir -p "$output_path"
rm -f -- "$result_file"
touch "$result_file"

echo -e "${WHITE}========================================${NC}"
echo -e "${GREEN}[DEBUG] pytest -m \"${MARKER_EXPR}\" -n ${JOBS}${NC}"
echo -e "${WHITE}========================================${NC}"

cd "$ST_DIR" || exit 1
start_time=$(date "+%s")

pytest_cmd=(python3 -m pytest -m "$MARKER_EXPR" -v --tb=short --junitxml="$output_path/run_all_result.xml")
if [ "$JOBS" -gt 1 ]; then
    pytest_cmd+=(-n "$JOBS")
fi
if [ "$KEEP_ARTIFACTS" = "1" ]; then
    pytest_cmd+=(-o tmp_path_retention_policy=all)
fi

"${pytest_cmd[@]}" 2>&1 | tee "$output_path/pytest_console.log"
pytest_exit=${PIPESTATUS[0]}
end_time=$(date "+%s")
total_duration=$((end_time - start_time))

n_pass=0
n_fail=0
n_skip=0
if [ -f "$output_path/run_all_result.xml" ]; then
    summary=$(python3 - "$output_path/run_all_result.xml" "$result_file" <<'PY'
import sys
import xml.etree.ElementTree as ET

xml_path, out_path = sys.argv[1], sys.argv[2]
root = ET.parse(xml_path).getroot()
n_pass = n_fail = n_skip = 0
lines = []
for test_case in root.iter("testcase"):
    name = test_case.get("name")
    duration = test_case.get("time", "0")
    status = "pass"
    for child in test_case:
        if child.tag in ("failure", "error"):
            status = "fail"
        elif child.tag == "skipped":
            status = "skip"
    if status == "pass":
        n_pass += 1
    elif status == "fail":
        n_fail += 1
    else:
        n_skip += 1
    lines.append(f"{name} {status} {duration}")
with open(out_path, "w", encoding="utf-8") as handle:
    handle.write("\n".join(lines) + "\n")
print(f"{n_pass} {n_fail} {n_skip}")
PY
)
    n_pass=$(echo "$summary" | awk '{print $1}')
    n_fail=$(echo "$summary" | awk '{print $2}')
    n_skip=$(echo "$summary" | awk '{print $3}')
else
    echo -e "${RED}[ERROR] 未生成 JUnit 结果（pytest 未产出），退出码 $pytest_exit${NC}"
fi

echo -e "${WHITE}========================================${NC}"
echo -e "${GREEN}PASS: ${n_pass}    ${RED}FAIL: ${n_fail}    ${YELLOW}SKIP: ${n_skip}    ${WHITE}共 ${total_duration}s${NC}"
echo -e "${WHITE}详细结果: $result_file${NC}"
echo -e "${WHITE}JUnit: $output_path/run_all_result.xml${NC}"
echo -e "${WHITE}========================================${NC}"

if [ "${n_fail:-0}" -ne 0 ]; then
    exit 1
fi
if [ "${n_pass:-0}" -lt "${REQUIRE_PASS:-0}" ]; then
    echo -e "${RED}[ERROR] 实际通过 ${n_pass} 个，少于要求的 --require-pass ${REQUIRE_PASS}${NC}"
    echo -e "${YELLOW}提示：全部 skip 通常意味着环境不满足或门禁在空转；确认环境后重试，或显式加 --allow-no-pass${NC}"
    exit 1
fi
[ "${pytest_exit:-0}" -ne 0 ] && exit "${pytest_exit}"
exit 0
