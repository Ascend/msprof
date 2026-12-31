# test/st 用例全景

> 122 个 pytest item（22 个文件）。marker 说明与运行方式见 [README.md](README.md)。
> 采集用例通过 `msprof` CLI 包裹应用，或在代码内调用 `torch_npu.profiler`、`torch.profiler`。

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

## profile冒烟

`daily_smoke` 共 94 个节点，包含下表的 33 个 PTA 节点、[MSPTI 与 ACLprof 专项](#mspti-与-aclprof-专项)的 59 个节点和 [Graph 回放专项](#graph-回放专项)的 2 个节点。执行、复跑和结果记录见 [Agent 指南](../AGENTS.md)。

下表覆盖 `smoke_test/910b_arm/testcase/pta_smoke` 的 26 个启用场景及恢复的 GC，AI Core 的 7 组参数各自运行一次。节点均相对于 `cases/l1/`。表中独占用例申请整个卡池，数字表示实际使用的卡数。CLI 指标、CLI 通信及原 TorchAir Add 仍按原 marker 运行。

| 源场景 | pytest 节点 | 卡数 | 核心校验 |
| --- | --- | --- | --- |
| `default` | `test_pta_profile.py::test_profile_config[default]` | 1 | 只设置 trace 回调，保留 API 默认值。校验前反向、Conv2D、TransData、Step 列与 DB 字段。 |
| `experimental_config_l1_default` | `test_pta_profile.py::test_profile_config[level1]` | 1 | 显式配置 Level1，保留 CPU/NPU 活动、时间线事件及 Step 1、2。 |
| `experimental_config_l2_default` | `test_pta_profile.py::test_profile_config[level2]` | 1 | 用同一参数化函数走 Level2，分别核对两个 Step、算子和时间线。 |
| `all_params` | `test_pta_metrics.py::test_pta_metrics[all_params]` | 1 | Level2、ArithmeticUtilization、L2 Cache、系统开关、Text 和 DB。核对算子、内存、系统事件及字段顺序。 |
| `jit_compile_true` | `test_pta_profile.py::test_profile_config[jit]` | 1 | 在独立进程开启 JIT，训练前初始化模型，检查卷积、转换算子、Step 与 4 张内存表字段。 |
| `task_queue_0` | `test_pta_profile.py::test_profile_config[queue-off]` | 1 | 在加载 PTA 前设置 `TASK_QUEUE_ENABLE=0`，检查时间线无异步任务队列事件。 |
| `experimental_aic_metrics` | `test_pta_metrics.py::test_pta_experimental_aic_metrics` | 1 | 逐项核对 `kernel_details.csv` 中的 PMU 列。参数为 `PipeUtilization`、`ArithmeticUtilization`、`Memory`、`MemoryL0`、`ResourceConflictRatio`、`MemoryUB`、`L2Cache`。 |
| `host_sys` | `test_pta_metrics.py::test_pta_metrics[host_sys]` | 1 | Level1 开启主机和互联采集。检查 CPU、内存、PCIe、HCCS、NIC、RoCE 事件及算子和 DB。 |
| `cpu_memory` | `test_pta_metrics.py::test_pta_metrics[cpu_memory]` | 1 | 只选 CPU activity，仍在 NPU 上训练。检查 PTA、PTA+GE、aten 算子内存和 Step。 |
| `npu_memory` | `test_pta_metrics.py::test_pta_metrics[npu_memory]` | 1 | 选择 NPU activity，保留 JIT。检查 APP、PTA+GE、GE、图算子和内存 DB。 |
| `sys_io_db` | `test_pta_concurrency.py::test_pta_hccl[sys_io_db]` | 2 | 双 rank AllReduce，Level2 开启 sys_io，关闭数据精简，仅导出 DB。核对 NETDEV_STATS、NIC、RANK_DEVICE_MAP 等 24 张表的字段。 |
| `type_db` | `test_pta_export.py::test_pta_export[type_db]` | 1 | 经 PTA ExportType.Db 导出 Level1 数据，校验必需表、TASK_PMU_INFO 和列顺序。 |
| `add_metadata` | `test_pta_export.py::test_pta_export[add_metadata]` | 1 | 分别写入字符串和 JSON 元数据，读取 profiler_metadata.json，检查两个键及对应内容。 |
| `experimental_config_record_op_args` | `test_pta_export.py::test_pta_export[experimental_config_record_op_args]` | 1 | 开启 record_op_args，确认本次运行恰好生成一个匹配的算子参数目录。 |
| `export_chrome_trace_and_stacks` | `test_pta_export.py::test_pta_export[export_chrome_trace_and_stacks]` | 1 | 调用两种导出 API，检查 Chrome Trace 与 stacks 产物均非空。 |
| `output_permission_check` | `test_pta_metrics.py::test_pta_metrics[output_permission_check]` | 1 | 复用全开关驱动，在独立进程设 umask 0077，确认有产物，按权限位递归检查目录上限 0750、文件上限 0640。 |
| `start_stop` | `test_pta_export.py::test_pta_export[start_stop]` | 1 | 显式调用 start 和 stop，检查时间线、算子、内核与内存记录。 |
| `mutil_repeat` | `test_pta_export.py::test_pta_export[mutil_repeat]` | 1 | 核对三组产物，按采集窗口匹配时间线与 kernel 的 Step 3/4、7/8、11/12。 |
| `multi_start_stop_in_thread` | `test_pta_concurrency.py::test_pta_multi_start_stop_in_thread` | 1 | 保留三线程并发及单个子线程内的五轮启停。逐轮检查独立目录、Trace、日志和 DB。 |
| `multi_thread_with_mstx` | `test_pta_concurrency.py::test_pta_multi_thread_with_mstx` | 3 | 真实执行三卡打点，核对三种标记和租约分配的物理 Device ID。 |
| `communication` | `test_pta_concurrency.py::test_pta_hccl[communication]` | 2 | 双 rank 执行 5 次 SUM AllReduce 和 Broadcast，检查 Step 1/2、通信事件、通信 JSON、HCCL/HCCP 内存及 34 张表。 |
| `torchair_all_params` | `test_msprof_torchair.py::test_pta_torchair_all_params` | 1 | 在已有 TorchAir 文件中增加 Level2 编译负载，验证 MatMul、Add、Mul、内存、Text 和 DB。 |
| `dynamic_all_params` | `test_pta_dynamic.py::test_pta_dynamic_all_params` | 独占，1 | 训练中两次改写动态配置，分别核实 3–4 和 8–9 两个窗口的 Text、DB、Step 和 39 张表字段。 |
| `msmonitor_npu_monitor` | `test_pta_dynamic.py::test_pta_msmonitor[msmonitor_npu_monitor]` | 独占，2 | 预加载 libmspti.so，覆盖 7 秒采集及 8 秒上报间隔。逐库检查 Marker、Kernel、API、Communication 四类数据的专用字段。 |
| `msmonitor_npu_trace` | `test_pta_dynamic.py::test_pta_msmonitor[msmonitor_npu_trace]` | 独占，2 | 通过 dyno 启用模块采集，核对 Step 10、11、MatMul、Reduce、allReduce、L2、系统指标及 38 张表字段。 |
| `complete_process` | `test_pta_dynamic.py::test_pta_msmonitor[complete_process]` | 独占，2 | 开启调用栈，核验两 rank 的 Text 及 42 张表字段。执行 advisor、compare、cluster，检查报告内容与退出状态。 |
| `opattr_gc_modules` | `test_pta_profile.py::test_gc_records` | 1 | 保留 20 张表及 PYTORCH_API.type=50003 断言，额外要求独立输出中的 GC_RECORD 至少含一条真实事件。 |

## MSPTI 与 ACLprof 专项

以下 59 个节点位于 `cases/l1/`，包括 MSPTI 53 个和 ACLprof 6 个，均标记为 `l1`、`daily_smoke`、`torchnpu_profiler` 和 `needs_cann`。
在 `test/st` 下运行 `python -m pytest -m l1 cases/l1/test_pta_mspti*.py cases/l1/test_pta_aclprof.py`，完整运行需要两张可用 NPU。

| pytest 节点 | 数量 | 卡数 | 采集与校验 |
| --- | ---: | ---: | --- |
| `test_pta_mspti.py::test_pta_mspti` | 5 | 1 | 两个 profiler 接口的单线程、多线程采集，以及 torch_npu 提前停止。原生 trace 检查 Runtime 和 Kernel 事件，PTA 产物检查 MatMul、Kernel 表头及 Flow 关联。 |
| `test_pta_mspti.py::test_pta_mspti_all_activities` | 1 | 1 | 原生 MSPTI 检查 MSTX 打点和范围、ACL API、异步 Memset、HtoD/DtoD/DtoH 拷贝、Overhead 及 MatMul Kernel 与 CPU 的 External id 关联。 |
| `test_pta_mspti.py::test_pta_mspti_taskqueue` | 6 | 1 | 多线程下发，检查 Flow 配对、时间顺序及 CPU 算子归属。 |
| `test_pta_mspti.py::test_pta_mspti_profile_twice` | 1 | 1 | 同一进程连续采集两次，分别校验两份 trace 的 Flow 配对。 |
| `test_pta_mspti_taskqueue.py::test_mspti_taskqueue_single_device` | 30 | 1 | 常规采集、同步下发、关闭采集、连续采集两次、CPU 作用域跨越采集启停。关闭采集时验证计算结果且无 trace，其他场景检查 MatMul、Add、ReduceSum 的关联与顺序。 |
| `test_pta_mspti_taskqueue.py::test_mspti_taskqueue_multi_device` | 10 | 2 | 单进程跨卡下发 MatMul 和 Add，检查设备归属、算子数量及重启后 ReduceSum 的关联残留。每组再用两个 HCCL rank 采集 AllReduce，核对归约结果、通信域、设备和流。 |
| `test_pta_aclprof.py::test_pta_aclprof` | 5 | 1 | 使用 LeNet 覆盖基础采集、周期调度、默认 activities、Level2 DB 和 Text + DB。按导出格式检查时间线、算子、内存、步号及数据库表结构。 |
| `test_pta_aclprof.py::test_pta_aclprof_all_params` | 1 | 1 | 复用 LeNet 全开关校验，检查系统资源、L2 Cache、算子参数、GC、MSTX、调用栈和采集配置，不启用 ftrace。 |

TaskQueue 参数组合覆盖 `TASK_QUEUE_ENABLE=0/1/2` 和 `PER_STREAM_QUEUE=0/1`，其中双卡重启仅使用队列模式 1、2。
关联专项根据 trace 格式校验 `ac2g` 起止事件与 Kernel 落点，或通过 Kernel 的 `External id` 匹配 CPU 算子。

## Graph 回放专项

`cases/l1/test_msprof_graph_replay.py` 中两个单卡用例均纳入 `daily_smoke`，需要 CMake 和 AscendC 工具链。通过 msprof CLI 动态采集，逐轮检查 Device 数据、task_track、capture_stream_info 和 task_time CSV 中的算子名称。

| pytest 节点 | 采集与校验 |
| --- | --- |
| `test_dynamic_repeat_stability` | 每组在同一进程中复用同一张图，连续采集两轮，每轮应有 64 条计算任务，共执行 3 组。 |
| `test_dynamic_post_after_one_replay` | 24 张图各回放一次后启动采集，检查采集窗口内仍有计算任务且名称有效。 |

## 校验机制

- 采集类校验：`checkers/runner.py` 按交付件逐个执行既有 checker 方法，聚合为
  「交付件 → 校验项 → 差异 → 建议」的失败报告；`OPTIONAL_CHECKS`/`OPTIONAL_DB_TABLES`
  用于表达「场景不涉及则允许不产出，产出则严格校验」。
- 自定义校验函数（acl_graph/torchair/triton）：由 `st_framework/verify.py::assert_verify`
  包装，按「交付件缺失 / 断言不符 / 执行异常」分类。
- 覆盖矩阵：`result/coverage_matrix.json` 记录实际产出但未断言的交付件。
- 环境边界：netdev 空快照、缺卡、缺 triton/torchair/AscendC 工具链均以 skip 呈现并注明原因；
  上游枚举用例在 `gitcode.com` 不可达时 skip（`MSPROF_ST_REQUIRE_NETWORK=1` 可改为失败上报）。
