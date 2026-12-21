# profile冒烟

在 ARM64 / 910B 上执行 `daily_smoke`、复跑和记录 Issue。[场景清单](st/CASE_PANORAMA.md#profile冒烟)共 27 个场景、33 个节点。

## 运行环境

在测试服务器的仓库根目录开启独立 Bash，按[依赖清单](st/requirements.txt)准备环境。

- 必填 `ST_ARCHIVE`（服务器持久磁盘上的归档目录绝对路径）。
- 全量和复跑共用 ST 卡池，默认纳入检测到的所有 NPU。用 `npu-smi info` 核对健康和占用情况。共享机器上按实际分配导出 `MSPROF_ST_DEVICES`（物理卡号，逗号分隔），仅纳入健康空闲卡。
- 全量至少需要 3 张卡。动态采集用例独占整个卡池，运行前确认 dynolog 无冲突。
- 可选 `ST_CONDA_ENV`（Conda 环境名或前缀路径）和 `CANN_ENV`（CANN 环境脚本绝对路径）。已激活的部分留空，沿用当前环境。

```bash
set -e
if [[ -n ${ST_CONDA_ENV:-} ]]; then
    conda activate "$ST_CONDA_ENV"
fi
if [[ -n ${CANN_ENV:-} ]]; then
    source "$CANN_ENV"
fi
command -v msprof
cd test/st
export MSPROF_ST_NO_AUTO_INSTALL=1
python3 -m pytest --collect-only -q -m daily_smoke
```

## 归档清理

每周首次执行前，若归档目录已存在，运行 `df -h "$ST_ARCHIVE"` 和 `du -sh "$ST_ARCHIVE"`。环境有保留策略时按其执行，否则采用以下期限。

- 成功归档保留 7 天，并保留最近一次全量通过的现场。失败归档从关联问题解决之日起保留 30 天。
- 先列出到期的运行编号、绝对路径和大小。只清理 `ST_ARCHIVE` 下本套测试的到期目录。跳过符号链接、运行中、待查、标记保留及状态不明的目录。清理后记录释放空间和已过期路径。

## 执行

核对清单后在 `test/st` 执行。默认全量，单项复跑设 `NODE` 为完整 nodeid，复跑后 `unset NODE`。

```bash
(
    set -eo pipefail
    umask 077
    [[ ${ST_ARCHIVE:?} == /* ]] || { echo "ST_ARCHIVE 必须为绝对路径"; exit 1; }
    mkdir -p -- "$ST_ARCHIVE"
    run=$(mktemp -d "${ST_ARCHIVE:?}/$(date -u +%Y%m%dT%H%M%SZ)-XXXXXXXX")
    echo "run=$run"
    export PYTEST_ADDOPTS="--basetemp='$run/raw'" MSPROF_ST_RESULT_DIR="$run"
    rc=0
    if [[ -n ${NODE:-} ]]; then
        python3 -m pytest -v -o tmp_path_retention_policy=all --junitxml="$run/rerun.xml" "$NODE" > "$run/console.log" 2>&1 || rc=$?
    else
        [[ ! -e result && ! -e run_all_result.txt ]] || { echo "请先归档上轮结果"; exit 1; }
        bash run_all.sh --level=l0,l1 -m daily_smoke --keep-artifacts > "$run/console.log" 2>&1 || rc=$?
        for item in result run_all_result.txt; do
            if [[ -e $item ]]; then mv "$item" "$run/"; fi
        done
    fi
    echo "exit=$rc" >> "$run/console.log"
    cd "$run"
    find . -type f ! -path ./SHA256SUMS -print0 | xargs -0 sha256sum > SHA256SUMS
    sha256sum -c --quiet SHA256SUMS
    exit "$rc"
)
```

## 验收

- 对照清单与 `result/run_all_result.xml`。通过率 = 通过数 ÷ 应跑数。退出码为 0 且逐项通过才算成功。跳过、漏跑需补跑，中断或 JUnit 无效标为未完成。
- GC 专项将 `NODE` 设为 `cases/l1/test_pta_profile.py::test_gc_records`，独立跑 3 次。每次 20 张表齐全，`GC_RECORD` 非空且 `PYTORCH_API` 有 `type=50003` 记录。
- 日志、JUnit、profile 和归档包只保存在测试服务器，禁止复制回本地。核对 `SHA256SUMS` 后再复跑，修复后全量复验。

## 失败定位

先按时间、设备和 rank 对齐首错。缺原始数据时按实际 CANN 版本查采集链路。已有原始数据但缺表或报告时，检查本仓 `analysis/` 的解析和导出日志。

| 现象 | 排查入口 |
| --- | --- |
| 采集命令异常、工具侧报错 | [cann/oam-tools](https://gitcode.com/cann/oam-tools) 的 `src/msprof/`，故障诊断见 `src/asys/` |
| 运行时采集启动失败、通道异常或设备数据缺失 | [cann/runtime](https://gitcode.com/cann/runtime) 的 `src/dfx/msprof/collector/` |
| 需要收集维测信息 | 按 [collect-skill](https://gitcode.com/cann/oam-tools/blob/master/skills/tool-fault-diagnosis/collect-skill/SKILL.md) 在故障服务器采集，核对时间窗口和 rank 覆盖。全量采集还需执行该 Skill 的补采流程 |

补采材料放入对应运行目录的独立子目录，更新校验清单，在 Issue 中记录路径和缺失项。

## GitCode 每日记录

- **里程碑**　每日记录必须关联 `Daily Smoke`。在列表中核对同名活动里程碑的 `number`，填入 `MILESTONE`。发布后用 `issue view` 确认 `milestone.title`。
- **标题**　`TITLE` 取最后一轮全量的日期（UTC+8）和通过率，如 `[profile冒烟] 2026-12-21 通过率 87.88%（29/33）`。
- **正文**　`REPORT` 指向 UTF-8 文件。先写结论、耗时、异常计数和待查问题，再列各轮结果、环境与归档。逐项说明节点、rank、首错行号、原因依据、处理与复验。根因待查时给出验证步骤。
- **失败归档**　逐轮列出运行编号、服务器归档目录、控制台日志、各失败节点的 plog 和 profile **绝对路径**。发布前逐条验证并脱敏。未生成 profile 时注明原因和替代日志路径。复跑通过后保留首错记录。

按运行编号查重。新建时核对预演，获准后去掉 `--dry-run`。

```bash
gitcode milestone list -R Ascend/msprof --limit 100 --json
gitcode issue list -R Ascend/msprof --state all --search 'profile冒烟' --json
gitcode issue create -R Ascend/msprof --milestone "${MILESTONE:?}" --title "${TITLE:?}" --body-file "${REPORT:?}" --dry-run --json
```

已有单先核对里程碑、正文和评论。获准追加时将 `TITLE` 写入报告首行。

```bash
gitcode issue view "${ISSUE:?}" -R Ascend/msprof --json
gitcode issue comments "$ISSUE" -R Ascend/msprof --limit 0 --json
gitcode issue comment "$ISSUE" -R Ascend/msprof --body-file "${REPORT:?}" --json
```
