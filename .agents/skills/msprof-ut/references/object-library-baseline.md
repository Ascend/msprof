# 共享 OBJECT 库：事实与数值速查

这里只放改 UT CMake 时要用到的事实和数字。完整方案、实测过程和内存分析在本地目录 `.dsh-artifacts/ci-smoke-analysis/`（不入库）。

## 1. 做法

做法：在 `test/msprof_cpp/analysis_ut/CMakeLists.txt` 里给每个产品源码目录建一个 OBJECT 库：

```cmake
file(GLOB utobj_analysis_csrc_infrastructure_utils_SRCS "${TOP_DIR}/analysis/csrc/infrastructure/utils/*.cpp")
add_library(utobj_analysis_csrc_infrastructure_utils OBJECT ${utobj_analysis_csrc_infrastructure_utils_SRCS})
```

各模块的 `CMakeLists.txt`、以及被 3 个 target 共享的 `native_topology_sources.cmake`，把原来的 `aux_source_directory(${TOP_DIR}/analysis/...)` 换成：

```cmake
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_utils>)
```

如果某棵树里已经有 `ut_use_sources(var rel)` helper（按需建库），等价写法是一行：

```cmake
ut_use_sources(SOURCES analysis/csrc/infrastructure/utils)
```

helper 参考写法：

```cmake
function(_ut_obj_name rel out)
    string(REGEX REPLACE "[^A-Za-z0-9_]" "_" _mangled "${rel}")
    set(${out} "utobj_${_mangled}" PARENT_SCOPE)
endfunction()

function(ut_use_sources var rel)
    _ut_obj_name("${rel}" _lib)
    if(NOT TARGET ${_lib})
        file(GLOB _srcs CONFIGURE_DEPENDS "${TOP_DIR}/${rel}/*.cpp")
        if(NOT _srcs)
            return()          # 纯头文件目录直接跳过
        endif()
        add_library(${_lib} OBJECT ${_srcs})
    endif()
    set(_var_value ${${var}})
    list(APPEND _var_value "$<TARGET_OBJECTS:${_lib}>")
    set(${var} "${_var_value}" PARENT_SCOPE)
endfunction()
```

两种写法效果相同：同一个产品目录在整棵 UT 树里只编一次，17 个用例 target 共用这批对象文件。个别只用到单个文件的场景用 `utfile_*` 对象库。

## 2. 改动范围

本次改造：19 个文件、+475 / −322，全部在 `test/msprof_cpp/analysis_ut/` 下。

| 项 | 数量 |
|---|---|
| 顶层 `CMakeLists.txt` 新增 | 62 个按目录的对象库（61 个产品源码库、1 个测试桩库）+ 30 个按单文件的对象库 + 7 个公共 include + `find_package(Python)` |
| 模块/共享 cmake 改动 | 18 个（17 个模块 CMakeLists.txt 和 native_topology_sources.cmake） |
| 公共 include | `platform/securec/include`、`analysis/csrc`、dump_tools、dump_tools/csv_tool、process_control、domain/services、`Python_INCLUDE_DIRS` |
| 仍然重复的编译 | 当前 PR 源码树为 29 次、涉及 29 个产品文件（目录库和单文件库重叠，各编译 2 次） |

## 3. 验收数值（同一棵树、-j32）

首次改造时那棵树的数据（master 后续新增源码，绝对数量会随之增加）：

| 指标 | 优化前 | 优化后 |
|---|---|---|
| 总编译调用 | 1664 | **606** |
| 产品源码编译 | 1344 次（唯一 263 个文件） | **292 次** |
| 产品源码重复率 | 80.4% | **9.9%** |
| 单个文件最多编译次数 | 17 | 2–3 |
| 用例 | 1970 / 248 suite | 1970 / 248 suite |
| `*_utest` 二进制 | 17 个 / 1864.3 MB | 17 个 / 1864.3 MB |
| 墙钟 | 272.8 s | 147.4 s |
| CPU 时间 | 7761 s | 3182 s |

CI 上的实测：`UT_msprof` 阶段从 332 s 降到 227 s（−31.6%），C++ 阶段从 237 s 降到 124 s（−47.7%），总编译从 1740 降到 634。

### 3.1 当前 master 同树复测

2026-12-08 在 aarch64（256 核，`make -j32`）上对同一份 master 代码做改造前后对比（只差 `analysis_ut` 下的 19 个 CMake 文件）：

| 指标 | 改造前 | 改造后 | 变化 |
|---|---|---|---|
| 墙钟 | 294.5 s | **164.8 s** | −44.0% |
| CPU 时间 | 8502 s | 3495 s | −58.9% |
| 总编译调用 | 1816 | **659** | −63.7% |
| UT 相关编译（产品 + 测试源码） | 1724（1474 + 250） | **573（323 + 250）** | −66.8% |
| 产品源码编译 | 1474 次 / 294 个唯一文件 | **323 次 / 294 个唯一文件** | −78.1% |
| 产品源码重复率 | 80.1% | **9.0%** | — |
| 用例 | 2286，0 失败 | 2286，0 失败 | 一致 |

## 4. 资源约束

| 项 | 实测 |
|---|---|
| 构建峰值（进程树 RSS，-j32） | 15.5–16.5 GB（优化前 13.7–15.2 GB）；单进程峰值仍是 `ld` 的 2.4 GB，没变 |
| 内存均值 / 内存积分 | −19% / −50% |
| `-j16` | 峰值 9.9–11.3 GB，墙钟 209–213 s |
| 只用例执行阶段 | 4.6 s，0.41–0.42 GB（没有变化） |
| 容器 `/dev/shm` | 小于 2 GB 时 `viewer_utest` 可能 exit 139 |
| 决定 OOM 的指标 | anon 约 13–15 GB，不是含 page cache 的 `memory.current` |

## 5. 文档版本规则

- 版本号对应“工作区交付的方案版本”，和 git 提交、PR、合入节奏无关。
- 每次有改动就把子版本号 +1（v1.1 → v1.2 → v1.3……）：先复制上一版为 `-vX.Y.md`，再在新副本上改，旧版原样保留。
- 每份副本开头写“本次改动点”：改了什么、为什么改、怎么验证、影响范围。

## 6. 相关入口

| 用途 | 入口 |
|---|---|
| 构建（和 CI 同口径） | `scripts/execute_cpp_test_case.sh`（`cmake ../ -DPACKAGE=ut -DMODE=all` + `make -j$(nproc)`） |
| 覆盖率 | `scripts/generate_coverage_cpp.sh`（同一套 CMake，改完要复核 lcov 采集） |
| CI 定义 | `.gitcode/workflows/PR-pipeline_full.yml`（UT job 用 `cpu=32`） |
| 用例清单 | 冒烟见 `test/st/st_case_summary.md`；C++ UT 见 `analysis_ut/**/CMakeLists.txt` |
