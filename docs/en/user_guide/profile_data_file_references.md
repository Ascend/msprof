# Profile Data File Reference

## Overview<a name="en-us_TOPIC_0000002509383183"></a>

After raw profile data is collected, parsed, and exported into visualized profile data files, the file directory structure and main files are as follows:

**Directory Structure and File Description<a name="en-us_topic_0000001798537961_section469834321910"></a>**

The following example shows the structure of a profile data directory:

   ```ColdFusion
    PROF_XXX
    ├── host   // Raw profile data on the host. You can ignore it.
    │   └── data
    ├── device_{id}   // Raw profile data on the device. You can ignore it.
    │   └── data
    ├── msprof_{timestamp}.db  // Profile data in DB format
    ├── mindstudio_profiler_output   // Profile data in text format
        ├── msprof_{timestamp}.json
        ├── op_summary_{timestamp}.csv
        └── ...
    PLATFORM_{timestamp}_{random_id}   // NUMA profile data result, which is used for internal visualization. You can ignore it.
    ├── platform.db
    └── metrics.csv
   ```

The profile data files in the `PROF_XXX` directory are classified into the following types:

- **DB**: `msprof_{timestamp}.db` file

  This file stores the parsed profile data in DB format. It contains all profile data. For details about the table structure and content, see [Profile Data File Reference (DB)](profile_data_file_references_db.md).

- **Text**: `mindstudio_profiler_output` directory

  This directory stores the parsed text-based profile data, including:

  - Timeline files (`msprof_{timestamp}.json`):

    You can use MindStudio Insight to open these files and visualize the calling relationships and execution sequence of operators across all levels during AI task execution.

  - Summary files (CSV files in the directory)

    Multi-dimensional statistical summary and execution durations aggregated in a tabular format.

  For details, see [Profile Data in Text Format](#en-us_TOPIC_0000002509383184).

For details about the preceding `PLATFORM_{timestamp}_{random_id}` directory, see [PLATFORM_{timestamp}_{random_id}](#en-us_TOPIC_0000012509383185).

## Profile Data in Text Format<a name="en-us_TOPIC_0000002509383184"></a>

### Common Deliverables

#### `msprof_*.json` (Timeline Report)<a name="en-us_TOPIC_0000002477303238"></a>

**Supported Products<a name="en-us_topic_0000001751419248_section5889102116569"></a>**

> [!NOTE]
>
> For the specific models of Ascend products, see *[Ascend Product Form Description](https://www.hiascend.com/document/detail/en/Glossary/productform/hardwaredesc_0001.html)*.

<!-- npu="950" id1 -->
- 950PR&950DT products: supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: supported
<!-- end id6 -->

The timeline data table file is `msprof_*.json`.

The following figure shows a sample `msprof*.json` file opened in `chrome://tracing`.

**Figure 1** Timeline summary display<a name="en-us_topic_0000001751419248_fig10608132131617"></a>
![](../figures/timeline_summary.png "Timeline summary")

As shown in [Figure 1](#en-us_topic_0000001751419248_fig10608132131617), the timeline summary data is displayed in the following areas.

- Area 1: displays application-layer data, including execution duration information for upper-layer applications. This data is collected using msproftx or in other framework-based environments.
- Area 2: displays CANN-track data, including execution duration information for components (such as Runtime) and nodes (operators)
- Area 3: displays underlying NPU data, including the execution duration and iteration trace data for task streams under **Ascend Hardware**, **Communication** and **Overlap Analysis** data, and other Ascend AI Processor system data.
- Area 4: displays details about each operator and API in the timeline (displayed when you click the timeline).

> [!NOTE]
>
> - The data in the timeline data summary table is described in detail in [Performance Data File Reference](profile_data_file_references.md).
> - The data in each area of [Figure 1](#en-us_topic_0000001751419248_fig10608132131617) is related to the collection scenario. For example, Area 1 is generated only when collected in msproftx or other framework scenarios. Communication and Overlap Analysis communication data can be collected only in scenarios involving communication, such as multi-rank, multi-node, or cluster scenarios. Refer to the actual collected data.
> - The data displayed in `msprof_*.json` is the data within iterations. Data outside iterations is not displayed.

**Viewing Operator Dispatch Directions<a name="en-us_topic_0000001751419248_section174114535213"></a>**

When viewing a .json file in `chrome://tracing`, enable options under **Flow events** to display connection lines between application-layer operators and NPU operators. These lines show the mappings between dispatch and execution. For more information, see [Figure 2](#en-us_topic_0000001751419248_fig490591821019).

The mappings include:

- `async_npu`: dispatch and execution mappings from application-layer operators to NPU operators on Ascend Hardware.
- `MsTx`: dispatch and execution mappings from training or inference process instrumentation tasks to NPU instrumentation operators on Ascend Hardware. These mappings are generated when the `aclprofMarkEx` API is called for instrumentation.
- `async_task_queue`: mappings from enqueue to dequeue at the application layer.
- `HostToDevice`: dispatch and execution mappings from CANN-layer nodes (operators) to NPU operators on Ascend Hardware (`host to device`).
- `HostToDevice`: dispatch and execution mappings from CANN-layer nodes (operators) to communication operators on Ascend Hardware (`host to device`).
- `fwdbwd`: mappings from forward APIs to backward APIs.

> [!NOTE]
>
> - Due to the error between the software-measured Ascend AI Processor frequency and the actual frequency, as well as the time synchronization error between the Host and the Device, lower-layer operators may be misaligned and thus fail to be connected.
> - Whether the relationship between layers is displayed depends on the data collected in the current scenario.

**Figure 2** Operator mapping relationship<a name="en-us_topic_0000001751419248_fig490591821019"></a>
![](../figures/operator_mappings.png "Operator mappings")

You can click the operator or API at each end of a connection line to view the operator dispatch direction. For more information, see [Figure 3](#en-us_topic_0000001751419248_fig11692135416129).

**Figure 3** Operator information<a name="en-us_topic_0000001751419248_fig11692135416129"></a>
![](../figures/operator_information.png "Operator information")

View the inbound and outbound directions of an operator or API in the **Event(s)** column. View the information at both ends of a mapping line in the **Link** column.

<!-- npu="A3,910b,310b" id14 -->
**Viewing AI Core Frequency**<a name="en-us_topic_0000001751419248_section9194165318231"></a>

Supported products:

<!-- npu="310b" id15 -->
- Atlas 200I/500 A2 inference products
<!-- end id15 -->
<!-- npu="910b" id16 -->
- Atlas A2 products
<!-- end id16 -->
<!-- npu="A3" id17 -->
- Atlas A3 products
<!-- end id17 -->

The **AI Core Freq** track in `msprof_*.json` displays the frequency changes of the AI Core during AI task execution, as shown in [Figure 4](#en-us_topic_0000001751419248_fig66071155154219).

**Figure 4** Viewing the AI Core frequency<a name="en-us_topic_0000001751419248_fig66071155154219"></a>
![](../figures/viewing_AI_Core_frequency.png "Viewing AI Core frequency")

At timestamp 148089.72045898438, the AI Core operated at a high frequency. However, the frequency decreased at 170178.44116210938, which inevitably led to a performance drop for AI tasks during this period. The AI Core frequency may decrease due to rising temperatures triggering protection mechanisms, or when the AI Core enters a low-power state while no AI tasks are being executed.

When frequency changes occur, a 0–1 ms delay exists between the actual change time and the time monitored by the software. This delay may cause the recorded operator execution duration before and after the frequency change to be inconsistent with the actual situation.
<!-- end id14 -->

<!-- npu="A3,910b" id18 -->
**SIO Data Analysis<a name="en-us_topic_0000001751419248_section18441122912161"></a>**

Supported products:

<!-- npu="910b" id19 -->
- For Atlas A2 products, this data is always 0 and has no reference value.
<!-- end id19 -->
<!-- npu="A3" id20 -->
- Atlas A3 products
<!-- end id20 -->

The **SIO** track in `msprof_*.json` displays the transmission bandwidth between channels.

In Atlas A3 products, each stream of SIO data uses two virtual channels, die 0 and die 1.

**Figure 5** SIO (Atlas A3 products)<a name="en-us_topic_0000001751419248_fig1090119416103"></a>
![](../figures/SIO.png "SIO")

In the figure, the horizontal coordinates of the color blocks correspond to time (ms), and the vertical coordinates correspond to bandwidth values (MB/s).

**Table 1** Field description

|Field|Description|
|--|--|
|dat_rx|Receive bandwidth of the data stream channel|
|dat_tx|Transmit bandwidth of the data stream channel|
|req_rx|Receive bandwidth of the request stream channel|
|req_tx|Transmit bandwidth of the request stream channel|
|rsp_rx|Receive bandwidth of the response stream channel|
|rsp_tx|Transmit bandwidth of the response stream channel|
|snp_rx|Receive bandwidth of the monitor stream channel|
|snp_tx|Transmit bandwidth of the monitor stream channel|
<!-- end id18 -->

<!-- npu="A3,910b" id21 -->
**QoS Data Analysis<a name="en-us_topic_0000001751419248_section7237154131716"></a>**

The **QoS** track in `msprof_*.json` displays the device QoS bandwidth.

Supported products:

<!-- npu="910b" id22 -->
- Atlas A2 products
<!-- end id22 -->
<!-- npu="A3" id23 -->
- Atlas A3 products
<!-- end id23 -->

**Figure 6** QoS OTHERS<a name="en-us_topic_0000001751419248_fig109246157107"></a>
![](../figures/QoS-OTHERS.png "QoS-OTHERS")

In the figure, the horizontal coordinates of the color blocks correspond to time (ms), and the vertical coordinates correspond to bandwidth values (MB/s).
<!-- end id21 -->

<!-- npu="910b,310p" id24 -->
**MC<sup>2</sup> for Computation and Communication Operator Fusion<a name="en-us_topic_0000001751419248_section10665117313"></a>**

Supported products:

<!-- npu="310p" id25 -->
- Atlas Inference products
<!-- end id25 -->
<!-- npu="910b" id26 -->
- Atlas A2 products
<!-- end id26 -->

This section applies to scenarios where computation and communication operators are fused.

MC<sup>2</sup> (Matrix Computation & Communication) is a collective term for a series of fused computation-communication operators in CANN. By fusing traditionally serial communication and compute operators, MC<sup>2</sup> fuses traditionally serial communication and compute operators and uses Tiling to partition operations into multiple rounds. This creates pipeline parallelism across rounds, effectively overlapping communication overhead to enhance overall execution performance.

Specific operators are generally named by concatenating the original computation and communication operator names in their order of dependency. For example, the `AllgatherMatmul` fused operator represents the integration of the communication operator `Allgather` and the compute operator `Matmul`, where `Matmul` depends on the output of `Allgather`.

`commTurn` (communication rounds): The number of tiles partitioned by the fused operator. This value is typically calculated as the total data size divided by the data volume per communication.

In the MC<sup>2</sup> implementation, two operators are loaded onto the computation and communication streams, respectively. These two operators collaborate internally to achieve pipeline parallelism.

- The operator name on the computation stream corresponds to the name of the fused operator, such as `AllgatherMatmul`.
- The operator name on the communication stream follows the format of *fused operator name* + **Aicpu**, such as `AllgatherMatmulAicpu`.

The communication operator executes in multiple rounds according to the tiles partitioned by the fused operator. In each round, the communication operator performs collective communication algorithms based on parameters provided by the compute operator, orchestrates specific tasks, and delivers the tasks to the hardware. Then, it waits for the execution to complete and notifies the computation side of the results.

> [!NOTE]
>
> - Fused MC² is not supported in communication API scenarios. Communication API scenarios include low-bit communication MatmulAllReduce operators and custom MC² operators that use communication APIs.
> - The Communication section of Timeline presents only Level0 data.

The following example shows the MC<sup>2</sup> profile data results.

**Figure 7** MC²<a name="en-us_topic_0000001751419248_fig16795116316"></a>
![](../figures/MC.png "MC")

[Figure 7](#en-us_topic_0000001751419248_fig16795116316) shows the timeline information of the fused operator `MatmulAllReduceAddRmsNormAicpu`. [Table 2](#en-us_topic_0000001751419248_table137165193119) describes the meaning of each internal phase.

**Table 2** Field Description<a name="en-us_topic_0000001751419248_table137165193119"></a>

|Field|Description|
|--|--|
|StartServer|KFC initialization time|
|TaskWaitRequest|Time spent waiting for the compute operator to deliver communication parameters|
|TaskOrchestration|Time for the communication operator to execute the collective communication algorithm and orchestrate execution tasks|
|TaskLaunch|Time required for task delivery|
|TaskExecute|Time spent waiting for hardware task completion|
|Finalize|KFC finalization process|
<!-- end id24 -->

<!-- npu="A3,910b" id27 -->
**Voltage Data Analysis<a name="en-us_topic_0000001751419248_section5199345010"></a>**

The **Voltage Info** track in `msprof_*.json` displays the device voltage transformation information.

Supported products:

<!-- npu="910b" id28 -->
- Atlas A2 products
<!-- end id28 -->
<!-- npu="A3" id29 -->
- Atlas A3 products
<!-- end id29 -->

The following example shows the voltage transformation characteristic curve.

**Figure 8** Voltage Data Analysis<a name="en-us_topic_0000001751419248_fig12628420171"></a>
![](../figures/voltage_data_analysis.png "Voltage data analysis")

[Figure 8](#en-us_topic_0000001751419248_fig12628420171) shows the voltage transformation characteristic curve. In the figure, the horizontal coordinates of the color blocks correspond to time (ms), and the vertical coordinates correspond to voltage values (mV). [Table 3](#en-us_topic_0000001751419248_table21964325014) describes the fields.

**Table 3** Field description<a name="en-us_topic_0000001751419248_table21964325014"></a>

|Field|Description|
|--|--|
|Aicore Voltage(mV)|AI Core voltage (mV)|
|Bus Voltage(mV)|Interconnect bus voltage (mV)|

<!-- end id27 -->
<!-- npu="950" id7 -->
**DPU Data Analysis<a name="en-us_topic_0000001751419248_section5199345011"></a>**

The **DPU** track in `msprof_*.json` displays the execution time of operators under DPU.

Supported Products:

- 950PR&950DT products

**Table 4** Field description<a name="en-us_topic_0000001751419248_table21964325015"></a>

| Field                | Description                                                    |
| ---------------------- | ------------------------------------------------------------ |
| Thread Id              | Thread ID.                                                    |
| Physic Stream Id       | Physical stream ID.                                                  |
| Task Id                | Task ID.                                              |
| OP Type                | Operator type.                                                  |
| AICPU Device Id       | ID of the associated AICPU device.                                  |
| AICPU Task Id         | ID of the associated AICPU task.                              |
| Plane Id               | Network plane ID                                                |
| Notify Id              | ID for which the collective communication task waits.                                      |
| Src Rank               | Source rank.                                                    |
| Dst Rank               | Destination rank.<br>For 950PR&950DT products, local on-chip operations display the same value as the src rank.<br>For other products, if this field displays 4294967295, it indicates a local on-chip operation. |
| Transport Type         | Transmission type. Valid values include: `LOCAL`, `SDMA`, `RDMA`, `UB`, and `RoCE`.             |
| Size(Byte)             | Data size (bytes). For `notify` tasks, this field is invalid and is populated with `0`.  |
| Bandwidth(GB/s)        | Bandwidth (GB/s).                                        |
| Data Type              | Data format.                                                  |
| Link Type              | Link type. Valid values include: `HCCS`, `PCIE`, `RoCE`, `UBoE`, `SIO`, `HCCS_SW`, `STANDARD_ROCE`, `UB`, and `ON_CHIP`.|
| Rdma Type              | RDMA type. Valid values include: `RDMASendNotify` and `RDMASendPayload`.         |
<!-- end id7 -->

<!-- npu="950" id8 -->
**Fusion Task Data Analysis<a name="en-us_topic_0000001751419248_section5199345011"></a>**

The **Fusion Task** track in `msprof_*.json` displays the fusion task data.

Supported Products:

- 950PR&950DT products

**Figure 9**  fusion_task<a name="en-us_topic_0000001751419248_fig12628420371"></a>
![](../figures/fusion_task.png "fusion_task")

**Table 5** Field description<a name="en-us_topic_0000001751419248_table21964325115"></a>

| Field          | Description                                                    |
| ---------------- | ------------------------------------------------------------ |
| task_id          | ID of the fusion task.                                            |
| acc_id           | Accelerator ID.                                                  |
| task_type        | Type of the accelerator that executes the task. For a fusion task, the value is fixed to `FUSION`. If `task_time` is set to `l0`, this field is not collected and `N/A` is displayed.|
| fusion_task_type | Type of the accelerator for a fusion subtask. Valid values include: AICORE, AIVECTORCORE, and AICPU. If `task_time` is set to `l0`, this field is not collected and `N/A` is displayed.|
<!-- end id8 -->

<!-- npu="950" id9 -->
**SIMT Data Analysis<a name="en-us_topic_0000001751419248_section5199345011"></a>**

Some operators on the **Ascend Hardware** track in `msprof_*.json` are SIMT operators. The thread hierarchy of the SIMT programming model is represented by the **Grid Dim** and **Block Dim** fields.

Supported products:

- 950PR&950DT products

**Table 6** Field description<a name="en-us_topic_0000001751419248_table21964325015"></a>

| Field          | Description                                                    |
| ---------------- | ------------------------------------------------------------ |
| Model ID         | Model ID.                                                    |
| Task Type        | Type of the accelerator that executes the task. For a SIMT operator, the value is fixed to `AI_VECTOR_CORE`. If `task_time` is set to `l0`, this field is not collected and `N/A` is displayed.|
| Physic Stream Id | Physical stream ID.                                                  |
| Task Id          | Task ID.                                              |
| Batch Id         | Batch ID of the corresponding task.                                        |
| Subtask Id       | Subtask ID of the corresponding task.                                      |
| connection_id    | ID of the connection between a CANN API and an NPU operator when the former is delivered to the latter.                    |
| Grid Dim         | Number of enabled thread blocks in the thread block grid of the SIMT programming model. An AI Vector (AIV) core executes only one thread block task at a time.|
| Block Dim        | Number of enabled threads in a thread block of the Single-Instruction Multiple-Threads (SIMT) model. A maximum of 2048 threads can be enabled in a thread block.|
<!-- end id9 -->

<!-- npu="950,A3,910b" id10 -->
**Ascend Hardware Collection Interval<a name="en-us_topic_0000001751419248_section5199345021"></a>**

Supported products:

<!-- npu="910b" id30 -->
- Atlas A2 products
<!-- end id30 -->
<!-- npu="A3" id31 -->
- Atlas A3 products
<!-- end id31 -->
<!-- npu="950" id32 -->
- 950PR&950DT products
<!-- end id32 -->

**Figure 10**  Ascend Hardware sampling interval<a name="en-us_topic_0000001751419248_fig12628420271"></a>
![](../figures/ascend_hardware_sampling_interval.png "ascend_hardware_sampling_interval")

As shown in [Figure 10](#en-us_topic_0000001751419248_fig12628420271), when `MEM_WAIT_VALUE` or `CAPTURE_WAIT` occurs on the Ascend Hardware track, a blank gap appears in the subsequent timeline. This gap comprises two parts:

- First, profiling is automatically disabled to reduce the volume of profile data collected. During this period, `MEM_WAIT_VALUE` or `CAPTURE_WAIT` is repeatedly executed, so only the first few records are retained.
- Second, the period from the occurrence of `MEM_WRITE_VALUE` or `CAPTURE_RECORD` to the resumption of normal operator data collection represents the time spent on restarting profiling. This gap has no performance analysis significance and does not exist during normal execution when profiling is disabled.
<!-- end id10 -->

#### op_summary (Operator Details)<a name="en-us_TOPIC_0000002477303242"></a>

The AI Core, AI Vector Core, and AICPU operator summary data does not contain timeline information. The summary information is aggregated in `op_summary_*.csv` to record statistics on specific details and durations of operators.

**Supported Products<a name="en-us_topic_0000001686107246_section5889102116569"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Supported
<!-- end id6 -->

**`op_summary_*.csv` File<a name="en-us_topic_0000001686107246_section1214520215155"></a>**

The following example shows the content format of `op_summary_*.csv`.

**Figure 1**  op_summary (example only)<a name="en-us_topic_0000001686107246_fig1265041210717"></a>
![](../figures/op_summary_(example_only).png "op_summary (example only)")

The **Task Duration** field specifies the operator duration. You can sort operators by **Task Duration** to identify time-consuming operators, or sort them by **Task Type** to view the time-consuming operators executed on the AI Core or AICPU.

> [!NOTE]
>
> - In the field descriptions below, the fields supported by different products vary slightly. Refer to the fields presented in the actual result file.
>
> - When `task_time` is configured as `l0` or off, `op_summary_*.csv` does not present the PMU data of AI Core and AI Vector Core.
>
<!-- npu="A3,910b" id33 -->
> - Atlas A2 products and Atlas A3 products: When the input matrices a and b of a MatMul operator satisfy the following conditions: the inner axis is greater than 1000, the theoretical MAC computation time is greater than 50 us, and the inner axis size is not 516B-aligned, the MatMul is converted into a MIX operator. In this case, the number of MatMul operators in `op_summary.csv` decreases, and the Task Type changes from the original AI_Core to `MIX_AIC`.
<!-- end id33 -->
>
> - For some operators, the execution time is too long, causing the metric-related data to be inaccurate and no longer meaningful. Such data is uniformly set to `N/A` and is not presented.
>
> - Because operators with the Task Type of communication typically contain a series of communication tasks, and each communication task has its own identifiers such as Task ID and Stream ID, these are not displayed here. Therefore, the Task ID and Stream ID of such operators are `N/A`.
>
> - When the Input Shapes of an operator is empty, that is, presented in the "; ; ; ;" format, it indicates that the current input is a scalar, where ";" is the delimiter for each dimension. The same applies to the output dimensions of the operator.
>
> - The tool detects operator overflow. If operator overflow is found, the following alarm is displayed, indicating that the computation result of the operator is unreliable.
>
>   **Figure 2**  Operator overflow alarm<a name="en-us_topic_0000001686107246_fig144168454163"></a>
> ![](../figures/operator_overflow_alarm.png "Operator overflow alarm")

The content of the `op_summary_*.csv` file varies depending on the msProf collection parameters used. The complete fields are as follows.

**Table 1** Common fields

|Field|Description|
|--|--|
|Device_id|Device ID.|
|Model Name|Model name. It may be left empty if the value is not provided in the collected data. (This field is not displayed by default or in single-operator scenarios.)|
|Model ID|Model ID.|
|Task ID|Task ID.|
|Stream ID|Stream ID of the task.|
|Infer ID|Inference iteration ID. (This field is not displayed by default or in single-operator scenarios.)|
|Op Name|Operator name.|
|OP Type|Operator type. If `task_time` is set to `l0`, this field is not collected and `N/A` is displayed.|
|OP State|Dynamic and static information about an operator. The value `dynamic` indicates a dynamic operator, and the value `static` indicates a static operator. Communication operators do not have this state, so `N/A` is displayed. This field is reported only when `--task-time` is `l1`. If `--task-time` is `l0`, `N/A` is displayed.|
|Task Type|Type of the accelerator that executes the task. Valid values include: `AI_CORE`, `AI_VECTOR_CORE`, `AI_CPU, CCU`, and `DPU`. If `task_time` is set to `l0`, this field is not collected and `N/A` is displayed.|
|Task Start Time(us)|Task start time (μs).|
|Task Duration(us)|Task duration, including the time spent scheduling the task to the accelerator, execution time on the accelerator, and the completion response time (μs).|
|Task Wait Time(us)|The time interval between the end of the previous task and the start of the current task (μs).|
|Block Num|Number of task blocks, which corresponds to the number of cores used during task execution. If `task_time` is set to `l0`, this field is not collected and `0` is displayed.|
|HF32 Eligible|Indicates whether the HF32 precision flag is enabled. `YES` indicates enabled, while `NO` indicates disabled. This field is reported only when `--task-time=l1`. It displays as `N/A` when `--task-time=l0`.|
|Mix Block Num|Some operators are executed simultaneously on both the AI Core and Vector Core. The block number for the primary accelerator is specified in the `Block Num` field, and the block number for the secondary accelerator is specified in this field. If `task_time` is set to `l0`, this field is not collected and `N/A` is displayed.|
|Input Shapes|Input shape of the operator. If `task_time` is set to `l0`, this field is not collected and `N/A` is displayed.|
|Input Data Types|Input data type of the operator. If `task_time` is set to `l0`, this field is not collected and `N/A` is displayed.|
|Input Formats|Input format of the operator. If `task_time` is set to `l0`, this field is not collected and `N/A` is displayed.|
|Output Shapes|Output shape of the operator. If `task_time` is set to `l0`, this field is not collected and `N/A` is displayed.|
|Output Data Types|Output data type of the operator. If `task_time` is set to `l0`, this field is not collected and `N/A` is displayed.|
|Output Formats|Output format of the operator. If `task_time` is set to `l0`, this field is not collected and `N/A` is displayed.|
|Context ID|Context ID, which identifies a small operator of a subtask. If no small operator exists, `N/A` is displayed.|
|aiv_time(us)|Theoretical execution duration of a task on the AI Vector Core when all blocks are scheduled simultaneously and each block has an equal execution duration (μs). Typically, the scheduling start time varies slightly across different blocks. Therefore, the value of this field is slightly less than the actual task execution time on the AI Vector Core. The field is populated when `--task-time` is set to `l1` and `--aic-mode` is set to `task-based`.|
|aicore_time(us)|Theoretical execution time of the Task on the AI Core when all Blocks are scheduled simultaneously and each Block has the same execution duration, in us. Generally, different Blocks start scheduling at slightly different times, so the value of this field is slightly less than the actual execution time of the Task on the AI Core.<br>This data is inaccurate and not recommended for reference when the AI Core frequency changes (for example, during manual frequency adjustment, dynamic frequency adjustment when power consumption exceeds the threshold, and on Atlas 300V/Atlas 300I Pro products).<br>For the specific frequency change points of Atlas 200I/500 A2 inference products, Atlas A2 products, Atlas A3 products, and 950PR&950DT products, see [Viewing the AI Core Frequency](#en-us_topic_0000001751419248_section9194165318231).<br>Generated when --task-time=l1 and --aic-mode=task-based are set.|
|total_cycles|Total number of cycles executed by the Task on the AI Core, accumulated from the execution cycle counts of all Blocks.<br>Generated when --task-time=l1 and --aic-mode=task-based are set.<br>For Atlas 200I/500 A2 inference products, Atlas A2 products, Atlas A3 products, and 950PR&950DT products, this field is split into aic_total_cycles (total number of cycles executed by the Task on the AI Cube Core) and aiv_total_cycles (total number of cycles executed by the Task on the AI Vector Core).|
|Register value|Value of the custom register whose data is to be collected. This field is determined by custom registers specified in the `--aic-metrics` option.|

The following fields are generated when `--task-time` is set to `l1` and `--aic-mode` is set to `task-based`. When `--task-time` is set to `l0`, these fields are not collected and `N/A` is displayed. The content of the generated data is determined by the value of the `--aic-metrics` option.

**Table 2** Field description (PipeUtilization)

|Field|Description|
|--|--|
|*_vec_time(us)|Execution time of vec-type instructions (vector operation instructions), in us. Atlas 200I/500 A2 inference products do not support this field, and the default value N/A is assigned.|
|*_vec_ratio|Ratio of the cycle count of vec-type instructions (vector operation instructions) to the total cycle count. Atlas 200I/500 A2 inference products do not support this field, and the default value N/A is assigned.|
|*_mac_time(us)|Time taken to execute Cube instructions (μs).|
|*_mac_ratio|Ratio of cycles taken to execute Cube instructions to the total cycles.|
|*_scalar_time(us)|Time taken to execute Scalar instructions (μs).|
|*_scalar_ratio|Ratio of cycles taken to execute Scalar instructions to the total cycles.|
|aic_fixpipe_time(us)|Execution time of fixpipe-type instructions (L0C->OUT/L1 data movement instructions), in us. Atlas 200I/500 A2 inference products, Atlas training products, and Atlas inference products do not support this field.|
|aic_fixpipe_ratio|Ratio of the cycle count of fixpipe-type instructions (L0C->OUT/L1 data movement instructions) to the total cycle count. Atlas 200I/500 A2 inference products, Atlas training products, and Atlas inference products do not support this field.|
|*_mte1_time(us)|Time taken to execute MTE1 instructions (L1-to-L0A/L0B transfer) (μs).|
|*_mte1_ratio|Ratio of cycles taken to execute MTE1 instructions (L1-to-L0A/L0B transfer) to the total cycles.|
|*_mte2_time(us)|Time taken to execute MTE2 instructions (DDR-to-AI Core transfer) (μs).|
|*_mte2_ratio|Ratio of cycles taken to execute MTE2 instructions (DDR-to-AI Core transfer) to the total cycles.|
|*_mte3_time(us)|Time taken to execute MTE3 instructions (AI Core-to-DDR transfer) (μs).|
|*_mte3_ratio|Ratio of cycles taken to execute MTE3 instructions (AI Core-to-DDR transfer) to the total cycles.|
|*_icache_miss_rate|iCache is the L2 cache dedicated to instructions. A high `icache_miss_rate` value indicates low instruction-read efficiency for the AI Core.|
|memory_bound|Memory bound used to identify memory bottlenecks during AI Core operator execution. It is calculated as: `mte2_ratio/max(mac_ratio, vec_ratio)`. A value less than 1 indicates no memory bottleneck. A value greater than 1 indicates that the AI Core spends most of its task execution time on memory transfers rather than computation. Higher values signify more severe memory bottlenecks.|
|cube_utilization(%)|Utilization of cube operators, indicating whether the number of operations performed by cube operators per unit time reaches the theoretical upper limit. The closer to 100%, the closer to the theoretical upper limit. Calculation formula: `cube_utilization = total_cycles / (freq * core_num * task_duration)`.|

> [!NOTE]
>
> For some products, specific fields in this table use an asterisk (`*`) prefix to represent `aic` or `aiv`, indicating that the data reflects execution results on the Cube Core or Vector Core, respectively.

**Table 3** Field description (ArithmeticUtilization)

|Field|Description|
|--|--|
| *_mac_fp16_ratio  | Occupancy ratio of cube fp16 instruction cycles in total cycles. 950PR&950DT products support only aic_mac_fp16_ratio. |
| *_mac_int8_ratio  | Occupancy ratio of cube int8 instruction cycles in total cycles. 950PR&950DT products support only aic_mac_int8_ratio. |
| *_vec_fp32_ratio  | Occupancy ratio of vec fp32 instruction cycles in total cycles. Atlas 200I/500 A2 inference products do not support this field and default to N/A. 950PR&950DT products do not support this field. |
| *_vec_fp16_ratio  | Occupancy ratio of vec fp16 instruction cycles in total cycles. 950PR&950DT products do not support this field. |
| *_vec_int32_ratio | Occupancy ratio of vec int32 instruction cycles in total cycles. Atlas 200I/500 A2 inference products do not support this field and default to N/A. 950PR&950DT products do not support this field. |
| *_vec_misc_ratio  | Occupancy ratio of vec misc instruction cycles in total cycles. Atlas 200I/500 A2 inference products do not support this field and default to N/A. 950PR&950DT products do not support this field. |
| *_cube_fops       | Number of cube-type floating-point operations, that is, the computational workload, which can be used to measure the complexity of an algorithm/model. Here, fops stands for floating point operations, abbreviated as FLOPs. 950PR&950DT products support only aic_cube_fops. |
| *_vector_fops     | Number of vector-type floating-point operations, that is, the computational workload, which can be used to measure the complexity of an algorithm/model. Here, fops stands for floating point operations, abbreviated as FLOPs. 950PR&950DT products do not support this field. |

> [!NOTE]
>
> For some products, specific fields in this table use an asterisk (`*`) prefix to represent `aic` or `aiv`, indicating that the data reflects execution results on the Cube Core or Vector Core, respectively.

**Table 4** Field description (Memory)

|Field|Description|
|--|--|
|*_ub_read_bw(GB/s)|UB read bandwidth rate, in GB/s. The Atlas 200I/500 A2 inference products do not support this field, and the default value N/A is given.|
|*_ub_write_bw(GB/s)|UB write bandwidth rate, in GB/s. The Atlas 200I/500 A2 inference products do not support this field, and the default value N/A is given.|
|*_l1_read_bw(GB/s)|L1 read bandwidth (GB/s).|
|*_l1_write_bw(GB/s)|L1 write bandwidth (GB/s).|
|*_l2_read_bw|L2 read bandwidth rate, in GB/s. The 950PR&950DT products do not support this field.|
|*_l2_write_bw|L2 write bandwidth rate, in GB/s. The Atlas 200I/500 A2 inference products do not support this field, and the default value N/A is given. The 950PR&950DT products do not support this field.|
|*_main_mem_read_bw(GB/s)|Main memory read bandwidth (GB/s).|
|*_main_mem_write_bw(GB/s)|Main memory write bandwidth rate, in GB/s. The Atlas 200I/500 A2 inference products do not support this field, and the default value N/A is given.|

> [!NOTE]
>
> For some products, specific fields in this table use an asterisk (`*`) prefix to represent `aic` or `aiv`, indicating that the data reflects execution results on the Cube Core or Vector Core, respectively.

**Table 5** Field description (MemoryL0)

|Field|Description|
|--|--|
|*_l0a_read_bw(GB/s)|l0a read bandwidth (GB/s).|
|*_l0a_write_bw(GB/s)|l0a write bandwidth (GB/s).|
|*_l0b_read_bw(GB/s)|l0b read bandwidth (GB/s).|
|*_l0b_write_bw(GB/s)|l0b write bandwidth (GB/s).|
|*_l0c_read_bw(GB/s)|Bandwidth for Vector to read data from L0C (GB/s).|
|*_l0c_write_bw(GB/s)|Bandwidth rate at which vectors are written to L0C, in GB/s. This field is not supported by 950PR&950DT products.|
|*_l0c_read_bw_cube(GB/s)|Bandwidth for Cube to read data from L0C (GB/s).|
|*_l0c_write_bw_cube(GB/s)|Bandwidth for Cube to write data to L0C (GB/s).|

> [!NOTE]
>
> - During the collection of `MemoryL0` performance metrics for the AI Vector Core, the collected data will always be `0`.
> - For some products, specific fields in this table use an asterisk (`*`) prefix to represent `aic` or `aiv`, indicating that the data reflects execution results on the Cube Core or Vector Core, respectively.

**Table 6** Field description (MemoryUB)

|Field|Description|
|--|--|
|*_ub_read_bw_vector(GB/s)|Bandwidth for Vector to read data from UB (GB/s).|
|*_ub_write_bw_vector(GB/s)|Bandwidth for Vector to write data to UB (GB/s).|
|*_ub_read_bw_scalar(GB/s)|Bandwidth for Scalar to read data from UB (GB/s).|
|*_ub_write_bw_scalar(GB/s)|Bandwidth for Scalar to write data to UB (GB/s).|
|*_ub_fixp2ub_write_bw(GB/s)|Bandwidth rate at which the vector fixpipe writes to UB (excluding UB backpressure), in GB/s. This field is supported only by 950PR&950DT products.|

> [!NOTE]
>
> For some products, specific fields in this table use an asterisk (`*`) prefix to represent `aic` or `aiv`, indicating that the data reflects execution results on the Cube Core or Vector Core, respectively.

**Table 7** Field description (ResourceConflictRatio)

|Field|Description|
|--|--|
|*_vec_bankgroup_cflt_ratio|Ratio of execution cycles of vec_bankgroup_stall_cycles type instructions to the total cycles. Bankgroup conflicts occur because the block stride value of vector instructions is set unreasonably. The Atlas 200I/500 A2 inference products do not support this field, and the default value N/A is assigned. The 950PR&950DT products do not support this field.|
|*_vec_bank_cflt_ratio|Ratio of execution cycles of vec_bank_stall_cycles type instructions to the total cycles. Bank conflicts occur because the read/write pointer addresses of vector instruction operands are unreasonable. The Atlas 200I/500 A2 inference products do not support this field, and the default value N/A is assigned.|
|*_vec_resc_cflt_ratio|Ratio of execution cycles of vec_resc_cflt_ratio type instructions to the total cycles. When an operator involves multiple compute units, concurrent scheduling of multiple units should be ensured as much as possible. When a compute unit is executing computation but the operator logic still dispatches instructions to that unit, the overall computing power is not fully utilized. The Atlas 200I/500 A2 inference products do not support this field, and the default value N/A is assigned.|

> [!NOTE]
>
> For some products, specific fields in this table use an asterisk (`*`) prefix to represent `aic` or `aiv`, indicating that the data reflects execution results on the Cube Core or Vector Core, respectively.

<!-- npu="A3,910b" id34 -->
**Table 8** Field description (MemoryAccess)

|Field|Description|
|--|--|
|*_read_main_memory_datas(KB)|Amount of data read from the on-chip memory (KB)|
|*_write_main_memory_datas(KB)|Amount of data written to the on-chip memory (KB)|
|*_GM_to_L1_datas(KB)|Amount of data transferred from GM to L1 (KB)|
|*_L0C_to_L1_datas(KB)|Amount of data transferred from L0C to L1 (KB)|
|*_L0C_to_GM_datas(KB)|Amount of data transferred from L0C to GM (KB)|
|*_GM_to_UB_datas(KB)|Amount of data transferred from GM to UB (KB)|
|*_UB_to_GM_datas(KB)|Amount of data transferred from UB to GM (KB)|

> [!NOTE]
>
> The asterisk (`*`) prefix in the preceding table represents `aic` or `aiv`, indicating that the data reflects execution results on the Cube Core or Vector Core, respectively.
>
> Supported Products:
>
<!-- npu="910b" id35 -->
> - Atlas A2 products
<!-- end id35 -->
<!-- npu="A3" id36 -->
> - Atlas A3 products
<!-- end id36 -->
<!-- end id34 -->

<!-- npu="950,A3,910b,310b" id11 -->
**Table 9** Field description (L2Cache)

| Field                         | Description                                                    |
| ------------------------------- | ------------------------------------------------------------ |
| `*_write_cache_hit`             | Number of write cache hits. This field is not supported by 950PR&950DT products.   |
| `*_write_cache_miss_allocate`   | Number of times the cache is reallocated after a write cache miss. This field is not supported by 950PR&950DT products. |
| `*_r*_read_cache_hit`           | Number of read cache hits on the r* channel. This field is not supported by 950PR&950DT products. |
| `*_r*_read_cache_miss_allocate` | Number of times the cache is reallocated after a read cache miss on the r* channel. This field is not supported by 950PR&950DT products. |
| `*_read_local_l2_hit`           | Number of read cache hits. This field is supported only by 950PR&950DT products.   |
| `*_read_local_l2_miss`          | Number of read cache misses. This field is supported only by 950PR&950DT products.     |
| `*_read_local_l2_victim`        | Number of times a read cache miss triggers eviction of data from the cache. This field is supported only by 950PR&950DT products. |
| `*_write_local_l2_hit`          | Number of write cache hits. This field is supported only by 950PR&950DT products.   |
| `*_write_local_l2_miss`         | Number of write cache misses. This field is supported only by 950PR&950DT products.     |
| `*_write_local_l2_victim`       | Number of times a write cache miss triggers eviction of data from the cache. This field is supported only by 950PR&950DT products. |

> [!NOTE]
>
> - The L2 cache hit rate is calculated as follows: Hits/(Hits + Misses). For example: `*_write_cache_hit / (*_write_cache_hit + *_write_cache_miss_allocate)`. Other hit rates in this table are calculated using the same logic.
> - For some products, specific fields in this table use an asterisk (`*`) prefix to represent `aic` or `aiv`, indicating that the data reflects execution results on the Cube Core or Vector Core, respectively.

Supported Products:

<!-- npu="910b" id37 -->
- Atlas A2 products
<!-- end id37 -->
<!-- npu="A3" id38 -->
- Atlas A3 products
<!-- end id38 -->
<!-- npu="950" id39 -->
- 950PR&950DT products
<!-- end id39 -->
<!-- npu="310b" id40 -->
- Atlas 200I/500 A2 inference products
<!-- end id40 -->
<!-- end id11 -->

<!-- npu="310b" id41 -->
**Table 10** Field description (PipelineExecuteUtilization)

|Field|Description|
|--|--|
|vec_exe_time(us)|Time taken to execute Vector instructions (μs).|
|vec_exe_ratio|Ratio of cycles consumed by vec-type instructions (vector operation instructions) to the total cycles. Atlas 200I/500 A2 inference products do not support this field, and the default value N/A is assigned.|
|mac_exe_time(us)|Time taken to execute Cube instructions (fp16 and s16) (μs).|
|mac_exe_ratio|Ratio of cycles taken to execute Cube instructions (fp16 and s16) to the total cycles.|
|scalar_exe_time(us)|Time taken to execute Scalar instructions (μs).|
|scalar_exe_ratio|Ratio of cycles taken to execute Scalar instructions to the total cycles.|
|mte1_exe_time(us)|Time taken to execute MTE1 instructions (L1-to-L0A/L0B transfer) (μs).|
|mte1_exe_ratio|Ratio of cycles taken to execute MTE1 instructions (L1-to-L0A/L0B transfer) to the total cycles.|
|mte2_exe_time(us)|Time taken to execute MTE2 instructions (DDR-to-AI Core transfer) (μs).|
|mte2_exe_ratio|Ratio of cycles taken to execute MTE2 instructions (DDR-to-AI Core transfer) to the total cycles.|
|mte3_exe_time(us)|Time taken to execute MTE3 instructions (AI Core-to-DDR transfer) (μs).|
|mte3_exe_ratio|Ratio of cycles taken to execute MTE3 instructions (AI Core-to-DDR transfer) to the total cycles.|
|fixpipe_exe_time(us)|Time taken to execute fixpipe instructions (L0C-to-OUT/L1 transfer) (μs).|
|fixpipe_exe_ratio|Ratio of cycles taken to execute fixpipe instructions (L0C-to-OUT/L1 transfer) to the total cycles.|
|memory_bound|Memory bound used to identify memory bottlenecks during AI Core operator execution. It is calculated as: `mte2_ratio/max(mac_ratio, vec_ratio)`. A value less than 1 indicates no memory bottleneck. A value greater than 1 indicates that the AI Core spends most of its task execution time on memory transfers rather than computation. Higher values signify more severe memory bottlenecks.|
|cube_utilization(%)|Utilization of cube operators, indicating whether the number of operations performed by cube operators per unit time reaches the theoretical upper limit. The closer the value is to 100%, the closer it is to the theoretical upper limit. Calculation formula: `cube_utilization = total_cycles / (freq * core_num * task_duration)`.|

Supported Products: Atlas 200I/500 A2 inference products
<!-- end id41 -->

#### op_statistic (Operator Call Counts and Durations)<a name="en-us_TOPIC_0000002509383189"></a>

Statistics about the AI Core and AICPU operator call counts and durations do not contain timeline information. The summary information is aggregated in `op_statistic_*.csv`.

**Supported Products<a name="en-us_topic_0000001686266978_section5889102116569"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Supported
<!-- end id6 -->

**Data Description for the `op_statistic_*.csv` File<a name="en-us_topic_0000001686266978_section142961814104116"></a>**

Analyzes the total durations and call counts for each operator type. This helps identify operators that consume excessive time and assess their potential for optimization.

**Figure 1**  op_statistic_*.csv<a name="en-us_topic_0000001686266978_fig1654182131816"></a>
![](../figures/op_statistic_-csv.png "op_statistic_-csv")

**Table 1** Field description

|Field|Description|
|--|--|
|Device_id|Device ID.|
|Model Name|Model name. It may be left empty if the value is not provided in the collected data. (This field is not displayed by default or in single-operator scenarios.)|
|OP Type|Operator type.|
|Core Type|Core type, including `AI_CORE`, `AI_VECTOR_CORE`, and `AI_CPU`.|
|Count|Number of operator calls.|
|Total Time(us)|Total duration of the operator calls (μs).|
|Avg Time(us), Min Time(us), Max Time(us)|Average, minimum, and maximum durations of the operator calls (μs).|
|Ratio(%)|Percentage of total duration for the operator type in the corresponding model.|

#### api_statistic (API Duration Statistics)<a name="en-us_TOPIC_0000002477303240"></a>

Timeline information of API duration statistics is displayed on the **CANN** track in `msprof_*.json`. The summary information is aggregated in `api_statistic_*.csv` to provide execution duration statistics for CANN APIs across layers such as **AscendCL**, **Runtime**, **Node**, **Model**, and **Communication**.

- **AscendCL**: AscendCL APIs (a C-language API library for developing deep neural network applications on the Ascend platform)
- **Runtime**: CANN runtime APIs
- **Node**: CANN operators
- **Model**: model information used for internal analysis (can be ignored)
- **Communication**: collective communication operators

**Supported Products<a name="en-us_topic_0000001656264690_section5889102116569"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas Inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas Training products: Supported
<!-- end id6 -->

**CANN Track in msprof_*.json<a name="en-us_topic_0000001656264690_section344219426541"></a>**

The CANN track in `msprof_*.json` primarily displays the duration of APIs executed in the current thread, as shown in the following figure.

**Figure 1**  CANN track data<a name="en-us_topic_0000001656264690_fig191420493165"></a>
![](../figures/CANN_track.png "CANN-track data")

The timeline color blocks in the figure allow you to identify time-consuming APIs. You can click a block to select an API and view its details, as shown in the following table.

**Table 1** Field description

|Field|Description|
|--|--|
|Title|Name of the selected API.|
|Start|Start timestamp on the timeline, which is automatically aligned by `chrome://tracing` (ms).|
|Wall Duration|Duration of the current API call (ms).|
|Self Time|Execution duration of the current API (ms).|
|Mode|AscendCL API type, which can be `ACL_OP` (single-operator model API), `ACL_MODEL` (model API), and `ACL_RTS` (runtime API).|
|level|Layer of the API (current layer: **AscendCL**).|

**`api_statistic_*.csv` File<a name="en-us_topic_0000001656264690_section11622953115117"></a>**

The following example shows the content format of `api_statistic_*.csv`.

**Figure 2**  api_statistic_*.csv<a name="en-us_topic_0000001656264690_fig881322061712"></a>
![](../figures/api_statistic_-csv.png "api_statistic_-csv")

The preceding figure is sorted by the **Time** column in descending order to identify the top N most time-consuming operators. You can also evaluate operator stability or identify calls with long durations by analyzing the maximum, minimum, average, and variance data. For example, a smaller variance indicates more stable operator execution. The closer the maximum and minimum values are to the average (without significant outliers), the more stable the operator performance.

**Table 2** Field description

|Field|Description|
|--|--|
|Device_id|Device ID (displayed as `host` for host-side data)|
|Level|Layer to which the API belongs|
|API Name|API name|
|Time(us)|Total duration (μs)|
|Count|Number of calls|
|Avg(us)|Average duration (μs)|
|Min(us)|Minimum duration (μs)|
|Max(us)|Maximum duration (μs)|
|Variance|Duration variance|

#### msproftx Data Description<a name="en-us_TOPIC_0000002509383185"></a>

**Supported Products<a name="en-us_topic_0000001798418925_section5889102116569"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas Inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas Training products: Supported
<!-- end id6 -->

**Overview<a name="en-us_topic_0000001798418925_section132087265710"></a>**

msproftx collects profile data output by users and upper-layer framework programs. The data is saved in the `mindstudio_profiler_output` directory.

[Table 1](#en-us_topic_0000001798418925_en-us_topic_0290106133_table972265435020) shows the related data.

**Table 1** Data file description<a name="en-us_topic_0000001798418925_en-us_topic_0290106133_table972265435020"></a>

|File|Description|
|--|--|
|msprof_*.json|Timeline summary data. For details, see [msproftx Timeline Summary Data](#en-us_topic_0000001798418925_section5704032072).|
|msprof_tx_*.json|msproftx timeline data. It is a subset of **msprof_*.json**. For details, see [msproftx Timeline Data](#en-us_topic_0000001798418925_section12121185651210).|
|msprof_tx_*.csv|msproftx summary data. The collected host msproftx summary data is concatenated by thread to provide an associated display of the profile data. For details, see [msprof_tx Summary Data](#en-us_topic_0000001798418925_section15813213018).|

**msproftx Timeline Summary Data<a name="en-us_topic_0000001798418925_section5704032072"></a>**

The timeline summary data of msproftx is displayed on the upper-layer application tracks of `msprof_*.json`, as shown in [Figure 1](#en-us_topic_0000001798418925_fig322453919307). For details about fields at other tracks and their meanings, see [msProf (Timeline Report)](#en-us_TOPIC_0000002477303238).

**Figure 1** Timeline summary data<a name="en-us_topic_0000001798418925_fig322453919307"></a>
![](../figures/timeline_summary_data.png "Timeline summary data")

**msproftx Timeline Data<a name="en-us_topic_0000001798418925_section12121185651210"></a>**

The timeline data of msproftx is displayed in `msprof_tx_*.json`, as shown in the following figure.

**Figure 2** msproftx timeline data<a name="en-us_topic_0000001798418925_fig912175631213"></a>
![](../figures/msproftx_timeline_data.png "msproftx timeline data")

As shown in [Figure 2](#en-us_topic_0000001798418925_fig912175631213), the msproftx timeline data is displayed in the following areas:

- Area 1: displays msproftx instrumentation data, which records upper-layer application profile data, including the execution durations of the upper-layer applications.
- Area 2: displays underlying NPU data, which contains the duration records of msproftx instrumentation and delivery to the device.
- Area 3: displays details about each operator and API in a timeline. The details are displayed when you click the timeline.

**Viewing Custom MSTX Resource Names in the Timeline<a name="mstx-resource-names"></a>**

Call the MSTX naming APIs in your application to identify threads and streams by name in the timeline. You can also see when the application named other resources, such as events.

Use versions of MSTX and the profiling tool that support resource naming. For collection with the msprof command, set `--msproftx=on`. For collection with AscendCL, include `ACL_PROF_MSPROFTX` in the `dataTypeConfig` argument to `aclprofCreateConfig`.

Include `mstx/ms_tools_ext.h` in your application and call the following APIs during collection to name an OS thread, a stream, and an event. `threadId` is the thread ID (TID) of the target thread in the current process. `stream` and `event` are valid AscendCL handles.

```cpp
mstxNameOsThreadA(threadId, "input-worker");
mstxNameRtStreamA(stream, "staging-stream");
mstxNameRtStreamA(stream, "input-stream");
mstxNameRtEventA(event, "input-ready");
```

After collection, run the following command to [parse and export the profile data](msprof_parsing_instruct.md#parsing-and-exporting-profile-data). Replace the example path with your collection directory.

```bash
msprof --export=on --output=/home/profiler_data/PROF_XXX --type=text
```

The `--type=text` option exports timeline data in JSON format. In the `mindstudio_profiler_output` directory, open `msprof_*.json` for the full timeline or `msprof_tx_*.json` for the msproftx subset. Table 2 shows how resource names appear in both files.

**Table 2** MSTX naming APIs and their effects on the timeline

|Resource|Naming API|Timeline display|
|--|--|--|
|OS thread|`mstxNameOsThreadA`|Track label of the target host thread|
|Stream|`mstxNameRtStreamA`|Track label of the corresponding NPU stream|
|Category in the default domain|`mstxNameCategoryA`|`MSTX Category: name` mark|
|Category in a specified domain|`mstxDomainNameCategoryA`|`MSTX Category: name` mark|
|Context|`mstxNameRtContextA`|`MSTX Context: name` mark|
|Event|`mstxNameRtEventA`|`MSTX Event: name` mark|
|Device|`mstxNameRtDeviceA`|`MSTX Device: name` mark|

In `chrome://tracing`, click **Load** and open the exported `msprof_tx_*.json` file. [Figure 3](#mstx-track-names) shows data collected on an Ascend 910B2. The labels on the left identify the host thread `input-worker` and NPU stream `input-stream`. On the right, `Copy to NPU` and `Copy to host` are MSTX ranges that the application recorded for data transfers.

Naming a thread or stream only updates its existing tracks in the file. In this example, the application names the same stream `staging-stream` and then `input-stream`. The track displays the last recorded name. Tracks without a unique match keep their default labels.

**Figure 3** Custom thread and stream names<a name="mstx-track-names"></a>

![Host thread input-worker and NPU stream input-stream](../figures/mstx_track_names.png)

Each call that names a category, context, event, or device adds a zero-duration mark to the calling host thread at the time of the call.

Enter `input-ready` in the search box in the upper right and click the right arrow to select the `MSTX Event: input-ready` mark. See **Args** in the details pane below ([Figure 4](#mstx-event-name)). Table 3 describes the corresponding JSON fields.

**Figure 4** Details of an event naming mark<a name="mstx-event-name"></a>

![Name and arguments of the MSTX Event: input-ready mark](../figures/mstx_event_name.png)

**Table 3** Fields in the `args` object of a resource naming mark in JSON

|Field|Type|Description|Example from Figure 4|
|--|--|--|--|
|`event_type`|String|Type of mark. Always `resource_name` for resource naming marks.|`"resource_name"`|
|`resource_type`|String|Type of resource. Possible values are `Category`, `Context`, `Event`, and `Device`.|`"Event"`|
|`resource_name`|String|Name passed to the naming API.|`"input-ready"`|
|`resource_id`|String|Category or device ID, or context or event handle, in decimal notation. Handle values can vary between runs.|`"187650421257336"`|
|`domain_hash`|String|Domain hash in decimal notation. Use it to distinguish categories with the same ID in different domains.|`"6438267842827357177"`|

**msprof_tx Summary Data<a name="en-us_topic_0000001798418925_section15813213018"></a>**

The msprof_tx summary data file is `msprof_tx_*.csv`.

The following example shows the content format of `msprof_tx_*.csv`.

**Figure 5**  msprof_tx summary data<a name="en-us_topic_0000001798418925_fig52151315519"></a>
![](../figures/msprof_tx_summary_data.png "msprof_tx summary data")

**Table 4** Field description

|Field|Description|
|--|--|
|Device_id|Device ID|
|pid|Process ID|
|tid|Thread ID of the selected AscendCL API|
|category|Type of the msproftx profiling process, which is used to identify the profiling content in the msproftx process (reserved, not used currently)|
|event_type|Event type|
|payload_type|Data type of the additional information payload carried in the msproftx profiling process (reserved, not used currently)|
|payload_value|Pointer to the additional information payload carried in the msproftx profiling process (reserved, not used currently)|
|Start_time(us)|Start time of the msproftx profiling process (μs)|
|End_time(us)|End time of the msproftx profiling process (μs)|
|message_type|Character string type carried in the msproftx profiling process (reserved, not used currently)|
|message|Character string description carried in the msproftx profiling process|
|domain|Domain to which the instrumentation data belongs|
|Device Start_time(us)|Start time of the msproftx profiling process on the device (μs)|
|Device End_time(us)|End time of the msproftx profiling process on the device (μs)|

#### `task_time` (Task Scheduling Information)<a name="en-us_TOPIC_0000002509503207"></a>

Timeline information of the task scheduler profile data is displayed on the **Ascend Hardware** track in `msprof_*.json`. The summary information is aggregated in `task_time_*.csv` to help identify the scheduling duration during AI task execution.

**Supported Products<a name="en-us_topic_0000001679380154_section5889102116569"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Supported
<!-- end id6 -->

**Task Scheduler Data in msprof_*.json<a name="en-us_topic_0000001679380154_section11622953115117"></a>**

The task scheduler data in `msprof_*.json` is displayed across various streams on the **Ascend Hardware** track. By recording the execution time of each task across different accelerators, you can intuitively identify bottlenecks in task scheduling.

The following example shows the task scheduler data in `msprof_*.json`.

**Figure 1**  Ascend Hardware<a name="en-us_topic_0000001679380154_fig1264110521453"></a>
![](../figures/Ascend-Hardware.png "Ascend-Hardware")

The following table describes the key fields.

**Table 1** Field description

|Field|Description|
|--|--|
|Title|API name of the selected component.|
|Start|Start timestamp on the timeline, which is automatically aligned by `chrome://tracing` (ms).|
|Wall Duration|Duration of the current API call (ms).|
|Model Id|Model ID.|
|Task Type|Type of the accelerator that executes the task. Valid values include: `AI_CORE`, `AI_VECTOR_CORE`, `AI_CPU, CCU`, and `DPU`.|
|Stream Id|Stream ID of the task. The stream ID under Ascend Hardware is the complete logic stream ID of the task, and the stream ID attribute of each API in the timeline on the right is the physical stream ID of the API.|
|Task Id|Task ID.|
|Batch Id|Number of times that the Task ID changes.|
|Subtask Id|Subtask ID.|
|connection_id|ID of the connection between a CANN API and an NPU operator when the former is delivered to the latter.|
|Receive Time|Time when the device receives information about the memory copy task (μs). This field is displayed only for the `MemcopyAsync` API.|
|Start Time|Time when the memory copy task starts (μs). This field is displayed only for the `MemcopyAsync` API.|
|End Time|Time when the memory copy task ends (μs). This field is displayed only for the `MemcopyAsync` API.|
|size(B)|Size of data copied (bytes). This field is displayed only for the `MemcopyAsync` API.|
|bandwidth(GB/s)|Copy bandwidth (GB/s). This field is displayed only for the `MemcopyAsync` API.|
|operation|Copy type, such as `host to device` or `device to host`. This field is displayed only for the `MemcopyAsync` API.|

**`task_time_*.csv` File<a name="en-us_topic_0000001679380154_section586724384714"></a>**

The following example shows the content format of `task_time_*.csv`.

**Figure 2**  task_time_*.csv<a name="en-us_topic_0000001679380154_fig77617419164"></a>
![](../figures/task_time_-csv.png "task_time_-csv")

By identifying the top-consuming operators in a task, you can determine if an operator is faulty based on its specific implementation.

**Table 2** Field description

|Field|Description|
|--|--|
|Device_id|Device ID|
|kernel_name|Kernel name (`N/A` indicates a non-compute operator)|
|kernel_type|Kernel type, including `KERNEL_AICORE` and `KERNEL_AICPU`|
|stream_id|Stream ID of the task|
|task_id|Task ID|
|task_time(us)|Task duration, including scheduling time to the accelerator, execution time on the accelerator, and response end time (μs)|
|task_start(us)|Task start time (μs)|
|task_stop(us)|Task end time (μs)|

#### step_trace (Iteration Trace Information)<a name="en-us_TOPIC_0000002477463224"></a>

Timeline information of the iteration trace data is displayed in `step_trace_*.json`. The summary information is aggregated in `step_trace_*.csv` to help identify time-consuming iterations.

This profile data file does not exist in single-operator scenarios (such as the PyTorch scenario).

**Supported Products<a name="en-us_topic_0000001706482137_section5889102116569"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Supported
<!-- end id6 -->

**`step_trace_*.json` File<a name="en-us_topic_0000001706482137_section8123844101012"></a>**

Iteration trace data is stored in `step_trace_*.json`. You can identify the most time-consuming iteration based on the iteration duration.

The following example shows the content format of `step_trace_*.json`.

**Figure 1**  step_trace_*.json<a name="en-us_topic_0000001706482137_fig131371629121716"></a>
![](../figures/step_trace_-json.png "step_trace_-json")

Iteration trace data is the software information of the training task and the AI software stack, and it enables performance analysis of the training task. Taking the default two-stage gradient splitting as an example, the execution of an iteration is described clearly by printing the times of the key nodes fp_start, `bp_end`, Reduce Start, and Reduce Duration(us) in the training task.

In offline inference scenarios, FP (start of the forward operator in the iteration trace) and BP (end of the backward operator in the iteration trace) are not collected. Consequently, **FP Start** and **BP End** will be displayed as **N/A** in the results, and no timeline will be generated.

![](../figures/gradient_splitting.png)

As shown in the preceding figure, to determine the gradient splitting policy, calculate the difference between `bp_end` and `allreduce1_end` as follows: (`BP End` – `Reduce End`)/`freq` (Based on the obtained iteration traces, the **first batch** of collective communication duration is used for calculation.)

**Table 1** Field description

|Field|Description|
|--|--|
|Title|API name of the selected component.|
|Start|Start timestamp on the timeline, which is automatically aligned by `chrome://tracing` (ms).|
|Wall Duration|Duration of the current API call (ms).|
|Iteration ID|Iteration ID for graph-based statistics collection. The iteration ID is incremented by 1 each time a graph is executed. When a script is compiled into multiple graphs, the iteration ID is different from the step ID at the script layer.|
|FP Start|FP start time (ns).|
|Iteration End|End time of each iteration (ns).|
|Iteration Time(ns)|Iteration duration (ns).|
|BP End|BP end time (ns).|
|FP_BP Time|FP/BP elapsed time (= `BP End` – `FP Start`) (ns).|
|Iteration Refresh|Iteration refresh lag (= `Iteration End` – `BP End`) (ns).|
|Data_aug Bound|Data augmentation refresh lag (= Current `FP Start` – Previous `Iteration End`). The elapsed time of iteration 0 is `N/A` because the previous `Iteration End` is absent.|
|Reduce|Collective communication duration (may involve groups of iterations). `ph:B` indicates the start time, and `ph:E` indicates the end time. If there is only one device, no `Reduce` data is output.|

**Data Reading Time Analysis<a name="en-us_topic_0000001706482137_section18193612191110"></a>**

For the interval between the end of a previous iteration and the start of the next, you can use the `GetNext` time slice to determine if an excessive interval is caused by long data reading time, as shown in [Figure 2](#en-us_topic_0000001706482137_fig989215211178).

Only the TensorFlow framework supports this function.

**Figure 2**  GetNext<a name="en-us_topic_0000001706482137_fig989215211178"></a>
![](../figures/GetNext.png "GetNext")

**Table 2** GetNext field description

|Field|Description|
|--|--|
|GetNext Start|Start time of data reading (ns)|
|GetNext End|End time of data reading (ns)|
|GetNext Time(ns)|Time required for data reading (ns)|

**`step_trace_*.csv` File<a name="en-us_topic_0000001706482137_section20701181816418"></a>**

The following example shows the content format of `step_trace_*.csv`.

**Figure 3**  step_trace_*.csv<a name="en-us_topic_0000001706482137_fig1790711444171"></a>
![](../figures/step_trace_-csv.png "step_trace_-csv")

Conclusions drawn from `step_trace_*.json` can be cross-verified using information in `step_trace_*.csv`.

**Table 3** Field description

|Field|Description|
|--|--|
|Device_id|Device ID.|
|Iteration ID|Iteration ID for graph-based statistics collection. The iteration ID is incremented by 1 each time a graph is executed. When a script is compiled into multiple graphs, the iteration ID is different from the step ID at the script layer.|
|FP Start(us)|FP start time (μs).|
|BP End(us)|BP end time (μs).|
|Iteration End(us)|End time of each iteration (μs).|
|Iteration Time(us)|Iteration duration (μs).|
|FP to BP Time(us)|FP/BP elapsed time (= `BP End` – `FP Start`) (μs).|
|Iteration Refresh(us)|Iteration refresh lag (= `Iteration End` – `BP End`) (μs).|
|Data Aug Bound(us)|Data augmentation refresh lag (= Current `FP Start` – Previous `Iteration End`) (μs). The elapsed time of iteration 0 is `N/A` because the previous `Iteration End` is absent.|
|Model ID|Graph ID within the model for a specific iteration.|
|Reduce Start(us)|Start time of collective communication (μs).|
|Reduce Duration(us)|Collective communication duration (may involve groups of iterations). In this example, the duration is divided into two segments according to the default splitting policy. **Reduce Start** indicates the start time, and **Reduce Duration** indicates the duration from the start to the end (μs). If there is only one device, no **Reduce** data is output.|

#### communication_statistic (Collective Communication Operator Statistics)<a name="en-us_TOPIC_0000002509503209"></a>

Timeline information for collective communication operators and compute-communication overlap is displayed on the **Communication** track in `msprof_*.json`. Summary data is aggregated in `communication_statistic_*.csv`. Compute-communication overlap analysis statistics are displayed on the **Overlap Analysis** track in `msprof_*.json`.

Collective communication operator data is collected and parsed only in scenarios involving inter-rank communication, such as the multi-rank, multi-server, and cluster scenarios.

**Supported Products<a name="en-us_topic_0000001658339478_section5889102116569"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Supported
<!-- end id6 -->

**Communication Track in msprof_*.json<a name="en-us_topic_0000001658339478_section8123844101012"></a>**

The following figure shows data on the **Communication** track in `msprof_*.json`.

**Figure 1**  Communication Large Operator Information<a name="en-us_topic_0000001658339478_fig18715851115013"></a>
![](../figures/large_communication_operators.png "Large communication operators")

**Figure 2**  Communication Small Operator Information<a name="en-us_topic_0000001658339478_fig471535125016"></a>
![](../figures/small_communication_operators.png "Small communication operators")

In multi-rank, multi-server, and cluster scenarios, ranks communicating with each other form communication groups. The **Communication** track displays the durations of communication operators based on the arranged communication groups, allowing you to intuitively identify the most time-consuming operators in this file.

**Table 1** Field description

|Field|Description|
|--|--|
|**Common information**||
|Group * *Communication* (communication group name, determined by the reported name)|Communication operators in a communication group. A rank may exist in different communication groups, and a group identifies the behavior of the current rank in the current communication group.|
|Plane ID|Network plane ID. For the parallel scheduling and execution of multiple transmit (TX)/receive (RX) links, each plane represents a distinct concurrent communication dimension.|
|Title|API name of the selected component.|
|Start|Start timestamp on the timeline, which is automatically aligned by `chrome://tracing` (ms).|
|Wall Duration|Duration of the current API call (ms).|
|Self Time|Execution duration of the current instruction (ms).|
|model id|Model ID.|
|**Information about large communication operators**||
|rank_size|Total number of ranks in each communication domain.|
|connection_id|ID of the connection between a CANN API and an NPU operator when the former is delivered to the latter.|
|data_type|Data type.|
|alg_type|Algorithm type in each phase of communication operators. Supported types include: `MESH`, `RING`, `NB`, `HD`, `NHR`, `PIPELINE`, and `PAIRWISE`. For details, see [HCCL_ALGO](https://gitcode.com/cann/hccl/blob/master/docs/en/user_guide/hccl_env/HCCL_ALGO.md).|
|count|Data transmission count.|
|relay|Whether the communication operator undergoes track borrowing. Displays yes (track borrowing occurred) or no (no track borrowing occurred). Supported models:<br>Atlas A2 products: only displays no, meaningless<br>Atlas A3 products|
|retry|Whether the communication operator undergoes re-execution. Displays yes (re-execution occurred) or no (no re-execution occurred). Supported models:<br>Atlas A2 products<br>Atlas A3 products|
|**Information about small communication operators**||
|notify id|Unique notify ID. The `notify id` is valid only for `notify` tasks and `RDMA send` tasks used to transmit `notify record` signals. For other task types, this field is invalid and is displayed as `18446744073709551615`.|
|stream id|Stream ID of the task.|
|task id|Task ID.|
|task type|Task type.|
|src rank|Source rank.|
|dst rank|Destination Rank.<br>For 950PR&950DT products, local on-chip operations display the same value as src rank.<br>For other products, if this field displays 4294967295, it is a local on-chip operation.|
|transport type|Transmission type. Valid values include: `LOCAL`, `SDMA`, `RDMA`, `UB`, and `RoCE`.|
|size(Byte)|Data size (bytes). If the size cannot be obtained, `0` is displayed.|
|data type|Data type.|
|link type|Link type. Valid values include: `HCCS`, `PCIE`, `RoCE`, `UBoE`, `SIO`, `HCCS_SW`, `STANDARD_ROCE`, `UB`, and `ON_CHIP`.|
|bandwidth(GB/s)|Bandwidth (GB/s).|

**Computation-Communication Overlap Analysis<a name="en-us_topic_0000001658339478_section18441122912161"></a>**

Overlap analysis statistics for computation and communication are displayed on the **Overlap Analysis** track in `msprof_*.json`, controlled by the `--task-time` and `--hccl` options, as shown in [Figure 3](#en-us_topic_0000001658339478_fig1514136114211).

Since computation and communication occur in parallel, you can assess computation-communication efficiency by analyzing the overlap duration (the period during which both processes run in parallel).

**Figure 3**  Pipeline Masking Effect of Computation and Communication<a name="en-us_topic_0000001658339478_fig1514136114211"></a>
![](../figures/computation-communication_overlap.png "Computation-communication overlap")

**Table 2** Field description

|Field|Description|
|--|--|
|Communication|Communication duration. This field is not displayed in single-rank scenarios because no communication is involved.|
|Communication(Not Overlapped)|Communication duration that is not overlapped. This field is not displayed in single-rank scenarios because no communication is involved.|
|Computing|Computation duration.|
|Free|Idle duration.|
|Start|Start time of the current API call (ms).|
|Wall Duration|Duration of the current API call (ms).|

**`communication_statistic_*.csv` File<a name="en-us_topic_0000001658339478_section1214520215155"></a>**

The following example shows the content format of `communication_statistic_*.csv`.

**Figure 4**  communication_statistic_*.csv<a name="en-us_topic_0000001658339478_fig172301674189"></a>
![](../figures/communication_statistic_-csv.png "communication_statistic_-csv")

`communication_statistic_*.csv` stores the collective communication operator statistics, through which you can learn the execution duration of an operator type and the duration ratio of each communication operator in collective communication to determine whether the operator can be optimized.

**Table 3** Field description

|Field|Description|
|--|--|
|Device_id|Device ID|
|OP Type|Type of the collective communication operator|
|Count|Number of collective communication operator executions|
|Total Time(us)|Total execution duration of collective communication operators (μs)|
|Min Time(us)|Minimum execution duration of collective communication operators (μs)|
|Avg Time(us)|Average execution duration of collective communication operators (μs)|
|Max Time(us)|Maximum execution duration of collective communication operators (μs)|
|Ratio(%)|Proportion of the execution duration of collective communication operators to the total collective communication duration|

#### memory_record (Memory Usage of CANN Operators)<a name="en-us_TOPIC_0000002477303250"></a>

The memory usage records of CANN operators do not contain timeline information. The summary information is aggregated in `memory_record_*.csv`, which records the memory allocated to the GE component on the **CANN** track and the occupation time.

**Supported Products<a name="en-us_topic_000000170451978_section5889102116569"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Supported
<!-- end id6 -->

**Data Description for the `memory_record_*.csv` File<a name="en-us_topic_000000170451978_section104048511517"></a>**

The following example shows the content format of `memory_record_*.csv`.

**Figure 1**  memory_record_*.csv<a name="en-us_topic_000000170451978_fig18726153033320"></a>
![](../figures/memory_record_-csv.png "memory_record_-csv")

**Table 1** Field description

|Field|Description|
|--|--|
|Device_id|Device ID|
|Component|Component (the CANN profiling tool collects data only for the GE component)|
|Timestamp(us)|Timestamp indicating the start of memory occupancy (μs)|
|Total Allocated(KB)|Total allocated memory (KB)|
|Total Reserved(KB)|Total reserved memory (KB)|
|Device|Device type and device ID (only NPUs are involved)|

#### operator_memory (Details About Memory Usage of CANN Operators)<a name="en-us_TOPIC_0000002477463232"></a>

The memory usage details of CANN operators do not contain timeline information. The summary information is aggregated in `operator_memory_*.csv`, which records the memory required for executing a specific CANN operator on the NPU and the occupation time.

**Supported Products<a name="en-us_topic_0000001752279281_section5889102116569"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Supported
<!-- end id6 -->

**Data Description for the `operator_memory_*.csv` File<a name="en-us_topic_0000001752279281_section104048511517"></a>**

The following example shows the content format of `operator_memory_*.csv`.

**Figure 1**  operator_memory_*.csv<a name="en-us_topic_0000001752279281_fig280612153313"></a>
![](../figures/operator_memory_-csv.png "operator_memory_-csv")

The following table describes the key fields.

**Table 1** Field description

|Field|Description|
|--|--|
|Device_id|Device ID|
|Name|Operator name|
|Size(KB)|Size of memory occupied by the operator (KB)|
|Allocation Time(us)|Memory allocation time (μs)|
|Duration(us)|Memory occupation duration (μs)|
|Allocation Total Allocated(KB)|Total memory allocated from the GE memory pool during operator memory allocation (KB)|
|Allocation Total Reserved(KB)|Total size of the GE memory pool during operator memory allocation (KB)|
|Release Total Allocated(KB)|Total memory allocated from the GE memory pool at the time of operator memory deallocation (KB)|
|Release Total Reserved(KB)|Total size of the GE memory pool during operator memory deallocation (KB)|
|Device|Device type and device ID (only NPUs are involved)|

**Negative and Empty Value Description<a name="en-us_topic_0000001752279281_section73121012154017"></a>**

`operator_memory_*.csv` may contain empty or negative values if certain operator allocation or deallocation events fall outside the profile data collection scope. For details, see the following example.

**Figure 2**  Null and Negative Value Description<a name="en-us_topic_0000001752279281_fig16334112284217"></a>
![](../figures/negative_and_empty_value_description.png "Negative and empty value description")

Negative value description: In the preceding figure, row 4873 of the **Size** column shows a negative value. (Memory allocation size is positive, while memory deallocation size is negative. If memory is both allocated and deallocated within the profiling window, the **Size** column displays the allocation value.) However, for this row, the **Name** column cannot identify an operator name, **Allocation** columns are empty, and **Release** columns show valid deallocation values. This indicates that memory allocation for the operator occurred before the profiling process, but memory deallocation occurred within the profiling window. Consequently, only a negative value for memory deallocation was captured. Furthermore, operator name identification occurs only during memory allocation. Consequently, the operator name cannot be identified during memory deallocation. Since the allocation fell outside the profiling window, the **Allocation** columns remain empty.

Empty value description: For operators after row 4874 in the preceding figure, values in the **Release** columns are empty, while other values remain normal. This indicates that memory allocation for these operators occurred within the profiling window, but memory deallocation occurred outside of it. Because memory deallocation was not captured, the **Release** columns remain empty.

#### npu_mem (NPU memory usage)<a name="en-us_TOPIC_0000002509383193"></a>

Timeline information of the NPU memory usage is displayed on the **NPU MEM** track in `msprof_*.json`. The summary information is aggregated in `npu_mem_*.csv`.

**Supported Products<a name="en-us_topic_0000001704360086_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas Inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas Training products: Supported
<!-- end id6 -->

**NPU MEM Track in msprof_*.json<a name="en-us_topic_0000001704360086_section11622953115117"></a>**

The following figure shows data on the **NPU MEM** track in `msprof_*.json`. (The following figure is only an example. The actual display depends on the product implementation.)

**Figure 1** NPU MEM track<a name="en-us_topic_0000001704360086_fig186331551142017"></a>
![](../figures/NPU-MEM_track.png "NPU-MEM track")

The preceding figure shows the process-level and device-level memory usage. The `Memory` field indicates the total memory usage (KB).

**`npu_mem_*.csv` File<a name="en-us_topic_0000001704360086_section11791341554"></a>**

The following example shows the content format of `npu_mem_*.csv`.

**Figure 2**  npu_mem_*.csv<a name="en-us_topic_0000001704360086_fig137821719212"></a>
![](../figures/npu_mem_-csv.png "npu_mem_-csv")

The preceding figure shows the memory usage details. The `Memory` field indicates the total memory usage (KB).

#### npu_module_mem (Memory Usage of NPU Components)<a name="en-us_TOPIC_0000002509503215"></a>

The memory usage data of the NPU components does not contain timeline information. The summary information is aggregated in `npu_module_mem_*.csv`.

**Supported Products<a name="en-us_topic_0000001797276317_section165442389381"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas Inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas Training products: Supported
<!-- end id6 -->

**Data Description for the `npu_module_mem_*.csv` File<a name="en-us_topic_0000001797276317_section104048511517"></a>**

The following example shows the content format of `npu_module_mem_*.csv`.

**Figure 1**  npu_module_mem_*.csv<a name="en-us_topic_0000001797276317_fig537247162117"></a>
![](../figures/npu_module_mem_-csv.png "npu_module_mem_-csv")

**Table 1** Field description

|Field|Description|
|--|--|
|Device_id|Device ID|
|Component|Component name.|
|Timestamp(us)|Timestamp (μs). You can view the memory used by the component at the current point in time.|
|Total Reserved(KB)|Memory usage (KB). A value of `–1` may indicate that only the released memory is collected for the component.|
|Device|Device type and device ID (NPUs only).|

### Extended Deliverables

<!-- npu="910" id57 -->
#### dp (Data Augmentation Information)<a name="en-us_TOPIC_0000002509383187"></a>

Data augmentation information is generated only in training scenarios and only the summary data file `dp_*.csv` is generated.

The `dp_*.csv` file can be generated when data preprocessing offload is enabled in the TensorFlow training scenario (that is, the `enable_data_pre_proc` switch is set to `True`). For details, see the "[Training Iteration Loop Offload](https://gitcode.com/cann/tensorflow/blob/master/docs/en/tfadapter_1/migration/performance_tuning/iteration_offload.md)" section in the *TensorFlow 1.15 Model Migration Guide*.

**Supported Products<a name="en-us_topic_0000001752181593_section91616487538"></a>**

<!-- npu="A3" id2 -->
- Atlas A3 products: Not supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Not supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference product: Not supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Not supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Supported
<!-- end id6 -->

**`dp_*.csv` File<a name="en-us_topic_0000001752181593_section5874203112014"></a>**

The following example shows the content format of `dp_*.csv`.

**Figure 1**  dp_*.csv<a name="en-us_topic_0000001752181593_fig5210278292"></a>
![](../figures/dp_-csv.png "dp_-csv")

**Table 1** Field description

|Field|Description|
|--|--|
|Device_id|Device ID|
|Timestamp(us)|Timestamp of the event (μs)|
|Action|Action of the event|
|Source|Event source|
|Cached Buffer Size|Cached buffer size occupied by an event|
<!-- end id57 -->

#### ai_core_utilization (Percentage of AI Core Instructions)<a name="en-us_TOPIC_0000002509503211"></a>

Timeline information about the percentage of AI Core instructions is displayed on the **AI Core Utilization** track in `msprof_*.json`. The summary information is aggregated in `ai_core_utilization_*.csv`.

**Supported Products<a name="en-us_topic_0000001731321225_section5889102116569"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Supported
<!-- end id6 -->

**Percentage of AI Core Instructions in msprof_*.json<a name="en-us_topic_0000001731321225_section432932191111"></a>**

The following example shows the content format of `msprof_*.json`.

**Figure 1** AI Core Utilization track<a name="en-us_topic_0000001731321225_fig8427528151814"></a>
![](../figures/AI_Core_Utilization_track.png "AI Core Utilization track")

**Table 1** Field description

|Field|Description|
|--|--|
|Average|Mean value.|
|Core {ID}|Core ID.|
|utilization(%)|Percentage of total AI Core cycles spent executing a task within the current sampling period (measured from the first to the last instruction of the operator).|

**`ai_core_utilization_*.csv` File<a name="en-us_topic_0000001731321225_section1214520215155"></a>**

The following example shows the content format of `ai_core_utilization_*.csv`.

**Figure 2** ai_core_utilization (example only)<a name="en-us_topic_0000001731321225_fig12780124014279"></a>
![](../figures/ai_core_utilization_(example_only).png "ai_core_utilization (example only)")

File results vary depending on the `--aic-metrics` option value. The complete fields are as follows.

> [!NOTE]
>
> - In the field descriptions below, the fields supported vary slightly by product. Refer to the fields presented in the actual result file.
> - The following fields are generated only when `--task-time=l1` and `--aic-mode=sample-based` are set. When `--task-time` is `l0`, these fields are not collected and are displayed as `N/A`. The generated data is controlled by the value of the `aic_metrics` parameter.

**Table 2** Field description (PipeUtilization)

|Field|Description|
|--|--|
|vec_ratio|Ratio of cycles of vec-type instructions (vector operation instructions) to the total cycles. Atlas 200I/500 A2 inference products do not support this field, and the default value N/A is used. Atlas A2 products do not support this field. Atlas A3 products do not support this field.|
|mac_ratio|Ratio of cycles taken to execute Cube instructions to the total cycles.|
|scalar_ratio|Ratio of cycles taken to execute Scalar instructions to the total cycles.|
|mte1_ratio|Ratio of cycles taken to execute MTE1 instructions (L1-to-L0A/L0B transfer) to the total cycles.|
|mte2_ratio|Ratio of cycles taken to execute MTE2 instructions (DDR-to-AI Core transfer) to the total cycles.|
|mte3_ratio|Ratio of cycles of mte3-type instructions (AI Core->DDR data transfer instructions) to the total cycles. Atlas A2 products do not support this field. Atlas A3 products do not support this field.|
|icache_miss_rate|iCache is the L2 cache dedicated to instructions. A high `icache_miss_rate` value indicates low instruction-read efficiency for the AI Core.|
|fixpipe_ratio|Ratio of cycles taken to execute fixpipe instructions (L0C-to-OUT/L1 transfer) to the total cycles.|
|memory_bound|Used to identify whether a memory bottleneck exists when the AI Core executes operator computation. It is calculated as mte2_ratio/max(mac_ratio, vec_ratio). A result less than 1 indicates no memory bottleneck. A result greater than 1 indicates that the AI Core spends most of its time on memory transfer rather than computation during Task execution, and the larger the value, the more severe the memory bottleneck. Atlas A2 products do not support this field. Atlas A3 products do not support this field.|

**Table 3** Field description (ArithmeticUtilization)

|Field|Description|
|--|--|
|mac_fp16_ratio|Ratio of cycles taken to execute Cube fp16 instructions to the total cycles.|
|mac_int8_ratio|Ratio of cycles taken to execute Cube int8 instructions to the total cycles.|
|vec_fp32_ratio|Ratio of cycles of vec fp32 instructions to total cycles. The Atlas 200I/500 A2 inference products do not support this field and use the default value N/A. The 950PR&950DT products do not support this field.|
|vec_fp16_ratio|Ratio of cycles of vec fp16 instructions to total cycles. The Atlas 200I/500 A2 inference products do not support this field and use the default value N/A. The 950PR&950DT products do not support this field.|
|vec_int32_ratio|Ratio of cycles of vec int32 instructions to total cycles. The Atlas 200I/500 A2 inference products do not support this field and use the default value N/A. The 950PR&950DT products do not support this field.|
|vec_misc_ratio|Ratio of cycles of vec misc instructions to total cycles. The Atlas 200I/500 A2 inference products do not support this field and use the default value N/A. The 950PR&950DT products do not support this field.|
|cube_fops|Floating-point operations of the Cube type, indicating the computation volume. This field can be used to measure the complexity of an algorithm or model.|
|vector_fops|Number of vector-type floating-point operations, that is, the computational workload, which can be used to measure the complexity of an algorithm/model. Here, fops stands for floating point operations, abbreviated as FLOPs. The 950PR&950DT products do not support this field.|

**Table 4** Field description (Memory)

|Field|Description|
|--|--|
|ub_read_bw(GB/s)|UB read bandwidth rate, in GB/s. Atlas 200I/500 A2 inference products do not support this field, and the default value N/A is given.|
|ub_write_bw(GB/s)|UB write bandwidth rate, in GB/s. Atlas 200I/500 A2 inference products do not support this field, and the default value N/A is given.|
|l1_read_bw(GB/s)|L1 read bandwidth (GB/s).|
|l1_write_bw(GB/s)|L1 write bandwidth (GB/s).|
|l2_read_bw|L2 read bandwidth rate, in GB/s. 950PR&950DT products do not support this field.|
|l2_write_bw|L2 write bandwidth rate, in GB/s. Atlas 200I/500 A2 inference products do not support this field, and the default value N/A is given. 950PR&950DT products do not support this field.|
|main_mem_read_bw(GB/s)|Main memory read bandwidth (GB/s).|
|main_mem_write_bw(GB/s)|Main memory write bandwidth rate, in GB/s. Atlas 200I/500 A2 inference products do not support this field, and the default value N/A is given.|

**Table 5** Field description (MemoryL0)

|Field|Description|
|--|--|
|l0a_read_bw(GB/s)|l0a read bandwidth (GB/s).|
|l0a_write_bw(GB/s)|l0a write bandwidth (GB/s).|
|l0b_read_bw(GB/s)|l0b read bandwidth (GB/s).|
|l0b_write_bw(GB/s)|l0b write bandwidth (GB/s).|
|l0c_read_bw(GB/s)|Bandwidth for Vector to read data from L0C (GB/s).|
|l0c_write_bw(GB/s)|Bandwidth rate for writing from vector to l0c, in GB/s. 950PR&950DT products do not support this field.|
|l0c_read_bw_cube(GB/s)|Bandwidth for Cube to read data from L0C (GB/s).|
|l0c_write_bw_cube(GB/s)|Bandwidth for Cube to write data to L0C (GB/s).|

> [!NOTE]
>
> During the collection of `MemoryL0` performance metrics for the AI Vector Core, the collected data will always be `0`.

**Table 6** Field description (MemoryUB)

|Field|Description|
|--|--|
|ub_read_bw_vector(GB/s)|Bandwidth for Vector to read data from UB (GB/s)|
|ub_write_bw_vector(GB/s)|Bandwidth for Vector to write data to UB (GB/s)|
|ub_read_bw_scalar(GB/s)|Bandwidth for Scalar to read data from UB (GB/s)|
|ub_write_bw_scalar(GB/s)|Bandwidth for Scalar to write data to UB (GB/s)|

**Table 7** Field description (ResourceConflictRatio)

|Field|Description|
|--|--|
|vec_bankgroup_cflt_ratio|Ratio of the execution cycles of vec_bankgroup_stall_cycles instructions to the total cycles. Bankgroup conflicts occur because the block stride value of vector instructions is set unreasonably. The Atlas 200I/500 A2 inference products do not support this field and assigns the default value N/A. The 950PR&950DT products do not support this field.|
|vec_bank_cflt_ratio|Ratio of the execution cycles of vec_bank_stall_cycles instructions to the total cycles. Bank conflicts occur because the read/write pointer addresses of vector instruction operands are unreasonable. The Atlas 200I/500 A2 inference products do not support this field and assigns the default value N/A.|
|vec_resc_cflt_ratio|Ratio of the execution cycles of vec_resc_cflt_ratio instructions to the total cycles. When an operator involves multiple compute units, concurrent scheduling of multiple units should be ensured as much as possible. When a compute unit is performing computation but the operator logic still dispatches instructions to that unit, the overall computing power is not fully utilized. The Atlas 200I/500 A2 inference products do not support this field and assigns the default value N/A.|

<!-- npu="950,A3,910b,310b" id12 -->
**Table 8** Field description (L2Cache)

|Field|Description|
|--|--|
|write_cache_hit|Number of write cache hits. This field is not supported by 950PR&950DT products.|
|write_cache_miss_allocate|Number of times the cache is reallocated after a write cache miss. This field is not supported by 950PR&950DT products.|
|r*_read_cache_hit|Number of read cache hits on the r* channel. This field is not supported by 950PR&950DT products.|
|r*_read_cache_miss_allocate|Number of times the cache is reallocated after a read cache miss on the r* channel. This field is not supported by 950PR&950DT products.|
|read_local_l2_hit|Number of read cache hits. This field is supported only by 950PR&950DT products.|
|read_local_l2_miss|Number of read cache misses. This field is supported only by 950PR&950DT products.|
|read_local_l2_victim|Number of times a read cache miss triggers eviction of data from the cache. This field is supported only by 950PR&950DT products.|
|write_local_l2_hit|Number of write cache hits. This field is supported only by 950PR&950DT products.|
|write_local_l2_miss|Number of write cache misses. This field is supported only by 950PR&950DT products.|
|write_local_l2_victim|Number of times a write cache miss triggers eviction of data from the cache. This field is supported only by 950PR&950DT products.|

Supported Products:

<!-- npu="910b" id42 -->
- Atlas A2 products
<!-- end id42 -->
<!-- npu="A3" id43 -->
- Atlas A3 products
<!-- end id43 -->
<!-- npu="950" id44 -->
- 950PR&950DT products
<!-- end id44 -->
<!-- npu="310b" id45 -->
- Atlas 200I/500 A2 inference products
<!-- end id45 -->
<!-- end id12 -->

<!-- npu="A3,910b" id46 -->
**Table 9** Field description (MemoryAccess)

|Field|Description|
|--|--|
|read_main_memory_datas(KB)|Amount of data read from the on-chip memory (KB)|
|write_main_memory_datas(KB)|Amount of data written to the on-chip memory (KB)|
|gm_to_l1_datas(KB)|Amount of data transferred from GM to L1 (KB)|
|l0c_to_l1_datas(KB)|Amount of data transferred from L0C to L1 (KB)|
|l0c_to_gm_datas(KB)|Amount of data transferred from L0C to GM (KB)|
|gm_to_ub_datas(KB)|Amount of data transferred from GM to UB (KB)|
|ub_to_gm_datas(KB)|Amount of data transferred from UB to GM (KB)|

Supported Products:

<!-- npu="910b" id47 -->
- Atlas A2 products
<!-- end id47 -->
<!-- npu="A3" id48 -->
- Atlas A3 products
<!-- end id48 -->
<!-- end id46 -->

<!-- npu="950,A3,910b,310b" id73 -->
#### ai_vector_core_utilization (Percentage of AI Vector Core Instructions)<a name="en-us_TOPIC_0000002477463228"></a>

Statistics about the percentage of AI Vector Core instructions do not contain timeline information. The summary information is aggregated in `ai_vector_core_utilization_*.csv`.

**Supported Products<a name="en-us_topic_0000001750641108_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas Inference products: Not supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas Training products: Not supported
<!-- end id6 -->

**`ai_vector_core_utilization_*.csv` File<a name="en-us_topic_0000001750641108_section44809124408"></a>**

The following example shows the content format of `ai_vector_core_utilization_*.csv`.

**Figure 1**  ai_vector_core_utilization_*.csv<a name="en-us_topic_0000001750641108_fig167159472016"></a>
![](../figures/ai_vector_core_utilization_-csv.jpg "ai_vector_core_utilization_-csv")

**Table 1** Field description

|Field|Description|
|--|--|
|vec_ratio|Represents the ratio of cycles of vec-type instructions (vector operation instructions) to the total cycles. Atlas 200I/500 A2 inference products do not support this field, and the default value N/A is given.|
|mac_ratio|Ratio of cycles taken to execute Cube instructions (fp16 and s16) to the total cycles.|
|scalar_ratio|Ratio of cycles taken to execute Scalar instructions to the total cycles.|
|mte1_ratio|Ratio of cycles taken to execute MTE1 instructions (L1-to-L0A/L0B transfer) to the total cycles.|
|mte2_ratio|Represents the ratio of cycles of mte2-type instructions (DDR->AI Core transfer instructions) to the total cycles. (Atlas 200I/500 A2 inference products)|
|mte2_ratio|Represents the ratio of cycles of mte2-type instructions (on-chip memory->AI Core transfer instructions) to the total cycles. (Atlas A2 products) (Atlas A3 products)|
|mte3_ratio|Represents the ratio of cycles of mte3-type instructions (AI Core->DDR transfer instructions) to the total cycles. (Atlas 200I/500 A2 inference products)|
|mte3_ratio|Represents the ratio of cycles of mte3-type instructions (AI Core->on-chip memory transfer instructions) to the total cycles. (Atlas A2 products) (Atlas A3 products)|
|icache_miss_rate|iCache miss rate (L1 instruction cache misses). A smaller value indicates better performance.|
|memory_bound|Memory bound used to identify memory bottlenecks during AI Vector Core operator execution. It is calculated as: `mte2_ratio/max(mac_ratio, vec_ratio)`. A value less than 1 indicates no memory bottleneck. A value greater than 1 indicates a memory bottleneck. Higher values signify more severe memory bottlenecks.|

> [!NOTE]
>
> This section uses PipeUtilization in a `sample-based` scenario as an example of AI Vector Core performance metrics. For more parameter details, see [ai_core_utilization (AI Core Instruction Ratio)](#en-us_TOPIC_0000002509503211).
<!-- end id73 -->

#### aicpu (Detailed Duration of AICPU Operators)<a name="en-us_TOPIC_0000002509383191"></a>

The AICPU operator duration data does not contain timeline information. The summary information is aggregated in `aicpu_*.csv`.

**Supported Products<a name="en-us_topic_0000001752101817_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas Inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas Training products: Supported
<!-- end id6 -->

**`aicpu_*.csv` File<a name="en-us_topic_0000001752101817_section98641131621"></a>**

The following example shows the content format of `aicpu_*.csv`.

**Figure 1**  aicpu_*.csv<a name="en-us_topic_0000001752101817_fig101583132201"></a>
![](../figures/aicpu_-csv.png "aicpu_-csv")

This file records AICPU data reported during data preprocessing. Other AICPU-related files contain full AICPU data.

**Table 1** Field description

|Field|Description|
|--|--|
|Device_id|Device ID|
|Timestamp(us)|Timestamp of the event|
|Node|Node name of the task|
|Compute_time(us)|Computation duration (μs)|
|Memcpy_time(us)|Memory copy duration (μs)|
|Task_time(us)|AICPU operator execution duration, including operator preprocessing, computation, and memory copy (μs)|
|Dispatch_time(us)|Time taken to distribute the task (μs)|
|Total_time(us)|Duration from the start to the end of the task recorded in kernel mode, including `Dispatch_time`, AICPU framework scheduling time, and AICPU operator execution duration (μs)|
|Stream ID|Stream ID of the task.|
|Task ID|Task ID.|

#### aicpu_mi (Data Preparation Queues)<a name="en-us_TOPIC_0000002509503213"></a>

Records the sizes of data preparation queues. It is generated when AICPU is enabled in data offloading scenarios.

**Supported Products<a name="en-us_topic_0000002013989984_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Supported
<!-- end id6 -->

**`aicpu_mi_*.csv` File<a name="en-us_topic_0000002013989984_section98641131621"></a>**

The following example shows the content format of `aicpu_mi_*.csv`.

**Figure 1**  aicpu_mi_*.csv<a name="en-us_topic_0000002013989984_fig10248152262010"></a>
![](../figures/aicpu_mi_-csv.png "aicpu_mi_-csv")

**Table 1** Field description

|Field|Description|
|--|--|
|Device_id|Device ID|
|Node Name|Name of the data preparation queue|
|Start Time(us)|Start time of data reading (μs)|
|End Time(us)|End time of data reading (μs)|
|Queue Size|Queue size|

#### l2_cache (`L2` Cache Hit Ratio)<a name="en-us_TOPIC_0000002477303246"></a>

The L2 cache data does not contain timeline information. The summary information is aggregated in `l2_cache_*.csv`.

> [!NOTE]
>
> In static graph scenarios, only the L2 cache data of the first execution of the graph can be collected and parsed.

**Supported Products<a name="en-us_topic_0000001704262430_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Supported
<!-- end id6 -->

**`l2_cache_*.csv` File<a name="en-us_topic_0000001704262430_section98641131621"></a>**

The following example shows the content format of `l2_cache_*.csv`.

**Figure 1**  l2_cache_*.csv<a name="en-us_topic_0000001704262430_fig1350115305204"></a>
![](../figures/l2_cache_-csv.png "l2_cache_-csv")

<!-- npu="910,310p" id54 -->
For the following products:

<!-- npu="310p" id49 -->
- Atlas inference products
<!-- end id49 -->
<!-- npu="910" id50 -->
- Atlas training products
<!-- end id50 -->

The `Hit Rate` and `Victim Rate` for the first operator in this file are not intended for reference.
<!-- end id54 -->

<!-- npu="A3,910b,310b" id55 -->
For the following products:

<!-- npu="310b" id51 -->
- Atlas 200I/500 A2 inference products
<!-- end id51 -->
<!-- npu="910b" id52 -->
- Atlas A2 products
<!-- end id52 -->
<!-- npu="A3" id53 -->
- Atlas A3 products
<!-- end id53 -->

Data of the first operator in the file is missing. This does not affect the overall performance analysis.
<!-- end id55 -->

**Table 1** Field description

|Field|Description|
|--|--|
|Device_id|Device ID.|
|Stream Id|Stream ID of the task.|
|Task Id|Task ID.|
|Hit Rate|Ratio of the number of memory access requests that hit L2 to the total number of memory access requests.<br>For Atlas 200I/500 A2 inference products, Atlas A2 products, and Atlas A3 products, it is recommended to obtain Hit Rate data using the L2 Cache group of aic_metrics. In this collection mode, Hit Rate data is presented in the op_summary_*.csv file.|
|Victim Rate|Ratio of the number of memory access requests that miss and trigger data eviction from the Cache to the total number of memory access requests.<br>For Atlas 200I/500 A2 inference products, Atlas A2 products, and Atlas A3 products, Victim Rate data may be greater than 1.|
|Op Name|Operator name.|

#### fusion_op (Operator Fusion Data)<a name="en-us_TOPIC_0000002477463230"></a>

The operator fusion data (before and after) does not contain timeline information. The summary information is aggregated in `fusion_op_*.csv`.

This profile data file does not exist in single-operator scenarios (such as the PyTorch scenario).

**Supported Products<a name="en-us_topic_0000001704421886_section5889102116569"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Supported
<!-- end id6 -->

**`fusion_op_*.csv` File<a name="en-us_topic_0000001704421886_section98641131621"></a>**

The following example shows the content format of `fusion_op_*.csv`.

**Figure 1**  fusion_op_*.csv<a name="en-us_topic_0000001704421886_fig686494418203"></a>
![](../figures/fusion_op_-csv.png "fusion_op_-csv")

**Table 1** Field description

|Field|Description|
|--|--|
|Device_id|Device ID (displayed as `host` for host-side data)|
|Model Name|Model name|
|Model ID|Model ID|
|Fusion Op|Name of the fused operator|
|Original Ops|Names of base operators|
|Memory Input(KB)|Input tensor memory size (KB)|
|Memory Output(KB)|Output tensor memory size (KB)|
|Memory Weight(KB)|Weight memory size (KB)|
|Memory Workspace(KB)|Workspace  size (KB)|
|Memory Total(KB)|Total memory size calculated as the sum of `Memory Input`, `Memory Output`, `Memory Weight`, and `Memory Workspace` (KB)|

#### static_op_mem (Static Graph Operator Memory)<a name="en-us_TOPIC_0000002509383197"></a>

Memory statistics for static graph operators do not contain timeline information. The summary information is aggregated in `static_op_mem_*.csv`.

**Supported Products<a name="en-us_topic_0000001924444106_section5889102116569"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas Training products: Supported
<!-- end id6 -->

**Data Description for the `static_op_mem_*.csv` File<a name="en-us_topic_0000001924444106_section104048511517"></a>**

The following example shows the content format of `static_op_mem_*.csv`.

**Figure 1**  static_op_mem_*.csv<a name="en-us_topic_0000001924444106_fig788719246226"></a>
![](../figures/static_op_mem_-csv.png "static_op_mem_-csv")

In single-operator scenarios, the `ACL_PROF_TASK_MEMORY` data collection function is enabled by calling the `aclprofCreateConfig` API. The data is reported only during the model compilation phase. This file provides a view of operator memory allocation within each subgraph for static graph scenarios.

In static graph scenarios, different computation graphs are distinguished by their Graph ID. In dynamic subgraph scenarios, subgraphs are distinguished by their Model Name (root node name).

**Table 1** Field description

|Field|Description|
|--|--|
|Device_id|Device ID.|
|Op Name|Operator name. The last row **TOTAL** shows the total allocated memory.|
|Model Name|Name of the root node of a static submap. If the value is `0`, the graph is a static graph and the static subgraph does not exist. If a static submap exists, the root node name is displayed.|
|Graph ID|Graph ID. Each graph ID corresponds to a computation graph.|
|Node Index Start|Logical time of operator memory allocation.|
|Node Index End|Logical time of operator memory release. A value of `4294967295` indicates the maximum timestamp for operator memory allocation. That is, memory release occurs at the end of the life cycle of the computation graph.|
|Size(KB)|Size of the allocated memory (KB).|

#### sys_mem (System Memory Data)<a name="en-us_TOPIC_0000002509503219"></a>

The system memory data does not contain timeline information. The summary information is aggregated in `sys_mem_*.csv`.

**Supported Products<a name="en-us_topic_0000001751484586_section5889102116569"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas Inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas Training products: Supported
<!-- end id6 -->

**Data Description for the `sys_mem_*.csv` File<a name="en-us_topic_0000001751484586_section104048511517"></a>**

The following example shows the content format of `sys_mem_*.csv`.

**Figure 1**  sys_mem_*.csv<a name="en-us_topic_0000001751484586_fig1844811313228"></a>
![](../figures/sys_mem_-csv.png "sys_mem_-csv")

**Table 1** Field description

|Field|Description|
|--|--|
|Device_id|Device ID|
|Memory Total(kB)|Total system memory (KB)|
|Memory Free(kB)|Available system memory (KB)|
|Buffers(kB)|Memory buffer size (KB)|
|Cached(kB)|Cache size (KB)|
|Share Memory(kB)|Shared memory (KB)|
|Commit Limit(kB)|Virtual memory limit (KB)|
|Committed AS(kB)|Memory committed to the system (KB)|
|Huge Pages Total(pages)|Total number of huge pages in the system|
|Huge Pages Free(pages)|Total number of free huge pages in the system|

#### process_mem (Process Memory Usage Data)<a name="en-us_TOPIC_0000002477303252"></a>

The process memory usage data does not contain timeline information. The summary information is aggregated in `process_mem_*.csv`.

**Supported Products<a name="en-us_topic_0000001798284369_section5889102116569"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Supported
<!-- end id6 -->

**Data Description for the `process_mem_*.csv` File<a name="en-us_topic_0000001798284369_section104048511517"></a>**

The following example shows the content format of `process_mem_*.csv`.

**Figure 1**  process_mem_*.csv<a name="en-us_topic_0000001798284369_fig13750153752213"></a>
![](../figures/process_mem_-csv.png "process_mem_-csv")

**Table 1** Field description

|Field|Description|
|--|--|
|Device_id|Device ID|
|PID|Process ID|
|Name|Process name|
|Size(pages)|Memory pages used by the process|
|Resident(pages)|Physical memory pages used by the process|
|Shared(pages)|Shared memory pages used by the process|

#### cpu_usage (AICPU and Ctrl CPU Utilization)<a name="en-us_TOPIC_0000002477463234"></a>

Utilization data for the AICPU (executing AICPU operators) and Ctrl CPU (executing driver tasks) does not contain timeline information. The summary information is aggregated in `cpu_usage_*.csv`.

**Supported Products<a name="en-us_topic_0000001798325329_section5889102116569"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas Inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas Training products: Supported
<!-- end id6 -->

**Data Description for the `cpu_usage_*.csv` File<a name="en-us_topic_0000001798325329_section104048511517"></a>**

The following example shows the content format of `cpu_usage_*.csv`.

**Figure 1**  cpu_usage_*.csv<a name="en-us_topic_0000001798325329_fig1012454414220"></a>
![](../figures/cpu_usage_-csv.png "cpu_usage_-csv")

**Table 1** Field description

|Field|Description|
|--|--|
|Device_id|Device ID|
|Cpu Type|CPU type, including `AICPU` and `Ctrl CPU`|
|User(%)|Percentage of the user-mode process execution duration (average duration of multiple AICPUs and Ctrl CPUs)|
|Sys(%)|Percentage of the kernel-mode process execution duration (average duration of multiple AICPUs and Ctrl CPUs)|
|IoWait(%)|Percentage of the I/O wait duration (average duration of multiple AICPUs and Ctrl CPUs)|
|Irq(%)|Percentage of the hardware interrupt duration (average duration of multiple AICPUs and Ctrl CPUs)|
|Soft(%)|Percentage of the software interrupt duration (average duration of multiple AICPUs and Ctrl CPUs)|
|Idle(%)|Percentage of the idle duration (average duration of multiple AICPUs and Ctrl CPUs)|

#### process_cpu_usage (Process CPU Utilization)<a name="en-us_TOPIC_0000002509383199"></a>

The CPU utilization data of processes does not contain timeline information. The summary information is aggregated in `process_cpu_usage_*.csv`.

**Supported Products<a name="en-us_topic_0000001751325670_section5889102116569"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas Inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas Training products: Supported
<!-- end id6 -->

**Data Description for the `process_cpu_usage_*.csv` File<a name="en-us_topic_0000001751325670_section104048511517"></a>**

The following example shows the content format of `process_cpu_usage_*.csv`.

**Figure 1**  process_cpu_usage_*.csv<a name="en-us_topic_0000001751325670_fig939675212225"></a>
![](../figures/process_cpu_usage_-csv.png "process_cpu_usage_-csv")

**Table 1** Field description

|Field|Description|
|--|--|
|Device_id|Device ID|
|PID|Process ID|
|Name|Process name|
|CPU(%)|CPU utilization of the process|

#### On-Chip Memory Read/Write Rate<a name="en-us_TOPIC_0000002509503221"></a>

Timeline information of the on-chip memory read/write speed data is displayed in `msprof_*.json`. The summary information is aggregated in `ddr_*.csv` and `hbm_*.csv`.

**Supported Products<a name="en-us_topic_000000170451974_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Supported
<!-- end id6 -->

**On-chip Memory Data Description for the msprof_*.json File<a name="en-us_topic_000000170451974_section1861610200457"></a>**

The following figure shows the on-chip memory data in `msprof_*.json`.

**Figure 1**  On-chip memory 1<a name="en-us_topic_000000170451974_fig766519153238"></a>
![](../figures/on-chip_memory_1.png "On-chip memory 1")

**Figure 2**  On-chip memory 2<a name="en-us_topic_000000170451974_fig128671226172320"></a>
![](../figures/on-chip_memory_2.png "On-chip memory 2")

The preceding figure shows the read/write speed of the on-chip memory (MB/s).

**`ddr_*.csv` File<a name="en-us_topic_000000170451974_section11791341554"></a>**

The following example shows the content format of `ddr_*.csv`.

**Figure 3**  ddr_*.csv<a name="en-us_topic_000000170451974_fig4397103862317"></a>
![](../figures/ddr_-csv.png "ddr_-csv")

**Table 1** Field description

|Field|Description|
|--|--|
|Device_id|Device ID|
|Metric|Metric|
|Read(MB/s)|Read bandwidth (MB/s)|
|Write(MB/s)|Write bandwidth (MB/s)|

**`hbm_*.csv` File<a name="en-us_topic_000000170451974_section0146822185620"></a>**

The following example shows the content format of `hbm_*.csv`.

**Figure 4**  hbm_*.csv<a name="en-us_topic_000000170451974_fig13282164482314"></a>
![](../figures/hbm_-csv.png "hbm_-csv")

**Table 2** Field description

|Field|Description|
|--|--|
|Device_id|Device ID|
|Metric|Metric whose value is the ID of the memory access unit|
|Read(MB/s)|Read bandwidth (MB/s)|
|Write(MB/s)|Write bandwidth (MB/s)|

<!-- npu="950,A3,910b,910" id58 -->
#### hccs (Collective Communication Bandwidth)<a name="en-us_TOPIC_0000002477463236"></a>

Timeline information of the HCCS collective communication bandwidth data is displayed on the **HCCS** track in `msprof_*.json`. The summary information is aggregated in `hccs_*.csv`.

**Supported Products<a name="en-us_topic_0000001752359493_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Not supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Not supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Supported
<!-- end id6 -->

**HCCS Track in msprof_*.json<a name="en-us_topic_0000001752359493_section279614455011"></a>**

The following figure shows data on the **HCCS** track in `msprof_*.json`.

**Figure 1**  HCCS track<a name="en-us_topic_0000001752359493_fig876626102412"></a>
![](../figures/HCCS_track.png "HCCS track")

**Table 1** Field description

|Field|Description|
|--|--|
|Rx|Receive bandwidth, in MB/s.|
|Tx|Transmit bandwidth, in MB/s.|

**`hccs_*.csv` File<a name="en-us_topic_0000001752359493_section12139135285518"></a>**

The following example shows the content format of `hccs_*.csv`.

**Figure 2**  hccs_*.csv<a name="en-us_topic_0000001752359493_fig597612312247"></a>
![](../figures/hccs_-csv.png "hccs_-csv")

**Table 2** Field description

|Field|Description|
|--|--|
|Device_id|Device ID|
|Mode|TX bandwidth and RX bandwidth (MB/s)|
|Max|Maximum bandwidth (MB/s)|
|Min|Minimum bandwidth (MB/s)|
|Average|Average bandwidth (MB/s)|
<!-- end id58 -->

<!-- npu="A3,910b,910,310p,310b" id59 -->
#### nic (NIC Summary)<a name="en-us_TOPIC_0000002509383201"></a>

Timeline information of NIC summary is displayed on the **NIC** track in `msprof_*.json`. The summary information is aggregated in `nic_*.csv`.

**Supported Products<a name="en-us_topic_0000001750414058_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Not supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas Inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas Training products: Supported
<!-- end id6 -->

**NIC Track in msprof_*.json<a name="en-us_topic_0000001750414058_section10870339706"></a>**

The following figure shows data on the **NIC** track in `msprof_*.json`.

**Figure 1**  NIC track<a name="en-us_topic_0000001750414058_fig1930611382249"></a>
![](../figures/NIC_track.png "NIC track")

**Table 1** Field description

|Field|Description|
|--|--|
|Tx/Rx Dropped Rate|TX/RX packet loss rate|
|Tx/Rx Error Rate|TX/RX packet error rate|
|Tx/Rx Packets|Packet TX/RX rate|
|Tx/Rx Bandwidth Efficiency|TX/RX bandwidth utilization|

**`nic_*.csv` File<a name="en-us_topic_0000001750414058_section10366164515"></a>**

The following example shows the content format of `nic_*.csv`.

**Figure 2**  nic_*.csv<a name="en-us_topic_0000001750414058_fig135704512412"></a>
![](../figures/nic_-csv.png "nic_-csv")

**Table 2** Field description

|Field|Description|
|--|--|
|Device_id|Device ID|
|Timestamp(us)|Timestamp (μs)|
|Bandwidth(MB/s)|Bandwidth (MB/s)|
|Rx Bandwidth efficiency(%)|RX bandwidth utilization|
|rxPacket/s|Packets received per second|
|rxError rate(%)|RX packet error rate|
|rxDropped rate(%)|RX packet loss rate|
|Tx Bandwidth efficiency(%)|TX bandwidth utilization|
|txPacket/s|Packets transmitted per second|
|txError rate(%)|TX packet error rate|
|txDropped rate(%)|TX packet loss rate|
|funcId|Network node|
<!-- end id59 -->

<!-- npu="A3,910b,910" id60 -->
#### roce (RoCE Bandwidth)<a name="en-us_TOPIC_0000002509503223"></a>

Timeline information of the RoCE bandwidth data is displayed on the **RoCE** track in `msprof_*.json`. The summary information is aggregated in `roce_*.csv`.

**Supported Products<a name="en-us_topic_0000001750572972_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Not supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Not supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas Inference products: Not supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas Training products: Supported
<!-- end id6 -->

**RoCE Track in msprof_*.json<a name="en-us_topic_0000001750572972_section11622953115117"></a>**

The following figure shows data on the **RoCE** track in `msprof_*.json`.

**Figure 1**  RoCE track<a name="en-us_topic_0000001750572972_fig12169145011241"></a>
![](../figures/RoCE_track.png "RoCE track")

**Table 1** Field description

|Field|Description|
|--|--|
|Tx/Rx_Dropped_Rate|TX/RX packet loss rate|
|Tx/Rx_Error_Rate|TX/RX packet error rate|
|Tx/Rx_Packets|Packets transmitted/received per second|
|Tx/Rx_Bandwidth_Efficiency|TX/RX bandwidth utilization|

**`roce_*.csv` File<a name="en-us_topic_0000001750572972_section11791341554"></a>**

The following example shows the content format of `roce_*.csv`.

**Figure 2**  roce_*.csv<a name="en-us_topic_0000001750572972_fig8322115682418"></a>
![](../figures/roce_-csv.png "roce_-csv")

**Table 2** Field description

|Field|Description|
|--|--|
|Device_id|Device ID|
|Timestamp(us)|Timestamp (μs)|
|Bandwidth(MB/s)|Bandwidth (MB/s)|
|Rx Bandwidth efficiency(%)|RX bandwidth utilization|
|rxPacket/s|Packets received per second|
|rxError rate(%)|RX packet error rate|
|rxDropped rate(%)|RX packet loss rate|
|Tx Bandwidth efficiency(%)|TX bandwidth utilization|
|txPacket/s|Packets transmitted per second|
|txError rate(%)|TX packet error rate|
|txDropped rate(%)|TX packet loss rate|
|funcId|Port ID, which is used to distinguish multiple ports on a device|
<!-- end id60 -->

<!-- npu="950,A3,910b,910,310p" id61 -->
#### pcie (PCIe Bandwidth)<a name="en-us_TOPIC_0000002477303256"></a>

Timeline information of the PCIe bandwidth data is displayed on the **PCIe** track in `msprof_*.json`. The summary information is aggregated in `pcie_*.csv`.

**Supported Products<a name="en-us_topic_0000001797493789_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Not supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas Inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas Training products: Supported
<!-- end id6 -->

**PCIe Track in msprof_*.json<a name="en-us_topic_0000001797493789_section11622953115117"></a>**

The following figure shows data on the **PCIe** track in `msprof_*.json`.

**Figure 1**  PCIe track<a name="en-us_topic_0000001797493789_fig35584202518"></a>
![](../figures/PCIe_track.png "PCIe track")

**Table 1** Field description

|Field|Description|
|--|--|
|PCIe_cpl|Throughput of completion packets for received write requests (MB/s). `TX` indicates transmit, and `RX` indicates receive.|
|PCIe_nonpost|PCIe non-posted data transmission bandwidth (MB/s). `TX` indicates transmit, and `RX` indicates receive.|
|PCIe_nonpost_latency|Transmission latency in PCIe Non-Posted mode (μs). `TX` indicates transmit, and `RX` indicates receive. `PCIe_nonpost_latency` does not involve `TX`. The value is fixed at `0`.|
|PCIe_post|PCIe posted data transmission bandwidth (MB/s). `TX` indicates transmit, and `RX` indicates receive.|

**`pcie_*.csv` File<a name="en-us_topic_0000001797493789_section12139135285518"></a>**

The following example shows the content format of `pcie_*.csv`.

**Figure 2**  pcie_*.csv<a name="en-us_topic_0000001797493789_fig97188812514"></a>
![](../figures/pcie_-csv.png "pcie_-csv")

**Table 2** Field description

|Field|Description|
|--|--|
|Device_id|Device ID|
|Mode|Mode. Valid values:<br>&#8226; `Tx_p_avg(MB/s)`: average PCIe posted data transmission bandwidth at the TX side (MB/s). `TX` indicates transmit, and `RX` indicates receive.<br>&#8226; `Tx_np_avg(MB/s)`: average PCIe non-posted data transmission bandwidth at the TX side (MB/s).<br>&#8226; `Tx_cpl_avg(MB/s)`: average throughput of completion packets for received write requests at the TX side (MB/s).<br>&#8226; `Tx_latency_avg (us)`: average PCIe non-posted transmission latency at the TX side (μs).<br>&#8226; `Rx_p_avg(MB/s)`: average PCIe posted data transmission bandwidth at the RX side (MB/s).<br>&#8226; `Rx_np_avg (MB/s)`: average PCIe non-posted data transmission bandwidth at the RX side (MB/s).<br>&#8226; `Rx_cpl_avg(MB/s)`: average throughput of completion packets for received write requests at the RX side (MB/s).|
|Min, Max, Avg|Minimum, maximum, and average values.|
<!-- end id61 -->

<!-- npu="A3,910b,310b" id62 -->
#### Acc PMU (Accelerator Bandwidth and Concurrency Information)<a name="en-us_TOPIC_0000002509383203"></a>

The accelerator bandwidth and concurrency data does not contain summary information. The timeline information is displayed on the **Acc PMU** track in `msprof_*.json`.

**Supported Products<a name="en-us_topic_0000001750723840_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Not supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas Inference products: Not supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas Training products: Not supported
<!-- end id6 -->

**Acc PMU Track in msprof_*.json<a name="en-us_topic_0000001750723840_section432932191111"></a>**

The following figure shows data on the **Acc PMU** track in `msprof_*.json`.

**Figure 1**  Acc PMU track<a name="en-us_topic_0000001750723840_fig19052202251"></a>
![](../figures/Acc-PMU_track.png "Acc-PMU track")

**Table 1** Field description

|Field|Description|
|--|--|
|read_bandwidth|Read bandwidth of the DVPP and DSA accelerators|
|read_ost|Concurrent read operations of the DVPP and DSA accelerators|
|write_bandwidth|Write bandwidth of the DVPP and DSA accelerators|
|write_ost|Concurrent write operations of the DVPP and DSA accelerators|
<!-- end id62 -->

<!-- npu="A3,910b,310b" id63 -->
#### Stars Soc Info (SoC Transmission Bandwidth Information)<a name="en-us_TOPIC_0000002509503225"></a>

The SoC transmission bandwidth information does not contain summary information. The timeline information is displayed on the **Stars Soc Info** track in `msprof_*.json`.

**Supported Products<a name="en-us_topic_0000001797682569_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Not supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Not supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Not supported
<!-- end id6 -->

**Stars Soc Info Track in msprof_*.json<a name="en-us_topic_0000001797682569_section432932191111"></a>**

The following figure shows data on the **Stars Soc Info** track in `msprof_*.json`.

**Figure 1**  Stars Soc Info track<a name="en-us_topic_0000001797682569_fig125031026102512"></a>
![](../figures/Stars_Soc_Info_track.png "Stars Soc Info track")

**Table 1** Field description

|Field|Description|
|--|--|
|L2 Buffer Bw Level|L2 buffer bandwidth level information. When buffer bandwidth information is available, avoid using this field as a reference, as it provides only coarse-grained statistics.|
|Mata Bw Level|Mata bandwidth level information. The load level is indicated by a numerical value in ascending order. A higher value indicates a heavier load. This can be used to analyze the change trend of bandwidth load. <!-- codespell:ignore mata -->|
<!-- end id63 -->

<!-- npu="950,A3,910b" id64 -->
#### Stars Chip Trans (Inter-Chip Transmission Bandwidth Information)<a name="en-us_TOPIC_0000002477303258"></a>

The inter-chip transmission bandwidth data does not contain summary information. The timeline information is displayed on the **Stars Chip Trans** track in `msprof_*.json`.

**Supported Products<a name="en-us_topic_0000001750882752_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Not supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Not supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Not supported
<!-- end id6 -->

**Stars Chip Trans Track in msprof_*.json<a name="en-us_topic_0000001750882752_section11622953115117"></a>**

The following figure shows data on the **Stars Chip Trans** track in `msprof_*.json`.

**Figure 1**  Stars Chip Trans track<a name="en-us_topic_0000001750882752_fig16602113442510"></a>
![](../figures/Stars_Chip_Trans_track.png "Stars Chip Trans track")

**Table 1** Field description

|Field|Description|
|--|--|
|PA Link Rx|PA traffic reception level. When collective communication bandwidth is available, it is not recommended to refer to this field value, as it is a coarse-grained statistical value. 950PR&950DT products do not support this data.|
|PA Link Tx|PA traffic transmission level. When collective communication bandwidth is available, it is not recommended to refer to this field value, as it is a coarse-grained statistical value. 950PR&950DT products do not support this data.|
|PCIE Read Bandwidth|PCIe read bandwidth. When PCIe bandwidth is available, it is not recommended to refer to this field value, as it is a coarse-grained statistical value. Only 950PR&950DT products support this data.|
|PCIE Write Bandwidth|PCIe write bandwidth. When PCIe bandwidth is available, it is not recommended to refer to this field value, as it is a coarse-grained statistical value. Only 950PR&950DT products support this data.|
<!-- end id64 -->

#### llc_read_write (L3 Cache Read/Write Rate)<a name="en-us_TOPIC_0000002477463240"></a>

The timeline information of the L3 cache read/write rate data is displayed on the **LLC** track in `msprof_*.json`. The summary information is aggregated in `llc_read_write_*.csv`.

**Supported Products<a name="en-us_topic_0000001750960004_section1413114612162"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Supported
<!-- end id6 -->

**LLC Track in msprof_*.json<a name="en-us_topic_0000001750960004_section12203141812107"></a>**

The following figure shows data on the **LLC** track in `msprof_*.json`.

**Figure 1**  LLC track<a name="en-us_topic_0000001750960004_fig197198423259"></a>
![](../figures/LLC_track.png "LLC track")

**Table 1** Field description

|Field|Description|
|--|--|
|LLC {ID} Read/Throughput|L3 cache read throughput|
|LLC {ID} Write/Throughput|L3 cache write throughput|
|LLC {ID} Read/Hit Rate|L3 cache read hit rate|
|LLC {ID} Write/Hit Rate|L3 cache write hit rate|

**`llc_read_write_*.csv` File<a name="en-us_topic_0000001750960004_section11791341554"></a>**

The following example shows the content format of `llc_read_write_*.csv`.

**Figure 2**  llc_read_write_*.csv<a name="en-us_topic_0000001750960004_fig1718935117257"></a>
![](../figures/llc_read_write_-csv.png "llc_read_write_-csv")

**Table 2** Field description

|Field|Description|
|--|--|
|Device_id|Device ID|
|Mode|Mode|
|Task|Task ID|
|Hit Rate(%)|L3 cache hit rate|
|Throughput(MB/s)|L3 cache throughput (MB/s)|

<!-- npu="950,A3,910b,910,310b" id65 -->
#### dvpp (DVPP Information)<a name="en-us_TOPIC_0000002477463244"></a>

The DVPP data does not contain timeline information. The summary information is aggregated in `dvpp_*.csv`.

**Supported Products<a name="en-us_topic_0000001798325341_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Not supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Supported
<!-- end id6 -->

**`dvpp_*.csv` File<a name="en-us_topic_0000001798325341_section11791341554"></a>**

The following example shows the content format of `dvpp_*.csv`.

**Figure 1**  dvpp_*.csv<a name="en-us_topic_0000001798325341_fig123751313132713"></a>
![](../figures/dvpp_-csv.png "dvpp_-csv")

**Table 1** Field description

|Field|Description|
|--|--|
|Device_id|Device ID.|
|Dvpp Id|Engine group ID. Currently, each engine type has only one group. Therefore, the value of this field is always `0`.|
|Engine Type|Engine type, such as `VDEC`, `JPEGD`, and `PNGD`.|
|Engine ID|ID of each engine instance in an engine group.|
|All Time(us)|Execution duration of the current engine in the sampling period (µs).|
|All Frame|Number of frames processed in the sampling period.|
|All Utilization(%)|Engine utilization in the sampling period, calculated as: Execution duration of the current engine/Sampling period.|
<!-- end id65 -->

#### ai_cpu_top_function (AICPU Top Functions)<a name="en-us_TOPIC_0000002509383209"></a>

The AICPU top function data does not contain timeline information. The summary information is aggregated in `ai_cpu_top_function_*.csv`.

**Supported Products<a name="en-us_topic_0000001798284377_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Supported
<!-- end id6 -->

**`ai_cpu_top_function_*.csv` File<a name="en-us_topic_0000001798284377_section11791341554"></a>**

The following example shows the content format of `ai_cpu_top_function_*.csv`.

**Figure 1**  ai_cpu_top_function_*.csv<a name="en-us_topic_0000001798284377_fig20671163622713"></a>
![](../figures/ai_cpu_top_function_-csv.png "ai_cpu_top_function_-csv")

**Table 1** Field description

|Field|Description|
|--|--|
|Device_id|Device ID|
|Function|Name of a top function of AICPU|
|Module|Module where the function is located|
|Cycles|Cycles taken to execute the function in the sampling period|
|Cycles(%)|Percentage of cycles taken to execute the function in the sampling period|

#### ai_cpu_pmu_events (AICPU PMU Events)<a name="en-us_TOPIC_0000002509503231"></a>

The AICPU PMU event data does not contain timeline information. The summary information is aggregated in `ai_cpu_pmu_events_*.csv`.

**Supported Products<a name="en-us_topic_0000001751325686_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas Inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas Training products: Supported
<!-- end id6 -->

**`ai_cpu_pmu_events_*.csv` File<a name="en-us_topic_0000001751325686_section11791341554"></a>**

The following example shows the content format of `ai_cpu_pmu_events_*.csv`.

**Figure 1**  ai_cpu_pmu_events_*.csv<a name="en-us_topic_0000001751325686_fig9742143132713"></a>
![](../figures/ai_cpu_pmu_events_-csv.png "ai_cpu_pmu_events_-csv")

**Table 1** Field description

|Field|Description|
|--|--|
|Device_id|Device ID|
|Event|Register value|
|Name|Event name|
|Count|Register count value|

#### ctrl_cpu_top_function (Ctrl CPU Top Functions)<a name="en-us_TOPIC_0000002477303264"></a>

The Ctrl CPU top function data does not contain timeline information. The summary information is aggregated in `ctrl_cpu_top_function_*.csv`.

**Supported Products<a name="en-us_topic_0000001798325349_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas Inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas Training products: Supported
<!-- end id6 -->

**`ctrl_cpu_top_function_*.csv` File<a name="en-us_topic_0000001798325349_section11791341554"></a>**

The following example shows the content format of `ctrl_cpu_top_function_*.csv`.

**Figure 1**  ctrl_cpu_top_function_*.csv<a name="en-us_topic_0000001798325349_fig116201349122718"></a>
![](../figures/ctrl_cpu_top_function_-csv.png "ctrl_cpu_top_function_-csv")

**Table 1** Field description

|Field|Description|
|--|--|
|Device_id|Device ID|
|Function|Name of a top function of Ctrl CPU|
|Module|Module where the function is located|
|Cycles|Cycles taken to execute the function in the sampling period|
|Cycles(%)|Percentage of cycles taken to execute the function in the sampling period|

#### ctrl_cpu_pmu_events (Ctrl CPU PMU Events)<a name="en-us_TOPIC_0000002477463246"></a>

The Ctrl CPU PMU event data does not contain timeline information. The summary information is aggregated in `ctrl_cpu_pmu_events_*.csv`.

**Supported Products<a name="en-us_topic_0000001751484602_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Supported
<!-- end id6 -->

**`ctrl_cpu_pmu_events_*.csv` File<a name="en-us_topic_0000001751484602_section11791341554"></a>**

The following example shows the content format of `ctrl_cpu_pmu_events_*.csv`.

**Figure 1**  ctrl_cpu_pmu_events_*.csv<a name="en-us_topic_0000001751484602_fig01371555142714"></a>
![](../figures/ctrl_cpu_pmu_events_-csv.png "ctrl_cpu_pmu_events_-csv")

**Table 1** Field description

|Field|Description|
|--|--|
|Device_id|Device ID|
|Event|Register value|
|Name|Event name|
|Count|Register count value|

<!-- npu="A3,910b,910,310p,310b" id66 -->
#### ts_cpu_top_function (TS CPU Top Functions)<a name="en-us_TOPIC_0000002509383211"></a>

The TS CPU top function data does not contain timeline information. The summary information is aggregated in `ts_cpu_top_function_*.csv`.

**Supported Products<a name="en-us_topic_0000001798284385_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Not supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Supported
<!-- end id6 -->

**`ts_cpu_top_function_*.csv` File<a name="en-us_topic_0000001798284385_section11791341554"></a>**

The following example shows the content format of `ts_cpu_top_function_*.csv`.

**Figure 1**  ts_cpu_top_function_*.csv<a name="en-us_topic_0000001798284385_fig633819114286"></a>
![](../figures/ts_cpu_top_function_-csv.png "ts_cpu_top_function_-csv")

**Table 1** Field description

|Field|Description|
|--|--|
|Device_id|Device ID|
|Function|Name of a top function of TS CPU|
|Cycles|Cycles taken to execute the function in the sampling period|
|Cycles(%)|Percentage of cycles taken to execute the function in the sampling period|
<!-- end id66 -->

<!-- npu="A3,910b,910,310p,310b" id67 -->
#### ts_cpu_pmu_events (TS CPU PMU Events)<a name="en-us_TOPIC_0000002509503233"></a>

The TS CPU PMU event data does not contain timeline information. The summary information is aggregated in `ts_cpu_pmu_events_*.csv`.

**Supported Products<a name="en-us_topic_0000001751325694_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Not supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Supported
<!-- end id6 -->

**`ts_cpu_pmu_events_*.csv` File<a name="en-us_topic_0000001751325694_section11791341554"></a>**

The following example shows the content format of `ts_cpu_pmu_events_*.csv`.

**Figure 1**  ts_cpu_pmu_events_*.csv<a name="en-us_topic_0000001751325694_fig1666014619286"></a>
![](../figures/ts_cpu_pmu_events_-csv.png "ts_cpu_pmu_events_-csv")

**Table 1** Field description

|Field|Description|
|--|--|
|Device_id|Device ID|
|Event|Register value|
|Name|Event name|
|Count|Register count value|
<!-- end id67 -->

#### host_cpu_usage (Host-side CPU Utilization)<a name="en-us_TOPIC_0000002477463248"></a>

The host-side CPU utilization data is displayed on the **CPU Usage** track in `msprof_*.json`. The summary information is aggregated in `host_cpu_usage_*.csv`.

**Supported Products<a name="en-us_topic_0000001751778214_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas Inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas Training products: Supported
<!-- end id6 -->

**CPU Usage Track in msprof_*.json<a name="en-us_topic_0000001751778214_section11622953115117"></a>**

The following figure shows data on the **CPU Usage** track in `msprof_*.json`.

**Figure 1**  CPU Usage track<a name="en-us_topic_0000001751778214_fig03894179287"></a>
![](../figures/CPU_Usage_track.png "CPU Usage track")

**Table 1** Field description

|Field|Description|
|--|--|
|CPU {ID}|CPU ID|
|CPU Avg|Average CPU utilization|
|usage|Usage.|

**`host_cpu_usage_*.csv` File<a name="en-us_topic_0000001751778214_section11791341554"></a>**

The following example shows the content format of `host_cpu_usage_*.csv`.

**Figure 2**  host_cpu_usage_*.csv<a name="en-us_topic_0000001751778214_fig1156013718322"></a>
![](../figures/host_cpu_usage_-csv.png "host_cpu_usage_-csv")

**Table 2** Field description

|Field|Description|
|--|--|
|Device_id|Device ID (displayed as `host` for host-side data)|
|Total Cpu Numbers|Total number of CPU cores in the system|
|Occupied Cpu Numbers|Number of CPU cores occupied by processes|
|Recommend Cpu Numbers|Number of CPU cores in use, or the recommended CPU core allocation in virtualization scenarios|

#### CPU Freq (Host-side CPU Frequency)<a name="en-us_TOPIC_0000002477463249"></a>

Host-side CPU frequency data is displayed at the CPU Freq level of the `msprof_*.json` file, with no summary information.

**Product Support**

<!-- npu="950" id1 -->

- 950PR&950DT products: Supported
  <!-- end id1 -->
  <!-- npu="A3" id2 -->
- Atlas A3 products: Supported
  <!-- end id2 -->
  <!-- npu="910b" id3 -->
- Atlas A2 products: Supported
  <!-- end id3 -->
  <!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
  <!-- end id4 -->
  <!-- npu="310p" id5 -->
- Atlas inference products: Supported
  <!-- end id5 -->
  <!-- npu="910" id6 -->
- Atlas training products: Supported
  <!-- end id6 -->

**CPU Freq Level Data Description of the `msprof_*.json` File**

`msprof_*.json` The CPU Freq hierarchy data in the file is shown in the following figure.

**Figure 1**  CPU Freq hierarchy

![cpu_freq](../figures/cpu_freq.png)

The figure above records the CPU frequency at each moment during collection.

**Table 1**  Field Description

| Field Name | Field Meaning |
| -------- | -------- |
| CPU {ID} | CPU ID. |

#### host_mem_usage (Host-side Memory Usage)<a name="en-us_TOPIC_0000002509383213"></a>

Timeline information about host-side memory usage is displayed on the **Memory Usage** track in `msprof_*.json`. The summary information is aggregated in `host_mem_usage_*.csv`.

**Supported Products<a name="en-us_topic_0000001751619310_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas Inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas Training products: Supported
<!-- end id6 -->

**Memory Usage Track in msprof_*.json<a name="en-us_topic_0000001751619310_section11622953115117"></a>**

The following figure shows data on the **Memory Usage** track in `msprof_*.json`.

**Figure 1**  Memory Usage track<a name="en-us_topic_0000001751619310_fig142149295285"></a>
![](../figures/Memory_Usage_track.png "Memory Usage track")

**Table 1** Field description

|Field|Description|
|--|--|
|Memory Usage|Memory usage|

**`host_mem_usage_*.csv` File<a name="en-us_topic_0000001751619310_section11791341554"></a>**

The following example shows the content format of `host_mem_usage_*.csv`.

**Figure 2**  host_mem_usage_*.csv<a name="en-us_topic_0000001751619310_fig10818133753117"></a>
![](../figures/host_mem_usage_-csv.png "host_mem_usage_-csv")

**Table 2** Field description

|Field|Description|
|--|--|
|Device_id|Device ID (displayed as `host` for host-side data)|
|Total Memory(KB)|Total system memory (KB)|
|Peak Used Memory(KB)|Peak memory usage (KB)|
|Recommend Memory(KB)|Recommended memory allocation in virtualization scenarios (KB)|

#### host_disk_usage (Host-side Drive I/O Usage)<a name="en-us_TOPIC_0000002509503235"></a>

Timeline information about host-side drive I/O usage is displayed on the **Disk Usage** track in `msprof_*.json`. The summary information is aggregated in `host_disk_usage_*.csv`.

**Supported Products<a name="en-us_topic_0000001798578961_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas Inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas Training products: Supported
<!-- end id6 -->

**Disk Usage Track in msprof_*.json<a name="en-us_topic_0000001798578961_section11622953115117"></a>**

The following figure shows data on the **Disk Usage** track in `msprof_*.json`.

**Figure 1**  Disk Usage track<a name="en-us_topic_0000001798578961_fig2438443142810"></a>
![](../figures/Disk_Usage_track.png "Disk Usage track")

**Table 1** Field description

|Field|Description|
|--|--|
|Disk Usage|Drive usage|

**`host_disk_usage_*.csv` File<a name="en-us_topic_0000001798578961_section11791341554"></a>**

The following example shows the content format of `host_disk_usage_*.csv`.

**Figure 2**  host_disk_usage_*.csv<a name="en-us_topic_0000001798578961_fig169961347312"></a>
![](../figures/host_disk_usage_-csv.png "host_disk_usage_-csv")

**Table 2** Field description

|Field|Description|
|--|--|
|Device_id|Device ID (displayed as `host` for host-side data)|
|Peak Disk Read(KB/s)|Peak drive read rate (KB/s)|
|Recommend Disk Read(KB/s)|Recommended drive read rate in virtualization scenarios (KB/s)|
|Peak Disk Write(KB/s)|Peak drive write rate (KB/s)|
|Recommend Disk Write(KB/s)|Recommended drive write rate in virtualization scenarios (KB/s)|

#### host_network_usage (Host-side Network I/O Usage)<a name="en-us_TOPIC_0000002477303268"></a>

Timeline information about host-side network I/O usage is displayed on the **Network Usage** track in `msprof_*.json`. The summary information is aggregated in `host_network_usage_*.csv`.

**Supported Products<a name="en-us_topic_0000001798698005_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Supported
<!-- end id6 -->

**Network Usage Track in msprof_*.json<a name="en-us_topic_0000001798698005_section11622953115117"></a>**

The following figure shows data on the **Network Usage** track in `msprof_*.json`.

**Figure 1**  Network Usage track<a name="en-us_topic_0000001798698005_fig9276175712815"></a>
![](../figures/Network_Usage_track.png "Network Usage track")

**Table 1** Field description

|Field|Description|
|--|--|
|Network Usage|Network I/O usage|

**`host_network_usage_*.csv` File<a name="en-us_topic_0000001798698005_section11791341554"></a>**

The following example shows the content format of `host_network_usage_*.csv`.

**Figure 2**  host_network_usage_*.csv<a name="en-us_topic_0000001798698005_fig16572542193015"></a>
![](../figures/host_network_usage_-csv.png "host_network_usage_-csv")

**Table 2** Field description

|Field|Description|
|--|--|
|Device_id|Device ID (displayed as `host` for host-side data)|
|Netcard Speed(KB/s)|NIC rated rate (KB/s)|
|Peak Used Speed(KB/s)|Maximum network rate (KB/s)|
|Recommend Speed(KB/s)|Recommended network rate in virtualization scenarios (KB/s)|

#### os_runtime_statistic (Host-side syscall and pthreadcall)<a name="en-us_TOPIC_0000002477463250"></a>

Timeline information of the syscall and pthreadcall data on the host is displayed on the **OS Runtime API** track in `msprof_*.json`. The summary information is aggregated in `os_runtime_statistic_*.csv`.

**Supported Products<a name="en-us_topic_0000001751778218_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Supported
<!-- end id6 -->

**OS Runtime API Track in msprof_*.json<a name="en-us_topic_0000001751778218_section11622953115117"></a>**

The following figure shows data on the **OS Runtime API** track in `msprof_*.json`.

**Figure 1**  OS Runtime API track<a name="en-us_topic_0000001751778218_fig144942132296"></a>
![](../figures/OS_runtime_API_track.png "OS runtime API track")

**Table 1** Field description

|Field|Description|
|--|--|
|Title|API name of a component. As shown in the figure, `pthread_mutex_unlock` is selected.|
|Start|Start timestamp on the timeline, which is automatically aligned by `chrome://tracing` (ms).|
|Wall Duration|Duration of the current API call (ms).|

**`os_runtime_statistic_*.csv` File<a name="en-us_topic_0000001751778218_section11791341554"></a>**

The following example shows the content format of `os_runtime_statistic_*.csv`.

**Figure 2**  os_runtime_statistic_*.csv<a name="en-us_topic_0000001751778218_fig1425753011116"></a>
![](../figures/os_runtime_statistic_-csv.png "os_runtime_statistic_-csv")

**Table 2** Field description

|Field|Description|
|--|--|
|Device_id|Device ID (displayed as `host` for host-side data)|
|Process ID|Process ID|
|Thread ID|Thread ID|
|Name|API name|
|Time(%)|Percentage of the total execution duration of the API|
|Time(us)|Total execution duration of the API (μs)|
|Count|API call count|
|Avg(us), Max(us), Min(us)|Average, maximum, and minimum durations of the API calls (μs)|

#### cpu_usage (Host-side System CPU Utilization)<a name="en-us_TOPIC_0000002509383215"></a>

The host-side system CPU utilization data does not contain timeline information. The summary information is aggregated in `cpu_usage_*.csv`.

**Supported Products<a name="en-us_topic_0000001751619314_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Supported
<!-- end id6 -->

**`cpu_usage_*.csv` File<a name="en-us_topic_0000001751619314_section11791341554"></a>**

The following example shows the content format of `cpu_usage_*.csv`.

**Figure 1**  cpu_usage_*.csv<a name="en-us_topic_0000001751619314_fig514903822911"></a>
![](../figures/cpu_usage_-csv-0.png "cpu_usage_-csv-0")

**Table 1** Field description

|Field|Description|
|--|--|
|Device_id|Device ID (displayed as `host` for host-side data)|
|Cpu Type|CPU type|
|User(%)|Percentage of time taken to execute user-mode processes|
|Sys(%)|Percentage of time taken to execute kernel-mode processes|
|IoWait(%)|Percentage of I/O wait duration|
|Irq(%)|Percentage of hardware interrupt duration|
|Soft(%)|Percentage of software interrupt duration|
|Idle(%)|Percentage of idle duration|

#### process_cpu_usage (Host-side Process CPU Utilization)<a name="en-us_TOPIC_0000002509503237"></a>

The CPU utilization data of host-side processes does not contain timeline information. The summary information is aggregated in `process_cpu_usage_*.csv`.

**Supported Products<a name="en-us_topic_0000001798578965_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas Training products: Supported
<!-- end id6 -->

**`process_cpu_usage_*.csv` File<a name="en-us_topic_0000001798578965_section11791341554"></a>**

The following example shows the content format of `process_cpu_usage_*.csv`.

**Figure 1**  process_cpu_usage_*.csv<a name="en-us_topic_0000001798578965_fig18181124942913"></a>
![](../figures/process_cpu_usage_-csv-1.png "process_cpu_usage_-csv-1")

**Table 1** Field description

|Field|Description|
|--|--|
|Device_id|Device ID (displayed as `host` for host-side data)|
|PID|Process ID|
|Name|Process name|
|CPU(%)|CPU utilization of the process|

#### sys_mem (Host-side System Memory Usage)<a name="en-us_TOPIC_0000002477303270"></a>

The host-side system memory usage data does not contain timeline information. The summary information is aggregated in `sys_mem_*.csv`.

**Supported Products<a name="en-us_topic_0000001798698009_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas Inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas Training products: Supported
<!-- end id6 -->

**`sys_mem_*.csv` File<a name="en-us_topic_0000001798698009_section11791341554"></a>**

The following example shows the content format of `sys_mem_*.csv`.

**Figure 1**  sys_mem_*.csv<a name="en-us_topic_0000001798698009_fig99825716297"></a>
![](../figures/sys_mem_-csv-2.png "sys_mem_-csv-2")

**Table 1** Field description

|Field|Description|
|--|--|
|Device_id|Device ID (displayed as `host` for host-side data)|
|Memory Total(kB)|Total system memory (KB)|
|Memory Free(kB)|Available system memory (KB)|
|Buffers(kB)|Memory buffer size (KB)|
|Cached(kB)|Cache size (KB)|
|Share Memory(kB)|Shared memory (KB)|
|Commit Limit(kB)|Virtual memory limit (KB)|
|Committed AS(kB)|Memory committed to the system (KB)|
|Huge Pages Total(pages)|Total number of huge pages in the system|
|Huge Pages Free(pages)|Total number of free huge pages in the system|

#### process_mem (Host-side Process Memory Usage)<a name="en-us_TOPIC_0000002477463252"></a>

The memory usage data for processes on the host does not contain timeline information. The summary information is aggregated in `process_mem_*.csv`.

**Supported Products<a name="en-us_topic_0000001800355893_section91616487538"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas Inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas Training products: Supported
<!-- end id6 -->

**`process_mem_*.csv` File<a name="en-us_topic_0000001800355893_section11791341554"></a>**

The following example shows the content format of `process_mem_*.csv`.

**Figure 1**  process_mem_*.csv<a name="en-us_topic_0000001800355893_fig31171443301"></a>

![](../figures/en-us_image_0000002123036985.png)

**Table 1** Field description

|Field|Description|
|--|--|
|Device_id|Device ID (displayed as `host` for host-side data)|
|PID|Process ID|
|Name|Process name|
|Size(pages)|Memory pages used by the process|
|Resident(pages)|Physical memory pages used by the process|
|Shared(pages)|Shared memory pages used by the process|

<!-- npu="950,A3,910b" id68 -->
#### soc_pmu (TLB Hit Rate)<a name="en-us_TOPIC_0000002416100682"></a>

`soc_pmu_*.csv` records the translation lookaside buffer (TLB) hit rate data.

**Product Support<a name="section1568858014"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Not supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Not supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Not supported
<!-- end id6 -->

**File Description<a name="section13876175514481"></a>**

**Figure 1**  soc_pmu_*.csv file<a name="fig1844571018216"></a>
![](../figures/soc_pmu_-csv_file.png "soc_pmu_-csv file")

**Table 1** Field description

| Field       | Description                 |
| ------------- | ------------------------- |
| Device_id     | Device ID.                 |
| Stream Id     | Stream ID of the task.  |
| Task Id       | Task ID           |
| TLB Miss Rate | TLB miss rate|
| TLB Hit Rate  | TLB hit rate  |
| Op Name       | Operator name.               |

> [!NOTE]
>
> When a large number of operator tasks are delivered, the execution duration of each operator is 2 to 3 μs. In this case, the sum of `TLB Miss Rate` and `TLB Hit Rate` may not be 1.
<!-- end id68 -->

<!-- npu="950,A3,910b" id69 -->
#### page_fault (SMMU Error Data)<a name="en-us_TOPIC_0000002416100683"></a>

SMMU page table error data. The file name is page_fault_*.csv. This file records errors that occur when the SMMU performs address translation, page table permission verification, and PTW.

**PTW**: (Page Table Walk). When the CPU accesses a virtual address, it first looks up the corresponding physical address in the TLB. If a TLB miss occurs, the SMMU needs to query the page tables level by level in memory to translate the virtual address into a physical address. This process is called PTW.

**Product Support<a name="section156885801410"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Not supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Not supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Not supported
<!-- end id6 -->

**File Description<a name="section13876175514482"></a>**

**Figure 1**  page_fault_*.csv File<a name="fig1844571018213"></a>
![](../figures/page_fault.png "page_fault")

**Table 1**  Field Description

| Field Name     | Field Meaning                                                    |
| -------------- | ----------------------------------------------------------- |
| Device_id      | Device ID.                                                    |
| Stream Id      | ID of the stream where the task resides.                                     |
| Task Id        | ID of the task.                                              |
| Page Fault Num | Number of errors that occur during SMMU address translation, page table permission check, and PTW. |
| Op Name        | Operator Name.                                                  |
<!-- end id69 -->

<!-- npu="950" id70 -->
#### ccu_mission (Collective Communication Instruction Information)<a name="en-us_TOPIC_0000002344234016"></a>

Timeline information of the collective communication instructions is displayed on the **CCU** track in `msprof_*.json`. The summary information is aggregated in `ccu_mission_*.csv`.

**Product Support<a name="section156885801411"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Not supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Not supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Not supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Not supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Not supported
<!-- end id6 -->

**CCU Track in `msprof_*.json`<a name="section11622953115117"></a>**

The following figure shows data on the **CCU** track in `msprof_*.json`.

**Figure 1**  CCU track
![ccu_track](../figures/ccu_track.png)

For a Wait event, `Notify Rank ID` shows the remote rank IDs reported by the host for that instruction. A single ID is an integer. Multiple IDs appear as a comma-separated string in the reported order, for example, `"17,0,17"`. If no valid ID matches the instruction, the timeline omits the field and the corresponding CSV cell is blank.

**`ccu_mission_*.csv` File<a name="section13876175514481"></a>**

**Figure 1**  ccu_mission_*.csv<a name="fig1844571018214"></a>

![](../figures/en-us_image_0000002378234113.png)

**Table 1** Field description

| Field                    | Description                              |
| -------------------------- | -------------------------------------- |
| Device_id                  | Device ID                              |
| Stream ID                  | Stream ID of the task               |
| Task Id                    | Task ID                        |
| Instruction ID             | Instruction ID of the collective communication task              |
| Instruction Start Time(us) | Start time of the collective communication task instruction (μs)|
| Instruction Duration(us)   | Duration of the collective communication task instruction (μs)|
| Notify Instruction ID      | ID of the instruction for which the collective communication task waits            |
| Notify Rank ID             | Remote rank IDs associated with the wait instruction. |
| Notify Duration(us)        | Wait duration of the collective communication task (μs)    |
<!-- end id70 -->

<!-- npu="960,950" id71 -->
#### ccu_channel (CCU Channel Data)<a name="en-us_TOPIC_0000002420022685"></a>

The channel data of the collective communication unit (CCU) does not contain timeline information. The summary information is aggregated in `ccu_channel_*.csv`. The column layout depends on the product. For field descriptions, see the following tables.

**Product Support<a name="section156885801412"></a>**

<!-- npu="960" id56 -->
- 960PR&960DT products: Supported
<!-- end id56 -->
<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Not supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Not supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Not supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Not supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Not supported
<!-- end id6 -->

**File Description<a name="section13876175514481"></a>**

<!-- npu="950" id91 -->
**Figure 1**  ccu_channel_*.csv (950PR&950DT products)<a name="fig1844571018215"></a>

![](../figures/en-us_image_0000002386383444.png)

**Table 1** Field description (950PR&950DT products)

| Field             | Description                              |
| ------------------- | -------------------------------------- |
| Device_id           | Device ID                              |
| Channel Id          | ID of the channel used for collective communication                |
| Timestamp(us)       | Timestamp (μs)                    |
| Max Bandwidth(MB/s) | Maximum bandwidth of the channel at the current time (MB/s)|
| Min Bandwidth(MB/s) | Minimum bandwidth of the channel at the current time (MB/s)|
| Avg Bandwidth(MB/s) | Average bandwidth of the channel at the current time (MB/s)|
<!-- end id91 -->

<!-- npu="960" id92 -->
**Figure 2**  ccu_channel_*.csv (960PR&960DT products)

![](../figures/ccu_channel_960_csv.png)

**Table 2** Field description (960PR&960DT products)

| Field       | Description                                                                        |
| ----------- | ---------------------------------------------------------------------------------- |
| Device_id   | Device ID                                                                          |
| Channel Id  | ID of the channel used for collective communication                                |
| Die Id      | ID of the die to which the channel belongs                                          |
| Timestamp(us) | Timestamp (μs)                                                                    |
| Avg Delay   | Average delay of the channel. The value is the raw hardware counter and is not converted to a time unit. |
| Max Delay   | Maximum delay of the channel. The value is the raw hardware counter and is not converted to a time unit. |
<!-- end id92 -->
<!-- end id71 -->

<!-- npu="950" id72 -->
#### ub (UB Bandwidth Data)<a name="en-us_TOPIC_0000002378351781"></a>

Timeline information of the UB bandwidth data is displayed on the **UB** track in `msprof_*.json`. The summary information is aggregated in `ub_*.csv`.

**Product Support<a name="section156885801414"></a>**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Not supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Not supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Not supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Not supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Not supported
<!-- end id6 -->

**UB Track in msprof_*.json**

The following figure shows data on the UB track in `msprof_*.json`.

**Figure 1** UB track

![img](../figures/UB_track.png)

**Table 1** Field description

| Field  | Description                             |
| -------- | ------------------------------------- |
| UB Port* | RX/TX bandwidth of the corresponding UB port ID. `*` indicates the port ID.|

**ub_*.csv File**

The following example shows the content format of `ub_*.csv`.

**Figure 2** ub_*.csv

![img](../figures/ub_csv.png)

**Table 2** Field description

| Field                 | Description                        |
| ----------------------- | -------------------------------- |
| Device_id               | Device ID                        |
| PortId                  | Port ID                        |
| TimeStamp               | Timestamp (μs)                |
| UBRxPortBandWidth(MB/s) | UB RX bandwidth at the current time (MB/s)|
| UBTxPortBandWidth(MB/s) | UB TX bandwidth at the current time (MB/s)|
<!-- end id72 -->

## PLATFORM_{timestamp}_{random_id}<a name="en-us_TOPIC_0000012509383185"></a>

The `timestamp` and `random_id` in the directory name are taken from the timestamp and random identifier of the associated `PROF_<index>_<timestamp>_<random_id>` directory, respectively. They distinguish different PROF directories created at the same collection time. This directory is generated only when parseable NUMA platform data exists in the raw host data. Existing `PLATFORM_{timestamp}` directories are not migrated automatically.

Currently, only the `platform.db` and `metrics.csv` files are included. The `platform.db` file is used for internal visualization and can be ignored. The `metrics.csv` file records the bandwidth information of each NUMA node in each time segment.

This file is generated when the `msprof --host-sys=numa` parameter is configured during profile data collection.

Currently, this data is used for internal visualization. You can ignore it.

**Supported Products**

<!-- npu="950" id1 -->
- 950PR&950DT products: Supported
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 products: Supported
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 products: Supported
<!-- end id3 -->
<!-- npu="310b" id4 -->
- Atlas 200I/500 A2 inference products: Supported
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas inference products: Supported
<!-- end id5 -->
<!-- npu="910" id6 -->
- Atlas training products: Supported
<!-- end id6 -->

**`metrics.csv`**

The following shows the file content of `metrics.csv`.

**Table 1** Field description

| Field| Description        |
| ------ | ---------------- |
| ts     | Timestamp        |
| value  | Bandwidth        |
| name   | Metric name of the event|

## V6.2 Task Timeline Fields

The following arguments apply to devices identified as V6.2 and require the corresponding raw records.

Task Timeline events add the following arguments, all in ns:

- `Write Latency(ns)`: the converted difference between the end-log counter and the task-end counter. It is 0 for non-V6.2 devices, missing end-log counters, or historical databases without this column. In these cases, 0 does not represent a measured write latency.
- `AIC Preprocessing Stage(ns)` and `AIV Preprocessing Stage(ns)`: the earliest PMU block's `fake_end_time` minus the task start time, matched by device, stream, task, batch/context, and core type.
- `AIC ComputeExecution Stage(ns)` and `AIV ComputeExecution Stage(ns)`: the task duration minus the corresponding preprocessing stage duration.

Stage arguments for a core type are omitted if no PMU block matches, the earliest block lacks a valid `fake_end_time`, or this timestamp is at or before the task start or after the task end. The intermediate database fields `write_latency` and `fake_end_time` carry these values. Historical tables without these columns remain readable; missing data is not used to infer stage durations.
