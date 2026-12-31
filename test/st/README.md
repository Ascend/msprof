# msprof ST（系统测试）

`test/st` 是 msprof 的 NPU 端到端系统测试。通过 msprof CLI、`torch_npu.profiler` 或
`torch.profiler` 在真实昇腾环境上采集，校验 Timeline / CSV / DB / torch profiler 交付件的结构与取值。

> 旧实现是 25 个 `l*_test_ascend_msprof_*.sh` + 自研 shell runner（固定 2 卡、无超时、
> 首个失败即退出、无法按场景筛选）。现已整体迁移为 pytest：
> 用例按「层级 × 场景 × 卡数」三维 marker 管理，采集按空闲 NPU 卡动态分配并跨卡并行。

---

## 1. 目录结构

```text
test/st/
├── pyproject.toml              # pytest 配置与 marker 注册（--strict-markers）
├── requirements.txt            # pytest / xdist / timeout / rerunfailures / pandas / bs4
├── conftest.py                 # 环境自检、marker 校验与派生、排序、fixture
├── st_framework/               # 运行框架（可单测，不依赖 NPU）
│   ├── env.py                  #   msprof/CANN/NPU/torch/triton 探测与版本识别
│   ├── device_pool.py          # ★ NPU 卡池：原子租约、陈旧回收、独占、超时诊断
│   ├── collector.py            #   msprof CLI / python 驱动采集器（注入可见卡、超时、plog）
│   ├── artifacts.py            #   PROF/CSV/DB 定位、netdev 抖动判定、诊断落盘
│   ├── flows.py                #   采集流程封装 + 失败分类（fail vs 环境 skip）
│   ├── markers.py              #   marker 规则与派生（single_card/multi_card/exclusive）
│   ├── options.py              #   采集开关单一来源（替代 16 份重复开关串）
│   └── reporting.py            #   覆盖矩阵汇总
├── cases/                      # pytest 用例（22 文件 / 122 item）
│   ├── l0/                     #   冒烟门禁
│   └── l1/                     #   集成/回归
├── checkers/                   # 交付件校验（由 src/l*_test_*.py 迁移，保留断言语义）
│   ├── base.py                 #   基类：SPEC/DB 断言、可选交付件与可选 DB 表
│   ├── runner.py               #   逐交付件执行 + 全量聚合的 DFX runner
│   └── upstream_enum/          #   上游枚举对齐看护
├── builders/                   # AscendC 样例构建器
├── src/                        # 场景驱动：train.py / model.py / communication_train.py …
├── tests/                      # 框架自测（-m unit，不占 NPU）
├── run_all.sh                  # 一键入口（CI 契约）
├── README.md                   # 本文
└── CASE_PANORAMA.md            # 用例全景
```

---

## 2. marker 体系

所有 marker 在 `pyproject.toml` 注册并启用 `--strict-markers`；`conftest.py` 在收集期校验
规则并追加派生 marker。

### 2.1 层级（每个用例恰好 1 个）

| marker | 含义 | 典型用途 |
| --- | --- | --- |
| `l0` | 冒烟门禁，PR 必过 | `-m l0` |
| `l1` | 集成/回归 | `-m l1` |

### 2.2 场景（≥1 个，可叠加）

| marker | 场景 |
| --- | --- |
| `msprof_cli` | msprof CLI 采集 |
| `hccl` | 集合通信（HCCL allReduce / 多卡计算+通信） |
| `aclgraph` | ACL Graph 图捕获/回放 |
| `triton` | Triton 算子（含 inductor 融合） |
| `torchair` | TorchAir 编译 |
| `mc2` | MC² 融合算子（预留，暂无用例） |
| `ascendc` | AscendC 自定义算子 |
| `torchnpu_profiler` | torch_npu.profiler 和 torch.profiler 采集路径，含 [MSPTI 与 ACLprof 专项](CASE_PANORAMA.md#mspti-与-aclprof-专项) |
| `upstream_enum` | 上游枚举对齐看护 |

### 2.3 资源（采集用例恰好 1 个 `cards`；CPU 用例 `cpu_only`）

| marker | 含义 |
| --- | --- |
| `cards(n)` | 需要 n 张**空闲**卡，由卡池动态分配（不写死卡号） |
| `cards("all")` | 需要全部可用卡（系统级采集，独占） |
| `pin_devices("2,3")` | 可选：必须使用指定物理卡；必须是卡池（`MSPROF_ST_DEVICES`/`--devices`）的子集，否则直接报配置错误 |
| `cpu_only` | 不占 NPU（校验类、上游枚举） |
| `single_card` / `multi_card` / `exclusive` | 派生 marker（钩子自动追加），供 `-m` 过滤 |

### 2.4 环境依赖与性质

| marker | 含义 |
| --- | --- |
| `needs_cann` / `needs_hccl` / `needs_triton` / `needs_torchair` / `needs_ascendc` / `needs_network` | 环境不满足时 skip 并注明原因（不 fail）；`needs_network` 会探测 `gitcode.com` 可达性，`MSPROF_ST_REQUIRE_NETWORK=1` 可强制运行并以拉取失败判失败 |
| `flaky` | 允许按配置重跑（需 `pytest-rerunfailures`） |
| `negative` / `boundary` / `stability` | 预留用例性质 |
| `daily_smoke` | profile冒烟，共 94 个节点，覆盖原有 PTA、MSPTI、ACLprof 和 Graph 回放，见 [场景索引](CASE_PANORAMA.md#profile冒烟) 和 [运行与归档指南](../AGENTS.md) |
| `unit` | 框架自测，不参与 l0/l1 门禁 |

### 2.5 常用筛选

```bash
pytest -m l0                          # 冒烟
pytest -m "l0 or l1"                  # 全量
pytest -m hccl                        # 通信场景
pytest -m "aclgraph and l1"           # 图场景 l1
pytest -m "not multi_card"            # 只要单卡用例
pytest -m "cards"                     # 只要占卡采集用例
pytest -m "not needs_hccl"            # 跳过依赖通信环境的用例
pytest -m cpu_only                    # 纯校验，秒级
pytest -k memory                      # 按用例名/参数 id
```

---

## 3. 运行

### 3.1 一键入口（推荐，CI 使用）

```bash
cd test/st
source /usr/local/Ascend/ascend-toolkit/set_env.sh   # 使 msprof 在 PATH 中
python3 -m pip install -r requirements.txt           # 首次准备环境

./run_all.sh --level=l0              # 冒烟（等价 pytest -m l0）
./run_all.sh --level=l1              # 集成（等价 pytest -m l1）
./run_all.sh --level=l0,l1           # 全量
./run_all.sh --level=l1 -m hccl      # 只跑通信场景
bash run_all.sh --level=l0,l1 -m daily_smoke --devices=0,1,2  # 示例卡号，按实际分配替换，至少 3 张空闲卡
./run_all.sh --level=l0,l1 -n 8      # 指定并行度
./run_all.sh --devices=2,3,4,5       # 限定参与卡池的卡（非法/越界直接报错）
./run_all.sh --require-pass 5        # 要求至少 5 个用例通过（默认 1，拦全部 skip）
./run_all.sh --allow-no-pass         # 允许全部 skip（默认不要求）
./run_all.sh --keep-artifacts         # 保留通过用例的采集产物（排障）
```

- 默认并行度 = 卡池可用卡数（无 `pytest-xdist` 时自动退化为串行并告警）。
- 产物：`run_all_result.txt`（逐用例 `名称 状态 耗时`）、`result/run_all_result.xml`（JUnit）、
  `result/pytest_console.log`、`result/coverage_matrix.json`。
- 退出码：任一 fail → 1；pytest 收集/执行异常 → 非零；环境缺少 pytest → 2。

### 3.2 直接用 pytest

> **平台限制**：运行框架依赖 Linux 专有 API（`fcntl` 文件锁、`os.killpg`、`os.getuid`），
> 仅支持 Linux；Windows/macOS 无法运行框架自测与采集用例。

```bash
cd test/st
python -m pytest --collect-only -q -m "l0 or l1"     # 结构自检（122 item）
python -m pytest cases/l0 -m l0 -n 8                 # 冒烟并行
python -m pytest "cases/l1/test_ai_core_metrics.py::test_ai_core_metrics[sample-memory]"
python -m pytest -m cpu_only                          # 无需 NPU
python -m pytest tests -m unit                        # 框架自测（无需 NPU）
```

### 3.3 卡池与并行

- 每个采集用例声明 `cards(n)`；执行前向卡池申请 n 张**空闲**卡，租约决定子进程的
  `ASCEND_RT_VISIBLE_DEVICES`，结束后释放（`try/finally`），因此单卡用例天然分布到不同卡。
- 同一张卡同一时刻只允许一个采集；多卡用例在卡不足时等待，`cards("all")` 在全卡可用时独占。
- 卡池状态跨 worker 共享（`fcntl.flock` + 原子"全占或全不占"），不会死锁；owner 进程退出
  或租约超时（默认 3600s）自动回收。
- 用例排序：`cpu_only` → 单卡 → 多卡 → 独占，避免独占/多卡用例长时间阻塞。

| 环境变量 | 默认 | 说明 |
| --- | --- | --- |
| `MSPROF_ST_DEVICES` | `0..npu_count-1` | 参与卡池的卡，如 `0,2,3`、`0-3` |
| `MSPROF_ST_JOBS` | 池卡数 | run_all 默认并行度 |
| `MSPROF_ST_POOL_TIMEOUT` | `600` | 单个用例等卡超时（秒） |
| `MSPROF_ST_POOL_DIR` | `$TMPDIR/msprof_st_pool_<uid>` | 卡池状态目录（多会话共享） |
| `MSPROF_ST_IGNORE_BUSY` | 未设置 | `1` 时按 `npu-smi` 进程表剔除他人占用的卡 |
| `MSPROF_ST_POOL` | 未设置 | `off` 时退化为固定卡 0（单卡开发机） |
| `MSPROF_ST_PYTHON` | `python3` | 采集驱动的 python 解释器 |
| `MSPROF_ST_COLLECT_TIMEOUT` | `900` | 单次采集超时（秒） |
| `MSPROF_ST_RESULT_DIR` | `test/st/result` | JUnit/覆盖矩阵/日志输出目录 |
| `MSPROF_ST_REQUIRE_PASS` | `1` | `run_all.sh` 要求的最少通过数（默认拦全部 skip；`--allow-no-pass` 可关闭） |
| `MSPROF_ST_REQUIRE_NETWORK` | 未设置 | `1` 时忽略 `needs_network` 探测，强制运行上游枚举用例并以拉取失败判失败 |
| `MSPROF_REPO_ROOT` | 自动探测 | 仓库根目录（供上游枚举用例定位源文件） |

---

## 4. 新增用例

```python
# cases/l1/test_msprof_xxx.py
import os
import pytest

from checkers.xxx import TestAscendMsprofXxx          # 复用现有 checker（推荐）
from st_framework.flows import collect_msprof, python_script
from st_framework.options import ALL_SWITCH_OPTS
from st_framework.verify import assert_checker

@pytest.mark.l1
@pytest.mark.msprof_cli
@pytest.mark.cards(1)
@pytest.mark.needs_cann
def test_msprof_xxx(collector, npu_lease, tmp_path, coverage):
    out_dir = os.path.join(tmp_path, "xxx")
    app_cmd = python_script(collector, "train.py", "--model", "resnet50")
    _res, container = collect_msprof(collector, npu_lease, "xxx", ALL_SWITCH_OPTS, app_cmd, out_dir)
    assert_checker(TestAscendMsprofXxx(container), "xxx", coverage)
```

要点：

1. **必须**声明层级 + 场景 + 资源，否则收集期直接报错并给出正确写法；
2. 需要 n 张卡就写 `cards(n)`，不要写死卡号；
3. 采集与校验用 `st_framework.flows` / `st_framework.verify`，不要自己 `subprocess`；
4. 自定义校验函数用 `assert_verify(verify_fn, out_dir, case_id)`（参考 acl_graph/triton）；
5. 新增参数化变体只加一行 `pytest.param(...)`（参考 `test_ai_core_metrics.py`）；
6. 新增「场景可选交付件」时，在 checker 里声明 `OPTIONAL_CHECKS` / `OPTIONAL_DB_TABLES`，
   未产出时跳过、产出时仍严格校验（参考 `checkers/communication.py`）。

---

## 5. 校验与失败语义

- **fail（真实问题）**：采集失败（非环境特征）、无 `PROF_*`、交付件缺失、表/字段/取值不符、
  跨交付件不一致。
- **skip（环境边界）**：无 NPU / 卡数不足 / 缺 CANN / 缺 triton、torchair、AscendC 工具链 /
  netdev 采集偶发空快照（仅当用例开启 `--sys-io-profiling=on` 且只缺 `NETDEV_STATS`、日志中
  仅 netdev 错误时）/ HCCL 上下文不可用。
- 全量 skip 视为「未验证」：`run_all.sh` 支持 `--require-pass N` / `MSPROF_ST_REQUIRE_PASS`，
  PreSmoke 设为 1，避免环境故障时门禁空转仍判绿。
- 失败信息为「交付件 → 校验项 → 差异 → 建议」；采集器超时会杀进程组并在失败中附 plog 尾部。
- 校验默认**聚合全部失败项**再抛出（不再首个失败即退出）。

---

## 6. 产物与磁盘

- `tmp_path` 下保存每次采集的完整产物；默认仅保留失败用例（`tmp_path_retention_policy=failed`），
  通过用例自动清理（全量采集本身约 2–3 GB）。
- `--keep-artifacts` 保留通过用例产物；失败用例路径会打印在失败信息中。
- `result/coverage_matrix.json` 记录「实际产出但未被断言的交付件」，用于发现校验盲区。

---

## 7. 排障

| 现象 | 处理 |
| --- | --- |
| 全部用例 skip，提示缺 CANN/msprof | `source <CANN>/set_env.sh`，确认 `which msprof` |
| `环境无可用 NPU 卡` | `npu-smi info` 检查卡；或设置 `MSPROF_ST_DEVICES` 只使用空闲卡 |
| 等卡超时（LeaseTimeout） | 查看报错中的池快照；调大 `MSPROF_ST_POOL_TIMEOUT`；清理 `MSPROF_ST_POOL_DIR` 下陈旧状态 |
| 采集失败且 plog 有 HCCL/Triton 特征 | 属环境依赖问题，会以 skip 呈现；确认 HCCL 两卡/`triton_ascend` |
| netdev 相关 skip | 单机无网卡流量时的已知采集边界；需要覆盖时在有机内网络流量的环境执行 |
| torchair 用例 skip | 该包位于 `torch_npu.dynamo.torchair`，需 `torch_npu` 环境；确认 `python -c "import torch_npu"` 正常 |
| torch profiler 用例报找不到 msprof.py | `msprof` 必须来自完整安装布局（`<cann>/tools/profiler/bin/msprof`），不要单独拷贝二进制 |
| 磁盘不足 | 清理 `result/tmp`（或 `$TMPDIR/pytest-of-*`）；`--keep-artifacts` 关闭 |

---

## 8. 与旧 shell 用例的对照

| 旧 shell 用例 | 新 pytest item |
| --- | --- |
| `l0_test_ascend_msprof_all_switch` | `l0/test_msprof_all_switch.py::test_msprof_all_switch` |
| `l0_test_ascend_msprof_all_sys_switch` | `l0/test_msprof_all_sys_switch.py::test_msprof_all_sys_switch` |
| `l0_test_ascend_msprof_communication` | `l0/test_msprof_hccl.py::test_msprof_hccl` |
| `l0_test_ascend_msprof_export_db_text` | `l0/test_msprof_export_db_text.py::test_msprof_export_db_text` |
| —（新增） | `l0/test_msprof_analyze_level0.py::test_msprof_analyze_level0` |
| `l0_test_ascend_msprof_app_{sample,task}_based_pipeutilization` | `l0/test_msprof_pipeutilization.py::test_pipeutilization_metrics[sample-based/task-based]` |
| `l1_test_ascend_msprof_app_{sample,task}_based_{arithmetic_utilization,memory,memory_l0,memory_ub,resource_conflict_ratio}`（10 个） | `l1/test_ai_core_metrics.py::test_ai_core_metrics[...]`（10 参数） |
| `l1_test_ascend_msprof_acl_graph` | `l1/test_msprof_aclgraph.py::test_acl_graph_scenarios[pure]` |
| `l1_test_ascend_msprof_acl_graph_and_triton` | `l1/test_msprof_aclgraph.py::test_acl_graph_scenarios[triton]` |
| `l1_test_ascend_msprof_acl_graph_and_triton_inductor` | `l1/test_msprof_aclgraph.py::test_acl_graph_scenarios[inductor]` |
| `l1_test_ascend_msprof_torchair_add` | `l1/test_msprof_torchair.py::test_msprof_torchair_add` |
| `l1_test_ascend_msprof_triton` | `l1/test_msprof_triton.py::test_msprof_triton` |
| `l1_test_ascend_msprof_matmul_{basic,leakyrelu}_api` | `l1/test_msprof_ascendc_matmul.py::test_msprof_ascendc_matmul[matmul/matmul-leakyrelu]` |
| `l1_test_ascend_msprof_upstream_enum_{data_type,data_format,module_id}` | `l1/test_upstream_enum.py::test_upstream_enum_alignment[...]` |

用例全景（marker/卡数/采集/校验项）见 [CASE_PANORAMA.md](CASE_PANORAMA.md)。

---

## 9. 已知边界与后续

- 系统级用例（`--sys-devices=all`）在「包裹应用」模式下会被 msprof 忽略（plog 告警），
  系统侧数据只覆盖应用所在卡，故按 `cards(1)` 执行；如需真·全卡系统采集，需单独设计
  不包裹应用的系统采集用例。
- `hccl` 场景当前只覆盖 allReduce（`src/communication_train.py`）。
- 语义化断言（取值范围/单位/跨交付件一致性）与「schema 单一来源」（`checkers` 的字段清单
  与产品 DTO 对齐）为后续工作；负向/边界用例已预留 marker。
