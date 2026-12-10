# test/st 用例全景

> 28 个 pytest item（13 个文件）。marker 说明与运行方式见 [README.md](README.md)。
> 采集方式只有两类且互斥：`msprof` CLI 包裹应用，或代码内 `torch_npu.profiler`。

| # | 用例 item | 层级 | 场景 marker | 卡 | 采集方式 | 校验重点 |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | `l0/test_msprof_all_switch.py::test_msprof_all_switch` | l0 | msprof_cli | 1 | msprof + `train.py resnet50`（22 开关全开） | timeline、op_summary/op_statistic、api_statistic、task_time、hbm/llc/l2_cache/soc_pmu/npu_mem/npu_module_mem、dvpp/hccs/nic/pcie/roce/ts_cpu_*、DB 表与字段 |
| 2 | `l0/test_msprof_all_sys_switch.py::test_msprof_all_sys_switch` | l0 | msprof_cli | 1 | msprof + resnet50（系统级开关组合） | 系统侧 CSV、timeline、nic/roce/dvpp/hccs/pcie、DB 表；`soc_pmu`/`l2_cache` 不校验 |
| 3 | `l0/test_msprof_hccl.py::test_msprof_hccl` | l0 | hccl, msprof_cli | 2 | msprof + `train.py communication`（HCCL allReduce） | timeline `HostToDevice`/`allReduce`、`op_summary` 通信算子、`task_time`、`communication_statistic`、`COMMUNICATION_OP.rankSize=2` 等通信表；计算类交付件为场景可选 |
| 4 | `l0/test_msprof_pipeutilization.py::test_pipeutilization_metrics[sample-based]` | l0 | msprof_cli | 1 | msprof + resnet50，`--aic-mode=sample-based --llc-profiling=read --aic-metrics=PipeUtilization` | `ai_core_utilization`/`ai_vector_core_utilization` 指标列、通用 CSV、DB 表 |
| 5 | `l0/test_msprof_pipeutilization.py::test_pipeutilization_metrics[task-based]` | l0 | msprof_cli | 1 | 同上，`task-based/write` | 同上 |
| 6 | `l0/test_msprof_export_db_text.py::test_msprof_export_db_text` | l0 | msprof_cli | 1 | msprof + `train.py resnet50`，先删解析库与导出结果 | `--export=on --type=db` 只产 DB（output 目录仅允许 `finish.txt`）；`--export=on` 恢复采集时的全部交付件类型 |
| 7 | `l0/test_msprof_analyze_level0.py::test_msprof_analyze_level0` | l0 | hccl, msprof_cli | 2 | msprof（`--task-time=l0`）+ `train.py communication`（HCCL allReduce） | `sample.json` 确认为 level0；`--analyze=on` 产出 `communication.json` 与 `CommAnalyzerTime`（`allReduce` 算子及汇总耗时一致、细分耗时与 ratio 全为 `-1`、带宽为空/`CommAnalyzerBandwidth` 0 行）、跳过 `communication_matrix`；`--analyze=on --type=db` 仅产 DB 不产 JSON |
| 8 | `l0/test_msprof_reports_export.py::test_msprof_reports_export` | l0 | msprof_cli | 1 | msprof + `train.py resnet50`，`--reports` 只配 `csv_process` 的 op_summary/op_statistic | 只产出这两类 CSV，无 timeline JSON、无 DB；随后全量导出恢复采集时的全部交付件 |
| 9-13 | `l1/test_ai_core_metrics.py::test_ai_core_metrics[sample-arithmetic / sample-memory / sample-memory-l0 / sample-memory-ub / sample-resource-conflict]` | l1 | msprof_cli | 1 | msprof + resnet50，`sample-based/read` × 5 指标 | 对应指标列存在/非负 + 通用 CSV/DB |
| 14-18 | `l1/test_ai_core_metrics.py::test_ai_core_metrics[task-arithmetic / task-memory / task-memory-l0 / task-memory-ub / task-resource-conflict]` | l1 | msprof_cli | 1 | msprof + resnet50，`task-based/write` × 5 指标 | 同上 |
| 19 | `l1/test_msprof_aclgraph.py::test_acl_graph_scenarios[pure]` | l1 | aclgraph, torchnpu_profiler | 1 | `train.py acl_graph --prof-path`（torch_npu.profiler） | `ASCEND_PROFILER_OUTPUT` 的 kernel_details/api_statistic/op_statistic/step_trace_time/trace_view/DB；Add/MatMul 记录与 Input Shapes 非 N/A |
| 20 | `l1/test_msprof_aclgraph.py::test_acl_graph_scenarios[triton]` | l1 | aclgraph, triton, msprof_cli | 1 | msprof + `src/acl_graph_and_triton.py` | `op_summary` 中 `triton_kernel_add` 存在、`Model ID` 非默认无效值 |
| 21 | `l1/test_msprof_aclgraph.py::test_acl_graph_scenarios[inductor]` | l1 | aclgraph, triton, msprof_cli | 1 | msprof + `src/acl_graph_and_triton_inductor.py` | 所有 `triton*` 行 `Model ID` 有效 |
| 22 | `l1/test_msprof_torchair.py::test_msprof_torchair_add` | l1 | torchair, torchnpu_profiler | 1 | `train.py torchair_add --prof-path` | kernel_details/operator_details/api_statistic/op_statistic/step_trace_time/trace_view/DB；Add 记录与 Input Shapes |
| 23 | `l1/test_msprof_triton.py::test_msprof_triton` | l1 | triton, msprof_cli | 1 | msprof + `src/triton_op.py` | `op_summary` 中 Triton/ACL 算子名与 OP Type；原生 `triton_kernel_*` 的 shape 列非 N/A |
| 24 | `l1/test_msprof_ascendc_matmul.py::test_msprof_ascendc_matmul[matmul]` | l1 | ascendc, msprof_cli | 1 | AscendC 构建（tmp）+ msprof 直调 demo | `task_time`/`op_summary`/`op_statistic` 中 `mmad_custom` 记录 + 通用 CSV/DB |
| 25 | `l1/test_msprof_ascendc_matmul.py::test_msprof_ascendc_matmul[matmul-leakyrelu]` | l1 | ascendc, msprof_cli | 1 | 同上（Matmul+LeakyReLU 样例） | `mmad_vec_custom` 记录 + 通用 CSV/DB |
| 26 | `l1/test_upstream_enum.py::test_upstream_enum_alignment[data-type]` | l1 | upstream_enum, cpu_only | 0 | 不采集（实时拉取上游头文件） | `C_DataType` 与本仓库 Python/C++ 枚举包含关系、同值异名、两份副本一致性 |
| 27 | `l1/test_upstream_enum.py::test_upstream_enum_alignment[data-format]` | l1 | upstream_enum, cpu_only | 0 | 同上 | `C_Format` 与 Python/C++ 数据格式枚举对齐 |
| 28 | `l1/test_upstream_enum.py::test_upstream_enum_alignment[module-id]` | l1 | upstream_enum, cpu_only | 0 | 同上 | `ModuleName` 与 `MODULE_NAME_TABLE` 对齐 |

## 校验机制

- 采集类校验：`checkers/runner.py` 按交付件逐个执行既有 checker 方法，聚合为
  「交付件 → 校验项 → 差异 → 建议」的失败报告；`OPTIONAL_CHECKS`/`OPTIONAL_DB_TABLES`
  用于表达「场景不涉及则允许不产出，产出则严格校验」。
- 自定义校验函数（acl_graph/torchair/triton）：由 `st_framework/verify.py::assert_verify`
  包装，按「交付件缺失 / 断言不符 / 执行异常」分类。
- 覆盖矩阵：`result/coverage_matrix.json` 记录实际产出但未断言的交付件。
- 环境边界：netdev 空快照、缺卡、缺 triton/torchair/AscendC 工具链均以 skip 呈现并注明原因；
  上游枚举用例在 `gitcode.com` 不可达时 skip（`MSPROF_ST_REQUIRE_NETWORK=1` 可改为失败上报）。
