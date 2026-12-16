---
name: msprof-ut
description: 新增或修改 msprof 的 UT 用例与 C++ UT CMake：用例质量按有效性、可诊断性、契约性等要求自检；C++ UT 沿用“每个产品源码目录只编一次、各用例共享对象文件”的写法，避免产品源码被重复编译，并验证编译量、用例数与通过率。适用于“新增 UT 用例”“改 UT CMake”“UT 编译变慢/重复编译”“用例质量自检”。
metadata:
  version: 1.0.0
  repository: Ascend/msprof
---

# msprof C++ UT 增量开发（共享 OBJECT 库）

UT 以前是“每个 `*_utest` 各编一遍产品源码”，同一批代码被编十几遍，八成编译量是重复的。现在改成：**每个产品源码目录只编一次 OBJECT 库，各用例 target 链接这些对象文件**。改完之后编译调用从 1664 降到 606，构建墙钟从 272.8 s 降到 147.4 s，CPU 时间减少约 59%，用例数与通过率不变。

本 Skill 负责一件事——**别在新增或修改用例时把这个前提破坏掉**，同时给出可复现的验收方法。

优化背景、实测数据和内存结论在本地目录 `.dsh-artifacts/ci-smoke-analysis/`（每次修改新增版本副本，规则见第 5 节）；具体数值和资源约束见 [references/object-library-baseline.md](references/object-library-baseline.md)。

## 适用场景与边界

- 触发：新增或修改 C++ UT 用例、新增 `*_utest` target、调整 `test/msprof_cpp/analysis_ut/**/CMakeLists.txt` 或 `native_topology_sources.cmake`、怀疑 UT 编译变慢或出现重复编译。
- 不适用：纯 Python UT（`test/msprof_python/`）走 [msprof-dev](../msprof-dev/SKILL.md)；CI 失败定位走 [gitcode-ci](../gitcode-ci/SKILL.md)；第一次把这套写法铺到基线（跨 19 个 CMake）按 msprof-dev 当独立改造做，验收仍用本 Skill 第 4 节的标准。
- 本 Skill 的 CMake 部分不动用例语义、断言和编译选项，只管“产品源码怎么进 target”；新增或修改用例本身时，仍需满足下文“用例质量要求”。

## 用例质量要求

用例自检与写法示例见 [assets/ut-case-template.md](assets/ut-case-template.md)。提交前逐项自检并在 PR/交付说明中写明；编译量与用例数验收不替代质量验收。

| 维度 | 要求 |
| --- | --- |
| **a. 有效性** | 每条用例必须有能失败的断言。禁止：空断言、print、只验证不抛异常、非空类弱断言、抄实现输出做期望值、mock 被测对象、sleep 等待、共享可变状态。 |
| **b. 可诊断性** | 用例名包含“单元 + 场景 + 预期”；断言失败信息包含期望与实际；输入构造一眼可见。 |
| **c. 契约性** | 只断言公开输出和协议边界（DB/HTTP/MQ 等）的 mock 调用；禁止私有状态断言、域内 mock 断言、复制粘贴用例（须参数化）、单用例多行为。 |
| **d. 负贡献** | 本次改动删除冗余用例、修了 flaky，或缩短了套件。 |
| **e. 极简性** | 无 mock，或 mock 外部依赖 < 50%；不读 mock 配置也能懂用例。 |
| **f. 确定性** | 新增用例通过乱序 + 重复执行验证（有 CI 记录或本地结果）。 |

- 先保证 a，再补齐 b、c，并尽量满足 d/e/f；做不到的项写明原因。
- 命名示例：`test_executeDownload_given_absFilePath_when_fileNotExist_then_throwException`，或“简短注释 + `test_executeDownload_ifFileNotExist()`”。
- 不得为了通过测试而删用例、放宽断言或跳过检查；新增行为或修复缺陷必须有回归用例。

## 前置条件与事实来源

1. 先按 [AGENTS.md](../../../AGENTS.md) 第 2、5 节看工作区和当前分支，别覆盖别人没提交的改动。
2. 确认共享 OBJECT 库的写法是否已经在树上：

   ```bash
   grep -rn "utobj_\|ut_use_sources" test/msprof_cpp/analysis_ut | head
   ```

   - 有 `utobj_` 库或 `ut_use_sources`：说明这套写法已经铺开，按本 Skill 改。
   - 都没有：当前还是“每个 target 各编一遍”的旧状态。这时**不要顺手全量改造**，先跟维护者确认；确实要连带做，按 msprof-dev 单独提交，用第 4 节口径验收。
3. 事实来源：`test/msprof_cpp/analysis_ut/CMakeLists.txt`（库定义和公共 include）、各模块 `CMakeLists.txt`、`native_topology_sources.cmake`、`scripts/execute_cpp_test_case.sh`（构建入口）、`scripts/generate_coverage_cpp.sh`（覆盖率入口）。

## 执行流程

### 1. 先判断属于哪种改动

| 改动 | 做法 |
|---|---|
| 只在已有 `*_utest` 里加/改用例文件（`*/test/*.cpp`） | 放进该模块的 `test/` 目录就行，不用碰产品源码引用 |
| 用例要用到**新的产品源码目录** | 在 `analysis_ut/CMakeLists.txt` 为该目录建一个 `utobj_*` 对象库，再在模块里 `list(APPEND ... $<TARGET_OBJECTS:...>)`；如果树上已有 `ut_use_sources` helper，一行即可 |
| 只需要某个目录里的**单个 `.cpp`** | 优先把整个目录纳入；确实要单文件时，建 `utfile_*` 对象库并引用它 |
| 新增一个 `*_utest` target | `add_executable` 之前用共享库引用收集产品源码，不要再写 `aux_source_directory(${TOP_DIR}/analysis/...)` |
| 改 `native_topology_sources.cmake` | 同样只用共享库引用。它被 3 个 target 共享，重复一次就是三份 |
| 目录里只有头文件（比如 `infrastructure/db/include`） | 不建库；`file(GLOB ...)` 拿不到 `.cpp` 时跳过，helper 也会自动返回 |
| 需要额外的头文件搜索路径 | 加到 `analysis_ut/CMakeLists.txt` 的公共 `include_directories`（securec、`analysis/csrc`、dump_tools、process_control、domain/services、Python 都已经在），别在每个 target 上重复加 |

### 2. 按规则改 CMake

**按目录建库（默认写法）**

在 `test/msprof_cpp/analysis_ut/CMakeLists.txt` 里加两行，目录名里的 `/` 换成 `_`：

```cmake
file(GLOB utobj_analysis_csrc_infrastructure_utils_SRCS "${TOP_DIR}/analysis/csrc/infrastructure/utils/*.cpp")
add_library(utobj_analysis_csrc_infrastructure_utils OBJECT ${utobj_analysis_csrc_infrastructure_utils_SRCS})
```

模块里改成引用对象文件：

```cmake
# 对：所有 target 共用同一批对象文件，目录只编一次
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_utils>)

# 错：每个 target 都会再编一遍，重复率会回到 80%
aux_source_directory(${TOP_DIR}/analysis/csrc/infrastructure/utils SOURCES)
```

如果树上已经有 helper，也可以写成一行（效果一样，可读性更好）：

```cmake
ut_use_sources(SOURCES analysis/csrc/infrastructure/utils)
```

规则：

- 产品源码**一律**通过共享对象库引入；`<VAR>` 用模块里已有的变量名（`SOURCES`、`DEVICE_PARSER_SOURCE` 这些），跟旁边代码保持一致。
- 单文件依赖只能用 `utfile_*` 库，不要在 `list(APPEND ...)` 里直接写 `${TOP_DIR}/analysis/xxx.cpp`。
- 不要另起一套 helper，也不要复制 helper 的实现；要扩展就改 `analysis_ut/CMakeLists.txt` 里那一份。
- 别动 `add_compile_options`、`add_link_options`、`_GLIBCXX_USE_CXX11_ABI` 和覆盖率插桩。这次优化只改变“编译产物怎么复用”，不改编译参数。

### 3. 静态检查

```bash
python3 .agents/skills/msprof-ut/scripts/check_ut_cmake.py
```

- 返回 0：没有违规；返回 1：还有 `aux_source_directory(${TOP_DIR}/analysis/...)` 或内联单文件；返回 3：树上还没有这套写法（会提示先确认）。
- 改完必须重跑，直到 0 违规。
- 需要新目录的库定义时，可以用 `python3 .agents/skills/msprof-ut/scripts/print_ut_object_lib.py analysis/csrc/xxx` 生成 CMake 片段。目录不存在或没有 `.cpp` 时，脚本返回 2。

### 4. 构建验证

在标准构建环境里跑和 CI 等价的 UT 构建（Linux，CANN 环境按安装指南准备）：

```bash
cd test/build_llt   # 或者新建一个干净目录
cmake ../ -DPACKAGE=ut -DMODE=all
make -j32 2>&1 | tee /tmp/ut_build.log
```

再用干净构建的完整日志查重复编译。未识别到产品源码编译记录时，脚本返回 2，统计无效：

```bash
python3 .agents/skills/msprof-ut/scripts/check_ut_build_log.py /tmp/ut_build.log
```

调整对象库布局后，运行 `bash scripts/generate_coverage_cpp.sh analysis` 验证全量覆盖率。需要增量报告时追加 `diff`，并把 `DIFF_BASE` 指向有实际 C++ 改动可比较的基线。覆盖率脚本按产品源码的计数文件目录采集，兼容共享 OBJECT 库和直接编译产品源码的 `*_utest`。

判据（下面是优化后的实测值，允许 ±10% 浮动）：

| 指标 | 期望 |
|---|---|
| UT 相关编译（产品源码 + 测试源码） | 同一棵树约 570–650（当前 master 实测 573）；新增产品目录后大致等于多出该目录的 `.cpp` 数量，**不是**乘以 target 数 |
| 产品源码重复率 | ≤ 10%（改造后 9.0%–9.9%，改造前约 80%） |
| 单个文件最多被编译几次 | ≤ 3（优化后是 2–3 次，来自目录库和单文件库的重叠） |
| C++ 用例 | 1970 个 / 248 个 suite，0 失败（新增用例后按预期增加） |
| `*_utest` 二进制 | 17 个，新增 target 时 +1 |
| 二进制大小 | 和改动前同一个 target 保持一致（这次优化不改产物内容） |

本机跑不了标准构建时，说明缺的是环境（CANN、依赖、架构）还是数据，并至少完成第 3 步的静态检查和 `cmake` 配置；不能拿“配置成功”当作用例通过。

### 5. 文档与版本

- 方案说明放在本地 `.dsh-artifacts/ci-smoke-analysis/`。版本号只跟工作区交付的方案版本走，和 git 提交、PR、合入节奏没关系。
- 每次有改动都先把上一版复制成 `-vX.Y.md`（子版本号 +1：v1.1 → v1.2 → v1.3……），在新副本上改，旧版原样保留。
- 每份副本开头写“本次改动点”：改了什么、为什么改、怎么验证、影响范围；需要时把上一版的改动点也留在下面，方便追溯。
- 仓库里不引用 `.dsh-artifacts/` 的具体路径（这个目录不入库），SKILL 里只用目录名说明。

## 授权与安全

| 操作 | 授权 |
|---|---|
| 读代码、改本地 CMake 和用例、本地构建与检查 | 自主执行 |
| 提交、推送、创建或更新 PR、评论、触发 CI | 需要任务明确要求或用户明确授权（见 AGENTS.md 第 4 节） |
| 改 CI 定义、放宽断言、跳过检查 | 需要单独确认；不能靠删用例或放宽断言换通过 |

## 完成标准

- `check_ut_cmake.py` 返回 0（如果树上还没铺开这套写法，返回 3 并说明情况）。
- `check_ut_build_log.py` 没有超阈项：重复率 ≤10%，单文件 ≤3 次。
- 用例数符合预期、0 失败；二进制数量和大小与预期一致。
- 新增/修改的用例已按“用例质量要求”a~f 自检；未满足项写明原因。
- 变更说明写清：改了哪些 CMake、新增或复用了哪些对象库、跑了什么命令、结果如何、还有什么没覆盖。
- 文档有改动时，已经生成新的版本副本并写了改动点。

## 常见错误

| 现象 | 原因 | 处理 |
|---|---|---|
| 编译次数比基线多出几十到几百 | 新 target 又用了 `aux_source_directory(${TOP_DIR}/analysis/...)` | 改成共享对象库引用 |
| 某个目录被编了 N 次（N 是引用它的 target 数） | 共享的 `native_topology_sources.cmake` 或内联单文件导致 | 改成共享对象库引用或 `utfile_*` |
| `add_library` 报 “No SOURCES given” | 给纯头文件目录建了库 | 跳过这种目录，或让 helper 自动返回 |
| 链接报 `multiple definition` | 同一个文件既来自目录库又来自 `utfile_*`，还被同一个 target 引用 | 二选一：要么移出目录库覆盖范围，要么在 target 里只引用其中一个 |
| `viewer_utest` 段错误（exit 139） | 容器 `/dev/shm` 只有 64 MB | 构建或运行容器加 `--shm-size=2g` |
| 内存峰值变高、被 OOM | 编译压缩之后链接更集中，`-j32` 峰值约 15–16 GB（其中 anon 13–15 GB） | 降到 `-j16`（峰值约 10–11 GB），或者确认 runner 内存上限 ≥20 GB |
| 覆盖率报告缺数据 | `generate_coverage_cpp.sh` 走同一套 CMake，要确认 lcov 收到 OBJECT 库的 `.gcda` | 改完 CMake 跑一次覆盖率脚本并核对报告 |
