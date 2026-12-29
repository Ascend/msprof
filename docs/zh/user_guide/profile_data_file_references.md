# 性能数据文件参考

## 总体说明<a name="ZH-CN_TOPIC_0000002509383183"></a>

采集性能原始数据，并解析导出成可视化的性能数据文件后，文件目录结构及主要文件如下。

**目录结构及文件说明<a name="zh-cn_topic_0000001798537961_section469834321910"></a>**

性能数据目录结构示例如下：

   ```ColdFusion
    PROF_XXX
    ├── host   // Host侧性能原始数据，用户无需关注
    │   └── data
    ├── device_{id}   // Device侧性能原始数据，用户无需关注
    │   └── data
    ├── msprof_{timestamp}.db  // DB类型的性能数据
    ├── mindstudio_profiler_output   // Text类型的性能数据
        ├── msprof_{timestamp}.json
        ├── op_summary_{timestamp}.csv
        └── ...
    PLATFORM_{timestamp}_{random_id}   // NUMA性能数据结果，当前用于内部可视化绘图，用户无需关注
    ├── platform.db
    └── metrics.csv
   ```

上述PROF_XXX目录中的性能数据文件主要包括如下类型：

- **DB**：`msprof_{timestamp}.db`文件

  以DB格式存放解析后的性能数据，该文件汇总所有性能数据，具体表结构与内容请参见[DB格式性能数据文件](profile_data_file_references_db.md)。

- **Text**：`mindstudio_profiler_output`目录

  存放解析后的Text类型性能数据，包含以下两类文件：

  - Timeline信息文件（`msprof_{timestamp}.json`）

    使用MindStudio Insight打开，可视化展示AI任务运行时各层级算子的调用关系与执行时序。

  - Summary信息文件（目录下的csv格式文件）

    多维度的统计摘要信息；以表格形式汇总运行耗时。

  详细介绍请参见[Text格式性能数据](#ZH-CN_TOPIC_0000002509383184)。

上述PLATFORM_{timestamp}_{random_id}目录详细介绍请参见[PLATFORM\_{timestamp}\_{random\_id}](#ZH-CN_TOPIC_0000012509383185)。

## Text格式性能数据<a name="ZH-CN_TOPIC_0000002509383184"></a>

### 常用交付件

#### msprof_*.json（timeline数据总表）<a name="ZH-CN_TOPIC_0000002477303238"></a>

**产品支持情况<a name="zh-cn_topic_0000001751419248_section5889102116569"></a>**

> [!NOTE]
>
> 昇腾产品的具体型号，请参见《[昇腾产品形态说明](https://www.hiascend.com/document/detail/zh/Glossary/productform/hardwaredesc_0001.html)》

<!-- npu="960" id85 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id85 -->
<!-- npu="950" id84 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id84 -->
<!-- npu="A3" id83 -->
- Atlas A3系列产品：支持
<!-- end id83 -->
<!-- npu="910b" id82 -->
- Atlas A2系列产品：支持
<!-- end id82 -->
<!-- npu="310b" id81 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id81 -->
<!-- npu="310p" id80 -->
- Atlas推理系列产品：支持
<!-- end id80 -->
<!-- npu="910" id79 -->
- Atlas训练系列产品：支持
<!-- end id79 -->

timeline数据总表文件为msprof\_\*.json。

msprof\_\*.json在“chrome://tracing”中展示如下。

**图 1** timeline汇总展示<a name="zh-cn_topic_0000001751419248_fig10608132131617"></a>
![timeline数据总表在chrome://tracing中的汇总展示，含应用层、CANN层、底层NPU数据和算子详情区域](../figures/timeline汇总展示.png)

如[图1](#zh-cn_topic_0000001751419248_fig10608132131617)所示，timeline汇总数据主要展示如下区域：

- 区域1：应用层数据，包含上层应用运行的耗时信息，需要使用msproftx采集或其他框架场景采集。
- 区域2：CANN层数据，主要包含Runtime等组件以及Node（算子）的耗时数据。
- 区域3：底层NPU数据，主要包含Ascend Hardware下各个Stream任务流的耗时数据和迭代轨迹数据、Communication和Overlap Analysis通信数据以及其他昇腾AI处理器系统数据。
- 区域4：展示timeline中各算子、接口的详细信息（单击各个timeline时展示）。

> [!NOTE]
>
> - timeline数据总表的数据在[性能数据文件参考](profile_data_file_references.md)均有对应数据的详细介绍。
> - [图1](#zh-cn_topic_0000001751419248_fig10608132131617)中各区域的数据与采集场景有关，例如区域1仅在msproftx或其他框架场景采集时生成；Communication和Overlap Analysis通信数据仅在多卡、多节点或集群等存在通信的场景可采集到数据等。请以采集数据实际情况为准。
> - msprof\_\*.json展示的数据是迭代内的数据，迭代外的数据不展示。

**查看算子下发方向<a name="zh-cn_topic_0000001751419248_section174114535213"></a>**

在tracing中查看.json文件时，开启“Flow events”下的选项后，应用层算子到NPU算子之间通过连线方式展示下发到执行的对应关系。如[图2](#zh-cn_topic_0000001751419248_fig490591821019)所示。

主要包括的对应关系有：

- async\_npu：应用层算子 \> Ascend Hardware的NPU算子的下发执行关系。
- MsTx：推理训练进程打点任务 \> Ascend Hardware的NPU打点算子的下发执行关系。调用aclprofMarkEx接口打点时生成。
- async\_task\_queue：应用层Enqueue \> Dequeue的入队列到出队列对应关系。
- HostToDevice：CANN层Node（算子） \> Ascend Hardware的NPU算子的下发执行关系（Host到Device）。
- HostToDevice：CANN层Node（算子） \> Communication通信算子的下发执行关系（Host到Device）。
- HostToDevice(*)：Host侧的CANN层API到Device侧执行算子的下发关系，其中`*`代表不同的连线场景，当前仅支持Graph。
- fwdbwd：前向API \> 反向API。

> [!NOTE]
>
> - 由于软件测量的昇腾AI处理器频率与真实频率有误差，以及Host与Device的时间同步误差，可能会出现下层算子因错位而无法连线的问题。
> - 各层的对应关系是否呈现与对应采集场景是否采集该数据有关，请以实际情况为准。

**图 2** 算子映射关系<a name="zh-cn_topic_0000001751419248_fig490591821019"></a>
![开启Flow events后应用层算子到Ascend Hardware中NPU算子的下发执行连线映射示例](../figures/算子映射关系.png)

通过单击连线两端的算子或接口，即可查看算子下发的方向。如[图3](#zh-cn_topic_0000001751419248_fig11692135416129)所示。

**图 3** 算子信息<a name="zh-cn_topic_0000001751419248_fig11692135416129"></a>
![选定算子或接口的详情面板，Event(s)列显示出入方向，Link列显示映射关系两端信息](../figures/算子信息.png)

其中Event\(s\)列查看该算子或接口的出入方向，Link列查看映射关系两端的信息。

<!-- npu="960,950,A3,910b,310b" id14 -->
**查看AI Core频率**<a name="zh-cn_topic_0000001751419248_section9194165318231"></a>

支持的产品：

<!-- npu="960" id90 -->
- Ascend 960PR&960DT系列产品
<!-- end id90 -->
<!-- npu="950" id89 -->
- Ascend 950PR&950DT系列产品
<!-- end id89 -->
<!-- npu="A3" id17 -->
- Atlas A3系列产品
<!-- end id17 -->
<!-- npu="910b" id16 -->
- Atlas A2系列产品
<!-- end id16 -->
<!-- npu="310b" id15 -->
- Atlas 200I/500 A2推理产品
<!-- end id15 -->

msprof\_\*.json下的“AI Core Freq”层级展示AI Core芯片在执行AI任务的过程中频率的变化情况，如[图4](#zh-cn_topic_0000001751419248_fig66071155154219)所示。

**图 4** 查看AI Core频率<a name="zh-cn_topic_0000001751419248_fig66071155154219"></a>
![AI Core Freq层级频率曲线，标出高频运行与降频时段以及降频对任务性能的影响](../figures/查看AI-Core频率.png)

在148089.72045898438时刻下，AI Core处于高频状态，而在170178.44116210938时刻频率降低，那么在该时间段下AI任务的性能必然下降。AI Core芯片可能因温度升高，触发保护机制，降低频率；也可能因当前无AI任务运行，AI Core进入低功耗状态而降频。

在发生变频时，实际变频时间与软件监测到的时间存在0\~1ms的延时，该延时可能导致变频前后统计出的算子执行时间与实际不符。
<!-- end id14 -->

<!-- npu="960,A3,910b" id18 -->
**SIO数据分析<a name="zh-cn_topic_0000001751419248_section18441122912161"></a>**

支持的产品：

<!-- npu="960" id86 -->
- Ascend 960PR&960DT系列产品
<!-- end id86 -->
<!-- npu="910b" id19 -->
- 对于Atlas A2系列产品，该数据均为0，不具有参考性。
<!-- end id19 -->
<!-- npu="A3" id20 -->
- Atlas A3系列产品
<!-- end id20 -->

msprof\_\*.json下的“SIO”层级展示通道间传输带宽的信息。

Atlas A3系列产品中，SIO数据的每条流使用两条虚拟通道，Die 0和Die 1。

**图 5** SIO（Atlas A3系列产品）<a name="zh-cn_topic_0000001751419248_fig1090119416103"></a>
![SIO层级色块图，横轴为时间、纵轴为dat与req等各流通道的收发带宽](../figures/SIO.png)

图中色块横坐标对应时间Time，单位ms，纵坐标对应带宽Value，单位MB/s。

**表 1** 字段说明

|字段名|字段含义|
|--|--|
|dat_rx|数据流通道的接收带宽。|
|dat_tx|数据流通道的发送带宽。|
|req_rx|请求流通道的接收带宽。|
|req_tx|请求流通道的发送带宽。|
|rsp_rx|回应流通道的接收带宽。|
|rsp_tx|回应流通道的发送带宽。|
|snp_rx|侦听流通道的接收带宽。|
|snp_tx|侦听流通道的发送带宽。|
<!-- end id18 -->

<!-- npu="960,A3,910b" id21 -->
**QoS数据分析<a name="zh-cn_topic_0000001751419248_section7237154131716"></a>**

msprof\_\*.json下的“QoS”层级展示设备QoS带宽信息。

支持的产品：

<!-- npu="960" id87 -->
- Ascend 960PR&960DT系列产品
<!-- end id87 -->
<!-- npu="910b" id22 -->
- Atlas A2系列产品
<!-- end id22 -->
<!-- npu="A3" id23 -->
- Atlas A3系列产品
<!-- end id23 -->

**图 6** QoS OTHERS<a name="zh-cn_topic_0000001751419248_fig109246157107"></a>
![QoS层级色块图，横轴为时间、纵轴为设备各通道的QoS带宽数值](../figures/QoS-OTHERS.png)

图中色块横坐标对应时间Time，单位ms，纵坐标对应带宽Value，单位MB/s。
<!-- end id21 -->

<!-- npu="960,910b,310p" id24 -->
**计算及通信算子融合MC²<a name="zh-cn_topic_0000001751419248_section10665117313"></a>**

支持的产品：

<!-- npu="960" id88 -->
- Ascend 960PR&960DT系列产品
<!-- end id88 -->
<!-- npu="310p" id25 -->
- Atlas推理系列产品
<!-- end id25 -->
<!-- npu="910b" id26 -->
- Atlas A2系列产品
<!-- end id26 -->

存在计算和通信算子融合的场景。

MC²：Matrix Computation & Communication，是CANN中一系列计算通信融合算子的统称，把原本串行的两个通信、计算算子融合到一起，内部通过Tiling切分成多轮通信计算，轮次间形成流水并行，从而掩盖通信耗时，提升整体执行性能。

具体算子一般以原计算通信算子名称按照依赖关系排列命名。比如AllgatherMatmul融合算子代表通信算子Allgather和计算算子Matmul融合，Matmul依赖Allgather输出。

通信轮次commTurn：即融合算子Tiling切分的份数。一般值为总数据量/单次通信量。

MC²实现中，内部分别在计算流、通信流上加载两个算子，两个算子内部实现协同完成流水并行执行：

- 计算流对应算子名称为融合算子名称，比如AllgatherMatmul。
- 通信流对应算子名称为融合算子名称+Aicpu，比如AllgatherMatmulAicpu。

通信算子根据融合算子Tiling切分执行多个通信轮次，每轮的基本流程是，根据计算算子下发的通信参数，执行集合通信算法，编排好具体任务，下发给硬件执行，并等待执行完成，通知计算侧执行结果。

> [!NOTE]
>
> - 通信API场景暂不支持融合MC²，通信API场景包括：低bit通信MatmulAllReduce算子以及自定义的使用通信API的MC²算子。
> - Timeline的Communication部分仅呈现Level0级别的数据。

MC²性能数据结果示例如下：

**图 7** MC²<a name="zh-cn_topic_0000001751419248_fig16795116316"></a>
![MC²融合算子timeline，展示计算流与通信流各阶段按通信轮次流水并行执行](../figures/MC.png)

[图7](#zh-cn_topic_0000001751419248_fig16795116316)展示了MatmulAllReduceAddRmsNormAicpu融合算子，内部各阶段含义介绍如[表2](#zh-cn_topic_0000001751419248_table137165193119)所示。

**表 2** 字段说明<a name="zh-cn_topic_0000001751419248_table137165193119"></a>

|字段名|字段含义|
|--|--|
|StartServer|KFC初始化时间。|
|TaskWaitRequest|等待计算算子下发通信参数。|
|TaskOrchestration|通信算子内部执行集合通信算法，编排执行任务耗时。|
|TaskLaunch|任务下发耗时。|
|TaskExecute|等待硬件任务执行完成耗时。|
|Finalize|KFC结束流程。|
<!-- end id24 -->

<!-- npu="A3,910b" id27 -->
**电压数据分析<a name="zh-cn_topic_0000001751419248_section5199345010"></a>**

msprof\_\*.json下的“Voltage Info”层级展示设备电压变压信息。

支持的产品：

<!-- npu="910b" id28 -->
- Atlas A2系列产品
<!-- end id28 -->
<!-- npu="A3" id29 -->
- Atlas A3系列产品
<!-- end id29 -->

变压特性曲线结果示例如下：

**图 8** 电压数据分析<a name="zh-cn_topic_0000001751419248_fig12628420171"></a>
![Voltage Info层级变压特性曲线，横轴为时间、纵轴为AI Core与互联总线电压](../figures/电压数据分析.png)

[图8](#zh-cn_topic_0000001751419248_fig12628420171)展示了变压特性曲线，图中色块横坐标对应时间，单位ms，纵坐标对应电压Value，单位mV。各字段含义介绍如[表3](#zh-cn_topic_0000001751419248_table21964325014)所示。

**表 3** 字段说明<a name="zh-cn_topic_0000001751419248_table21964325014"></a>

|字段名|字段含义|
|--|--|
|Aicore Voltage(mV)|AI Core电压，单位mV。|
|Bus Voltage(mV)|互联总线电压，单位mV。|

<!-- end id27 -->
<!-- npu="960,950" id7 -->
**DPU数据分析<a name="zh-cn_topic_0000001751419248_section5199345011"></a>**

msprof\_\*.json下的“DPU”层级展示在DPU下算子的执行耗时信息。

支持的产品：

- Ascend 950PR&950DT系列产品
- Ascend 960PR&960DT系列产品

**表 4** 字段说明<a name="zh-cn_topic_0000001751419248_table21964325015"></a>

| 字段名                 | 字段含义                                                     |
| ---------------------- | ------------------------------------------------------------ |
| Thread Id              | 线程ID。                                                     |
| Physic Stream Id       | 物理流ID。                                                   |
| Task Id                | Task任务的ID。                                               |
| OP Type                | 算子类型。                                                   |
| AI CPU Device Id       | 对应关联的AI CPU的设备ID。                                   |
| AI CPU Task Id         | 对应关联的AI CPU的Task任务ID。                               |
| Plane Id               | 网络平面ID。                                                 |
| Notify Id              | 集合通信任务等待的ID。                                       |
| Src Rank               | 源Rank。                                                     |
| Dst Rank               | 目的Rank。<br>对于Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品，本地片内操作显示为与src rank一致的数值。<br>对于其他产品，若此字段显示为4294967295，则为本地片内操作。 |
| Transport Type         | 传输类型，包含：LOCAL、SDMA、RDMA、UB和ROCE等。              |
| Size(Byte)             | 数据量，单位Byte。在task type为notify类型时无效，填充为0。   |
| Bandwidth(GB/s)        | 带宽大小，单位GB/s。                                         |
| Data Type              | 数据格式。                                                   |
| Link Type              | 链路类型，包含：HCCS、PCIE、ROCE、UBoE、SIO、HCCS_SW、STANDARD_ROCE、UB和ON_CHIP等。 |
| Rdma Type              | RDMA类型，包含：RDMASendNotify、RDMASendPayload等。          |
<!-- end id7 -->

<!-- npu="960,950" id8 -->
**Fusion Task数据分析<a name="zh-cn_topic_0000001751419248_section5199345011"></a>**

msprof\_\*.json下的“Fusion Task”层级展示Fusion任务数据。

支持的产品：

- Ascend 950PR&950DT系列产品
- Ascend 960PR&960DT系列产品

**图 9** fusion_task<a name="zh-cn_topic_0000001751419248_fig12628420371"></a>
![Fusion Task层级timeline，展示Fusion任务及其各小任务的调度与执行情况](../figures/fusion_task.png)

**表 5** 字段说明<a name="zh-cn_topic_0000001751419248_table21964325115"></a>

| 字段名           | 字段含义                                                     |
| ---------------- | ------------------------------------------------------------ |
| task_id          | Fusion任务的ID。                                             |
| acc_id           | 加速器的ID                                                   |
| task_type        | 执行该Task的加速器类型，对于Fusion任务，固定为FUSION。task_time为l0时，不采集该字段，显示为N/A。 |
| fusion_task_type | Fusion小任务的加速器类型，包含AICORE、AIVECTORCORE、AICPU等。task_time为l0时，不采集该字段，显示为N/A。 |
<!-- end id8 -->

<!-- npu="960,950" id9 -->
**SIMT数据分析<a name="zh-cn_topic_0000001751419248_section5199345011"></a>**

msprof\_\*.json下的“Ascend Hardware”层级中的部分算子为SIMT算子，主要通过Grid Dim和Block Dim字段体现SIMT编程模型的线程层次结构。

支持的产品：

- Ascend 950PR&950DT系列产品
- Ascend 960PR&960DT系列产品

**表 6** 字段说明<a name="zh-cn_topic_0000001751419248_table21964325015"></a>

| 字段名           | 字段含义                                                     |
| ---------------- | ------------------------------------------------------------ |
| Model ID         | 模型ID。                                                     |
| Task Type        | 执行该Task的加速器类型，对于SIMT算子，当前仅包含AI_VECTOR_CORE。task_time为l0时，不采集该字段，显示为N/A。 |
| Physic Stream Id | 物理流ID。                                                   |
| Task Id          | Task任务的ID。                                               |
| Batch Id         | 对应任务的Batch ID。                                         |
| Subtask Id       | 对应任务的Subtask ID。                                       |
| connection_id    | CANN层API向NPU算子下发时二者关联的标识。                     |
| Grid Dim         | 体现SIMT编程模型的线程块网格（Grid）中启用的线程块个数，同一时刻一个AIV核只执行一个线程块任务。 |
| Block Dim        | 体现SIMT编程模型的线程块（Thread Block）启用的线程个数，一个线程块最多可以启用2048个线程。 |
<!-- end id9 -->

<!-- npu="960,950,A3,910b" id10 -->
**Ascend Hardware采集间隙说明<a name="zh-cn_topic_0000001751419248_section5199345021"></a>**

支持的产品：

<!-- npu="960" id74 -->
- Ascend 960PR&960DT系列产品
<!-- end id74 -->
<!-- npu="950" id32 -->
- Ascend 950PR&950DT系列产品
<!-- end id32 -->
<!-- npu="A3" id31 -->
- Atlas A3系列产品
<!-- end id31 -->
<!-- npu="910b" id30 -->
- Atlas A2系列产品
<!-- end id30 -->

**图 10** Ascend Hardware采集间隙<a name="zh-cn_topic_0000001751419248_fig12628420271"></a>
![Ascend Hardware层级中MEM_WAIT_VALUE或CAPTURE_WAIT之后出现的空白采集间隙](../figures/ascend_hardware_sampling_interval.png)

如[图10](#zh-cn_topic_0000001751419248_fig12628420271)所示在Ascend Hardware层级中，当timeline中出现MEM_WAIT_VALUE或CAPTURE_WAIT时，后续的timeline会出现一段空白的间隙，这段间隙包含两个事件：

- 一是为了减少Profiling数据量，而自动关闭了Profiling采集，这段时间的性能数据是重复执行MEM_WAIT_VALUE或CAPTURE_WAIT，故只保留了前面的若干条。
- 二是在出现MEM_WRITE_VALUE或CAPTURE_RECORD到正常采集算子耗时的时间段，这段间隙为重新启动Profiling的时间。这段间隙无性能参考意义，正常情况下未使用Profiling采集时，这段间隙实际不存在。
<!-- end id10 -->

**Ascend 960PR&960DT系列产品特有Timeline字段说明**

以下参数为采集Ascend 960PR&960DT系列产品时特有的Timeline字段，为Ascend Hardware层级的NPU数据：

- `Write Latency(ns)`：任务写出HBM的损耗时间，由任务结束日志计数与任务结束计数之差并进行时间转换得到。非Ascend 960PR&960DT系列产品，该值为0，不作为参考。
- `AIC Preprocessing Stage(ns)`、`AIV Preprocessing Stage(ns)`：在Outstanding场景下算子执行的第一个阶段时间，包含调度（Stars到AI Core、AI Vector Core的时间）、Scalar运算时间和指令下发时间。
- `AIC ComputeExecution Stage(ns)`、`AIV ComputeExecution Stage(ns)`：在Outstanding场景下算子执行的第二个阶段时间，包含算子的Cube和Vector等运算。

#### op\_summary（算子详细信息）<a name="ZH-CN_TOPIC_0000002477303242"></a>

AI Core、AI Vector Core和AI CPU算子汇总信息无timeline信息，summary信息在op\_summary\_\*.csv文件汇总，用于统计算子的具体信息和耗时情况。

**产品支持情况<a name="zh-cn_topic_0000001686107246_section5889102116569"></a>**

<!-- npu="960" id75 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id75 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**op\_summary\_\*.csv文件说明<a name="zh-cn_topic_0000001686107246_section1214520215155"></a>**

op\_summary\_\*.csv文件内容格式示例如下：

**图 1**  op\_summary（仅为示例）<a name="zh-cn_topic_0000001686107246_fig1265041210717"></a>
![op_summary_*.csv示例表，含Device_id、OP Type、Task Duration等算子耗时字段](../figures/op_summary（仅为示例）.png)

Task Duration字段为算子耗时信息，可以按照Task Duration排序，找出高耗时算子；也可以按照Task Type排序，查看AI Core或AI CPU上运行的高耗时算子。

> [!NOTE]
>
> - 下文字段说明中，不同产品支持的字段略有不同，请以实际结果文件呈现字段为准。
>
> - task\_time配置为l0或off时，op\_summary\_\*.csv不呈现AI Core、AI Vector Core的PMU数据。
>
> <!-- npu="A3,910b" id33 -->
>
> - Atlas A2系列产品、Atlas A3系列产品：MatMul算子的输入a、b矩阵满足：内轴大于1000，MAC理论计算耗时大于50us，内轴大小非516B对齐时，MatMul会转化为MIX算子，此时op\_summary.csv中的MatMul算子数量减少且Task Type由原来的AI\_Core转变为MIX\_AIC。
> <!-- end id33 -->
>
> - 对于部分算子，执行时间过长，导致metric相关数据失准，不再具有参考意义，此类数据统一置为N/A，不做相关呈现。
>
> - 由于Task Type为communication类型的算子通常包含一系列通信任务，每个通信任务均有独立的Task ID和Stream ID等标识，此处不作展示，因此该类算子的Task ID和Stream ID为N/A。
>
> - 算子的输入维度Input Shapes取值为空，即表示为“; ; ; ;”格式时，表示当前输入的为标量，其中“;”为每个维度的分隔符。算子的输出维度同理。
>
> - 工具会检测算子溢出情况，若发现算子溢出，则提示如下告警，此时该算子的计算结果不可信。
>
> **图 2**  算子溢出告警<a name="zh-cn_topic_0000001686107246_fig144168454163"></a>
> ![算子溢出时工具给出的告警提示，提示此时该算子的计算结果不可信](../figures/算子溢出告警.png)

op\_summary\_\*.csv文件根据msprof采集参数取值不同，文件呈现结果不同。完整字段如下。

**表 1** 公共字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|Model Name|模型名称。如果Model Name值为空，则可能由于获取的数据中该值为空。（默认情况下或单算子场景不显示该字段）|
|Model ID|模型ID。|
|Task ID|Task任务的ID。|
|Stream ID|该Task所处的Stream ID。|
|Infer ID|标识第几轮推理数据。（默认情况下或单算子场景不显示该字段）|
|Op Name|算子名称。|
|OP Type|算子类型。task_time为l0时，不采集该字段，显示为N/A。|
|OP State|算子的动静态信息，dynamic表示动态算子，static表示静态算子，通信算子无该状态显示为N/A，该字段仅在--task-time=l1情况下上报，--task-time=l0时显示为N/A。|
|Task Type|执行该Task的加速器类型，包含AI_CORE、AI_VECTOR_CORE、AI_CPU、CCU和DPU等。task_time为l0时，不采集该字段，显示为N/A。|
|Task Start Time(us)|Task开始时间，单位us。|
|Task Duration(us)|Task耗时，包含调度到加速器的时间、加速器上的执行时间以及结束响应时间，单位us。|
|Task Wait Time(us)|上一个Task的结束时间与当前Task的开始时间间隔，单位us。|
|Block Num|Task运行切分数量，对应Task运行时核数。task_time为l0时，不采集该字段，显示为0。|
|HF32 Eligible|标识是否使用HF32精度标记，YES表示使用，NO表示未使用，该字段仅在--task-time=l1情况下上报，--task-time=l0时显示为N/A。|
|Mix Block Num|部分算子同时在AI Core和Vector Core上执行，主加速器的Block Num在Block Num字段描述，从加速器的Block Num在本字段描述。task_time为l0时，不采集该字段，显示为N/A。|
|Input Shapes|算子的输入维度。task_time为l0时，不采集该字段，显示为N/A。|
|Input Data Types|算子输入数据类型。task_time为l0时，不采集该字段，显示为N/A。|
|Input Formats|算子输入数据格式。task_time为l0时，不采集该字段，显示为N/A。|
|Output Shapes|算子的输出维度。task_time为l0时，不采集该字段，显示为N/A。|
|Output Data Types|算子输出数据类型。task_time为l0时，不采集该字段，显示为N/A。|
|Output Formats|算子输出数据格式。task_time为l0时，不采集该字段，显示为N/A。|
|Context ID|Context ID，用于标识Sub Task粒度的小算子，不存在小算子时显示为N/A。|
|aiv_time(us)|当所有的Block被同时调度，且每个Block的执行时长相等时，该Task在AI Vector Core上的理论执行时间，单位us。通常情况下，不同的Block开始调度时间略有差距，故该字段值略小于Task在AI Vector Core上的实际执行时间。--task-time=l1、--aic-mode=task-based时生成。|
|aicore_time(us)|当所有的Block被同时调度，且每个Block的执行时长相等时，该Task在AI Core上的理论执行时间，单位us。通常情况下，不同的Block开始调度时间略有差距，故该字段值略小于Task在AI Core上的实际执行时间。<br>当AI Core频率变化（比如进行手动调频、功耗超出阈值时动态调频以及Atlas 300V/Atlas 300I Pro产品）时该数据不准确，不建议参考。<br>Atlas 200I/500 A2推理产品、Atlas A2系列产品、Atlas A3系列产品、Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品具体频率变化点请参考[查看AI Core频率](#zh-cn_topic_0000001751419248_section9194165318231)。<br>--task-time=l1、--aic-mode=task-based时生成。|
|total_cycles|该Task在AI Core上执行的cycle总数，由所有的Block的执行cycle数累加而成。<br>--task-time=l1、--aic-mode=task-based时生成。<br>对于Atlas 200I/500 A2推理产品、Atlas A2系列产品、Atlas A3系列产品、Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品拆分为aic_total_cycles（该Task在AI Cube Core上执行的cycle总数）和aiv_total_cycles（该Task在AI Vector Core上执行的cycle总数）。|
|寄存器值|自定义采集的寄存器的数值。由--aic-metrics配置自定义寄存器控制。|

<!-- npu="960" id13 -->
> [!NOTE]
>
> Early Start场景说明：
>
> - 对于Ascend 960PR&960DT系列产品，同一Stream中，前一个Task尚未执行结束时，后一个Task可能已经被调度，该调度机制称为Early Start。此时在Timeline上可能观察到同一Stream中相邻两个Task的时间区间存在重叠。
> - 在该场景下，Task Duration(us)包含提前调度后等待前一个Task执行结束的时间。计算aicore_time(us)和aiv_time(us)时，工具会扣除这部分等待时间，因此部分算子的核上执行耗时可能明显小于Task Duration(us)。Early Start场景下，total_cycles及依赖其计算的比例类指标无法获取到剔除等待时间后的真实值，不建议作为参考。
<!-- end id13 -->

下列字段均在--task-time=l1、--aic-mode=task-based时生成，--task-time为l0时，不采集该字段，显示为N/A。生成的数据由aic\_metrics参数取值控制。

**表 2** 字段说明（PipeUtilization）

|字段名|字段含义|
|--|--|
|*_vec_time(us)|vec类型指令（向量类运算指令）耗时，单位us。Atlas 200I/500 A2推理产品不支持该字段，给予默认值N/A。|
|*_vec_ratio|vec类型指令（向量类运算指令）的cycle数在total cycle数中的占用比。Atlas 200I/500 A2推理产品不支持该字段，给予默认值N/A。|
|*_mac_time(us)|Cube类型指令（矩阵类运算指令）耗时，单位us。|
|*_mac_ratio|cube类型指令（矩阵类运算指令）的cycle数在total cycle数中的占用比。|
|*_scalar_time(us)|scalar类型指令（标量类运算指令）耗时，单位us。|
|*_scalar_ratio|scalar类型指令（标量类运算指令）的cycle数在total cycle数中的占用比。|
|aic_fixpipe_time(us)|fixpipe类型指令（L0C->OUT/L1搬运类指令）耗时，单位us。Atlas 200I/500 A2推理产品、Atlas训练系列产品和Atlas推理系列产品不支持该字段。|
|aic_fixpipe_ratio|fixpipe类型指令（L0C->OUT/L1搬运类指令）的cycle数在total cycle数中的占用比。Atlas 200I/500 A2推理产品、Atlas训练系列产品和Atlas推理系列产品不支持该字段。|
|*_mte1_time(us)|MTE1类型指令（L1->L0A/L0B搬运类指令）耗时，单位us。|
|*_mte1_ratio|mte1类型指令（L1->L0A/L0B搬运类指令）的cycle数在total cycle数中的占用比。|
|*_mte2_time(us)|MTE2类型指令（DDR->AI Core搬运类指令）耗时，单位us。|
|*_mte2_ratio|mte2类型指令（DDR->AI Core搬运类指令）的cycle数在total cycle数中的占用比。|
|*_mte3_time(us)|MTE3类型指令（AI Core->DDR搬运类指令）耗时，单位us。|
|*_mte3_ratio|mte3类型指令（AI Core->DDR搬运类指令）的cycle数在total cycle数中的占用比。|
|*_icache_miss_rate|icache是为instruction预留的L2 Cache，icache_miss_rate数值高代表AI Core读取指令的效率低。|
|memory_bound|用于识别AI Core执行算子计算过程是否存在Memory瓶颈，由mte2_ratio/max(mac_ratio, vec_ratio)计算得出。计算结果小于1，表示没有Memory瓶颈；计算结果大于1则表示AI Core在执行Task过程中大部分时间都在做内存搬运而不是计算，且数值越大Memory瓶颈越严重。|
|cube_utilization(%)|cube算子利用率，查看cube算子在单位时间内的运算次数是否达到理论上限，越接近于100%则表示越接近理论上限。计算公式：`cube_utilization = total_cycles / (freq * core_num * task_duration)`。|

> [!NOTE]
>
> 对于部分产品，部分字段在该表中使用*前缀指代aic或aiv，表示该数据是在Cube Core或Vector Core上执行的结果。

**表 3** 字段说明（ArithmeticUtilization）

|字段名|字段含义|
|--|--|
| *_mac_fp16_ratio  | cube fp16类型指令的cycle数在total cycle数中的占用比。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品仅支持aic_mac_fp16_ratio。 |
| *_mac_int8_ratio  | cube int8类型指令的cycle数在total cycle数中的占用比。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品仅支持aic_mac_int8_ratio。 |
| *_vec_fp32_ratio  | vec fp32类型指令的cycle数在total cycle数中的占用比。Atlas 200I/500 A2推理产品不支持该字段，给予默认值N/A。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持该字段。 |
| *_vec_fp16_ratio  | vec fp16类型指令的cycle数在total cycle数中的占用比。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持该字段。 |
| *_vec_int32_ratio | vec int32类型指令的cycle数在total cycle数中的占用比。Atlas 200I/500 A2推理产品不支持该字段，给予默认值N/A。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持该字段。 |
| *_vec_misc_ratio  | vec misc类型指令的cycle数在total cycle数中的占用比。Atlas 200I/500 A2推理产品不支持该字段，给予默认值N/A。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持该字段。 |
| *_cube_fops       | cube类型的浮点运算数，即计算量，可用于衡量算法/模型的复杂度，其中fops表示floating point operations，缩写为FLOPs。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品仅支持aic_cube_fops。 |
| *_vector_fops     | vector类型浮点运算数，即计算量，可用于衡量算法/模型的复杂度，其中fops表示floating point operations，缩写为FLOPs。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持该字段。 |

> [!NOTE]
>
> 对于部分产品，部分字段在该表中使用*前缀指代aic或aiv，表示该数据是在Cube Core或Vector Core上执行的结果。

**表 4** 字段说明（Memory）

|字段名|字段含义|
|--|--|
|*_ub_read_bw(GB/s)|ub读带宽速率，单位GB/s。Atlas 200I/500 A2推理产品不支持该字段，给予默认值N/A。|
|*_ub_write_bw(GB/s)|ub写带宽速率，单位GB/s。Atlas 200I/500 A2推理产品不支持该字段，给予默认值N/A。|
|*_l1_read_bw(GB/s)|l1读带宽速率，单位GB/s。|
|*_l1_write_bw(GB/s)|l1写带宽速率，单位GB/s。|
|*_l2_read_bw|l2读带宽速率，单位GB/s。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持该字段。|
|*_l2_write_bw|l2写带宽速率，单位GB/s。Atlas 200I/500 A2推理产品不支持该字段，给予默认值N/A。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持该字段。|
|*_main_mem_read_bw(GB/s)|主存储器读带宽速率，单位GB/s。|
|*_main_mem_write_bw(GB/s)|主存储器写带宽速率，单位GB/s。Atlas 200I/500 A2推理产品不支持该字段，给予默认值N/A。|

> [!NOTE]
>
> 对于部分产品，部分字段在该表中使用*前缀指代aic或aiv，表示该数据是在Cube Core或Vector Core上执行的结果。

**表 5**  字段说明（MemoryL0）

|字段名|字段含义|
|--|--|
|*_l0a_read_bw(GB/s)|l0a读带宽速率，单位GB/s。|
|*_l0a_write_bw(GB/s)|l0a写带宽速率，单位GB/s。|
|*_l0b_read_bw(GB/s)|l0b读带宽速率，单位GB/s。|
|*_l0b_write_bw(GB/s)|l0b写带宽速率，单位GB/s。|
|*_l0c_read_bw(GB/s)|vector从l0c读带宽速率，单位GB/s。|
|*_l0c_write_bw(GB/s)|vector向l0c写带宽速率，单位GB/s。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持该字段。|
|*_l0c_read_bw_cube(GB/s)|cube从l0c读带宽速率，单位GB/s。|
|*_l0c_write_bw_cube(GB/s)|cube向l0c写带宽速率，单位GB/s。|

> [!NOTE]
>
> - 采集AI Vector Core的MemoryL0性能指标时，采集到的数据都为0。
> - 对于部分产品，部分字段在该表中使用*前缀指代aic或aiv，表示该数据是在Cube Core或Vector Core上执行的结果。

**表 6**  字段说明（MemoryUB）

|字段名|字段含义|
|--|--|
|*_ub_read_bw_vector(GB/s)|vector从ub读带宽速率，单位GB/s。|
|*_ub_write_bw_vector(GB/s)|vector向ub写带宽速率，单位GB/s。|
|*_ub_read_bw_scalar(GB/s)|scalar从ub读带宽速率，单位GB/s。|
|*_ub_write_bw_scalar(GB/s)|scalar向ub写带宽速率，单位GB/s。|
|*_ub_fixp2ub_write_bw(GB/s)|vector fixpipe向ub写带宽速率（排除ub反压），单位GB/s。仅Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品支持该字段。|

> [!NOTE]
>
> 对于部分产品，部分字段在该表中使用*前缀指代aic或aiv，表示该数据是在Cube Core或Vector Core上执行的结果。

**表 7**  字段说明（ResourceConflictRatio）

|字段名|字段含义|
|--|--|
|*_vec_bankgroup_cflt_ratio|vec_bankgroup_stall_cycles类型指令执行cycle数在total cycle数中的占用比。由于vector指令的block stride的值设置不合理，造成bankgroup冲突。Atlas 200I/500 A2推理产品不支持该字段，给予默认值N/A。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持该字段。|
|*_vec_bank_cflt_ratio|vec_bank_stall_cycles类型指令执行cycle数在total cycle数中的占用比。由于vector指令操作数的读写指针地址不合理，造成bank冲突。Atlas 200I/500 A2推理产品不支持该字段，给予默认值N/A。|
|*_vec_resc_cflt_ratio|vec_resc_cflt_ratio类型指令执行cycle数在total cycle数中的占用比。当算子中涉及多个计算单元，应该尽量保证多个单元并发调度。当某个计算单元正在执行计算，但算子逻辑仍然往该单元下发指令，就会造成整体的算力没有得到充分应用。Atlas 200I/500 A2推理产品不支持该字段，给予默认值N/A。|

> [!NOTE]
>
> 对于部分产品，部分字段在该表中使用*前缀指代aic或aiv，表示该数据是在Cube Core或Vector Core上执行的结果。

<!-- npu="A3,910b" id34 -->
**表 8**  字段说明（MemoryAccess）

|字段名|字段含义|
|--|--|
|*_read_main_memory_datas(KB)|对片上内存读的数据量，单位KB。|
|*_write_main_memory_datas(KB)|对片上内存写的数据量，单位KB。|
|*_GM_to_L1_datas(KB)|GM到L1的数据搬运量，单位KB。|
|*_L0C_to_L1_datas(KB)|L0C到L1的数据搬运量，单位KB。|
|*_L0C_to_GM_datas(KB)|L0C到GM的数据搬运量，单位KB。|
|*_GM_to_UB_datas(KB)|GM到UB的数据搬运量，单位KB。|
|*_UB_to_GM_datas(KB)|UB到GM的数据搬运量，单位KB。|

> [!NOTE]
>
> 上表中字段的*前缀，指代aic或aiv，表示该数据是在Cube Core或Vector Core上执行的结果。
>
> 支持的产品：
>
<!-- npu="910b" id35 -->
> - Atlas A2系列产品
<!-- end id35 -->
<!-- npu="A3" id36 -->
> - Atlas A3系列产品
<!-- end id36 -->
<!-- end id34 -->

<!-- npu="960,950,A3,910b,310b" id11 -->
**表 9**  字段说明（L2Cache）

| 字段名                          | 字段含义                                                     |
| ------------------------------- | ------------------------------------------------------------ |
| `*_write_cache_hit`             | 写cache命中的次数。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持该字段。   |
| `*_write_cache_miss_allocate`   | 写cache缺失后重新分配缓存的次数。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持该字段。 |
| `*_r*_read_cache_hit`           | 读r*通道cache命中次数。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持该字段。 |
| `*_r*_read_cache_miss_allocate` | 读r*通道cache缺失后重新分配的次数。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持该字段。 |
| `*_read_local_l2_hit`           | 读Cache命中的次数。仅Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品支持该字段。   |
| `*_read_local_l2_miss`          | 读Cache缺失次数。仅Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品支持该字段。     |
| `*_read_local_l2_victim`        | 读Cache未命中并触发Cache中数据被换出的次数。仅Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品支持该字段。 |
| `*_write_local_l2_hit`          | 写Cache命中的次数。仅Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品支持该字段。   |
| `*_write_local_l2_miss`         | 写Cache缺失次数。仅Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品支持该字段。     |
| `*_write_local_l2_victim`       | 写Cache未命中并触发Cache中数据被换出的次数。仅Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品支持该字段。 |

> [!NOTE]
>
> - L2 Cache命中率计算公式为：命中次数/（命中次数+未命中次数），例如，`*_write_cache_hit/(*_write_cache_hit+*_write_cache_miss_allocate)`，本表中其他命中率计算方式类似。
> - 对于部分产品，部分字段在该表中使用*前缀指代aic或aiv，表示该数据是在Cube Core或Vector Core上执行的结果。

支持的产品：

<!-- npu="960" id76 -->
- Ascend 960PR&960DT系列产品
<!-- end id76 -->
<!-- npu="950" id39 -->
- Ascend 950PR&950DT系列产品
<!-- end id39 -->
<!-- npu="A3" id38 -->
- Atlas A3系列产品
<!-- end id38 -->
<!-- npu="910b" id37 -->
- Atlas A2系列产品
<!-- end id37 -->
<!-- npu="310b" id40 -->
- Atlas 200I/500 A2推理产品
<!-- end id40 -->
<!-- end id11 -->

<!-- npu="310b" id41 -->
**表 10** 字段说明（PipelineExecuteUtilization）

|字段名|字段含义|
|--|--|
|vec_exe_time(us)|vec类型指令（向量类运算指令）耗时，单位us。|
|vec_exe_ratio|vec类型指令（向量类运算指令）的cycle数在total cycle数中的占用比。Atlas 200I/500 A2推理产品不支持该字段，给予默认值N/A。|
|mac_exe_time(us)|cube类型指令（fp16及s16矩阵类运算指令）耗时，单位us。|
|mac_exe_ratio|cube类型指令（fp16及s16矩阵类运算指令）的cycle数在total cycle数中的占用比。|
|scalar_exe_time(us)|scalar类型指令（标量类运算指令）耗时，单位us。|
|scalar_exe_ratio|scalar类型指令（标量类运算指令）的cycle数在total cycle数中的占用比。|
|mte1_exe_time(us)|mte1类型指令（L1->L0A/L0B搬运类指令）耗时，单位us。|
|mte1_exe_ratio|mte1类型指令（L1->L0A/L0B搬运类指令）的cycle数在total cycle数中的占用比。|
|mte2_exe_time(us)|mte2类型指令（DDR->AI Core搬运类指令）耗时，单位us。|
|mte2_exe_ratio|mte2类型指令（DDR->AI Core搬运类指令）的cycle数在total cycle数中的占用比。|
|mte3_exe_time(us)|mte3类型指令（AI Core->DDR搬运类指令）耗时，单位us。|
|mte3_exe_ratio|mte3类型指令（AI Core->DDR搬运类指令）的cycle数在total cycle数中的占用比。|
|fixpipe_exe_time(us)|fixpipe类型指令（L0C->OUT/L1搬运类指令）耗时，单位us。|
|fixpipe_exe_ratio|fixpipe类型指令（L0C->OUT/L1搬运类指令）的cycle数在total cycle数中的占用比。|
|memory_bound|用于识别AI Core执行算子计算过程是否存在Memory瓶颈，由mte2_ratio/max(mac_ratio, vec_ratio)计算得出。计算结果小于1，表示没有Memory瓶颈；计算结果大于1则表示AI Core在执行Task过程中大部分时间都在做内存搬运而不是计算，且数值越大Memory瓶颈越严重。|
|cube_utilization(%)|cube算子利用率，查看cube算子在单位时间内的运算次数是否达到理论上限，越接近于100%则表示越接近理论上限。计算公式：`cube_utilization = total_cycles / (freq * core_num * task_duration)`。|

支持的产品：Atlas 200I/500 A2推理产品
<!-- end id41 -->

#### op\_statistic（算子调用次数及耗时）<a name="ZH-CN_TOPIC_0000002509383189"></a>

AI Core和AI CPU算子调用的次数及耗时数据无timeline信息，summary信息在op\_statistic\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001686266978_section5889102116569"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**op\_statistic\_\*.csv文件数据说明<a name="zh-cn_topic_0000001686266978_section142961814104116"></a>**

分析各类算子的调用总时间、总次数等，排查是否某类算子总耗时较长，进而分析这类算子是否有优化空间。

**图 1** op\_statistic\_\*.csv<a name="zh-cn_topic_0000001686266978_fig1654182131816"></a>
![op_statistic_*.csv示例表，按算子类型统计调用次数、总耗时与耗时占比](../figures/op_statistic_-csv.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|Model Name|模型名称。如果Model Name值为空，则可能由于获取的数据中该值为空。（默认情况下或单算子场景不显示该字段）|
|OP Type|算子类型。|
|Core Type|Core类型，包含AI_CORE、AI_VECTOR_CORE、AI_CPU等。|
|Count|算子调用次数。|
|Total Time(us)|算子调用总耗时，单位us。|
|Avg Time(us)、Min Time(us)、Max Time(us)|分别对应算子调用平均耗时、最小耗时、最大耗时，单位us。|
|Ratio(%)|该类算子在对应模型中的耗时占比。|

#### api\_statistic（API耗时统计信息）<a name="ZH-CN_TOPIC_0000002477303240"></a>

API耗时信息统计数据timeline信息在msprof\_\*.json文件的CANN层级展示，summary信息在api\_statistic\_\*.csv文件汇总，用于统计CANN层的API执行耗时信息，主要包括AscendCL、Runtime、Node、Model、Communication层级的API。

- AscendCL：AscendCL API，昇腾平台上开发深度神经网络应用的C语言API库。
- Runtime：Runtime API，CANN运行时API。
- Node：对应CANN层算子。
- Model：模型，内部分析使用，无须关注。
- Communication：集合通信算子。

**产品支持情况<a name="zh-cn_topic_0000001656264690_section5889102116569"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**msprof\_\*.json文件的CANN层级数据说明<a name="zh-cn_topic_0000001656264690_section344219426541"></a>**

msprof\_\*.json文件CANN层数据部分主要展示当前Thread下运行的接口耗时，如下图所示。

**图 1** CANN层数据<a name="zh-cn_topic_0000001656264690_fig191420493165"></a>
![msprof_*.json的CANN层timeline，展示当前Thread下各接口的调用耗时色块](../figures/CANN层数据.png)

通过图中的timeline色块，可以直接观察到哪些接口耗时较长，并通过单击选中耗时较长的接口查看该接口的详细信息，如下表所示。

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Title|选择某个接口名称。|
|Start|显示界面中时间轴上的时刻点，chrome trace自动对齐，单位ms。|
|Wall Duration|表示当前接口调用耗时，单位ms。|
|Self Time|表示当前接口本身执行耗时，单位ms。|
|Mode|AscendCL API类型。包含：ACL_OP（单算子模型接口）、ACL_MODEL（模型接口）、ACL_RTS（Runtime接口）等。|
|level|层级，当前为AscendCL层。|

**api\_statistic\_\*.csv文件说明<a name="zh-cn_topic_0000001656264690_section11622953115117"></a>**

api\_statistic\_\*.csv文件内容格式示例如下：

**图 2** api\_statistic\_\*.csv<a name="zh-cn_topic_0000001656264690_fig881322061712"></a>
![api_statistic_*.csv示例表，含API Name、Count、平均与最大最小耗时及方差](../figures/api_statistic_-csv.png)

上图根据Time列进行降序排列，找出耗时最长的TopN算子；也可以根据最大、最小、平均耗时、方差等信息判断该算子运行是否稳定或者是否存在某次调用耗时较长的情况。例如方差数值越小，则代表算子运行越稳定；最大最小值越接近平均值且不存在个别数据差异较大的情况，则代表算子运行越稳定。

**表 2** 字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。采集到的数据来源于Host侧时，显示值为host。|
|Level|API所属层级。|
|API Name|API名称。|
|Time(us)|总耗时，单位us。|
|Count|调用次数。|
|Avg(us)|耗时平均值，单位us。|
|Min(us)|最小耗时，单位us。|
|Max(us)|最大耗时，单位us。|
|Variance|耗时方差。|

#### msproftx数据说明<a name="ZH-CN_TOPIC_0000002509383185"></a>

**产品支持情况<a name="zh-cn_topic_0000001798418925_section5889102116569"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**总体说明<a name="zh-cn_topic_0000001798418925_section132087265710"></a>**

msproftx采集的是用户和上层框架程序输出性能数据，数据保存在mindstudio\_profiler\_output目录下。

相关数据如[表1](#zh-cn_topic_0000001798418925_zh-cn_topic_0290106133_table972265435020)所示。

**表 1** 数据文件介绍<a name="zh-cn_topic_0000001798418925_zh-cn_topic_0290106133_table972265435020"></a>

|文件名|说明|
|--|--|
|msprof_*.json|timeline汇总数据。详情请参见[msproftx timeline汇总数据](#zh-cn_topic_0000001798418925_section5704032072)。|
|msprof_tx_*.json|msproftx timeline数据。为msprof_*.json的子集。详情请参见[msproftx timeline数据](#zh-cn_topic_0000001798418925_section12121185651210)。|
|msprof_tx_*.csv|msproftx summary数据。对采集到的Host msproftx summary数据按线程进行拼接，并进行数据关联性展示。详情请参见[msprof_tx summary数据](#zh-cn_topic_0000001798418925_section15813213018)。|

**msproftx timeline汇总数据<a name="zh-cn_topic_0000001798418925_section5704032072"></a>**

msproftx的timeline汇总数据在msprof\_\*.json的上层应用层级展示，如[图1](#zh-cn_topic_0000001798418925_fig322453919307)所示。其他层级及含义请参见[msprof（timeline数据总表）](#ZH-CN_TOPIC_0000002477303238)。

**图 1**  timeline汇总数据<a name="zh-cn_topic_0000001798418925_fig322453919307"></a>
![msprof_*.json上层应用层级中msproftx打点的timeline汇总数据](../figures/timeline汇总数据.png)

**msproftx timeline数据<a name="zh-cn_topic_0000001798418925_section12121185651210"></a>**

msproftx的timeline数据在msprof\_tx\_\*.json展示。如下所示。

**图 2** msproftx timeline数据<a name="zh-cn_topic_0000001798418925_fig912175631213"></a>
![msprof_tx_*.json的timeline，分为msproftx打点、底层NPU数据和算子详情区域](../figures/msproftx-timeline数据.png)

如[图2](#zh-cn_topic_0000001798418925_fig912175631213)所示，msproftx timeline数据主要展示如下区域：

- 区域1：msproftx打点，记录上层应用数据，包含上层应用运行的耗时信息。
- 区域2：底层NPU数据，msproftx打点下发至Device侧的耗时记录。
- 区域3：展示timeline中各算子、接口的详细信息。单击各个timeline时展示。

**在 Timeline 中查看 MSTX 自定义资源名称<a name="mstx-resource-names"></a>**

在应用程序中调用 MSTX 命名接口后，可以在 Timeline 中按名称识别线程和 Stream，也可以查看应用程序何时为 Event 等资源命名。

请使用支持资源命名的 MSTX 和采集工具。使用 msprof 命令采集时，设置 `--msproftx=on`。通过 AscendCL 接口采集时，在 `aclprofCreateConfig` 的 `dataTypeConfig` 参数中启用 `ACL_PROF_MSPROFTX`。

在应用程序中包含头文件 `mstx/ms_tools_ext.h`，并在采集期间调用以下接口为操作系统线程、Stream 和 Event 命名。`threadId` 是当前进程中目标线程的线程 ID（TID），`stream` 和 `event` 是已创建的 AscendCL 句柄。

```cpp
mstxNameOsThreadA(threadId, "input-worker");
mstxNameRtStreamA(stream, "staging-stream");
mstxNameRtStreamA(stream, "input-stream");
mstxNameRtEventA(event, "input-ready");
```

采集完成后，可使用以下命令[解析并导出性能数据](msprof_parsing_instruct.md#解析并导出性能数据)。请将示例路径替换为实际的采集目录。

```bash
msprof --export=on --output=/home/profiler_data/PROF_XXX --type=text
```

`--type=text` 会导出 Timeline JSON 文件。在 `mindstudio_profiler_output` 目录下，选择 `msprof_*.json` 查看完整时间线，或选择 `msprof_tx_*.json` 仅查看其中的 msproftx 数据。两种文件中资源名称的展示方式见表 2。

**表 2** MSTX 命名接口及其展示效果

|资源|命名接口|Timeline 中的展示效果|
|--|--|--|
|操作系统线程|`mstxNameOsThreadA`|目标 Host 线程的轨道名称。|
|Stream（流）|`mstxNameRtStreamA`|对应 NPU Stream 的轨道名称。|
|Category（默认域中的类别）|`mstxNameCategoryA`|`MSTX Category: 名称` 打点。|
|Category（指定域中的类别）|`mstxDomainNameCategoryA`|`MSTX Category: 名称` 打点。|
|Context（上下文）|`mstxNameRtContextA`|`MSTX Context: 名称` 打点。|
|Event（事件）|`mstxNameRtEventA`|`MSTX Event: 名称` 打点。|
|Device（设备）|`mstxNameRtDeviceA`|`MSTX Device: 名称` 打点。|

在 `chrome://tracing` 中单击 **Load**，加载导出的 `msprof_tx_*.json`。[图 3](#mstx-track-names) 展示了在 Ascend 910B2 上采集的数据。左侧的 Host 线程名为 `input-worker`，NPU Stream 名为 `input-stream`。右侧的 `Copy to NPU` 和 `Copy to host` 是应用程序用 MSTX 标记的数据传输区间。

为线程或 Stream 命名时，只有文件中已有的对应轨道会更新名称。示例中，同一个 Stream 先后被命名为 `staging-stream` 和 `input-stream`，轨道显示最后一次记录的名称。没有命名记录或无法唯一匹配资源时，轨道保留默认名称。

**图 3** 自定义线程名和 Stream 名<a name="mstx-track-names"></a>

![Host 线程 input-worker 和 NPU Stream input-stream 的轨道](../figures/mstx_track_names.png)

为 Category、Context、Event 或 Device 命名时，每次调用都会在发起调用的 Host 线程上产生一个零时长打点。打点时间表示调用命名接口的时刻。

在右上角的搜索框中输入 `input-ready`，单击右箭头选中 `MSTX Event: input-ready` 打点。在下方详情面板中查看 **Args**，如[图 4](#mstx-event-name)所示。表 3 说明了这些参数在 JSON 中的含义。

**图 4** Event 命名打点详情<a name="mstx-event-name"></a>

![MSTX Event: input-ready 打点的名称和参数](../figures/mstx_event_name.png)

**表 3** JSON 中命名打点的 `args` 字段

|字段名|类型|含义|图 4 中的示例值|
|--|--|--|--|
|`event_type`|字符串|打点类型，资源命名打点固定为 `resource_name`。|`"resource_name"`|
|`resource_type`|字符串|资源类型，取值为 `Category`、`Context`、`Event` 或 `Device`。|`"Event"`|
|`resource_name`|字符串|调用命名接口时指定的名称。|`"input-ready"`|
|`resource_id`|字符串|Category 或 Device 的编号，或 Context、Event 的句柄值，以十进制表示。句柄值可能随每次运行而变化。|`"187650421257336"`|
|`domain_hash`|字符串|资源所属域的哈希值，以十进制表示。可用于区分不同域中编号相同的 Category。|`"6438267842827357177"`|

**msprof\_tx summary数据<a name="zh-cn_topic_0000001798418925_section15813213018"></a>**

msprof\_tx summary数据文件为msprof\_tx\_\*.csv。

msprof\_tx\_\*.csv文件内容格式示例如下：

**图 5** msprof\_tx summary数据<a name="zh-cn_topic_0000001798418925_fig52151315519"></a>
![msprof_tx_*.csv示例表，含pid、tid、event_type、开始与结束时间等打点字段](../figures/msprof_tx-summary数据.png)

**表 4** 字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|pid|进程ID。|
|tid|Thread ID，AscendCL API所在线程ID。|
|category|Profiling msproftx采集进程类别，用于标识msproftx采集进程的采集内容。（预留字段，暂未开放）|
|event_type|事件类型。|
|payload_type|Profiling msproftx采集进程中携带额外的信息Payload的数据类型。（预留字段，暂未开放）|
|payload_value|Profiling msproftx采集进程中携带额外的信息Payload的指针。（预留字段，暂未开放）|
|Start_time(us)|Profiling msproftx采集进程开始时间，单位us。|
|End_time(us)|Profiling msproftx采集进程结束时间，单位us。|
|message_type|Profiling msproftx采集进程中携带字符串类型。（预留字段，暂未开放）|
|message|Profiling msproftx采集进程中携带的字符串描述。|
|domain|打点所属的domain域。|
|Device Start_time(us)|Profiling msproftx采集进程在Device侧开始时间，单位us。|
|Device End_time(us)|Profiling msproftx采集进程在Device侧结束时间，单位us。|

#### task\_time（任务调度信息）<a name="ZH-CN_TOPIC_0000002509503207"></a>

任务调度信息数据timeline信息在msprof\_\*.json文件的Ascend Hardware层级展示，summary信息在task\_time\_\*.csv文件汇总，用于识别AI任务运行时的调度耗时。

**产品支持情况<a name="zh-cn_topic_0000001679380154_section5889102116569"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**msprof\_\*.json文件中的任务调度信息数据说明<a name="zh-cn_topic_0000001679380154_section11622953115117"></a>**

msprof\_\*.json文件中的任务调度信息数据在Ascend Hardware中的各个Stream呈现，通过记录AI任务运行时，各个Task在不同加速器下的执行耗时，可以直观判断任务调度耗时长短。

msprof\_\*.json文件中的任务调度信息数据示例如下：

**图 1** Ascend Hardware<a name="zh-cn_topic_0000001679380154_fig1264110521453"></a>
![Ascend Hardware层级各Stream的Task调度timeline，展示各加速器下的执行耗时](../figures/Ascend-Hardware.png)

关键字段说明如下。

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Title|选择某个组件的接口名称。|
|Start|显示界面中时间轴上的时刻点，chrome trace自动对齐，单位ms。|
|Wall Duration|表示当前接口调用耗时，单位ms。|
|Model Id|模型ID。|
|Task Type|执行该Task的加速器类型，包含AI_CORE、AI_VECTOR_CORE、AI_CPU、CCU和DPU等。|
|Stream Id|该Task所处的Stream ID。在Ascend Hardware下的Stream Id为该任务的完整逻辑流ID，而在右侧Timeline内的各个接口的Stream Id属性则为该接口的物理流ID（Physic Stream Id）。|
|Task Id|对应的Task ID。|
|Batch Id|记录Task ID的翻转次数。|
|Subtask Id|对应的Subtask ID。|
|connection_id|CANN层API向NPU算子下发时二者关联的标识。|
|Receive Time|Device收到内存拷贝Task的信息接收时间，单位us。仅MemcopyAsync接口展示。|
|Start Time|内存拷贝Task开始拷贝的时间，单位us。仅MemcopyAsync接口展示。|
|End Time|内存拷贝Task结束拷贝的时间，单位us。仅MemcopyAsync接口展示。|
|size(B)|拷贝的数据量，单位B。仅MemcopyAsync接口展示。|
|bandwidth(GB/s)|拷贝的带宽，单位GB/s。仅MemcopyAsync接口展示。|
|operation|拷贝类型，host to device或device to host等。仅MemcopyAsync接口展示。|

**task\_time\_\*.csv文件说明<a name="zh-cn_topic_0000001679380154_section586724384714"></a>**

task\_time\_\*.csv文件内容格式示例如下：

**图 2** task\_time\_\*.csv<a name="zh-cn_topic_0000001679380154_fig77617419164"></a>
![task_time_*.csv示例表，含kernel_name、kernel_type、stream_id与task耗时字段](../figures/task_time_-csv.png)

可以通过查看Task的Top耗时对应的算子，根据该算子的具体实现来判断算子是否存在问题。

**表 2**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|kernel_name|Kernel的名称。显示为N/A表示为非计算类算子。|
|kernel_type|Kernel的类型，包含：KERNEL_AICORE、KERNEL_AICPU等。|
|stream_id|该Task所处的Stream ID。|
|task_id|Task任务的ID。|
|task_time(us)|Task耗时，包含调度到加速器的时间、加速器上的执行时间以及结束响应时间，单位us。|
|task_start(us)|Task开始时间，单位us。|
|task_stop(us)|Task结束时间，单位us。|

#### step\_trace（迭代轨迹信息）<a name="ZH-CN_TOPIC_0000002477463224"></a>

迭代轨迹数据timeline信息在step\_trace\_\*.json文件展示，summary信息在step\_trace\_\*.csv文件汇总，用于判断并找出耗时较长的迭代。

单算子场景（如PyTorch场景）下无此性能数据文件。

**产品支持情况<a name="zh-cn_topic_0000001706482137_section5889102116569"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**step\_trace\_\*.json文件说明<a name="zh-cn_topic_0000001706482137_section8123844101012"></a>**

迭代轨迹数据step\_trace\_\*.json，根据Iteration的长短，判断哪个迭代耗时最长。

step\_trace\_\*.json文件内容格式示例如下：

**图 1** step\_trace\_\*.json<a name="zh-cn_topic_0000001706482137_fig131371629121716"></a>
![step_trace_*.json示例表，含Iteration ID、FP Start、BP End与迭代时长等字段](../figures/step_trace_-json.png)

迭代轨迹数据即训练任务及AI软件栈的软件信息，实现对训练任务的性能分析。以默认的两段式梯度切分为例，通过打印出训练任务中关键节点fp\_start、bp\_end、Reduce Start、Reduce Duration\(us\)的时间，达到把一个迭代的执行情况描述清楚的目的。

离线推理场景下不采集FP（训练网络迭代轨迹正向算子的开始位置）和BP（训练网络迭代轨迹反向算子的结束位置），采集结果将显示FP Start、BP End为NA且不存在timeline。

![两段式梯度切分示例，标出fp_start、bp_end与两组集合通信的开始结束位置](../figures/梯度切分.png)

如上图，如果需要确定梯度切分策略，则需要计算图中bp\_end - allreduce1\_end的大小。根据已获取的迭代轨迹数据，我们需要使用**第一组**集合通信时间来计算，具体公式如：（BP End – Reduce End）/ freq。

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Title|选择某个组件的接口名称。|
|Start|显示界面中时间轴上的时刻点，chrome trace自动对齐，单位ms。|
|Wall Duration|表示当前接口调用耗时，单位ms。|
|Iteration ID|以Graph为粒度统计的迭代ID，每个Graph执行一次，Iteration ID加1，当一个脚本被编译为多个Graph时，该ID与脚本层面的Step ID不一致。|
|FP Start|FP开始时间，单位ns。|
|Iteration End|每轮迭代结束时间，单位ns。|
|Iteration Time(ns)|迭代时长，单位ns。|
|BP End|BP结束时间，单位ns。|
|FP_BP Time|FP/BP计算时间（BP End - FP Start），单位ns。|
|Iteration Refresh|迭代拖尾时间（Iteration End - BP End），单位ns。|
|Data_aug Bound|数据增强拖尾（本轮迭代FP Start - 上一个迭代Iteration End）。如果计算第一轮数据增强拖尾时没有上一轮迭代的Iteration End数据，那么第一轮迭代的数据增强拖尾数据值默认为N/A。|
|Reduce|集合通信时间，可能存在多组集合通信时间（ph：B表示某一组的开始时间，ph：E表示该组的结束时间）；如果非多P环境，则没有Reduce数据。|

**数据读取时间分析<a name="zh-cn_topic_0000001706482137_section18193612191110"></a>**

对于前一个迭代结束到后一个迭代开始之间的迭代间隙，若因数据读取耗时较长导致间隙过大，可以通过GetNext时间片，判断是否由于迭代的数据读取时间较长导致间隙过大。如[图2](#zh-cn_topic_0000001706482137_fig989215211178)所示。

仅TensorFlow框架支持。

**图 2** GetNext<a name="zh-cn_topic_0000001706482137_fig989215211178"></a>
![GetNext时间片timeline，标出数据读取起止时间，用于判断迭代间隙成因](../figures/GetNext.png)

**表 2** GetNext字段说明

|字段名|字段含义|
|--|--|
|GetNext Start|数据读取开始时间，单位ns。|
|GetNext End|数据读取结束时间，单位ns。|
|GetNext Time(ns)|数据读取耗时，单位ns。|

**step\_trace\_\*.csv文件说明<a name="zh-cn_topic_0000001706482137_section20701181816418"></a>**

step\_trace\_\*.csv文件内容格式示例如下：

**图 3** step\_trace\_\*.csv<a name="zh-cn_topic_0000001706482137_fig1790711444171"></a>
![step_trace_*.csv示例表，含Iteration ID、FP Start、BP End与集合通信时长等字段](../figures/step_trace_-csv.png)

根据step\_trace\_\*.json文件的判断，可以对照step\_trace\_\*.csv文件的信息得到印证。

**表 3**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|Iteration ID|以Graph为粒度统计的迭代ID，每个Graph执行一次，Iteration ID加1，当一个脚本被编译为多个Graph时，该ID与脚本层面的Step ID不一致。|
|FP Start(us)|FP开始时间，单位us。|
|BP End(us)|BP结束时间，单位us。|
|Iteration End(us)|每轮迭代结束的时间，单位us。|
|Iteration Time(us)|迭代时长，单位us。|
|FP to BP Time(us)|FP/BP计算时间（BP End - FP Start），单位us。|
|Iteration Refresh(us)|迭代拖尾时间（Iteration End - BP End），单位us。|
|Data Aug Bound(us)|数据增强拖尾（本轮迭代FP Start - 上一个迭代Iteration End），单位us。如果计算第一轮数据增强拖尾时没有上一轮迭代的Iteration End数据，那么第一轮迭代的数据增强拖尾数据值默认为N/A。|
|Model ID|某轮迭代的模型中的图ID。|
|Reduce Start(us)|集合通信开始时间，单位us。|
|Reduce Duration(us)|集合通信时间，可能存在多组集合通信时间，本示例按照系统默认切分策略是分为两段集合通信时间，Reduce Start表示开始时间，Reduce Duration表示由开始到结束时间，单位us。如果非多P环境，则没有Reduce数据。|

#### communication\_statistic（集合通信算子统计信息）<a name="ZH-CN_TOPIC_0000002509503209"></a>

集合通信算子和计算及通信流水掩盖数据timeline信息在msprof\_\*.json文件的Communication层级展示，summary信息在communication\_statistic\_\*.csv文件汇总，以及在msprof\_\*.json下展示“Overlap Analysis”计算及通信的流水掩盖分析数据。

集合通信算子数据只有在多卡、多机或集群等存在卡间通信的场景下才能被采集并解析出性能数据。

**产品支持情况<a name="zh-cn_topic_0000001658339478_section5889102116569"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**msprof\_\*.json文件的Communication层级数据说明<a name="zh-cn_topic_0000001658339478_section8123844101012"></a>**

msprof\_\*.json文件Communication层数据如下图所示。

**图 1** 通信大算子信息<a name="zh-cn_topic_0000001658339478_fig18715851115013"></a>
![Communication层大算子timeline，按通信域排列并展示各通信算子耗时](../figures/通信大算子信息.png)

**图 2** 通信小算子信息<a name="zh-cn_topic_0000001658339478_fig471535125016"></a>
![Communication层小算子timeline，展示通信域内各Task的耗时分布](../figures/通信小算子信息.png)

多卡、多机或集群场景时各Device之间存在通信，形成各个通信域，Communication层按照各个通信域进行排列，收集通信算子的耗时，该文件下可以直观找出耗时最长的通信算子。

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|**公共信息**||
|Group * Communication（通信域名称，根据实际上报的名称确定）|通信域下的通信算子。一个卡（Rank）可以存在于不同的通信域中，一个Group标识当前卡在当前通信域的行为。|
|Plane ID|网络平面ID。对多个收发通信链路的并行调度执行，每个Plane就是一个并发通信维度。|
|Title|选择某个组件的接口名称。|
|Start|显示界面中时间轴上的时刻点，chrome trace自动对齐，单位ms。|
|Wall Duration|表示当前接口调用耗时，单位ms。|
|Self Time|表示当前指令本身执行耗时，单位ms。|
|model id|模型ID。|
|**通信大算子信息**||
|rank_size|表示每个通信域的总卡数。|
|connection_id|CANN层API向NPU算子下发时二者关联的标识。|
|data_type|数据类型。|
|alg_type|通信算子各阶段的算法类型，包含：MESH、RING、NB、HD、NHR、PIPELINE、PAIRWISE等，这些算法的详细介绍请参见《[HCCL_ALGO](https://gitcode.com/cann/hccl/blob/9.3.0/docs/zh/user_guide/hccl_env/HCCL_ALGO.md)》。|
|count|数据传输的数量。|
|relay|通信算子是否发生借轨。显示为yes（表示发生了借轨）或no（表示没有发生借轨）。支持型号：<br>Atlas A2系列产品：仅显示为no，无意义<br>Atlas A3系列产品|
|retry|通信算子是否发生重执行。显示为yes（表示发生了重执行）或no（表示没有发生重执行）。支持型号：<br>Atlas A2系列产品<br>Atlas A3系列产品|
|**通信小算子信息**||
|notify id|notify唯一ID。notify id仅对task type为notify类型及用于传输notify record信号的RDMA send类的task有效；其他task type时无效，显示为18446744073709551615。|
|stream id|Stream任务的ID。|
|task id|Task任务的ID。|
|task type|Task类型。|
|src rank|源Rank。|
|dst rank|目的Rank。<br>对于Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品，本地片内操作显示为与src rank一致的数值。<br>对于其他产品，若此字段显示为4294967295，则为本地片内操作。|
|transport type|传输类型，包含：LOCAL、SDMA、RDMA、UB和ROCE等。|
|size(Byte)|数据量，单位Byte。获取不到size时，统一显示为0。|
|data type|数据类型。|
|link type|链路类型，包含：HCCS、PCIE、ROCE、UBoE、SIO、HCCS_SW、STANDARD_ROCE、UB和ON_CHIP等。|
|bandwidth(GB/s)|带宽大小，单位GB/s。|

**计算及通信的流水掩盖分析<a name="zh-cn_topic_0000001658339478_section18441122912161"></a>**

msprof\_\*.json下的“Overlap Analysis”为计算及通信的流水掩盖分析数据，由--task-time和--hccl开关控制。如[图3](#zh-cn_topic_0000001658339478_fig1514136114211)所示。

计算和通信存在并行，那么可通过查看流水掩盖的重叠时间（计算和通信并行的时间）从而判断计算通信效率。

**图 3** 计算及通信的流水掩盖呈现效果图<a name="zh-cn_topic_0000001658339478_fig1514136114211"></a>
![Overlap Analysis流水掩盖分析，对比计算时间、通信时间与未掩盖的通信时间](../figures/计算及通信的流水掩盖呈现效果图.png)

**表 2**  字段说明

|字段名|字段含义|
|--|--|
|Communication|通信时间。单卡场景无通信，不展示该字段。|
|Communication(Not Overlapped)|无掩盖的通信时间。单卡场景无通信，不展示该字段。|
|Computing|计算时间。|
|Free|间隙时间。|
|Start|表示当前接口开始调用的时刻点，单位ms。|
|Wall Duration|表示当前接口调用耗时，单位ms。|

**communication\_statistic\_\*.csv文件说明<a name="zh-cn_topic_0000001658339478_section1214520215155"></a>**

communication\_statistic\_\*.csv文件内容格式示例如下：

**图 4** communication\_statistic\_\*.csv<a name="zh-cn_topic_0000001658339478_fig172301674189"></a>
![communication_statistic_*.csv示例表，含OP Type、Count、总耗时与耗时占比](../figures/communication_statistic_-csv.png)

communication\_statistic\_\*.csv为集合通信算子统计信息，通过集合通信算子统计信息了解该类算子的耗时，以及各通信算子在集合通信内部的耗时占比，从而判断某个算子是否存在优化空间。

**表 3** 字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|OP Type|集合通信算子类型。|
|Count|集合通信算子执行次数。|
|Total Time(us)|集合通信算子执行总耗时，单位us。|
|Min Time(us)|集合通信算子执行最小耗时，单位us。|
|Avg Time(us)|集合通信算子执行平均耗时，单位us。|
|Max Time(us)|集合通信算子执行最大耗时，单位us。|
|Ratio(%)|集合通信算子执行耗时与整体集合通信耗时占比。|

#### memory\_record（CANN算子的内存占用记录）<a name="ZH-CN_TOPIC_0000002477303250"></a>

CANN算子的内存占用记录无timeline信息，summary信息在memory\_record\_\*.csv文件汇总，主要记录CANN层级的GE组件申请的内存及占用时间。

**产品支持情况<a name="zh-cn_topic_000000170451978_section5889102116569"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**memory\_record\_\*.csv文件数据说明<a name="zh-cn_topic_000000170451978_section104048511517"></a>**

memory\_record\_\*.csv文件内容格式示例如下：

**图 1** memory\_record\_\*.csv<a name="zh-cn_topic_000000170451978_fig18726153033320"></a>
![memory_record_*.csv示例表，记录CANN层GE组件申请的内存大小及占用时间](../figures/memory_record_-csv.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|Component|组件，使用CANN软件包的性能分析工具仅采集GE组件。|
|Timestamp(us)|时间戳，记录内存占用的起始时间，单位us。|
|Total Allocated(KB)|内存分配总额，单位KB。|
|Total Reserved(KB)|内存预留总额，单位KB。|
|Device|设备类型和设备ID，仅涉及NPU。|

#### operator\_memory（CANN算子的内存占用明细）<a name="ZH-CN_TOPIC_0000002477463232"></a>

CANN算子的内存占用明细无timeline信息，summary信息在operator\_memory\_\*.csv文件汇总，主要记录CANN层级的算子在NPU上执行时所需内存及占用时间。

**产品支持情况<a name="zh-cn_topic_0000001752279281_section5889102116569"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**operator\_memory\_\*.csv文件数据说明<a name="zh-cn_topic_0000001752279281_section104048511517"></a>**

operator\_memory\_\*.csv文件内容格式示例如下：

**图 1** operator\_memory\_\*.csv<a name="zh-cn_topic_0000001752279281_fig280612153313"></a>
![operator_memory_*.csv示例表，含算子名、内存申请与释放大小及时间等字段](../figures/operator_memory_-csv.png)

关键字段说明如下。

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|Name|算子名称。|
|Size(KB)|算子占用内存大小，单位KB。|
|Allocation Time(us)|内存分配时间，单位us。|
|Duration(us)|内存占用时间，单位us。|
|Allocation Total Allocated(KB)|算子内存分配时GE内存池分配总额，单位KB。|
|Allocation Total Reserved(KB)|算子内存分配时GE内存池总额，单位KB。|
|Release Total Allocated(KB)|算子内存释放时GE内存池分配总额，单位KB。|
|Release Total Reserved(KB)|算子内存释放时GE内存池总额，单位KB。|
|Device|设备类型和设备ID，仅涉及NPU。|

**负值空值说明<a name="zh-cn_topic_0000001752279281_section73121012154017"></a>**

operator\_memory\_\*.csv文件中的部分信息存在空值或负值，是因为部分算子申请或释放不在性能数据采集进程的范围内，所以可能未采集到这些算子的内存申请或释放的过程。详细请参考下面示例：

**图 2** 空值负值说明<a name="zh-cn_topic_0000001752279281_fig16334112284217"></a>
![operator_memory_*.csv示例中Size列为负值、Release列为空值的现象说明](../figures/空值负值说明.png)

负值说明：上图中4873行的Size列出现了负值（内存申请Size为正值，内存释放Size为负值，如果在采集性能数据的范围内申请且释放了内存，那么Size取申请的数值），而Name列无法识别到算子名称，且其他Allocation列分配内存为空，Release列释放内存数值正常，说明该算子的内存申请在性能数据采集进程前，但内存释放在性能数据采集的范围内，所以仅采集到了内存释放的负值。另外算子名的识别仅在内存申请时进行，所以内存释放时无法识别到算子名，又因为内存申请不在采集性能数据的范围内，所以Allocation列分配内存为空。

空值说明：上图中4874行之后的算子在Release列释放内存数值为空，其他数值正常，说明这些算子的内存申请在性能数据采集的范围内，内存释放却在性能数据采集的范围外，未采集到内存释放所以Release列为空。

#### npu\_mem（NPU内存占用）<a name="ZH-CN_TOPIC_0000002509383193"></a>

NPU内存占用数据timeline信息在msprof\_\*.json文件的NPU MEM层级展示，summary信息在npu\_mem\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001704360086_section91616487538"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**msprof\_\*.json文件的NPU MEM层级数据说明<a name="zh-cn_topic_0000001704360086_section11622953115117"></a>**

msprof\_\*.json文件NPU MEM层级数据如下图所示。（下图仅为示例，实际呈现以产品实现为准）

**图 1** NPU MEM层<a name="zh-cn_topic_0000001704360086_fig186331551142017"></a>
![NPU MEM层级timeline，展示进程级与设备级内存占用随时间的变化](../figures/NPU-MEM层.png)

上图展示了进程级和设备级的内存占用情况，单位为KB，其中Memory字段表示内存占用总和。

**npu\_mem\_\*.csv文件说明<a name="zh-cn_topic_0000001704360086_section11791341554"></a>**

npu\_mem\_\*.csv文件内容格式示例如下：

**图 2** npu\_mem\_\*.csv<a name="zh-cn_topic_0000001704360086_fig137821719212"></a>
![npu_mem_*.csv示例表，列出各进程与设备的内存占用明细及Memory总和](../figures/npu_mem_-csv.png)

上图为内存占用情况明细，单位为KB，其中Memory字段表示内存占用总和。

#### npu\_module\_mem（NPU组件内存占用）<a name="ZH-CN_TOPIC_0000002509503215"></a>

NPU组件内存占用数据无timeline信息，summary信息在npu\_module\_mem\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001797276317_section165442389381"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**npu\_module\_mem\_\*.csv文件数据说明<a name="zh-cn_topic_0000001797276317_section104048511517"></a>**

npu\_module\_mem\_\*.csv文件内容格式示例如下：

**图 1** npu\_module\_mem\_\*.csv<a name="zh-cn_topic_0000001797276317_fig537247162117"></a>
![npu_module_mem_*.csv示例表，按Component列出各NPU组件的内存占用](../figures/npu_module_mem_-csv.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|Component|组件名称。|
|Timestamp(us)|时间戳，单位us。可查看组件在当前时刻占用的内存。|
|Total Reserved(KB)|内存占用大小，单位KB。若为-1，则可能是该组件只采集到了已释放的内存。|
|Device|设备类型和设备ID，仅涉及NPU。|

### 扩展交付件

<!-- npu="910" id57 -->
#### dp（数据增强信息）<a name="ZH-CN_TOPIC_0000002509383187"></a>

数据增强信息仅在训练场景下生成且仅生成summary数据dp\_\*.csv。

在TensorFlow训练场景开启数据预处理下沉（即enable\_data\_pre\_proc开关配置为True）时可生成dp\_\*.csv文件。详情请参见《TensorFlow 1.15模型迁移指南》中的“[训练迭代循环下沉](https://gitcode.com/cann/tensorflow/blob/master/docs/zh/tfadapter_1/migration/performance_tuning/iteration_offload.md)”章节。

**产品支持情况<a name="zh-cn_topic_0000001752181593_section91616487538"></a>**

<!-- npu="A3" id2 -->
- Atlas A3系列产品：不支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：不支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：不支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：不支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**dp\_\*.csv文件说明<a name="zh-cn_topic_0000001752181593_section5874203112014"></a>**

数据增强数据dp\_\*.csv文件内容格式示例如下：

**图 1** dp\_\*.csv<a name="zh-cn_topic_0000001752181593_fig5210278292"></a>
![dp_*.csv示例表，按Timestamp列出数据增强事件及相关耗时字段](../figures/dp_-csv.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|Timestamp(us)|事件的时间戳，单位us。|
|Action|事件的执行动作。|
|Source|事件的来源。|
|Cached Buffer Size|事件占用的Cached Buffer大小。|
<!-- end id57 -->

#### ai\_core\_utilization（AI Core指令占比）<a name="ZH-CN_TOPIC_0000002509503211"></a>

AI Core指令占比数据timeline信息在msprof\_\*.json文件的AI Core Utilization层级展示，summary信息在ai\_core\_utilization\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001731321225_section5889102116569"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**msprof\_\*.json文件的AI Core指令占比数据说明<a name="zh-cn_topic_0000001731321225_section432932191111"></a>**

msprof\_\*.json文件内容格式示例如下：

**图 1** AI Core Utilization层<a name="zh-cn_topic_0000001731321225_fig8427528151814"></a>
![AI Core Utilization层级timeline，展示各算子执行期间的AI Core指令占比](../figures/AI-Core-Utilization层.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Average|均值。|
|Core {ID}|Core ID。|
|utilization(%)|当前采样周期内，AI Core在执行Task的total cycle（从AI Core开始执行算子的第一条指令开始计数，到最后一条指令执行完成）占比。|

**ai\_core\_utilization\_\*.csv文件说明<a name="zh-cn_topic_0000001731321225_section1214520215155"></a>**

ai\_core\_utilization\_\*.csv文件内容格式示例如下：

**图 2** ai\_core\_utilization（仅为示例）<a name="zh-cn_topic_0000001731321225_fig12780124014279"></a>
![ai_core_utilization_*.csv示例表，按算子列出PipeUtilization等各项指令占比](../figures/ai_core_utilization（仅为示例）.png)

根据--aic-metrics参数取值不同，文件呈现结果不同。完整字段如下。

> [!NOTE]
>
> - 下文字段说明中，不同产品支持的字段略有不同，请以实际结果文件呈现字段为准。
> - 下列字段均在--task-time=l1、--aic-mode=sample-based时生成，--task-time为l0时，不采集该字段，显示为N/A。生成的数据由aic\_metrics参数取值控制。

**表 2**  字段说明（PipeUtilization）

|字段名|字段含义|
|--|--|
|vec_ratio|vec类型指令（向量类运算指令）的cycle数在total cycle数中的占用比。Atlas 200I/500 A2推理产品不支持该字段，给予默认值N/A。Atlas A2系列产品不支持该字段。Atlas A3系列产品不支持该字段。|
|mac_ratio|cube类型指令（矩阵类运算指令）的cycle数在total cycle数中的占用比。|
|scalar_ratio|scalar类型指令（标量类运算指令）的cycle数在total cycle数中的占用比。|
|mte1_ratio|mte1类型指令（L1->L0A/L0B搬运类指令）的cycle数在total cycle数中的占用比。|
|mte2_ratio|mte2类型指令（DDR->AI Core搬运类指令）的cycle数在total cycle数中的占用比。|
|mte3_ratio|mte3类型指令（AI Core->DDR搬运类指令）的cycle数在total cycle数中的占用比。Atlas A2系列产品不支持该字段。Atlas A3系列产品不支持该字段。|
|icache_miss_rate|icache是为instruction预留的L2 Cache，icache_miss_rate数值高代表AI Core读取指令的效率低。|
|fixpipe_ratio|fixpipe类型指令（L0C->OUT/L1搬运类指令）的cycle数在total cycle数中的占用比。|
|memory_bound|用于识别AI Core执行算子计算过程是否存在Memory瓶颈，由mte2_ratio/max(mac_ratio, vec_ratio)计算得出。计算结果小于1，表示没有Memory瓶颈；计算结果大于1则表示AI Core在执行Task过程中大部分时间都在做内存搬运而不是计算，且数值越大Memory瓶颈越严重。Atlas A2系列产品不支持该字段。Atlas A3系列产品不支持该字段。|

**表 3**  字段说明（ArithmeticUtilization）

|字段名|字段含义|
|--|--|
|mac_fp16_ratio|cube fp16类型指令的cycle数在total cycle数中的占用比。|
|mac_int8_ratio|cube int8类型指令的cycle数在total cycle数中的占用比。|
|vec_fp32_ratio|vec fp32类型指令的cycle数在total cycle数中的占用比。Atlas 200I/500 A2推理产品不支持该字段，给予默认值N/A。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持该字段。|
|vec_fp16_ratio|vec fp16类型指令的cycle数在total cycle数中的占用比。Atlas 200I/500 A2推理产品不支持该字段，给予默认值N/A。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持该字段。|
|vec_int32_ratio|vec int32类型指令的cycle数在total cycle数中的占用比。Atlas 200I/500 A2推理产品不支持该字段，给予默认值N/A。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持该字段。|
|vec_misc_ratio|vec misc类型指令的cycle数在total cycle数中的占用比。Atlas 200I/500 A2推理产品不支持该字段，给予默认值N/A。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持该字段。|
|cube_fops|cube类型的浮点运算数，即计算量，可用于衡量算法/模型的复杂度，其中fops表示floating point operations，缩写为FLOPs。|
|vector_fops|vector类型浮点运算数，即计算量，可用于衡量算法/模型的复杂度，其中fops表示floating point operations，缩写为FLOPs。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持该字段。|

**表 4**  字段说明（Memory）

|字段名|字段含义|
|--|--|
|ub_read_bw(GB/s)|ub读带宽速率，单位GB/s。Atlas 200I/500 A2推理产品不支持该字段，给予默认值N/A。|
|ub_write_bw(GB/s)|ub写带宽速率，单位GB/s。Atlas 200I/500 A2推理产品不支持该字段，给予默认值N/A。|
|l1_read_bw(GB/s)|l1读带宽速率，单位GB/s。|
|l1_write_bw(GB/s)|l1写带宽速率，单位GB/s。|
|l2_read_bw|l2读带宽速率，单位GB/s。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持该字段。|
|l2_write_bw|l2写带宽速率，单位GB/s。Atlas 200I/500 A2推理产品不支持该字段，给予默认值N/A。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持该字段。|
|main_mem_read_bw(GB/s)|主存储器读带宽速率，单位GB/s。|
|main_mem_write_bw(GB/s)|主存储器写带宽速率，单位GB/s。Atlas 200I/500 A2推理产品不支持该字段，给予默认值N/A。|

**表 5** 字段说明（MemoryL0）

|字段名|字段含义|
|--|--|
|l0a_read_bw(GB/s)|l0a读带宽速率，单位GB/s。|
|l0a_write_bw(GB/s)|l0a写带宽速率，单位GB/s。|
|l0b_read_bw(GB/s)|l0b读带宽速率，单位GB/s。|
|l0b_write_bw(GB/s)|l0b写带宽速率，单位GB/s。|
|l0c_read_bw(GB/s)|vector从l0c读带宽速率，单位GB/s。|
|l0c_write_bw(GB/s)|vector向l0c写带宽速率，单位GB/s。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持该字段。|
|l0c_read_bw_cube(GB/s)|cube从l0c读带宽速率，单位GB/s。|
|l0c_write_bw_cube(GB/s)|cube向l0c写带宽速率，单位GB/s。|

> [!NOTE]
>
> 采集AI Vector Core的MemoryL0性能指标时，采集到的数据都为0。

**表 6** 字段说明（MemoryUB）

|字段名|字段含义|
|--|--|
|ub_read_bw_vector(GB/s)|vector从ub读带宽速率，单位GB/s。|
|ub_write_bw_vector(GB/s)|vector向ub写带宽速率，单位GB/s。|
|ub_read_bw_scalar(GB/s)|scalar从ub读带宽速率，单位GB/s。|
|ub_write_bw_scalar(GB/s)|scalar向ub写带宽速率，单位GB/s。|

**表 7** 字段说明（ResourceConflictRatio）

|字段名|字段含义|
|--|--|
|vec_bankgroup_cflt_ratio|vec_bankgroup_stall_cycles类型指令执行cycle数在total cycle数中的占用比。由于vector指令的block stride的值设置不合理，造成bankgroup冲突。Atlas 200I/500 A2推理产品不支持该字段，给予默认值N/A。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持该字段。|
|vec_bank_cflt_ratio|vec_bank_stall_cycles类型指令执行cycle数在total cycle数中的占用比。由于vector指令操作数的读写指针地址不合理，造成bank冲突。Atlas 200I/500 A2推理产品不支持该字段，给予默认值N/A。|
|vec_resc_cflt_ratio|vec_resc_cflt_ratio类型指令执行cycle数在total cycle数中的占用比。当算子中涉及多个计算单元，应该尽量保证多个单元并发调度。当某个计算单元正在执行计算，但算子逻辑仍然往该单元下发指令，就会造成整体的算力没有得到充分应用。Atlas 200I/500 A2推理产品不支持该字段，给予默认值N/A。|

<!-- npu="960,950,A3,910b,310b" id12 -->
**表 8** 字段说明（L2Cache）

|字段名|字段含义|
|--|--|
|write_cache_hit|写cache命中的次数。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持该字段。|
|write_cache_miss_allocate|写cache缺失后重新分配缓存的次数。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持该字段。|
|r*_read_cache_hit|读r*通道cache命中次数。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持该字段。|
|r*_read_cache_miss_allocate|读r*通道cache缺失后重新分配的次数。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持该字段。|
|read_local_l2_hit|读Cache命中的次数。仅Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品支持该字段。|
|read_local_l2_miss|读Cache缺失次数。仅Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品支持该字段。|
|read_local_l2_victim|读Cache未命中并触发Cache中数据被换出的次数。仅Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品支持该字段。|
|write_local_l2_hit|写Cache命中的次数。仅Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品支持该字段。|
|write_local_l2_miss|写Cache缺失次数。仅Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品支持该字段。|
|write_local_l2_victim|写Cache未命中并触发Cache中数据被换出的次数。仅Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品支持该字段。|

支持的产品：

<!-- npu="960" id77 -->
- Ascend 960PR&960DT系列产品
<!-- end id77 -->
<!-- npu="950" id44 -->
- Ascend 950PR&950DT系列产品
<!-- end id44 -->
<!-- npu="A3" id43 -->
- Atlas A3系列产品
<!-- end id43 -->
<!-- npu="910b" id42 -->
- Atlas A2系列产品
<!-- end id42 -->
<!-- npu="310b" id45 -->
- Atlas 200I/500 A2推理产品
<!-- end id45 -->
<!-- end id12 -->

<!-- npu="A3,910b" id46 -->
**表 9** 字段说明（MemoryAccess）

|字段名|字段含义|
|--|--|
|read_main_memory_datas(KB)|对片上内存读的数据量，单位KB。|
|write_main_memory_datas(KB)|对片上内存写的数据量，单位KB。|
|gm_to_l1_datas(KB)|GM到L1的数据搬运量，单位KB。|
|l0c_to_l1_datas(KB)|L0C到L1的数据搬运量，单位KB。|
|l0c_to_gm_datas(KB)|L0C到GM的数据搬运量，单位KB。|
|gm_to_ub_datas(KB)|GM到UB的数据搬运量，单位KB。|
|ub_to_gm_datas(KB)|UB到GM的数据搬运量，单位KB。|

支持的产品：

<!-- npu="910b" id47 -->
- Atlas A2系列产品
<!-- end id47 -->
<!-- npu="A3" id48 -->
- Atlas A3系列产品
<!-- end id48 -->
<!-- end id46 -->

<!-- npu="960,950,A3,910b,310b" id73 -->
#### ai\_vector\_core\_utilization（AI Vector Core指令占比）<a name="ZH-CN_TOPIC_0000002477463228"></a>

AI Vector Core指令占比数据无timeline信息，summary信息在ai\_vector\_core\_utilization\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001750641108_section91616487538"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：不支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：不支持
<!-- end id6 -->

**ai\_vector\_core\_utilization\_\*.csv文件说明<a name="zh-cn_topic_0000001750641108_section44809124408"></a>**

ai\_vector\_core\_utilization\_\*.csv文件内容格式示例如下：

**图 1** ai\_vector\_core\_utilization\_\*.csv<a name="zh-cn_topic_0000001750641108_fig167159472016"></a>
![ai_vector_core_utilization_*.csv示例表，按算子列出AI Vector Core各项指令占比](../figures/ai_vector_core_utilization_-csv.jpg)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|vec_ratio|代表vec类型指令（向量类运算指令）的cycle数在total cycle数中的占用比。Atlas 200I/500 A2推理产品不支持该字段，给予默认值N/A。|
|mac_ratio|代表cube类型指令（fp16及s16矩阵类运算指令）的cycle数在total cycle数中的占用比。|
|scalar_ratio|代表scalar类型指令（标量类运算指令）的cycle数在total cycle数中的占用比。|
|mte1_ratio|代表mte1类型指令（L1->L0A/L0B搬运类指令）的cycle数在total cycle数中的占用比。|
|mte2_ratio|代表mte2类型指令（DDR->AI Core搬运类指令）的cycle数在total cycle数中的占用比。（Atlas 200I/500 A2推理产品）|
|mte2_ratio|代表mte2类型指令（片上内存->AI Core搬运类指令）的cycle数在total cycle数中的占用比。（Atlas A2系列产品）（Atlas A3系列产品）|
|mte3_ratio|代表mte3类型指令（AI Core->DDR搬运类指令）的cycle数在total cycle数中的占用比。（Atlas 200I/500 A2推理产品）|
|mte3_ratio|代表mte3类型指令（AI Core->片上内存搬运类指令）的cycle数在total cycle数中的占用比。（Atlas A2系列产品）（Atlas A3系列产品）|
|icache_miss_rate|代表icache缺失率，即未命中指令的L1 cache，数值越小越好。|
|memory_bound|用于识别AI Vector Core执行算子计算过程是否存在Memory瓶颈，由mte2_ratio/max(mac_ratio, vec_ratio)计算得出。计算结果小于1，表示没有Memory瓶颈；计算结果大于1则表示有Memory瓶颈，且数值越大瓶颈越严重。|

> [!NOTE]
>
> 此处AI Vector Core性能指标采集项以sample-based场景的PipeUtilization为例，更多参数解析参见[ai_core_utilization（AI Core指令占比）](#ZH-CN_TOPIC_0000002509503211)。
<!-- end id73 -->

#### aicpu（AI CPU算子详细耗时）<a name="ZH-CN_TOPIC_0000002509383191"></a>

AI CPU算子详细耗时数据无timeline信息，summary信息在aicpu\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001752101817_section91616487538"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**aicpu\_\*.csv文件说明<a name="zh-cn_topic_0000001752101817_section98641131621"></a>**

AI CPU数据aicpu\_\*.csv文件内容格式示例如下：

**图 1**  aicpu\_\*.csv<a name="zh-cn_topic_0000001752101817_fig101583132201"></a>
![aicpu_*.csv示例表，列出数据预处理上报的AI CPU算子耗时与调用次数](../figures/aicpu_-csv.png)

该文件采集的是数据预处理上报的AI CPU数据，其他涉及AI CPU数据的文件采集的是全量AI CPU数据。

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|Timestamp(us)|事件的时间戳。|
|Node|任务的节点名。|
|Compute_time(us)|计算耗时，单位us。|
|Memcpy_time(us)|内存拷贝耗时，单位us。|
|Task_time(us)|AI CPU算子执行时间，包括算子预处理、计算耗时、内存拷贝耗时，单位us。|
|Dispatch_time(us)|分发耗时，单位us。|
|Total_time(us)|从内核态记录的Task开始和结束的时间，包含了Dispatch_time、AI CPU框架调度时间和AI CPU算子执行时间，单位us。|
|Stream ID|该Task所处的Stream ID。|
|Task ID|Task任务的ID。|

#### aicpu\_mi（数据准备的队列）<a name="ZH-CN_TOPIC_0000002509503213"></a>

数据准备的队列大小。数据下沉场景下开启aicpu时生成。

**产品支持情况<a name="zh-cn_topic_0000002013989984_section91616487538"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**aicpu\_mi\_\*.csv文件说明<a name="zh-cn_topic_0000002013989984_section98641131621"></a>**

数据准备的队列数据aicpu\_mi\_\*.csv文件内容格式示例如下：

**图 1** aicpu\_mi\_\*.csv<a name="zh-cn_topic_0000002013989984_fig10248152262010"></a>
![aicpu_mi_*.csv示例表，列出数据准备场景下各队列的队列大小](../figures/aicpu_mi_-csv.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|Node Name|数据准备的队列名。|
|Start Time(us)|读取数据的开始时间，单位us。|
|End Time(us)|读取数据的结束时间，单位us。|
|Queue Size|队列大小。|

#### l2\_cache（L2 Cache命中率）<a name="ZH-CN_TOPIC_0000002477303246"></a>

L2 Cache数据无timeline信息，summary信息在l2\_cache\_\*.csv文件汇总。

> [!NOTE]
>
> 静态图场景时，仅支持采集并解析该图首次执行的L2 Cache数据。

**产品支持情况<a name="zh-cn_topic_0000001704262430_section91616487538"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**l2\_cache\_\*.csv文件说明<a name="zh-cn_topic_0000001704262430_section98641131621"></a>**

L2 Cache数据l2\_cache\_\*.csv文件内容格式示例如下：

**图 1** l2\_cache\_\*.csv<a name="zh-cn_topic_0000001704262430_fig1350115305204"></a>
![l2_cache_*.csv示例表，按算子列出L2 Cache的Hit Rate与Victim Rate](../figures/l2_cache_-csv.png)

<!-- npu="910,310p" id54 -->
对于下列产品：

<!-- npu="310p" id49 -->
- Atlas推理系列产品
<!-- end id49 -->
<!-- npu="910" id50 -->
- Atlas训练系列产品
<!-- end id50 -->

该文件中第一个算子的Hit Rate和Victim Rate数据不作为参考。
<!-- end id54 -->

<!-- npu="A3,910b,310b" id55 -->
对于下列产品：

<!-- npu="310b" id51 -->
- Atlas 200I/500 A2推理产品
<!-- end id51 -->
<!-- npu="910b" id52 -->
- Atlas A2系列产品
<!-- end id52 -->
<!-- npu="A3" id53 -->
- Atlas A3系列产品
<!-- end id53 -->

该文件中第一个算子数据缺失，不影响整体的性能分析。
<!-- end id55 -->

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|Stream Id|该Task所处的Stream ID。|
|Task Id|Task任务的ID。|
|Hit Rate|内存访问请求命中L2次数与内存访问请求总次数的比值。<br>对于Atlas 200I/500 A2推理产品、Atlas A2系列产品、Atlas A3系列产品，Hit Rate数据推荐使用aic_metrics的L2 Cache分组实现，此采集方式下Hit Rate数据在op\_summary\_\*.csv文件中呈现。|
|Victim Rate|内存访问请求未命中并触发Cache中数据被换出的次数与内存访问请求总次数的比值。<br>对于Atlas 200I/500 A2推理产品、Atlas A2系列产品、Atlas A3系列产品，Victim Rate数据可能出现大于1的情况。|
|Op Name|算子名称。|

#### fusion\_op（算子融合信息）<a name="ZH-CN_TOPIC_0000002477463230"></a>

展示模型中算子融合前后的信息数据，该数据无timeline信息，summary信息在fusion\_op\_\*.csv文件汇总。

单算子场景（如PyTorch场景）下无此性能数据文件。

**产品支持情况<a name="zh-cn_topic_0000001704421886_section5889102116569"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**fusion\_op\_\*.csv文件说明<a name="zh-cn_topic_0000001704421886_section98641131621"></a>**

模型中算子融合前后信息数据fusion\_op\_\*.csv文件内容格式示例如下：

**图 1** fusion\_op\_\*.csv<a name="zh-cn_topic_0000001704421886_fig686494418203"></a>
![fusion_op_*.csv示例表，对比算子融合前后的算子名称与耗时](../figures/fusion_op_-csv.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。采集到的数据来源于Host侧时，显示值为host。|
|Model Name|模型名称。|
|Model ID|模型ID。|
|Fusion Op|融合算子名称。|
|Original Ops|被融合算子名称。|
|Memory Input(KB)|输入Tensor内存大小，单位KB。|
|Memory Output(KB)|输出Tensor内存大小，单位KB。|
|Memory Weight(KB)|权值内存大小，单位KB。|
|Memory Workspace(KB)|Workspace内存大小，单位KB。|
|Memory Total(KB)|总内存，Memory Input、Memory Output、Memory Weight、Memory Workspace四项之和，单位KB。|

#### static\_op\_mem（静态图算子内存）<a name="ZH-CN_TOPIC_0000002509383197"></a>

静态图算子内存无timeline信息，summary信息在static\_op\_mem\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001924444106_section5889102116569"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**static\_op\_mem\_\*.csv文件数据说明<a name="zh-cn_topic_0000001924444106_section104048511517"></a>**

static\_op\_mem\_\*.csv文件内容格式示例如下：

**图 1** static\_op\_mem\_\*.csv<a name="zh-cn_topic_0000001924444106_fig788719246226"></a>
![static_op_mem_*.csv示例表，列出静态图各Graph子图中算子的内存占用](../figures/static_op_mem_-csv.png)

单算子场景通过调用aclprofCreateConfig接口开启ACL\_PROF\_TASK\_MEMORY开关采集生成，该数据仅在模型编译阶段上报。通过该文件可以查看静态图场景下每个Graph子图下算子的内存申请情况。

静态图场景下由Graph ID区分不同的计算图；动态子图场景下由Model Name（根节点名字）区分不同的子图。

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|Op Name|算子名称。其中最后一行为TOTAL，表示申请的总内存。|
|Model Name|表示的静态子图根节点的名字，如果为0表示为静态图，没有静态子图，如果有静态子图则显示其根节点名字。|
|Graph ID|Graph ID，每个Graph ID对应一张计算图。|
|Node Index Start|算子申请内存的逻辑时间。|
|Node Index End|算子释放内存的逻辑时间。显示为4294967295时，表示算子内存申请的时间最大值，即算子内存释放时间在计算图的生命周期结束时间。|
|Size(KB)|申请的内存大小，单位KB。|

#### sys\_mem（系统内存数据）<a name="ZH-CN_TOPIC_0000002509503219"></a>

系统内存数据无timeline信息，summary信息在sys\_mem\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001751484586_section5889102116569"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**sys\_mem\_\*.csv文件数据说明<a name="zh-cn_topic_0000001751484586_section104048511517"></a>**

sys\_mem\_\*.csv文件内容格式示例如下：

**图 1** sys\_mem\_\*.csv<a name="zh-cn_topic_0000001751484586_fig1844811313228"></a>
![sys_mem_*.csv示例表，含Memory Total等系统内存总量与已用内存字段](../figures/sys_mem_-csv.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|Memory Total(kB)|系统总内存，单位kB。|
|Memory Free(kB)|系统内存剩余，单位kB。|
|Buffers(kB)|内存缓冲区大小，单位kB。|
|Cached(kB)|高速缓冲存储器使用大小，单位kB。|
|Share Memory(kB)|共享内存，单位kB。|
|Commit Limit(kB)|虚拟内存限值，单位kB。|
|Committed AS(kB)|系统已经分配的内存，单位kB。|
|Huge Pages Total(pages)|系统大内存页（huge page）总数。|
|Huge Pages Free(pages)|系统大内存页（huge page）剩余总数。|

#### process\_mem（进程内存占用数据）<a name="ZH-CN_TOPIC_0000002477303252"></a>

进程内存占用数据无timeline信息，summary信息在process\_mem\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001798284369_section5889102116569"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**process\_mem\_\*.csv文件数据说明<a name="zh-cn_topic_0000001798284369_section104048511517"></a>**

process\_mem\_\*.csv文件内容格式示例如下：

**图 1** process\_mem\_\*.csv<a name="zh-cn_topic_0000001798284369_fig13750153752213"></a>
![process_mem_*.csv示例表，按PID列出各进程的内存占用明细](../figures/process_mem_-csv.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|PID|进程ID。|
|Name|进程名称。|
|Size(pages)|进程占用内存页数。|
|Resident(pages)|进程占用的物理内存页数。|
|Shared(pages)|进程占用的共享内存页数。|

#### cpu\_usage（AI CPU、Ctrl CPU利用率）<a name="ZH-CN_TOPIC_0000002477463234"></a>

AI CPU（执行AI CPU算子）、Ctrl CPU（执行Driver任务）利用率数据无timeline信息，summary信息在cpu\_usage\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001798325329_section5889102116569"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**cpu\_usage\_\*.csv文件数据说明<a name="zh-cn_topic_0000001798325329_section104048511517"></a>**

cpu\_usage\_\*.csv文件内容格式示例如下：

**图 1** cpu\_usage\_\*.csv<a name="zh-cn_topic_0000001798325329_fig1012454414220"></a>
![cpu_usage_*.csv示例表，按Cpu Type列出AI CPU与Ctrl CPU的利用率](../figures/cpu_usage_-csv.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|Cpu Type|CPU类型，包含AI CPU和Ctrl CPU。|
|User(%)|用户态进程执行时长（多个AI CPU和Ctrl CPU的平均值）占比。|
|Sys(%)|内核态进程执行时长（多个AI CPU和Ctrl CPU的平均值）占比。|
|IoWait(%)|I/O等待状态时长（多个AI CPU和Ctrl CPU的平均值）占比。|
|Irq(%)|硬件中断时长（多个AI CPU和Ctrl CPU的平均值）占比。|
|Soft(%)|软件中断时长（多个AI CPU和Ctrl CPU的平均值）占比。|
|Idle(%)|空闲状态时长（多个AI CPU和Ctrl CPU的平均值）占比。|

#### process\_cpu\_usage（进程CPU占用率）<a name="ZH-CN_TOPIC_0000002509383199"></a>

进程CPU占用率数据无timeline信息，summary信息在process\_cpu\_usage\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001751325670_section5889102116569"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**process\_cpu\_usage\_\*.csv文件数据说明<a name="zh-cn_topic_0000001751325670_section104048511517"></a>**

process\_cpu\_usage\_\*.csv文件内容格式示例如下：

**图 1**  process\_cpu\_usage\_\*.csv<a name="zh-cn_topic_0000001751325670_fig939675212225"></a>
![process_cpu_usage_*.csv示例表，按PID列出各进程的CPU占用率](../figures/process_cpu_usage_-csv.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|PID|进程ID。|
|Name|进程名称。|
|CPU(%)|该进程CPU占用率。|

#### 片上内存读写速率<a name="ZH-CN_TOPIC_0000002509503221"></a>

片上内存读写速率数据timeline信息在msprof\_\*.json文件展示，summary信息在ddr\_\*.csv和hbm\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_000000170451974_section91616487538"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**msprof\_\*.json文件的片上内存数据说明<a name="zh-cn_topic_000000170451974_section1861610200457"></a>**

msprof\_\*.json文件片上内存数据如下图所示。

**图 1** 片上内存1<a name="zh-cn_topic_000000170451974_fig766519153238"></a>
![片上内存读写速率timeline，色块横轴为时间、纵轴为DDR与HBM读写速率](../figures/片上内存1.png)

**图 2** 片上内存2<a name="zh-cn_topic_000000170451974_fig128671226172320"></a>
![片上内存读写速率timeline示例，展示采集过程中读写速率的波动情况](../figures/片上内存2.png)

上图展示了片上内存的读写速率，单位为MB/s。

**ddr\_\*.csv文件说明<a name="zh-cn_topic_000000170451974_section11791341554"></a>**

ddr\_\*.csv文件内容格式示例如下：

**图 3** ddr\_\*.csv<a name="zh-cn_topic_000000170451974_fig4397103862317"></a>
![ddr_*.csv示例表，按Metric统计项列出各时刻DDR的读写速率](../figures/ddr_-csv.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|Metric|统计项。|
|Read(MB/s)|读取速率，单位MB/s。|
|Write(MB/s)|写速率，单位MB/s。|

**hbm\_\*.csv文件说明<a name="zh-cn_topic_000000170451974_section0146822185620"></a>**

hbm\_\*.csv文件内容格式示例如下：

**图 4** hbm\_\*.csv<a name="zh-cn_topic_000000170451974_fig13282164482314"></a>
![hbm_*.csv示例表，按Metric统计项列出HBM内存访问单元的读写速率](../figures/hbm_-csv.png)

**表 2**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|Metric|统计项，数值为内存访问单元的ID，其中Average表示当前设备上内存访问单元读写速率的平均值。内存访问单元为连接NPU的高带宽内存。|
|Read(MB/s)|读取速率，单位MB/s。|
|Write(MB/s)|写速率，单位MB/s。|

<!-- npu="960,950,A3,910b,910" id58 -->
#### hccs（集合通信带宽）<a name="ZH-CN_TOPIC_0000002477463236"></a>

HCCS集合通信带宽数据timeline信息在msprof\_\*.json文件的HCCS层级展示，summary信息在hccs\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001752359493_section91616487538"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：不支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：不支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**msprof\_\*.json文件的HCCS层级数据说明<a name="zh-cn_topic_0000001752359493_section279614455011"></a>**

msprof\_\*.json文件HCCS层级数据如下图所示。

**图 1** HCCS层<a name="zh-cn_topic_0000001752359493_fig876626102412"></a>
![HCCS层级timeline，色块横轴为时间、纵轴为集合通信收发带宽](../figures/HCCS层.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Rx|接收带宽，单位MB/s。|
|Tx|发送带宽，单位MB/s。|

**hccs\_\*.csv文件说明<a name="zh-cn_topic_0000001752359493_section12139135285518"></a>**

hccs\_\*.csv文件内容格式示例如下：

**图 2** hccs\_\*.csv<a name="zh-cn_topic_0000001752359493_fig597612312247"></a>
![hccs_*.csv示例表，列出各时刻HCCS收发带宽](../figures/hccs_-csv.png)

**表 2**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|Mode|Tx（发送带宽），Rx（接收带宽），单位MB/s。|
|Max|最大带宽，单位MB/s。|
|Min|最小带宽，单位MB/s。|
|Average|平均带宽，单位MB/s。|
<!-- end id58 -->

<!-- npu="A3,910b,910,310p,310b" id59 -->
#### nic（每个时间节点网络信息）<a name="ZH-CN_TOPIC_0000002509383201"></a>

每个时间节点网络信息数据timeline信息在msprof\_\*.json文件的NIC层级展示，summary信息在nic\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001750414058_section91616487538"></a>**

<!-- npu="960" id78 -->
- Ascend 960PR&960DT系列产品：不支持
<!-- end id78 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：不支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**msprof\_\*.json文件的NIC层级数据说明<a name="zh-cn_topic_0000001750414058_section10870339706"></a>**

msprof\_\*.json文件NIC层数据如下图所示。

**图 1** NIC层<a name="zh-cn_topic_0000001750414058_fig1930611382249"></a>
![NIC层级timeline，色块横轴为时间、纵轴为网络收发速率与丢包率](../figures/NIC层.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Tx/Rx Dropped Rate|发送/接收包丢包率。|
|Tx/Rx Error Rate|发送/接收包错误率。|
|Tx/Rx Packets|发送/接收包速率。|
|Tx/Rx Bandwidth Efficiency|发送/接收包带宽利用率。|

**nic\_\*.csv文件说明<a name="zh-cn_topic_0000001750414058_section10366164515"></a>**

nic\_\*.csv文件内容格式示例如下：

**图 2** nic\_\*.csv<a name="zh-cn_topic_0000001750414058_fig135704512412"></a>
![nic_*.csv示例表，列出各时刻网卡收发速率与丢包率](../figures/nic_-csv.png)

**表 2**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|Timestamp(us)|时间节点，单位us。|
|Bandwidth(MB/s)|带宽大小，单位MB/s。|
|Rx Bandwidth efficiency(%)|接收包带宽利用率。|
|rxPacket/s|每秒接收包速率。|
|rxError rate(%)|接收包错误率。|
|rxDropped rate(%)|接收包丢包率。|
|Tx Bandwidth efficiency(%)|发送包带宽利用率。|
|txPacket/s|每秒发送包速率。|
|txError rate(%)|发送包错误率。|
|txDropped rate(%)|发送包丢包率。|
|funcId|网络节点。|
<!-- end id59 -->

<!-- npu="A3,910b,910" id60 -->
#### roce（RoCE通信接口带宽）<a name="ZH-CN_TOPIC_0000002509503223"></a>

RoCE通信接口带宽数据timeline信息在msprof\_\*.json文件的RoCE层级展示，summary信息在roce\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001750572972_section91616487538"></a>**

<!-- npu="960" id78 -->
- Ascend 960PR&960DT系列产品：不支持
<!-- end id78 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：不支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：不支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：不支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**msprof\_\*.json文件的RoCE层级数据说明<a name="zh-cn_topic_0000001750572972_section11622953115117"></a>**

msprof\_\*.json文件RoCE层级数据如下图所示。

**图 1** RoCE层<a name="zh-cn_topic_0000001750572972_fig12169145011241"></a>
![RoCE层级timeline，色块横轴为时间、纵轴为RoCE接口收发带宽与丢包率](../figures/RoCE层.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Tx/Rx_Dropped_Rate|发送/接收包丢包率。|
|Tx/Rx_Error_Rate|发送/接收包错误率。|
|Tx/Rx_Packets|每秒发送/接收包速率。|
|Tx/Rx_Bandwidth_Efficiency|发送/接收包带宽利用率。|

**roce\_\*.csv文件说明<a name="zh-cn_topic_0000001750572972_section11791341554"></a>**

roce\_\*.csv文件内容格式示例如下：

**图 2** roce\_\*.csv<a name="zh-cn_topic_0000001750572972_fig8322115682418"></a>
![roce_*.csv示例表，列出各时刻RoCE接口收发带宽与丢包率](../figures/roce_-csv.png)

**表 2**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|Timestamp(us)|时间戳，单位us。|
|Bandwidth(MB/s)|带宽大小，单位MB/s。|
|Rx Bandwidth efficiency(%)|接收包带宽利用率。|
|rxPacket/s|每秒接收包速率。|
|rxError rate(%)|接收包错误率。|
|rxDropped rate(%)|接收包丢包率。|
|Tx Bandwidth efficiency(%)|发送包带宽利用率。|
|txPacket/s|每秒发送包速率。|
|txError rate(%)|发送包错误率。|
|txDropped rate(%)|发送包丢包率。|
|funcId|端口ID，用于区分一个Device中的多个端口。|
<!-- end id60 -->

<!-- npu="960,950,A3,910b,910,310p" id61 -->
#### pcie（PCIe带宽）<a name="ZH-CN_TOPIC_0000002477303256"></a>

PCIe带宽数据timeline信息在msprof\_\*.json文件的PCIe层级展示，summary信息在pcie\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001797493789_section91616487538"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：不支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**msprof\_\*.json文件的PCIe层级数据说明<a name="zh-cn_topic_0000001797493789_section11622953115117"></a>**

msprof\_\*.json文件PCIe层级数据如下图所示。

**图 1** PCIe层<a name="zh-cn_topic_0000001797493789_fig35584202518"></a>
![PCIe层级timeline，色块横轴为时间、纵轴为PCIe收发带宽](../figures/PCIe层.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|PCIe_cpl|接收写请求的完成数据包，单位MB/s。Tx表示发送端，Rx表示接收端。|
|PCIe_nonpost|PCIe Non-Post数据传输带宽，单位MB/s。Tx表示发送端，Rx表示接收端。|
|PCIe_nonpost_latency|PCIe Non-Post模式下的传输时延，单位us。Tx表示发送端，Rx表示接收端。PCIe_nonpost_latency无Rx，取固定值0。|
|PCIe_post|PCIe Post数据传输带宽，单位MB/s。Tx表示发送端，Rx表示接收端。|

**pcie\_\*.csv文件说明<a name="zh-cn_topic_0000001797493789_section12139135285518"></a>**

pcie\_\*.csv文件内容格式示例如下：

**图 2** pcie\_\*.csv<a name="zh-cn_topic_0000001797493789_fig97188812514"></a>
![pcie_*.csv示例表，列出各时刻PCIe收发带宽](../figures/pcie_-csv.png)

**表 2**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|Mode|模式，包含：<br>&#8226; Tx_p_avg(MB/s)：发送端PCIe Post数据传输带宽，单位MB/s。Tx表示发送端，Rx表示接收端。<br>&#8226; Tx_np_avg(MB/s)：发送端PCIe Non-Post数据传输带宽，单位MB/s。<br>&#8226; Tx_cpl_avg(MB/s)：发送端接收写请求的完成数据包，单位MB/s。<br>&#8226; Tx_latency_avg(us)：发送端PCIe Non-Post模式下的传输时延，单位us。<br>&#8226; Rx_p_avg(MB/s)：接收端PCIe Post数据传输带宽，单位MB/s。<br>&#8226; Rx_np_avg(MB/s)：接收端PCIe Non-Post数据传输带宽，单位MB/s。<br>&#8226; Rx_cpl_avg(MB/s)：接收端接收写请求的完成数据包，单位MB/s。|
|Min、Max、Avg|最小值、最大值、平均值。|
<!-- end id61 -->

<!-- npu="A3,910b,310b" id62 -->
#### Acc PMU（加速器带宽及并发信息）<a name="ZH-CN_TOPIC_0000002509383203"></a>

加速器带宽及并发数据无summary信息，timeline信息在msprof\_\*.json文件的Acc PMU层级展示。

**产品支持情况<a name="zh-cn_topic_0000001750723840_section91616487538"></a>**

<!-- npu="960" id78 -->
- Ascend 960PR&960DT系列产品：不支持
<!-- end id78 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：不支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：不支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：不支持
<!-- end id6 -->

**msprof\_\*.json文件的Acc PMU层级数据说明<a name="zh-cn_topic_0000001750723840_section432932191111"></a>**

msprof\_\*.json文件Acc PMU层级数据如下图所示。

**图 1** Acc PMU层<a name="zh-cn_topic_0000001750723840_fig19052202251"></a>
![Acc PMU层级timeline，展示DVPP与DSA加速器的读带宽及并发量](../figures/Acc-PMU层.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|read_bandwidth|DVPP和DSA加速器读带宽。|
|read_ost|DVPP和DSA加速器读并发。|
|write_bandwidth|DVPP和DSA加速器写带宽。|
|write_ost|DVPP和DSA加速器写并发。|
<!-- end id62 -->

<!-- npu="A3,910b,310b" id63 -->
#### Stars Soc Info（SoC传输带宽信息）<a name="ZH-CN_TOPIC_0000002509503225"></a>

SoC传输带宽信息数据无summary信息，timeline信息在msprof\_\*.json文件的Stars Soc Info层级展示。

**产品支持情况<a name="zh-cn_topic_0000001797682569_section91616487538"></a>**

<!-- npu="960" id78 -->
- Ascend 960PR&960DT系列产品：不支持
<!-- end id78 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：不支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：不支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：不支持
<!-- end id6 -->

**msprof\_\*.json文件的Stars Soc Info层级数据说明<a name="zh-cn_topic_0000001797682569_section432932191111"></a>**

msprof\_\*.json文件Stars Soc Info层级数据如下图所示。

**图 1**  Stars Soc Info层<a name="zh-cn_topic_0000001797682569_fig125031026102512"></a>
![Stars Soc Info层级timeline，展示L2 Buffer等SoC链路的带宽等级信息](../figures/Stars-Soc-Info层.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|L2 Buffer Bw Level|L2 Buffer带宽等级信息。当有缓存带宽信息时，不建议参考该字段值，该字段为粗粒度的统计值。|
|Mata Bw Level|Mata带宽等级信息。以数值从低到高表示负载程度，数值越高，负载越重，可用于观察带宽负载的变化趋势。 <!-- codespell:ignore mata -->|
<!-- end id63 -->

<!-- npu="960,950,A3,910b" id64 -->
#### Stars Chip Trans（片间传输带宽信息）<a name="ZH-CN_TOPIC_0000002477303258"></a>

片间传输带宽信息数据无summary信息，timeline信息在msprof\_\*.json文件的Stars Chip Trans层级展示。

**产品支持情况<a name="zh-cn_topic_0000001750882752_section91616487538"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：不支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：不支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：不支持
<!-- end id6 -->

**msprof\_\*.json文件的Stars Chip Trans层级数据说明<a name="zh-cn_topic_0000001750882752_section11622953115117"></a>**

msprof\_\*.json文件Stars Chip Trans层级数据如下图所示。

**图 1** Stars Chip Trans层<a name="zh-cn_topic_0000001750882752_fig16602113442510"></a>
![Stars Chip Trans层级timeline，展示PA Link等片间传输的流量等级](../figures/Stars-Chip-Trans层.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|PA Link Rx|PA流量接收级别。当有集合通信带宽时，不建议参考该字段值，该字段为粗粒度的统计值。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持此数据。|
|PA Link Tx|PA流量发送级别。当有集合通信带宽时，不建议参考该字段值，该字段为粗粒度的统计值。Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品不支持此数据。|
|PCIE Read Bandwidth|PCIe读带宽。当有PCIe带宽时，不建议参考该字段值，该字段为粗粒度的统计值。仅Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品支持此数据。|
|PCIE Write Bandwidth|PCIe写带宽。当有PCIe带宽时，不建议参考该字段值，该字段为粗粒度的统计值。仅Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品支持此数据。|
<!-- end id64 -->

#### llc\_read\_write（三级缓存读写速率）<a name="ZH-CN_TOPIC_0000002477463240"></a>

三级缓存读写速率数据timeline信息在msprof\_\*.json文件的LLC层级展示，summary信息在llc\_read\_write\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001750960004_section1413114612162"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**msprof\_\*.json文件的LLC层级数据说明<a name="zh-cn_topic_0000001750960004_section12203141812107"></a>**

msprof\_\*.json文件LLC层级数据如下图所示。

**图 1** LLC层<a name="zh-cn_topic_0000001750960004_fig197198423259"></a>
![LLC层级timeline，色块横轴为时间、纵轴为三级缓存读取吞吐量](../figures/LLC层.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|LLC {ID} Read/Throughput|三级缓存读取时的吞吐量。|
|LLC {ID} Write/Throughput|三级缓存写入时的吞吐量。|
|LLC {ID} Read/Hit Rate|三级缓存读取时的命中率。|
|LLC {ID} Write/Hit Rate|三级缓存写入时的命中率。|

**llc\_read\_write\_\*.csv文件说明<a name="zh-cn_topic_0000001750960004_section11791341554"></a>**

llc\_read\_write\_\*.csv文件内容格式示例如下：

**图 2** llc\_read\_write\_\*.csv<a name="zh-cn_topic_0000001750960004_fig1718935117257"></a>
![llc_read_write_*.csv示例表，列出各时刻三级缓存的读写速率](../figures/llc_read_write_-csv.png)

**表 2**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|Mode|模式。|
|Task|任务ID。|
|Hit Rate(%)|三级缓存命中率。|
|Throughput(MB/s)|三级缓存吞吐量，单位MB/s。|

<!-- npu="950,A3,910b,910,310b" id65 -->
#### dvpp（DVPP信息）<a name="ZH-CN_TOPIC_0000002477463244"></a>

DVPP数据无timeline信息，summary信息在dvpp\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001798325341_section91616487538"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：不支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：不支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**dvpp\_\*.csv文件说明<a name="zh-cn_topic_0000001798325341_section11791341554"></a>**

dvpp\_\*.csv文件内容格式示例如下：

**图 1** dvpp\_\*.csv<a name="zh-cn_topic_0000001798325341_fig123751313132713"></a>
![dvpp_*.csv示例表，列出DVPP各模块的调用次数与耗时](../figures/dvpp_-csv.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|Dvpp Id|Engine group的ID。当前每一类Engine都只有一个group，所以该字段均为0。|
|Engine Type|引擎类型，包含VDEC、JPEGD、PNGD等。|
|Engine ID|Engine group中每个Engine实例的编号。|
|All Time(us)|采样周期内本引擎执行的时间，单位us。|
|All Frame|采样周期内处理的帧数。|
|All Utilization(%)|采样周期内本引擎的利用率，本引擎执行的时间/采样周期。|
<!-- end id65 -->

#### ai\_cpu\_top\_function（AI CPU热点函数）<a name="ZH-CN_TOPIC_0000002509383209"></a>

AI CPU热点函数数据无timeline信息，summary信息在ai\_cpu\_top\_function\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001798284377_section91616487538"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**ai\_cpu\_top\_function\_\*.csv文件说明<a name="zh-cn_topic_0000001798284377_section11791341554"></a>**

ai\_cpu\_top\_function\_\*.csv文件内容格式示例如下：

**图 1**  ai\_cpu\_top\_function\_\*.csv<a name="zh-cn_topic_0000001798284377_fig20671163622713"></a>
![ai_cpu_top_function_*.csv示例表，按Function列出AI CPU模块热点函数耗时](../figures/ai_cpu_top_function_-csv.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|Function|AI CPU模块的热点函数。|
|Module|函数所在的模块名。|
|Cycles|统计时间内函数消耗的Cycle数。|
|Cycles(%)|统计时间内函数消耗的Cycle数对于统计时长的占比。|

#### ai\_cpu\_pmu\_events（AI CPU PMU事件）<a name="ZH-CN_TOPIC_0000002509503231"></a>

AI CPU PMU事件数据无timeline信息，summary信息在ai\_cpu\_pmu\_events\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001751325686_section91616487538"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**ai\_cpu\_pmu\_events\_\*.csv文件说明<a name="zh-cn_topic_0000001751325686_section11791341554"></a>**

ai\_cpu\_pmu\_events\_\*.csv文件内容格式示例如下：

**图 1** ai\_cpu\_pmu\_events\_\*.csv<a name="zh-cn_topic_0000001751325686_fig9742143132713"></a>
![ai_cpu_pmu_events_*.csv示例表，按Event列出AI CPU各PMU事件计数值](../figures/ai_cpu_pmu_events_-csv.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|Event|寄存器的值。|
|Name|值对应的事件名。|
|Count|寄存器的计数值。|

#### ctrl\_cpu\_top\_function（Ctrl CPU热点函数）<a name="ZH-CN_TOPIC_0000002477303264"></a>

Ctrl CPU热点函数数据无timeline信息，summary信息在ctrl\_cpu\_top\_function\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001798325349_section91616487538"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**ctrl\_cpu\_top\_function\_\*.csv文件说明<a name="zh-cn_topic_0000001798325349_section11791341554"></a>**

ctrl\_cpu\_top\_function\_\*.csv文件内容格式示例如下：

**图 1**  ctrl\_cpu\_top\_function\_\*.csv<a name="zh-cn_topic_0000001798325349_fig116201349122718"></a>
![ctrl_cpu_top_function_*.csv示例表，按Function列出Ctrl CPU热点函数耗时](../figures/ctrl_cpu_top_function_-csv.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|Function|Ctrl CPU模块的热点函数。|
|Module|函数所在的模块名。|
|Cycles|统计时间内函数消耗的Cycle数。|
|Cycles(%)|统计时间内函数消耗的Cycle数对于统计时长的占比。|

#### ctrl\_cpu\_pmu\_events（Ctrl CPU PMU事件）<a name="ZH-CN_TOPIC_0000002477463246"></a>

Ctrl CPU PMU事件数据无timeline信息，summary信息在ctrl\_cpu\_pmu\_events\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001751484602_section91616487538"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**ctrl\_cpu\_pmu\_events\_\*.csv文件说明<a name="zh-cn_topic_0000001751484602_section11791341554"></a>**

ctrl\_cpu\_pmu\_events\_\*.csv文件内容格式示例如下：

**图 1** ctrl\_cpu\_pmu\_events\_\*.csv<a name="zh-cn_topic_0000001751484602_fig01371555142714"></a>
![ctrl_cpu_pmu_events_*.csv示例表，列出Ctrl CPU各PMU事件的计数值](../figures/ctrl_cpu_pmu_events_-csv.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|Event|寄存器的值。|
|Name|值对应的事件名。|
|Count|寄存器的计数值。|

<!-- npu="A3,910b,910,310p,310b" id66 -->
#### ts\_cpu\_top\_function（TS CPU热点函数）<a name="ZH-CN_TOPIC_0000002509383211"></a>

TS CPU热点函数数据无timeline信息，summary信息在ts\_cpu\_top\_function\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001798284385_section91616487538"></a>**

<!-- npu="960" id78 -->
- Ascend 960PR&960DT系列产品：不支持
<!-- end id78 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：不支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**ts\_cpu\_top\_function\_\*.csv文件说明<a name="zh-cn_topic_0000001798284385_section11791341554"></a>**

ts\_cpu\_top\_function\_\*.csv文件内容格式示例如下：

**图 1**  ts\_cpu\_top\_function\_\*.csv<a name="zh-cn_topic_0000001798284385_fig633819114286"></a>
![ts_cpu_top_function_*.csv示例表，按Function列出TS CPU热点函数耗时](../figures/ts_cpu_top_function_-csv.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|Function|TS CPU模块的热点函数。|
|Cycles|统计时间内函数消耗的Cycle数。|
|Cycles(%)|统计时间内函数消耗的Cycle数对于统计时长的占比。|
<!-- end id66 -->

<!-- npu="A3,910b,910,310p,310b" id67 -->
#### ts\_cpu\_pmu\_events（TS CPU PMU事件）<a name="ZH-CN_TOPIC_0000002509503233"></a>

TS CPU PMU事件数据无timeline信息，summary信息在ts\_cpu\_pmu\_events\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001751325694_section91616487538"></a>**

<!-- npu="960" id78 -->
- Ascend 960PR&960DT系列产品：不支持
<!-- end id78 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：不支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**ts\_cpu\_pmu\_events\_\*.csv文件说明<a name="zh-cn_topic_0000001751325694_section11791341554"></a>**

ts\_cpu\_pmu\_events\_\*.csv文件内容格式示例如下：

**图 1** ts\_cpu\_pmu\_events\_\*.csv<a name="zh-cn_topic_0000001751325694_fig1666014619286"></a>
![ts_cpu_pmu_events_*.csv示例表，列出TS CPU各PMU事件的计数值](../figures/ts_cpu_pmu_events_-csv.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。|
|Event|寄存器的值。|
|Name|值对应的事件名。|
|Count|寄存器的计数值。|
<!-- end id67 -->

#### host\_cpu\_usage（Host侧CPU利用率）<a name="ZH-CN_TOPIC_0000002477463248"></a>

Host侧CPU利用率数据在msprof\_\*.json文件的CPU Usage层级展示，summary信息在host\_cpu\_usage\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001751778214_section91616487538"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**msprof\_\*.json文件的CPU Usage层级数据说明<a name="zh-cn_topic_0000001751778214_section11622953115117"></a>**

msprof\_\*.json文件CPU Usage层级数据如下图所示。

**图 1** CPU Usage层<a name="zh-cn_topic_0000001751778214_fig03894179287"></a>
![CPU Usage层级timeline，按CPU ID展示Host侧各CPU的利用率](../figures/CPU-Usage层.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|CPU {ID}|CPU ID。|
|CPU Avg|CPU平均利用率。|
|usage|利用率。|

**host\_cpu\_usage\_\*.csv文件说明<a name="zh-cn_topic_0000001751778214_section11791341554"></a>**

host\_cpu\_usage\_\*.csv文件内容格式示例如下：

**图 2**  host\_cpu\_usage\_\*.csv<a name="zh-cn_topic_0000001751778214_fig1156013718322"></a>
![host_cpu_usage_*.csv示例表，列出Host侧各CPU的利用率统计数据](../figures/host_cpu_usage_-csv.png)

**表 2**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。Host侧数据时显示为host。|
|Total Cpu Numbers|系统CPU总核数。|
|Occupied Cpu Numbers|进程占用的CPU核数。|
|Recommend Cpu Numbers|使用中的CPU核数，虚拟化场景中为CPU核数资源的推荐分配值。|

#### CPU Freq（Host侧CPU频率）<a name="ZH-CN_TOPIC_0000002477463249"></a>

Host侧CPU频率数据在msprof\_\*.json文件的CPU Freq层级展示，无summary信息。

**产品支持情况**

<!-- npu="960" id78 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id78 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**msprof\_\*.json文件的CPU Freq层级数据说明**

msprof\_\*.json文件CPU Freq层级数据如下图所示。

**图 1** CPU Freq层

![CPU Freq层级timeline，记录采集过程中各CPU在各时刻的频率](../figures/cpu_freq.png)

上图中记录采集过程中每个时刻的CPU频率。

**表 1**  字段说明

| 字段名   | 字段含义 |
| -------- | -------- |
| CPU {ID} | CPU ID。 |

#### host\_mem\_usage（Host侧内存利用率）<a name="ZH-CN_TOPIC_0000002509383213"></a>

Host侧内存利用率数据timeline信息在msprof\_\*.json文件的Memory Usage层级展示，summary信息在host\_mem\_usage\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001751619310_section91616487538"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**msprof\_\*.json文件的Memory Usage层级数据说明<a name="zh-cn_topic_0000001751619310_section11622953115117"></a>**

msprof\_\*.json文件Memory Usage层级数据如下图所示。

**图 1** Memory Usage层<a name="zh-cn_topic_0000001751619310_fig142149295285"></a>
![Memory Usage层级timeline，展示Host侧内存使用率随时间的变化](../figures/Memory-Usage层.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Memory Usage|内存使用率。|

**host\_mem\_usage\_\*.csv文件说明<a name="zh-cn_topic_0000001751619310_section11791341554"></a>**

host\_mem\_usage\_\*.csv文件内容格式示例如下：

**图 2**  host\_mem\_usage\_\*.csv<a name="zh-cn_topic_0000001751619310_fig10818133753117"></a>
![host_mem_usage_*.csv示例表，列出Host侧内存使用率的统计数据](../figures/host_mem_usage_-csv.png)

**表 2**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。Host侧数据时显示为host。|
|Total Memory(KB)|系统总内存，单位KB。|
|Peak Used Memory(KB)|内存使用峰值，单位KB。|
|Recommend Memory(KB)|虚拟化场景中内存的推荐分配值，单位KB。|

#### host\_disk\_usage（Host侧磁盘I/O利用率）<a name="ZH-CN_TOPIC_0000002509503235"></a>

Host侧磁盘I/O利用率数据timeline信息在msprof\_\*.json文件的Disk Usage层级展示，summary信息在host\_disk\_usage\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001798578961_section91616487538"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**msprof\_\*.json文件的Disk Usage层级数据说明<a name="zh-cn_topic_0000001798578961_section11622953115117"></a>**

msprof\_\*.json文件Disk Usage层级数据如下图所示。

**图 1** Disk Usage层<a name="zh-cn_topic_0000001798578961_fig2438443142810"></a>
![Disk Usage层级timeline，展示各磁盘I/O利用率随时间的变化](../figures/Disk-Usage层.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Disk Usage|磁盘利用率。|

**host\_disk\_usage\_\*.csv文件说明<a name="zh-cn_topic_0000001798578961_section11791341554"></a>**

host\_disk\_usage\_\*.csv文件内容格式示例如下：

**图 2**  host\_disk\_usage\_\*.csv<a name="zh-cn_topic_0000001798578961_fig169961347312"></a>
![host_disk_usage_*.csv示例表，列出各磁盘的I/O利用率统计数据](../figures/host_disk_usage_-csv.png)

**表 2**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。Host侧数据时显示为host。|
|Peak Disk Read(KB/s)|磁盘读取速率的峰值，单位KB/s。|
|Recommend Disk Read(KB/s)|虚拟化场景中磁盘读取速率的推荐值，单位KB/s。|
|Peak Disk Write(KB/s)|磁盘写入速率的峰值，单位KB/s。|
|Recommend Disk Write(KB/s)|虚拟化场景中磁盘写入速率的推荐值，单位KB/s。|

#### host\_network\_usage（Host侧网络I/O利用率）<a name="ZH-CN_TOPIC_0000002477303268"></a>

Host侧网络I/O利用率数据timeline信息在msprof\_\*.json文件的Network Usage层级展示，summary信息在host\_network\_usage\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001798698005_section91616487538"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**msprof\_\*.json文件的Network Usage层级数据说明<a name="zh-cn_topic_0000001798698005_section11622953115117"></a>**

msprof\_\*.json文件Network Usage层级数据如下图所示。

**图 1** Network Usage层<a name="zh-cn_topic_0000001798698005_fig9276175712815"></a>
![Network Usage层级timeline，展示各网卡网络I/O利用率随时间的变化](../figures/Network-Usage层.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Network Usage|网络I/O利用率。|

**host\_network\_usage\_\*.csv文件说明<a name="zh-cn_topic_0000001798698005_section11791341554"></a>**

host\_network\_usage\_\*.csv文件内容格式示例如下：

**图 2** host\_network\_usage\_\*.csv<a name="zh-cn_topic_0000001798698005_fig16572542193015"></a>
![host_network_usage_*.csv示例表，列出各网卡网络I/O利用率统计数据](../figures/host_network_usage_-csv.png)

**表 2**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。Host侧数据时显示为host。|
|Netcard Speed(KB/s)|网卡的额定速率，单位KB/s。|
|Peak Used Speed(KB/s)|网络最高的使用速率，单位KB/s。|
|Recommend Speed(KB/s)|虚拟化场景中网络使用速率的推荐值，单位KB/s。|

#### os\_runtime\_statistic（Host侧syscall和pthreadcall）<a name="ZH-CN_TOPIC_0000002477463250"></a>

Host侧syscall和pthreadcall数据timeline信息在msprof\_\*.json文件的OS Runtime API层级展示，summary信息在os\_runtime\_statistic\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001751778218_section91616487538"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**msprof\_\*.json文件的OS Runtime API层级数据说明<a name="zh-cn_topic_0000001751778218_section11622953115117"></a>**

msprof\_\*.json文件OS Runtime API层级数据如下图所示。

**图 1** OS Runtime API层<a name="zh-cn_topic_0000001751778218_fig144942132296"></a>
![OS Runtime API层级timeline，展示pthread_mutex_unlock等syscall调用耗时](../figures/OS-Runtime-API层.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Title|选择某个组件的接口名称，例如本例选择的为pthread_mutex_unlock接口。|
|Start|显示界面中时间轴上的时刻点，chrome trace自动对齐，单位ms。|
|Wall Duration|表示当前接口调用耗时，单位ms。|

**os\_runtime\_statistic\_\*.csv文件说明<a name="zh-cn_topic_0000001751778218_section11791341554"></a>**

os\_runtime\_statistic\_\*.csv文件内容格式示例如下：

**图 2** os\_runtime\_statistic\_\*.csv<a name="zh-cn_topic_0000001751778218_fig1425753011116"></a>
![os_runtime_statistic_*.csv示例表，统计各syscall与pthreadcall的调用次数与耗时](../figures/os_runtime_statistic_-csv.png)

**表 2**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。Host侧数据时显示为host。|
|Process ID|进程ID。|
|Thread ID|线程ID。|
|Name|API接口名称。|
|Time(%)|该接口耗时占比。|
|Time(us)|该接口总耗时，单位us。|
|Count|该接口调用次数。|
|Avg(us)、Max(us)、Min(us)|该接口调用平均耗时、最大耗时、最小耗时，单位us。|

#### cpu\_usage（Host侧系统CPU利用率）<a name="ZH-CN_TOPIC_0000002509383215"></a>

Host侧系统CPU利用率数据无timeline信息，summary信息在cpu\_usage\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001751619314_section91616487538"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**cpu\_usage\_\*.csv文件说明<a name="zh-cn_topic_0000001751619314_section11791341554"></a>**

cpu\_usage\_\*.csv文件内容格式示例如下：

**图 1**  cpu\_usage\_\*.csv<a name="zh-cn_topic_0000001751619314_fig514903822911"></a>
![Host侧cpu_usage_*.csv示例表，列出Host侧系统各CPU的利用率](../figures/cpu_usage_-csv-0.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。Host侧数据时显示为host。|
|Cpu Type|CPU类型。|
|User(%)|用户态进程执行时长占比。|
|Sys(%)|内核态进程执行时长占比。|
|IoWait(%)|IO等待状态时长占比。|
|Irq(%)|硬件中断时长占比。|
|Soft(%)|软中断时长占比。|
|Idle(%)|空闲状态时长占比。|

#### process\_cpu\_usage（Host侧进程CPU利用率）<a name="ZH-CN_TOPIC_0000002509503237"></a>

Host侧进程CPU利用率数据无timeline信息，summary信息在process\_cpu\_usage\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001798578965_section91616487538"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**process\_cpu\_usage\_\*.csv文件说明<a name="zh-cn_topic_0000001798578965_section11791341554"></a>**

process\_cpu\_usage\_\*.csv文件内容格式示例如下：

**图 1**  process\_cpu\_usage\_\*.csv<a name="zh-cn_topic_0000001798578965_fig18181124942913"></a>
![Host侧process_cpu_usage_*.csv示例表，列出Host侧各进程的CPU利用率](../figures/process_cpu_usage_-csv-1.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。Host侧数据时显示为host。|
|PID|进程ID。|
|Name|进程名称。|
|CPU(%)|该进程CPU占用率。|

#### sys\_mem（Host侧系统内存利用率）<a name="ZH-CN_TOPIC_0000002477303270"></a>

Host侧系统内存利用率数据无timeline信息，summary信息在sys\_mem\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001798698009_section91616487538"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**sys\_mem\_\*.csv文件说明<a name="zh-cn_topic_0000001798698009_section11791341554"></a>**

sys\_mem\_\*.csv文件内容格式示例如下：

**图 1**  sys\_mem\_\*.csv<a name="zh-cn_topic_0000001798698009_fig99825716297"></a>
![Host侧sys_mem_*.csv示例表，列出Host侧系统内存利用率](../figures/sys_mem_-csv-2.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。Host侧数据时显示为host。|
|Memory Total(kB)|系统总内存，单位kB。|
|Memory Free(kB)|系统内存剩余，单位kB。|
|Buffers(kB)|内存缓冲区大小，单位kB。|
|Cached(kB)|高速缓冲存储器使用大小，单位kB。|
|Share Memory(kB)|共享内存，单位kB。|
|Commit Limit(kB)|虚拟内存限值，单位kB。|
|Committed AS(kB)|系统已经分配的内存，单位kB。|
|Huge Pages Total(pages)|系统大内存页（huge page）总数。|
|Huge Pages Free(pages)|系统大内存页（huge page）剩余总数。|

#### process\_mem（Host侧进程内存利用率）<a name="ZH-CN_TOPIC_0000002477463252"></a>

Host侧进程内存利用率数据无timeline信息，summary信息在process\_mem\_\*.csv文件汇总。

**产品支持情况<a name="zh-cn_topic_0000001800355893_section91616487538"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**process\_mem\_\*.csv文件说明<a name="zh-cn_topic_0000001800355893_section11791341554"></a>**

process\_mem\_\*.csv文件内容格式示例如下：

**图 1**  process\_mem\_\*.csv<a name="zh-cn_topic_0000001800355893_fig31171443301"></a>

![Host侧process_mem_*.csv示例表，列出Host侧各进程的内存利用率](../figures/zh-cn_image_0000002123036985.png)

**表 1**  字段说明

|字段名|字段含义|
|--|--|
|Device_id|设备ID。Host侧数据时显示为host。|
|PID|进程ID。|
|Name|进程名称。|
|Size(pages)|进程占用内存页数。|
|Resident(pages)|进程占用的物理内存页数。|
|Shared(pages)|进程占用的共享内存页数。|

<!-- npu="960,950,A3,910b" id68 -->
#### soc\_pmu（TLB命中率）<a name="ZH-CN_TOPIC_0000002416100682"></a>

TLB页表缓存命中率数据，文件名为soc\_pmu\_\*.csv，该文件记录页表缓存命中情况。

**产品支持情况<a name="section1568858014"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：不支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：不支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：不支持
<!-- end id6 -->

**文件说明<a name="section13876175514481"></a>**

**图 1** soc\_pmu\_\*.csv文件<a name="fig1844571018216"></a>
![soc_pmu_*.csv示例表，按算子列出TLB Miss Rate与TLB Hit Rate](../figures/soc_pmu_-csv文件.png)

**表 1**  字段说明

| 字段名        | 字段含义                  |
| ------------- | ------------------------- |
| Device_id     | 设备ID。                  |
| Stream Id     | 该Task所处的Stream ID。   |
| Task Id       | Task任务的ID。            |
| TLB Miss Rate | 页表缓存（TLB）未命中率。 |
| TLB Hit Rate  | 页表缓存（TLB）命中率。   |
| Op Name       | 算子名称。                |

> [!NOTE]
>
> 算子任务大量下发时，每个算子的执行时间为2~3us，此时TLB Miss Rate + TLB Hit Rate的值可能不为1。
<!-- end id68 -->

<!-- npu="960,950,A3,910b" id69 -->
#### page\_fault（SMMU错误数据）<a name="ZH-CN_TOPIC_0000002416100683"></a>

SMMU页表错误数据，文件名为page\_fault\_\*.csv，该文件记录SMMU进行地址翻译、页表权限校验以及PTW过程中发生错误的情况。

**PTW**：（Page Table Walk，页表遍历），当CPU要访问一个虚拟地址时，会先在TLB查找对应的物理地址。如果TLB miss，SMMU就需要去内存中逐级查询页表，把虚拟地址翻译成物理地址，该过程称为PTW。

**产品支持情况<a name="section156885801410"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：不支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：不支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：不支持
<!-- end id6 -->

**文件说明<a name="section13876175514482"></a>**

**图 1** page\_fault\_\*.csv文件<a name="fig1844571018213"></a>
![page_fault_*.csv示例表，按算子列出SMMU页表访问错误次数Page Fault Num](../figures/page_fault.png)

**表 1**  字段说明

| 字段名         | 字段含义                                                    |
| -------------- | ----------------------------------------------------------- |
| Device_id      | 设备ID。                                                    |
| Stream Id      | 该Task所处的Stream ID。                                     |
| Task Id        | Task任务的ID。                                              |
| Page Fault Num | SMMU进行地址翻译、页表权限校验以及PTW过程中发生错误的次数。 |
| Op Name        | 算子名称。                                                  |
<!-- end id69 -->

<!-- npu="960,950" id70 -->
#### ccu\_mission（集合通信指令信息）<a name="ZH-CN_TOPIC_0000002344234016"></a>

集合通信指令timeline信息在msprof\_\*.json文件的CCU层级展示，summary信息在ccu\_mission\_\*.csv文件汇总。

**产品支持情况<a name="section156885801411"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：不支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：不支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：不支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：不支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：不支持
<!-- end id6 -->

**msprof\_\*.json文件的CCU层级数据说明<a name="section11622953115117"></a>**

msprof\_\*.json文件CCU层级数据如下图所示。

**图 1** CCU层
![CCU层级timeline，展示集合通信硬件加速指令在各通道上的收发时序](../figures/ccu_level.png)

Wait 事件的 `Notify Rank ID` 显示 Host 为该指令上报的远端 Rank ID。单个 ID 为整数，多个 ID 按上报顺序用英文逗号分隔，例如 `"17,0,17"`。未关联到有效 ID 时，Timeline 省略该字段。

**ccu\_mission\_\*.csv文件说明<a name="section13876175514481"></a>**

**图 1**  ccu\_mission\_\*.csv<a name="fig1844571018214"></a>

![ccu_mission_*.csv示例表，列出各集合通信指令的ID、起止时间与等待时长](../figures/zh-cn_image_0000002378234113.png)

**表 1**  字段说明

| 字段名                     | 字段含义                               |
| -------------------------- | -------------------------------------- |
| Device_id                  | 设备ID。                               |
| Stream ID                  | 该Task所处的Stream ID。                |
| Task Id                    | Task任务的ID。                         |
| Instruction ID             | 该集合通信任务的指令ID。               |
| Instruction Start Time(us) | 该集合通信任务指令的开始时间，单位us。 |
| Instruction Duration(us)   | 该集合通信任务指令的持续时间，单位us。 |
| Notify Instruction ID      | 集合通信任务等待的指令ID。             |
| Notify Rank ID             | 等待指令关联的远端 Rank ID。无有效 ID 时显示 `N/A`。 |
| Notify Duration(us)        | 集合通信任务等待持续时间，单位us。     |
<!-- end id70 -->

<!-- npu="960,950" id71 -->
#### ccu\_channel（集合通信硬件加速单元通道信息）<a name="ZH-CN_TOPIC_0000002420022685"></a>

集合通信硬件加速单元（CCU）通道数据无timeline信息，summary信息在ccu\_channel\_\*.csv文件汇总。不同产品的列布局不同，字段说明见下表。

**产品支持情况<a name="section156885801412"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：不支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：不支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：不支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：不支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：不支持
<!-- end id6 -->

**文件说明<a name="section13876175514481"></a>**

<!-- npu="950" id91 -->
**图 1**  ccu\_channel\_\*.csv（Ascend 950PR&950DT系列产品）<a name="fig1844571018215"></a>

![ccu_channel_*.csv示例表，按Channel Id列出集合通信各通道的带宽](../figures/zh-cn_image_0000002386383444.png)

**表 1**  Ascend 950PR&950DT系列产品字段说明

| 字段名              | 字段含义                               |
| ------------------- | -------------------------------------- |
| Device_id           | 设备ID。                               |
| Channel Id          | 集合通信使用的通道ID。                 |
| Timestamp(us)       | 时间节点，单位us。                     |
| Max Bandwidth(MB/s) | 该通道在当前时刻的最大带宽，单位MB/s。 |
| Min Bandwidth(MB/s) | 该通道在当前时刻的最小带宽，单位MB/s。 |
| Avg Bandwidth(MB/s) | 该通道在当前时刻的平均带宽，单位MB/s。 |
<!-- end id91 -->

<!-- npu="960" id92 -->
**图 2**  ccu\_channel\_\*.csv（Ascend 960PR&960DT系列产品）

![](../figures/ccu_channel_960_csv.png)

**表 2**  Ascend 960PR&960DT系列产品字段说明

| 字段名        | 字段含义                                                       |
| ------------- | -------------------------------------------------------------- |
| Device_id     | 设备ID。                                                       |
| Channel Id    | 集合通信使用的通道ID。                                         |
| Die Id        | 通道所属Die的ID。                                              |
| Timestamp(us) | 时间节点，单位us。                                             |
| Avg Delay     | 该通道的平均时延，取硬件原始计数值，未换算为时间单位。         |
| Max Delay     | 该通道的最大时延，取硬件原始计数值，未换算为时间单位。         |
<!-- end id92 -->
<!-- end id71 -->

<!-- npu="960,950" id72 -->
#### ub（UB带宽数据）<a name="ZH-CN_TOPIC_0000002378351781"></a>

UB带宽数据timeline信息在msprof\_\*.json文件的UB层级展示，summary信息在ub\_\*.csv文件汇总。

**产品支持情况<a name="section156885801414"></a>**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：不支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：不支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：不支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：不支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：不支持
<!-- end id6 -->

**msprof_\*.json文件的UB层级数据说明**

msprof_*.json文件UB层级数据如下图所示。

**图 1** UB层

![UB层级timeline，按UB端口号展示各端口的收发带宽](../figures/UB层.png)

**表 1** 字段说明

| 字段名   | 字段含义                              |
| -------- | ------------------------------------- |
| UB Port* | 对应UB端口号的收发带宽，*代表端口号。 |

**ub_\*.csv文件说明**

ub_*.csv文件内容格式示例如下：

**图 2** ub_*.csv

![ub_*.csv示例表，按UB端口列出各端口的收发带宽数据](../figures/ub_csv.png)

**表 2** 字段说明

| 字段名                  | 字段含义                         |
| ----------------------- | -------------------------------- |
| Device_id               | 设备ID。                         |
| PortId                  | 端口ID。                         |
| TimeStamp               | 时间戳，单位us。                 |
| UBRxPortBandWidth(MB/s) | UB当前时刻的接收带宽，单位MB/s。 |
| UBTxPortBandWidth(MB/s) | UB当前时刻的发送带宽，单位MB/s。 |
<!-- end id72 -->

## PLATFORM_{timestamp}_{random_id}<a name="ZH-CN_TOPIC_0000012509383185"></a>

目录名中的 `timestamp` 和 `random_id` 分别取自所属 `PROF_<编号>_<timestamp>_<random_id>` 目录的时间戳与随机标识，用于区分同一采集时间的不同 PROF。仅当 host 原始数据中存在可解析的 NUMA 平台数据时生成此目录。历史已生成的 `PLATFORM_{timestamp}` 目录不自动迁移。

当前仅包含platform.db和metrics.csv文件，其中platform.db用于内部可视化绘图无需关注，metrics.csv记录各个NUMA节点在各个时间段下的带宽信息。

在性能数据采集时，配置msprof --host-sys=numa参数生成。

当前数据用于内部可视化绘图，用户无需关注。

**产品支持情况**

<!-- npu="960" id56 -->
- Ascend 960PR&960DT系列产品：支持
<!-- end id56 -->
<!-- npu="950" id1 -->
- Ascend 950PR&950DT系列产品：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3系列产品：支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品：支持
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2推理产品：支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas推理系列产品：支持
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas训练系列产品：支持
<!-- end id6 -->

**metrics.csv文件说明**

metrics.csv文件内容如下：

**表 1** 字段说明

| 字段名 | 字段含义         |
| ------ | ---------------- |
| ts     | 时间戳。         |
| value  | 带宽值。         |
| name   | 事件的指标名称。 |
