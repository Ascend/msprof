# DB格式性能数据文件参考<a name="ZH-CN_TOPIC_0000002477463220"></a>

msprof命令执行完成后，会生成一个汇总所有性能数据的msprof\_\{时间戳\}.db表结构文件，该文件推荐使用MindStudio Insight工具查看，也可以使用Navicat Premium等数据库开发工具直接打开。当前db文件汇总的性能数据如下：

> [!NOTE]
>db文件均以表格形式展示性能数据，且所有数据均以数字映射（例如opName字段下的算子名显示为194），数字与名称的映射表为[STRING\_IDS](#string_ids)。

**单位相关**

1. 时间相关，统一使用纳秒（ns），且为本地Unix时间。
2. 内存相关，统一使用字节（Byte）。
3. 带宽相关，统一使用Byte/s。
4. 频率相关，统一使用MHz。

## ENUM_API_TYPE

枚举表。

无对应开关，导出msprof\_\{时间戳\}.db文件时默认生成。

**表 1** 格式

|字段名|类型|含义|
|--|--|--|
|id|INTEGER|索引，ID|
|name|TEXT|API类型|

**表 2** 内容

|id|name|
|--|--|
|20000|acl|
|15000|model|
|10000|node|
|5500|communication|
|5000|runtime|
|50001|op|
|50002|queue|
|50003|trace|
|50004|mstx|

## ENUM\_MODULE

枚举表。

无对应开关，导出msprof\_\{时间戳\}.db文件时默认生成。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|id|INTEGER|索引，ID|
|name|TEXT|组件名|

**表 2**  内容

|id|name|
|--|--|
|0|UNKNOWN|
|1|IDEDD|
|2|IDEDH|
|3|HCCL|
|4|FMK|
|5|HIAIENGINE|
|6|DVPP|
|7|RUNTIME|
|8|CCE|
|9|HLT|
|22|DEVMM|
|24|LIBMEDIA|
|25|CCECPU|
|26|ASCENDDK|
|27|HCCP_SCHEDULE|
|28|HCCP|
|29|ROCE|
|30|TEFUSION|
|31|PROFILING|
|32|DP|
|33|APP|
|35|TSDUMP|
|36|AICPU|
|37|AICPU_SCHEDULE|
|38|TDT|
|39|FE|
|40|MD|
|41|MB|
|42|ME|
|45|GE|
|48|ASCENDCL|
|54|PROCMGR|
|56|AIVECTOR|
|57|TBE|
|58|FV|
|59|PYPTO|
|60|TUNE|
|61|HSS|
|62|FFTS|
|63|OP|
|64|UDF|
|65|HICAID|
|66|TSYNC|
|67|AUDIO|
|68|TPRT|
|69|ASCENDCKERNEL|
|70|ASYS|
|71|ATRACE|
|72|RTC|
|73|SYSMONITOR|
|74|AML|
|75|MBUFF|
|76|CUSTOM_SCHEDULE|

## ENUM\_HCCL\_DATA\_TYPE

枚举表。

无对应开关，导出msprof\_\{时间戳\}.db文件时默认生成。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|id|INTEGER|索引，ID|
|name|TEXT|通信数据类型|

**表 2**  内容

|id|name|
|--|--|
|0|INT8|
|1|INT16|
|2|INT32|
|3|FP16|
|4|FP32|
|5|INT64|
|6|UINT64|
|7|UINT8|
|8|UINT16|
|9|UINT32|
|10|FP64|
|11|BFP16|
|12|INT128|
|14|HIF8|
|15|FP8E4M3|
|16|FP8E5M2|
|17|FP8E8M0|
|255|RESERVED|
|65534|N/A|
|65535|INVALID_TYPE|

## ENUM\_HCCL\_LINK\_TYPE

枚举表。

无对应开关，导出msprof\_\{时间戳\}.db文件时默认生成。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|id|INTEGER|索引，ID|
|name|TEXT|通信链路类型|

**表 2**  内容

|id|name|
|--|--|
|0|ON_CHIP|
|1|HCCS|
|2|PCIE|
|3|ROCE|
|4|SIO|
|5|HCCS_SW|
|6|STANDARD_ROCE|
|7|UB|
|8|UBoE|
|255|RESERVED|
|65534|N/A|
|65535|INVALID_TYPE|

## ENUM\_HCCL\_TRANSPORT\_TYPE

枚举表。

无对应开关，导出msprof\_\{时间戳\}.db文件时默认生成。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|id|INTEGER|索引，ID|
|name|TEXT|通信传输类型|

**表 2**  内容

|id|name|
|--|--|
|0|SDMA|
|1|RDMA|
|2|LOCAL|
|3|UB|
|4|ROCE|
|255|RESERVED|
|65534|N/A|
|65535|INVALID_TYPE|

## ENUM\_HCCL\_RDMA\_TYPE

枚举表。

无对应开关，导出msprof\_\{时间戳\}.db文件时默认生成。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|id|INTEGER|索引，ID|
|name|TEXT|通信RDMA类型|

**表 2**  内容

|id|name|
|--|--|
|0|RDMA_SEND_NOTIFY|
|1|RDMA_SEND_PAYLOAD|
|255|RESERVED|
|65534|N/A|
|65535|INVALID_TYPE|

## ENUM\_MSTX\_EVENT\_TYPE

枚举表。

无对应开关，导出msprof\_\{时间戳\}.db文件时默认生成。

**表 1**  格式

|字段名| 类型     |含义|
|--|--------|--|
|id| INTEGER |索引，Host侧tx打点数据event类型对应的ID|
|name| TEXT   |Host侧tx打点数据event类型|

**表 2**  内容

|id|name|
|--|--|
|0|marker|
|1|push/pop|
|2|start/end|
|3|marker_ex|

## ENUM\_MEMCPY\_OPERATION

枚举表。

无对应开关，导出msprof\_\{时间戳\}.db文件时默认生成。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|id|INTEGER|主键，ID|
|name|TEXT|拷贝类型|

**表 2**  内容

|id|name|
|--|--|
|0|host to host|
|1|host to device|
|2|device to host|
|3|device to device|
|4|managed memory|
|5|addr device to device|
|6|host to device ex|
|7|device to host ex|
|65535|other|

## ENUM\_OVERLAP\_ANALYSIS\_TYPE

枚举表。

无对应开关，导出msprof\_\{时间戳\}.db文件时默认生成。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|id|INTEGER|索引，ID|
|name|TEXT|重叠分析事件类型|

**表 2**  内容

|id|name|
|--|--|
|0|COMPUTE|
|1|COMMUNICATION|
|2|COMM_NOT_OVERLAP_COMP|
|3|FREE|
|65535|RESERVED|

## ENUM\_GENERIC\_EVENT\_SOURCE

通用事件时钟来源枚举表。

无对应开关，导出msprof\_\{时间戳\}.db文件时按ftrace采集内容生成。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|id|INTEGER|主键，时钟来源编号|
|name|TEXT|时钟来源名称|
|label|TEXT|时钟来源显示标签|

**表 2**  内容

|id|name|label|
|--|--|--|
|0|NotSpecified|Not Specified|
|1|ClockMonotonicRaw|Clock Monotonic Raw|
|2|CntVct|Counter-Timer Virtual Count Register|
|3|SessionNs|Session Nanoseconds|

## ENUM\_GENERIC\_EVENT\_GROUP

通用事件来源组枚举表。

无对应开关，导出msprof\_\{时间戳\}.db文件时按ftrace采集内容生成。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|id|INTEGER|主键，来源组编号|
|name|TEXT|来源组名称|
|label|TEXT|来源组显示标签|

**表 2**  内容

|id|name|label|
|--|--|--|
|0|Unknown|Unknown|
|1|FTrace|FTrace|

## ENUM\_GENERIC\_EVENT\_FIELD\_TYPE

通用事件字段类型枚举表，用于选择GENERIC_EVENT_DATA表中对应的值列。字符串类型编号为4。

无对应开关，导出msprof\_\{时间戳\}.db文件时按ftrace采集内容生成。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|id|INTEGER|主键，字段类型编号|
|name|TEXT|字段类型名称|
|label|TEXT|字段类型显示标签|

**表 2**  内容

|id|name|label|
|--|--|--|
|0|Signed|Signed integer|
|1|Unsigned|Unsigned integer|
|2|Float|Float|
|3|Double|Double|
|4|String|String|

## STRING_IDS

映射表，用于存储ID和字符串映射关系。

无对应开关。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|id|INTEGER|索引，string ID|
|value|TEXT|string value|

## SESSION\_TIME\_INFO

时间表，用于存储性能数据中的开始结束时间。在采集未正常退出时，默认结束时间为：开始时间 + 30 min。

无对应开关。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|startTimeNs|INTEGER|任务开启时的Unix时间，单位ns|
|endTimeNs|INTEGER|任务结束时的Unix时间，单位ns|

## NPU\_INFO

对应deviceId的芯片型号。

无对应开关。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|id|INTEGER|设备ID，显示为-1时表示未采集到deviceId|
|name|TEXT|设备对应的芯片型号|

## HOST\_INFO

hostUid及名称。

无对应开关。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|hostUid|TEXT|标识Host的唯一ID|
|hostName|TEXT|Host主机名称，如localhost|

## TASK

task数据，呈现所有硬件执行的算子信息。

由--task-time开关控制。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|startNs|INTEGER|与globalTaskId联合索引，索引名称TaskIndex，算子任务开始时间，单位ns|
|endNs|INTEGER|算子任务结束时间，单位ns|
|deviceId|INTEGER|算子任务对应的设备ID|
|connectionId|INTEGER|生成host-device连线|
|globalTaskId|INTEGER|与startNs联合索引，索引名称TaskIndex，用于唯一标识全局算子任务|
|globalPid|INTEGER|算子任务执行时的PID|
|taskType|INTEGER|设备执行该算子的加速器类型|
|contextId|INTEGER|用于区分子图小算子，常见于MIX算子和FFTS+任务|
|streamId|INTEGER|算子任务对应的streamId|
|taskId|INTEGER|算子任务对应的taskId|
|modelId|INTEGER|算子任务对应的modelId|

## COMPUTE\_TASK\_INFO

计算算子描述信息。

由--task-time开关控制。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|name|INTEGER|算子名，STRING_IDS(name)|
|globalTaskId|INTEGER|索引，全局算子任务ID，用于关联TASK表|
|blockNum|INTEGER|算子运行切分数量，对应算子运行时核数|
|mixBlockNum|INTEGER|mix算子从加速器的blockNum值|
|taskType|INTEGER|Host执行该算子的加速器类型，STRING_IDS(taskType)|
|opType|INTEGER|算子类型，STRING_IDS(opType)|
|inputFormats|INTEGER|算子输入数据格式，STRING_IDS(inputFormats)|
|inputDataTypes|INTEGER|算子输入数据类型，STRING_IDS(inputDataTypes)|
|inputShapes|INTEGER|算子的输入维度，STRING_IDS(inputShapes)|
|outputFormats|INTEGER|算子输出数据格式，STRING_IDS(outputFormats)|
|outputDataTypes|INTEGER|算子输出数据类型，STRING_IDS(outputDataTypes)|
|outputShapes|INTEGER|算子输出维度，STRING_IDS(outputShapes)|
|attrInfo|INTEGER|算子的attr信息，用来映射算子shape，算子自定义的参数等，STRING_IDS(attrInfo)|
|opState|INTEGER|算子的动静态信息，dynamic表示动态算子，static表示静态算子，N/A表示该场景或该算子不识别，STRING_IDS(opState)|
|hf32Eligible|INTEGER|标识是否使用HF32精度标记，YES表示使用，NO表示未使用，N/A表示该场景或该算子不识别，STRING_IDS(hf32Eligible)|
|gridDim|INTEGER|体现SIMT线程模型的线程块网格（Grid）中启用的线程块个数，同一时刻一个AIV核只执行一个线程块任务。仅Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品支持该字段。STRING_IDS(gridDim)|
|blockDim|INTEGER|体现SIMT线程模型的线程块（Thread Block）启用的线程个数，一个线程块最多可以启用2048个线程。仅Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品支持该字段。STRING_IDS(blockDim)|

## COMMUNICATION\_TASK\_INFO

描述通信小算子信息。

由--task-time、--hccl、--ascendcl开关控制对应数据的采集。配置--task-time为非l0时数据有效。有通信数据的场景下默认生成该表。

**表 1**  格式

|字段名|类型| 含义                                                                     |
|--|--|------------------------------------------------------------------------|
|timestampNs|INTEGER| 通信小算子开始时间，单位ns                                                     |
|name|INTEGER| 算子名，STRING_IDS(name)                                                   |
|globalTaskId|INTEGER| 索引，索引名称CommunicationTaskIndex，全局算子任务ID，用于关联TASK表                       |
|taskType|INTEGER| 算子类型，STRING_IDS(taskType)                                              |
|planeId|INTEGER| 网络平面ID                                                                 |
|groupName|INTEGER| 通信域，STRING_IDS(groupName)                                              |
|notifyId|INTEGER| notify唯一ID                                                             |
|rdmaType|INTEGER| RDMA类型，包含：RDMASendNotify、RDMASendPayload，ENUM_HCCL_RDMA_TYPE(rdmaType) |
|srcRank|INTEGER| 源Rank                                                                  |
|dstRank|INTEGER| 目的Rank                                                                 |
|transportType|INTEGER| 传输类型，包含：LOCAL、SDMA、RDMA，ENUM_HCCL_TRANSPORT_TYPE(transportType)        |
|size|INTEGER| 数据量，单位Byte                                                             |
|dataType|INTEGER| 数据格式，ENUM_HCCL_DATA_TYPE(dataType)                                     |
|linkType|INTEGER| 链路类型，包含：HCCS、PCIe、RoCE，ENUM_HCCL_LINK_TYPE(linkType)                   |
|opId|INTEGER| 对应的大算子Id，用于关联COMMUNICATION_OP表                                         |
|isMaster|INTEGER| 标记主从流通信算子，分析时以主流算子为准，取值为：<br>0：从流<br>1：主流                                     |
|bandwidth|NUMERIC| 该通信小算子的带宽数据，单位Byte/s                                                 |

## COMMUNICATION\_OP

描述通信大算子信息。

由--task-time、--hccl开关控制对应数据的采集。有通信数据的场景下默认生成该表。

**表 1**  格式

| 字段名         |类型|含义|
|-------------|--|--|
| opName      |INTEGER|算子名，STRING_IDS(opName)，例：hcom_allReduce__428_0_1|
| startNs     |INTEGER|通信大算子的开始时间，单位ns|
| endNs       |INTEGER|通信大算子的结束时间，单位ns|
| connectionId |INTEGER|生成host-device连线|
| groupName   |INTEGER|通信域，STRING_IDS(groupName)，例：10.170.22.98%enp67s0f5_60000_0_1708156014257149|
| opId        |INTEGER|索引，通信大算子Id，用于关联COMMUNICATION_TASK_INFO表|
| relay       |INTEGER|借轨通信标识，取值为：0：非重传；1：重传|
| retry       |INTEGER|重传标识，取值为：0：非重传；1：重传|
| dataType    |INTEGER|大算子传输的数据类型，如（INT8、FP32），ENUM_HCCL_DATA_TYPE(dataType)|
| algType     |INTEGER|通信算子使用的算法，可分为多个阶段，STRING_IDS(algType)，如（HD-MESH）|
| count       |NUMERIC|算子传输的dataType类型的数据量|
| opType      |INTEGER|算子类型，STRING_IDS(opType)，例：hcom_broadcast_|
| deviceId    |INTEGER|设备ID|

## CANN\_API

CANN API数据。

由--ascendcl开关控制。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|startNs|INTEGER|API的开始时间，单位ns|
|endNs|INTEGER|API的结束时间，单位ns|
|type|INTEGER|API类型，ENUM_API_TYPE(type)|
|globalTid|INTEGER|API所属的全局TID。高32位：PID，低32位：TID|
|connectionId|INTEGER|索引，用于关联TASK表和COMMUNICATION_OP表|
|name|INTEGER|API的名称，STRING_IDS(name)|

## QOS

保存QoS的数据。

由--sys-hardware-mem、--sys-hardware-mem-freq开关控制。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|deviceId|INTEGER|设备ID|
|eventName|NUMERIC|QoS事件名称，STRING_IDS(eventName)|
|bandwidth|NUMERIC|QoS对应时间的带宽，单位Byte/s|
|timestampNs|NUMERIC|本地时间，单位ns|
|dieId|INTEGER|用于区分芯片场景的dieId，仅Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品支持<br>对于Atlas 200I/500 A2推理产品、Atlas A2系列产品和Atlas A3系列产品，不支持区分芯片场景，默认为-1，标识当前芯片场景无dieId内容区分|

## AICORE\_FREQ

AI Core频率信息。

无对应开关，导出msprof\_\{时间戳\}.db文件时默认生成。

**表 1**  格式

| 字段名         |类型|含义|
|-------------|--|--|
| deviceId    |INTEGER|设备ID|
| timestampNs |NUMERIC|频率变化时的本地时间，单位ns|
| freq        |INTEGER|AI Core频率值，单位MHz|
| dieId |INTEGER|用于区分芯片场景的dieId，仅Ascend 950PR&950DT系列产品和Ascend 960PR&960DT系列产品支持<br>对于Atlas 200I/500 A2推理产品、Atlas A2系列产品和Atlas A3系列产品，不支持区分芯片场景，默认为-1，标识当前芯片场景无dieId内容区分|

## ACC\_PMU

ACC\_PMU数据。

由--sys-hardware-mem、--sys-hardware-mem-freq开关控制。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|accId|INTEGER|加速器ID|
|readBwLevel|INTEGER|DVPP和DSA加速器读带宽的等级|
|writeBwLevel|INTEGER|DVPP和DSA加速器写带宽的等级|
|readOstLevel|INTEGER|DVPP和DSA加速器读并发的等级|
|writeOstLevel|INTEGER|DVPP和DSA加速器写并发的等级|
|timestampNs|NUMERIC|本地时间，单位ns|
|deviceId|INTEGER|设备ID|

## SOC\_BANDWIDTH\_LEVEL

SoC带宽等级信息。

由--sys-hardware-mem、--sys-hardware-mem-freq开关控制。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|l2BufferBwLevel|INTEGER|L2 Buffer带宽等级|
|mataBwLevel|INTEGER|Mata带宽等级|
|timestampNs|NUMERIC|本地时间，单位ns|
|deviceId|INTEGER|设备ID|

## NIC

每个时间节点网络信息数据。

控制开关：

- msprof命令的--sys-io-profiling、--sys-io-sampling-freq
- Ascend PyTorch Profiler的sys\_io

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|deviceId|INTEGER|设备ID|
|timestampNs|INTEGER|本地时间，单位ns|
|bandwidth|INTEGER|带宽，单位Byte/s|
|rxPacketRate|NUMERIC|收包速率，单位packet/s|
|rxByteRate|NUMERIC|接收字节速率，单位Byte/s|
|rxPackets|INTEGER|累计收包数量，单位packet|
|rxBytes|INTEGER|累计接收字节数量，单位Byte|
|rxErrors|INTEGER|累计接收错误包数量，单位packet|
|rxDropped|INTEGER|累计接收丢包数量，单位packet|
|txPacketRate|NUMERIC|发包速率，单位packet/s|
|txByteRate|NUMERIC|发送字节速率，单位Byte/s|
|txPackets|INTEGER|累计发包数量，单位packet|
|txBytes|INTEGER|累计发送字节数量，单位Byte|
|txErrors|INTEGER|累计发送错误包数量，单位packet|
|txDropped|INTEGER|累计发送丢包数量，单位packet|
|funcId|INTEGER|端口号|

## ROCE

RoCE通信接口带宽数据。

控制开关：

- msprof命令的--sys-io-profiling、--sys-io-sampling-freq
- Ascend PyTorch Profiler的sys\_io

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|deviceId|INTEGER|设备ID|
|timestampNs|INTEGER|本地时间，单位ns|
|bandwidth|INTEGER|带宽，单位Byte/s|
|rxPacketRate|NUMERIC|收包速率，单位packet/s|
|rxByteRate|NUMERIC|接收字节速率，单位Byte/s|
|rxPackets|INTEGER|累计收包数量，单位packet|
|rxBytes|INTEGER|累计接收字节数量，单位Byte|
|rxErrors|INTEGER|累计接收错误包数量，单位packet|
|rxDropped|INTEGER|累计接收丢包数量，单位packet|
|txPacketRate|NUMERIC|发包速率，单位packet/s|
|txByteRate|NUMERIC|发送字节速率，单位Byte/s|
|txPackets|INTEGER|累计发包数量，单位packet|
|txBytes|INTEGER|累计发送字节数量，单位Byte|
|txErrors|INTEGER|累计发送错误包数量，单位packet|
|txDropped|INTEGER|累计发送丢包数量，单位packet|
|funcId|INTEGER|端口号|

## LLC

三级缓存带宽数据。

由--sys-hardware-mem、--sys-hardware-mem-freq开关控制。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|deviceId|INTEGER|设备ID|
|llcId|INTEGER|三级缓存ID|
|timestampNs|INTEGER|本地时间，单位ns|
|hitRate|NUMERIC|三级缓存命中率(100%)|
|throughput|NUMERIC|三级缓存吞吐量，单位Byte/s|
|mode|INTEGER|模式，用于区分是读或写，STRING_IDS(mode)|

<!-- npu="910b,310b" id1 -->
## TASK\_PMU\_INFO

计算算子的PMU数据。

控制开关：

- msprof命令的--ai-core、--aic-mode=task-based开关控制该表生成，--aic-metrics开关控制具体数据采集
- Ascend PyTorch Profiler的aic\_metrics
- MindSpore Profiler的aic\_metrics

支持产品：

<!-- npu="310b" id2 -->
- Atlas 200I/500 A2推理产品
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2系列产品
<!-- end id3 -->

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|timestampNs|INTEGER|本地时间，单位ns|
|globalTaskId|INTEGER|全局算子任务ID，用于关联TASK表|
|name|INTEGER|PMU metric指标名，STRING_IDS(name)|
|value|NUMERIC|对应指标名的数值|
<!-- end id1 -->

## SAMPLE\_PMU\_TIMELINE

sample-based的PMU数据，用于timeline类的数据呈现。

控制开关：

- msprof命令的--ai-core、--aic-mode=sample-based开关控制该表生成，--aic-metrics开关控制具体数据采集
- Ascend PyTorch Profiler的aic\_metrics
- MindSpore Profiler的aic\_metrics

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|deviceId|INTEGER|设备ID|
|timestampNs|INTEGER|本地时间，单位ns|
|totalCycle|INTEGER|对应core在时间片上的cycle数|
|usage|NUMERIC|对应core在时间片上的利用率（100%）|
|freq|NUMERIC|对应core在时间片上的频率，单位MHz|
|coreId|INTEGER|coreId|
|coreType|INTEGER|core类型（AIC或AIV），STRING_IDS(coreType)|

## SAMPLE\_PMU\_SUMMARY

sample-based的PMU数据，用于summary类的数据呈现。

控制开关：

- msprof命令的--ai-core、--aic-mode=sample-based开关控制该表生成，--aic-metrics开关控制具体数据采集
- Ascend PyTorch Profiler的aic\_metrics
- MindSpore Profiler的aic\_metrics

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|deviceId|INTEGER|设备ID|
|metric|INTEGER|PMU metric指标名，STRING_IDS(metric)|
|value|NUMERIC|对应指标名的数值|
|coreId|INTEGER|coreId|
|coreType|INTEGER|core类型（AIC或AIV），STRING_IDS(coreType)|

## HOST\_PMU\_EVENTS

host侧PMU计数器的事件字典。同一个事件在多个CPU上采集时只记录一行，避免事件名随CPU重复存储。

数据来源：采集侧生成的host PMU计数文件（`host/data/pmu/host_pmu_*.data`及其`.timing`旁路文件）。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|eventId|INTEGER|事件ID，主键|
|name|TEXT|事件名，如cycles、instructions、page-faults|
|source|INTEGER|事件来源，取值见**表 2**|
|unit|TEXT|数值单位，`count`为计数，`ns`为纳秒|

**表 2** source取值

|取值|来源|含义|
|--|--|--|
|0|UNKNOWN|来源未知，旧版本采集器只写事件名、不写来源|
|1|SYSFS|经`/sys/bus/event_source/devices`下的PMU设备采集|
|2|GENERIC|perf通用硬件事件（PERF\_TYPE\_HARDWARE）|
|3|RAW|perf原始事件（PERF\_TYPE\_RAW），需结合事件编码解释|
|4|SOFTWARE|perf软件事件，如page-faults、task-clock|

## HOST\_PMU\_COUNTER\_INFO

每个事件在每组（进程、CPU）上的采集配置，一行对应一个计数器实例。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|counterId|INTEGER|计数器ID，主键|
|eventId|INTEGER|关联HOST\_PMU\_EVENTS.eventId|
|pid|INTEGER|被采集进程ID，-1表示全部进程|
|cpu|INTEGER|采集所在CPU，-1表示不绑定CPU|
|intervalNs|NUMERIC|采样间隔，单位ns|

## HOST\_PMU\_COUNTER\_DATA

计数器在各采样时刻的取值。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|counterId|INTEGER|关联HOST\_PMU\_COUNTER\_INFO.counterId|
|timestamp|NUMERIC|采样时刻，epoch时间，单位ns|
|countValue|REAL|缩放后的计数值，可直接用于展示|
|valid|INTEGER|1表示本次采样有效，0表示不可用|
|rawValue|INTEGER|内核读到的原始计数值|
|timeEnabled|INTEGER|事件被使能的时长|
|timeRunning|INTEGER|事件实际运行的时长|

说明：

- `valid`为0时`countValue`记为0，表示“读不到”而非“读到了0”；采样值为nan时按此方式记录。
- 多个事件复用同一个硬件计数器时`timeRunning`小于`timeEnabled`。`countValue`是已缩放的展示值，`rawValue`保留未缩放的原始计数；正常情况下满足`countValue = rawValue * timeEnabled / timeRunning`，可用这三个字段复算并校验。
- 索引`HostPmuCounterDataTsIndex`建立在`(counterId, timestamp)`上，用于按计数器查询时间序列。

## NPU\_MEM

NPU内存占用数据。

由--sys-hardware-mem、--sys-hardware-mem-freq开关控制。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|type|INTEGER|event类型，app或device，STRING_IDS(type)|
|ddr|NUMERIC|ddr占用大小，单位Byte|
|hbm|NUMERIC|hbm占用大小，单位Byte|
|timestampNs|INTEGER|本地时间，单位ns|
|deviceId|INTEGER|设备ID|

## NPU\_MODULE\_MEM

NPU组件内存占用数据。

由--sys-hardware-mem、--sys-hardware-mem-freq开关控制。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|moduleId|INTEGER|组件类型，ENUM_MODULE(moduleId)|
|timestampNs|INTEGER|本地时间，单位ns|
|totalReserved|NUMERIC|内存占用大小，单位Byte|
|deviceId|INTEGER|设备ID|

## NPU\_OP\_MEM

CANN算子内存占用数据，仅GE算子支持。

由--task-memory开关控制。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|operatorName|INTEGER|算子名字，STRING_IDS(operatorName)|
|addr|INTEGER|内存申请释放首地址|
|type|INTEGER|用于区分申请或是释放，STRING_IDS(type)|
|size|INTEGER|申请的内存大小，单位Byte|
|timestampNs|INTEGER|本地时间，单位ns|
|globalTid|INTEGER|该条记录的全局TID。高32位：PID，低32位：TID|
|totalAllocate|NUMERIC|总体已分配的内存大小，单位Byte|
|totalReserve|NUMERIC|总体持有的内存大小，单位Byte|
|component|INTEGER|组件名，STRING_IDS(component)|
|deviceId|INTEGER|设备ID|

## HBM

片上内存读写速率数据。

由--sys-hardware-mem、--sys-hardware-mem-freq开关控制。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|deviceId|INTEGER|设备ID|
|timestampNs|INTEGER|本地时间，单位ns|
|bandwidth|NUMERIC|带宽，单位Byte/s|
|hbmId|INTEGER|内存访问单元ID|
|type|INTEGER|用于区分读或写，STRING_IDS(type)|

## DDR

DDR内存读写速率数据。

由--sys-hardware-mem、--sys-hardware-mem-freq开关控制。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|deviceId|INTEGER|设备ID|
|timestampNs|INTEGER|本地时间，单位ns|
|read|NUMERIC|内存读取带宽，单位Byte/s|
|write|NUMERIC|内存写入带宽，单位Byte/s|

## HCCS

HCCS集合通信带宽数据。

控制开关：

- msprof命令的--sys-interconnection-profiling、--sys-interconnection-freq
- Ascend PyTorch Profiler的sys\_interconnection

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|deviceId|INTEGER|设备ID|
|timestampNs|INTEGER|本地时间，单位ns|
|txThroughput|NUMERIC|发送带宽，单位Byte/s|
|rxThroughput|NUMERIC|接收带宽，单位Byte/s|

## UB

保存UB带宽数据。

控制开关：

- msprof命令的--sys-interconnection-profiling、--sys-interconnection-freq
- Ascend PyTorch Profiler的sys\_interconnection

**表 1**  格式

| 字段名      | 类型    | 含义                 |
| ----------- | ------- | -------------------- |
| deviceId    | NUMERIC | 设备ID               |
| portId      | NUMERIC | 端口ID               |
| timestampNs | NUMERIC | 本地时间，单位ns     |
| rxUdmaBind  | NUMERIC | 请求流通道的接收带宽，单位Byte/s |
| txUdmaBind  | NUMERIC | 请求流通道的发送带宽，单位Byte/s |

## SIO

保存SIO数据。

控制开关：

- msprof命令的--sys-interconnection-profiling、--sys-interconnection-freq
- Ascend PyTorch Profiler的sys\_interconnection

**表 1**  格式

| 字段名      | 类型    | 含义                              |
| ----------- | ------- | --------------------------------- |
| deviceId    | NUMERIC | 设备ID                            |
| name        | INTEGER | die通道的标记，STRING_IDS(name) |
| timestampNs | NUMERIC | 本地时间，单位ns                  |
| rxReq       | NUMERIC | 请求流通道的接收带宽              |
| rxRsp       | NUMERIC | 回应流通道的接收带宽              |
| rxSnp       | NUMERIC | 侦听流通道的接收带宽              |
| rxDat       | NUMERIC | 数据流通道的接收带宽              |
| txReq       | NUMERIC | 请求流通道的发送带宽              |
| txRsp       | NUMERIC | 回应流通道的发送带宽              |
| txSnp       | NUMERIC | 侦听流通道的发送带宽              |
| txDat       | NUMERIC | 数据流通道的发送带宽              |

## CCU

保存CCU小算子数据。

控制开关：

- msprof命令的--sys-interconnection-profiling、--sys-interconnection-freq
- Ascend PyTorch Profiler的sys\_interconnection

**表 1**  格式

| 字段名       | 类型    | 含义                                               |
| ------------ | ------- | -------------------------------------------------- |
| deviceId     | NUMERIC | 设备ID                                             |
| globalTaskId | NUMERIC | 对应CCU算子的全局Task ID                           |
| name         | INTEGER | CCU小算子的名称，STRING_IDS(name)                  |
| startNs      | NUMERIC | CCU小算子的运行开始时间，单位ns                    |
| endNs        | NUMERIC | CCU小算子的运行结束时间，单位ns                    |
| args         | INTEGER | 元数据，格式以json字符串形式保存，STRING_IDS(args) |

## DPU_TASK

DPU下算子的执行耗时信息。

控制开关：

无对应开关，导出msprof\_\{时间戳\}.db文件时默认生成。

**表 1**  格式

| 字段名       | 类型    | 含义                                               |
| ------------ | ------- | -------------------------------------------------- |
| dpuDeviceId  | NUMERIC | DPU设备ID                                          |
| globalTid    | NUMERIC | 线程ID                                             |
| startNs      | NUMERIC | 算子运行的开始时间，单位ns                         |
| endNs        | NUMERIC | 算子运行的结束时间，单位ns                         |
| globalTaskId | NUMERIC | 全局Task ID                                        |
| streamId     | NUMERIC | DPU下的Stream ID                                   |
| taskId       | NUMERIC | DPU下的Task ID                                     |
| opName       | INTEGER | 对应算子的名称，STRING_IDS(opName)                 |
| args         | INTEGER | 元数据，格式以json字符串形式保存，STRING_IDS(args) |

## PCIE

PCIe带宽数据。

控制开关：

- msprof命令的--sys-interconnection-profiling、--sys-interconnection-freq
- Ascend PyTorch Profiler的sys\_interconnection

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|deviceId|INTEGER|设备ID|
|timestampNs|INTEGER|本地时间，单位ns|
|txPostMin|NUMERIC|发送端PCIe Post数据传输带宽最小值，单位Byte/s|
|txPostMax|NUMERIC|发送端PCIe Post数据传输带宽最大值，单位Byte/s|
|txPostAvg|NUMERIC|发送端PCIe Post数据传输带宽平均值，单位Byte/s|
|txNonpostMin|NUMERIC|发送端PCIe Non-Post数据传输带宽最小值，单位Byte/s|
|txNonpostMax|NUMERIC|发送端PCIe Non-Post数据传输带宽最大值，单位Byte/s|
|txNonpostAvg|NUMERIC|发送端PCIe Non-Post数据传输带宽平均值，单位Byte/s|
|txCplMin|NUMERIC|发送端接收写请求的完成数据包带宽最小值，单位Byte/s|
|txCplMax|NUMERIC|发送端接收写请求的完成数据包最大值，单位Byte/s|
|txCplAvg|NUMERIC|发送端接收写请求的完成数据包平均值，单位Byte/s|
|txNonpostLatencyMin|NUMERIC|发送端PCIe Non-Post模式下的传输时延最小值，单位ns|
|txNonpostLatencyMax|NUMERIC|发送端PCIe Non-Post模式下的传输时延最大值，单位ns|
|txNonpostLatencyAvg|NUMERIC|发送端PCIe Non-Post模式下的传输时延平均值，单位ns|
|rxPostMin|NUMERIC|接收端PCIe Post数据传输带宽最小值，单位Byte/s|
|rxPostMax|NUMERIC|接收端PCIe Post数据传输带宽最大值，单位Byte/s|
|rxPostAvg|NUMERIC|接收端PCIe Post数据传输带宽平均值，单位Byte/s|
|rxNonpostMin|NUMERIC|接收端PCIe Non-Post数据传输带宽最小值，单位Byte/s|
|rxNonpostMax|NUMERIC|接收端PCIe Non-Post数据传输带宽最大值，单位Byte/s|
|rxNonpostAvg|NUMERIC|接收端PCIe Non-Post数据传输带宽平均值，单位Byte/s|
|rxCplMin|NUMERIC|接收端收到写请求的完成数据包最小值，单位Byte/s|
|rxCplMax|NUMERIC|接收端收到写请求的完成数据包最大值，单位Byte/s|
|rxCplAvg|NUMERIC|接收端收到写请求的完成数据包平均值，单位Byte/s|

## META\_DATA

基础数据，保存版本号和ftrace导出标记信息。

无对应开关，导出msprof\_\{时间戳\}.db文件时默认生成。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|name|TEXT|字段名|
|value|TEXT|数值|

**表 2** 内容

|name|含义|
|--|--|
|SCHEMA_VERSION|总版本号，如1.0.2|
|SCHEMA_VERSION_MAJOR|大版本号，如1，仅当数据库格式存在重写或重构时更改|
|SCHEMA_VERSION_MINOR|中版本号，如0，当更改列或类型时更改，存在兼容性问题|
|SCHEMA_VERSION_MICRO|小版本号，如2，当更新表时都会更改，不具有兼容性问题|
|ftrace|值为1时表示发现ftrace采集产物，无ftrace产物时不写入该标记|
|ftrace_events_complete|值为1时表示通过过滤的事件表、索引及关联字符串已写入，不代表采集完整。没有可导出事件或无ftrace产物时不写入该标记；全部事件被过滤时仅保留ftrace=1，不生成事件表|

## GENERIC\_EVENT\_SOURCES

ftrace通用事件来源信息，每个ftrace子系统一行。

无对应开关，导出msprof\_\{时间戳\}.db文件时按ftrace采集内容生成。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|sourceId|INTEGER|主键，事件来源ID|
|nameId|INTEGER|ftrace子系统名称，STRING_IDS.id|
|timeSourceId|INTEGER|时钟来源，ENUM_GENERIC_EVENT_SOURCE.id|
|sourceGroupId|INTEGER|来源组，ENUM_GENERIC_EVENT_GROUP.id|
|data|TEXT|来源扩展信息，以JSON文本形式保存|

## GENERIC\_EVENT\_TYPES

ftrace通用事件类型信息。

无对应开关，导出msprof\_\{时间戳\}.db文件时按ftrace采集内容生成。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|typeId|INTEGER|主键，事件类型ID|
|sourceId|INTEGER|事件来源ID，用于关联GENERIC_EVENT_SOURCES表|
|nameId|INTEGER|事件类型名称，STRING_IDS.id|
|ftraceFormat|TEXT|tracefs格式原文|
|data|TEXT|类型扩展信息，以包含kernelId和formatHash的JSON文本形式保存|

## GENERIC\_EVENT\_TYPE\_FIELDS

ftrace通用事件类型的字段定义，typeId和fieldIdx共同标识一个字段。

无对应开关，导出msprof\_\{时间戳\}.db文件时按ftrace采集内容生成。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|typeId|INTEGER|事件类型ID，用于关联GENERIC_EVENT_TYPES表|
|fieldIdx|INTEGER|类型内的字段索引，从0开始|
|fieldNameId|INTEGER|字段名称，STRING_IDS.id|
|offset|INTEGER|字段偏移量，单位Byte|
|size|INTEGER|字段大小，单位Byte|
|type|INTEGER|字段类型，ENUM_GENERIC_EVENT_FIELD_TYPE.id|
|ftracePrefix|TEXT|字段显示前缀|
|ftraceSuffix|TEXT|字段显示后缀|

## GENERIC\_EVENTS

ftrace通用事件记录。字段解码失败的事件及其全部字段值不导出；CPU文件不完整时，成功解码的事件仍正常导出。文件完整性和过滤数量通过日志报告。

无对应开关，导出msprof\_\{时间戳\}.db文件时按ftrace采集内容生成。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|genericEventId|INTEGER|主键，通用事件ID；事件按(timestamp, cpuId)稳定排序，过滤后连续分配ID|
|rawTimestamp|NUMERIC|Host侧CLOCK_MONOTONIC_RAW原始时间，单位ns|
|timestamp|NUMERIC|通过同一次采集的Host时间锚点换算的Unix时间，单位ns|
|typeId|INTEGER|事件类型ID，用于关联GENERIC_EVENT_TYPES表|
|globalTid|INTEGER|全局线程ID，高32位为TGID，低32位为TID|
|cpuId|INTEGER|CPU编号|

查询结果需使用ORDER BY指定顺序。

## GENERIC\_EVENT\_DATA

存储 ftrace 通用事件的字段值。`genericEventId` 和 `fieldIdx` 共同标识一个事件字段。

无对应开关，导出msprof\_\{时间戳\}.db文件时按ftrace采集内容生成。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|genericEventId|INTEGER|通用事件ID，用于关联GENERIC_EVENTS表|
|fieldIdx|INTEGER|事件类型内的字段索引，与GENERIC_EVENTS表中对应事件的typeId共同关联GENERIC_EVENT_TYPE_FIELDS表|
|intVal|NUMERIC|`GENERIC_EVENT_TYPE_FIELDS.type = 0` 时存储有符号整数值。其他类型导出时填占位值 `0`。|
|uintVal|NUMERIC|`GENERIC_EVENT_TYPE_FIELDS.type = 1` 时存储无符号整数值。其他类型导出时填占位值 `0`。|
|floatVal|NUMERIC|`GENERIC_EVENT_TYPE_FIELDS.type = 2` 时存储单精度浮点数值。其他类型导出时填占位值 `0`。|
|doubleVal|NUMERIC|`GENERIC_EVENT_TYPE_FIELDS.type = 3` 时存储双精度浮点数值。其他类型导出时填占位值 `0`。|
|strId|INTEGER|`GENERIC_EVENT_TYPE_FIELDS.type = 4` 时关联 `STRING_IDS.id`，ID `0` 和空字符串均为有效值。其他类型导出时填占位值 `0`。|

## MSTX\_EVENTS

mstx接口采集的Host侧数据，Device侧数据在TASK表中整合。

由--msproftx开关控制表格输出，mstx接口控制数据的采集。

**表 1**  格式

| 字段名          |类型|含义|
|--------------|--|--|
| startNs      |INTEGER|Host侧tx打点数据开始时间，单位ns|
| endNs        |INTEGER|Host侧tx打点数据结束时间，单位ns|
| eventType    |INTEGER|Host侧tx打点数据类型，ENUM_MSTX_EVENT_TYPE(eventType)|
| rangeId      |INTEGER|Host侧range类型tx数据对应的range ID|
| category     |INTEGER|Host侧tx数据所属的分类ID|
| message      |INTEGER|Host侧tx打点数据携带信息，STRING_IDS(message)|
| globalTid    |INTEGER|Host侧tx打点数据开始线程的全局TID|
| endGlobalTid |INTEGER|Host侧tx打点数据结束线程的全局TID|
| domainId     |INTEGER|Host侧tx打点数据所属域的域ID|
| connectionId |INTEGER|Host侧tx打点数据的关联ID，TASK(connectionId)|

## COMMUNICATION\_SCHEDULE\_TASK\_INFO

通信调度描述信息，当前仅针对AI CPU通信算子的描述。

无对应开关，导出msprof\_\{时间戳\}.db文件时默认生成。需要采集环境中包含AI CPU通信算子。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|name|INTEGER|算子名，STRING_IDS(name)|
|globalTaskId|INTEGER|主键，全局算子任务ID，用于关联TASK表|
|taskType|INTEGER|Host执行该算子的加速器类型，STRING_IDS(taskType)|
|opType|INTEGER|算子类型，STRING_IDS(opType)|

## MEMCPY\_INFO

描述memcpy相关算子的拷贝数据量和拷贝方向。

由--runtime-api开关控制。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|globalTaskId|NUMERIC|主键，全局算子任务ID，用于关联TASK|
|size|NUMERIC|拷贝的数据量|
|memcpyOperation|NUMERIC|拷贝类型，ENUM_MEMCPY_OPERATION(memcpyOperation)|

## CPU\_USAGE

Host侧CPU利用率数据。

由--host-sys=cpu开关控制。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|timestampNs|NUMERIC|采样时的本地时间，单位ns|
|cpuId|NUMERIC|CPU编号|
|usage|NUMERIC|利用率(%)|

## CPU\_FREQ

Host侧CPU频率。

由--host-sys=cpu开关控制。

**表 1**  格式

| 字段名      | 类型    | 含义                     |
| ----------- | ------- | ------------------------ |
| timestampNs | NUMERIC | 采样时的本地时间，单位ns |
| cpuId       | NUMERIC | CPU编号                  |
| freq        | NUMERIC | 频率，单位MHz            |

## HOST\_MEM\_USAGE

Host侧内存利用率数据。

由--host-sys=mem开关控制。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|timestampNs|NUMERIC|采样时的本地时间，单位ns|
|usage|NUMERIC|利用率(%)|

## HOST\_DISK\_USAGE

Host侧磁盘I/O利用率数据。

由--host-sys=disk开关控制。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|timestampNs|NUMERIC|采样时的本地时间，单位ns|
|readRate|NUMERIC|磁盘读速率，单位Byte/s|
|writeRate|NUMERIC|磁盘写速率，单位Byte/s|
|usage|NUMERIC|利用率(%)|

## HOST\_NETWORK\_USAGE

Host侧系统级别的网络I/O利用率数据。

由--host-sys=network开关控制。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|timestampNs|NUMERIC|采样时的本地时间，单位ns|
|usage|NUMERIC|利用率(%)|
|speed|NUMERIC|网络使用速率，单位Byte/s|

## OSRT\_API

Host侧syscall和pthreadcall数据。

由--host-sys=osrt开关控制。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|name|INTEGER|OS Runtime API接口名|
|globalTid|NUMERIC|该API所在线程的全局TID。高32位：PID，低32位：TID|
|startNs|INTEGER|API的开始时间，单位ns|
|endNs|INTEGER|API的结束时间，单位ns|

## OVERLAP\_ANALYSIS

集合通信算子和计算及通信流水掩盖数据，该数据只有存在计算算子或存在卡间通信的场景下才能被采集并解析出性能数据。

无对应开关，导出msprof\_\{时间戳\}.db文件时默认生成。

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|id|INTEGER|主键，重叠分析事件ID|
|deviceId|INTEGER|设备ID|
|startNs|NUMERIC|事件开始时间，单位ns|
|endNs|NUMERIC|事件结束时间，单位ns|
|type|INTEGER|事件类型，ENUM_OVERLAP_ANALYSIS_TYPE(type)|

## NETDEV\_STATS

通过硬件采样带宽能力，可以部分识别通信问题，作为总览项，初步排查通信问题，如出现通信耗时异常，即可优先排查是否为网络拥塞导致。

控制开关：

- msprof命令的--sys-io-profiling、--sys-io-sampling-freq
- Ascend PyTorch Profiler的sys\_io
- MindSpore Profiler的sys\_io

**表 1**  格式

|字段名|类型|含义|
|--|--|--|
|deviceId|INTEGER|设备ID|
|timestampNs|INTEGER|采样时的本地时间，单位ns|
|macTxPfcPkt|INTEGER|MAC发送的PFC帧数|
|macRxPfcPkt|INTEGER|MAC接收的PFC帧数|
|macTxByte|INTEGER|MAC发送的字节数|
|macTxBandwidth|NUMERIC|MAC发送带宽，单位Byte/s|
|macRxByte|INTEGER|MAC接收的字节数|
|macRxBandwidth|NUMERIC|MAC接收带宽，单位Byte/s|
|macTxBadByte|INTEGER|MAC发送的坏包报文字节数|
|macRxBadByte|INTEGER|MAC接收的坏包报文字节数|
|roceTxPkt|INTEGER|RoCEE发送的报文数|
|roceRxPkt|INTEGER|RoCEE接收的报文数|
|roceTxErrPkt|INTEGER|RoCEE发送的坏包报文数|
|roceRxErrPkt|INTEGER|RoCEE接收的坏包报文数|
|roceTxCnpPkt|INTEGER|RoCEE发送的CNP类型报文数|
|roceRxCnpPkt|INTEGER|RoCEE接收的CNP类型报文数|
|roceNewPktRty|INTEGER|RoCEE发送的超时重传的数量|
|nicTxByte|INTEGER|NIC发送的字节数|
|nicTxBandwidth|NUMERIC|NIC发送带宽，单位Byte/s|
|nicRxByte|INTEGER|NIC接收的字节数|
|nicRxBandwidth|NUMERIC|NIC接收带宽，单位Byte/s|

## RANK\_DEVICE\_MAP

rankId和deviceId的映射关系数据。

无对应开关，导出ascend\_pytorch\_profiler\_\{Rank\_ID\}.db文件时默认生成。

**表 1** 格式

|字段名|类型|含义|
|--|--|--|
|rankId|INTEGER|取值固定为-1。|
|deviceId|INTEGER|节点上的设备ID，显示为-1时表示未采集到deviceId。|
