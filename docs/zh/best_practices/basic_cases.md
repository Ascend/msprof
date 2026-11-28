# ResNet50训练模型性能分析

本案例以ResNet50训练模型为例，演示如何使用华为昇腾MindStudio提供的msProf性能分析工具，完成性能数据的采集、解析与瓶颈定位。

## 1. 前置准备

### 1.1 环境要求

- 已安装昇腾NPU驱动和CANN软件（包含Toolkit和ops包），请参见《[CANN 快速安装](https://www.hiascend.com/zh/cann/download)》。
- 已安装与CANN版本配套的PyTorch、torch_npu和torchvision；容器环境准备及依赖安装可参考《[msProf 快速入门](../quick_start/msprof_quick_start.md#21-环境准备必做)》。
- 已安装MindStudio Insight可视化分析工具，请参见昇腾社区MindStudio[下载](https://www.hiascend.com/zh/developer/software/mindstudio/download)页面。

### 1.2 配置环境变量

在运行训练脚本的Linux环境中执行以下命令配置CANN环境变量，路径请按实际安装位置调整。

```bash
source /usr/local/Ascend/cann/set_env.sh
```

### 1.3 验证工具可用性

执行以下命令确认msProf工具版本正常。

```bash
msprof --version
```

同时验证NPU设备状态，确保设备可正常使用。

```bash
npu-smi info
```

### 1.4 准备ResNet50训练脚本

请参照《[msProf 快速入门：准备模型训练代码](https://gitcode.com/Ascend/msprof/blob/master/docs/zh/quick_start/msprof_quick_start.md#221-准备模型训练代码)》，在已配置好Python依赖和CANN环境的Linux终端中执行该节命令，生成`~/train.py`，然后返回本文继续采集。

该示例使用随机数据训练2个epoch，仅用于生成性能数据。脚本默认自动选择空闲NPU；如需指定设备，请按照快速入门中的说明修改设备编号。

## 2. 使用工具

### 2.1 性能数据采集

使用msProf命令行工具采集训练模型的性能数据。

```bash
msprof --output="./prof_data" --task-time=l1 python3 "${HOME}/train.py"
```

| 参数 | 说明 |
|------|------|
| --output | 性能数据的存放路径，默认为AI任务文件所在目录。 |
| --task-time | 采集数据级别，默认为l0级别。 |

命令执行后会打印训练损失和采集、解析进度，日志示例如下。具体日志、损失值和目录名称会因版本及运行环境而异：

![图一](../figures/msprof_collection_result.png)

**其他常见命令示例**：

```bash
# 传入Python脚本及参数
msprof --output=/home/projects/output python3 /home/projects/MyApp/out/sample_run.py param1 param2

# 传入二进制可执行程序
msprof --output=/home/projects/output /home/projects/MyApp/out/main

# 传入二进制程序及参数
msprof --output=/home/projects/output /home/projects/MyApp/out/main parameter1 parameter2

# 传入Shell脚本及参数
msprof --output=/home/projects/output /home/projects/MyApp/out/sample_run.sh param1 param2
```

### 2.2 性能数据解析

采集命令默认会自动解析并导出性能数据。若已生成所需报告，可直接进入第2.3节；如需单独解析或重新导出，可执行以下命令：

```bash
msprof --export=on --output="./prof_data"
```

采集阶段会在`./prof_data`下生成`PROF_*`目录，解析导出结果保存在对应目录中。下文的`PROF_XXX`代表本次采集生成的实际目录名，使用命令时请替换。CSV和Timeline JSON等文件位于`mindstudio_profiler_output`目录，具体交付件取决于采集内容和导出参数。

### 2.3 查看性能数据

1. 查看生成的文件结构。

    ```bash
    ls -la ./prof_data/PROF_XXX/
    ```

    ![图二](../figures/prof_data_structure.png)

    采集解析数据格式和交付件请参见《[性能数据文件参考](../user_guide/profile_data_file_references.md)》。

2. 使用MindStudio Insight可视化分析。

    将`./prof_data/PROF_XXX`目录拷贝至安装了MindStudio Insight的本地环境，并在工具中导入该目录进行可视化分析。MindStudio Insight提供了多种数据呈现形式，包括时间线视图、通信分析、计算耗时等可视化呈现，帮助用户快速定位性能瓶颈。
