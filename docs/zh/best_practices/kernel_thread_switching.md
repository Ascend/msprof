# 内核进程频繁切换

## 1. 问题背景

Linux操作系统基于时间片轮转、进程优先级调度机制实现线程调度，系统内核会根据CPU时间片耗尽、任务唤醒、资源竞争、中断触发等场景主动触发线程上下文切换。正常合理的线程切换是系统多任务并发运行的基础，切换频次处于合理区间时不会影响业务稳态性能。

本次客户业务模型基于Linux系统+昇腾平台部署运行，业务核心包含海量轻量任务调度、高频短时计算、多线程轮询监听、数据异步处理等高并发业务场景。业务运行过程中，系统存在大量内核态、用户态线程频繁抢占调度行为，引发超高频率的线程上下文切换。尤其存在时间片分配过小、线程数量过载、任务频繁唤醒与休眠、调度优先级不合理等异常场景时，会极大消耗CPU算力在上下文保存、寄存器读写、调度队列更新等冗余操作上，大幅挤占业务有效算力，造成系统调度开销激增、业务执行连续性断裂，最终导致模型整体运行性能严重损耗。

## 2. 问题现象

客户核心业务服务部署至服务器硬件及昇腾平台运行后，出现运行延迟波动大、任务吞吐不稳定、实时响应超时、CPU有效算力利用率偏低、系统sys开销偏高等性能不达标问题。

经过初步业务排查，确认业务无代码报错、无算子执行异常、无内存泄漏、无硬件资源满载瓶颈，排除业务逻辑、数据链路、环境配置、驱动适配、硬件故障等常规性能问题。结合系统运行监控特征分析，发现系统全局线程上下文切换次数异常暴涨、内核态CPU占用率过高、任务就绪队列堆积，初步判定为内核线程频繁切换引发的业务性能瓶颈。

## 3. 定位过程

为精准定位线程频繁切换的触发场景、切换频次、耗时开销及异常线程点位，本次采用系统调度监控工具、内核调度探针、业务性能剖析工具开展专项数据分析，完整定位流程如下：

1. 全量调度采集。
使用官方ftrace采集工具完成内核调度数据采集，工具详情参考：[ftrace_tools工具](https://gitcode.com/Ascend/msinsight/tree/26.3.0/scripts/ftrace_tools)。
2. 数据联合分析。
将线程上下文切换行为数据与业务Profiler性能数据、CPU占用数据、任务吞吐数据、延迟波动数据进行交叉比对、关联分析，匹配业务性能劣化时段与线程高频切换时段的对应关系，区分正常调度切换与异常高频切换场景。

   联合分析所需数据的采集、存放与对齐方法如下。

   采集业务Profiler性能数据：使用MindStudio Profiler采集，并通过`--host-sys=cpu`打开Host侧CPU利用率与频率采集，使Profiling数据中包含时序化的CPU占用数据。

   ```bash
   msprof --output=./output --application="python3 train.py" --host-sys=cpu
   ```

   采集内核调度数据：采集时长应覆盖业务性能劣化的时段，CPU范围覆盖业务实际使用的核。

   ```bash
   sudo python trace_record.py --record_time=30 --cpu=0-15 --output=trace.dat
   ```

   对齐时间轴：转换时通过`--profiling_data`指定Profiling输出目录（多卡场景可指定为包含多卡的上级目录），`trace_convert.py`会读取该目录下的`start_info`、`end_info`，将ftrace时间换算到Profiling时间轴。

   ```bash
   python trace_convert.py \
     --input=trace.dat \
     --output=ftrace_data.db \
     --format=db \
     --profiling_data=./output
   ```

   叠加查看：在MindStudio Insight中先导入Profiling数据，再在同一工程中导入`ftrace_data.db`，即可在统一时间轴上叠加查看CPU占用曲线，并结合Profiling的迭代与算子时间轴评估任务吞吐与延迟波动，与Process Scheduling、CPU Scheduling视图中的线程切换时刻逐段对照。
3. 异常位点锁定。
通过多维度数据分析精准识别异常行为：业务进程内存在大量轻量短时线程，线程频繁唤醒、休眠、抢占、让出CPU，单秒上下文切换次数远超合理阈值，内核调度开销持续走高，频繁打断业务任务连续执行，导致业务有效计算时间被严重压缩，任务执行碎片化，最终定位出引发性能问题的核心异常线程及调度逻辑。

   “合理阈值”建议按下述量化口径判定，具体取值可按业务实测基线调整：

   - 单线程每秒上下文切换次数超过10000次，判定为切换异常频繁；
   - 非自愿切换占比（`cs_involuntary_count` / `cs_count`）超过50%，判定为抢占严重；
   - 单线程`runnable_us`占其`running_us`、`sleeping_us`、`runnable_us`之和的比例明显偏高，说明调度延迟已成为瓶颈。

   上述指标来自`trace_analyze.py`生成的Excel报告：`task_summary_by_pid`工作表按`comm:pid`汇总了`cs_count`、`cs_involuntary_count`、`running_us`、`sleeping_us`、`runnable_us`。每秒切换次数按该行`cs_count`除以采集时长换算，采集时长即`trace_record.py`的`--record_time`取值；非自愿切换占比按`cs_involuntary_count`除以`cs_count`换算。

   也可直接从ftrace DB中按线程查看切换热点：

   ```bash
   sqlite3 ftrace_data.db "
   SELECT json_extract(s.args,'$.prev_comm') AS comm,
          json_extract(s.args,'$.prev_pid')  AS tid,
          COUNT(*)                            AS cs_count,
          SUM(json_extract(s.args,'$.prev_state') LIKE 'R%') AS cs_involuntary_count
   FROM slice s JOIN thread t ON s.track_id = t.track_id
   WHERE s.name='sched_switch' AND t.tid LIKE 'CPU %'
         AND json_extract(s.args,'$.prev_pid') <> 0
         AND json_extract(s.args,'$.prev_comm') NOT LIKE 'swapper%'
         AND json_extract(s.args,'$.prev_comm') NOT LIKE 'kworker%'
         AND json_extract(s.args,'$.prev_comm') NOT LIKE 'migration%'
   GROUP BY comm, tid
   ORDER BY cs_count DESC
   LIMIT 20;"
   ```

   > 说明：`cs_count`按`prev_pid`（切出方）统计，一次切换计一次，可直接换算为每秒切换次数。`WHERE`中的条件已排除idle（`prev_pid=0`）以及`swapper`、`kworker`、`migration`等内核线程，否则热点排名会被内核线程占满。`prev_state`使用`LIKE 'R%'`以同时覆盖`R`与`R+`（被抢占但仍可运行）两种取值；`trace_analyze.py`当前按严格等于`R`统计，因此本查询得到的`cs_involuntary_count`可能略高于报告值，两者不要求逐条相等。

## 4. 问题根因

1. 系统调度机制固有特性：Linux系统为保障多任务公平调度，默认采用时间片轮转抢占机制，多线程并发场景下天然存在线程上下文切换开销，高并发短时任务场景下该开销会被持续放大。
2. 业务线程设计缺陷（核心根因）：客户业务多线程架构设计不合理，业务创建大量轻量短时工作线程，单线程任务执行耗时极短、频繁退出与重建，或线程长期处于“唤醒-执行-休眠”循环状态，无批量任务处理机制，持续触发内核线程调度切换。
3. 系统调度配置不合理：系统默认时间片配置、调度优先级、nice值、调度策略适配性不足，大量业务线程采用普通分时调度策略，高并发场景下线程抢占无序，加剧频繁切换问题；同时未做线程CPU亲和性绑定，线程频繁跨核调度，进一步放大切换开销。
4. 连锁性能影响：超高频率的线程上下文切换导致系统内核调度开销激增，大量CPU算力消耗在上下文保存恢复、调度队列遍历、线程状态切换等无效操作中，业务有效算力被严重挤占，任务执行连续性断裂，最终造成业务延迟抖动、吞吐下降、算力利用率偏低，整体运行性能不达标。

## 5. 定位方法论总结

针对Linux系统业务部署后出现的调度开销高、性能抖动大、吞吐不稳、CPU有效利用率低的场景，可固化标准化定位流程，快速排查内核线程频繁切换类性能问题：

1. 初步筛查：监控系统全局上下文切换频次、内核态CPU占用率，确认调度开销是否异常，排除硬件瓶颈、资源限制、代码异常、环境配置等常规性能问题。
2. 专项采集：通过工具，采集整机线程切换频次、切换耗时、线程唤醒/休眠记录、CPU调度队列状态等全维度调度数据。
3. 联合分析：结合业务Profiler性能数据、任务耗时数据、CPU资源占用数据，关联线程高频切换高峰与业务性能劣化时段，区分正常调度开销与异常高频切换瓶颈。
4. 精准定位：锁定切换频次最高、频繁唤醒休眠、短时执行的异常线程，明确业务代码中不合理的线程创建、任务调度逻辑，指导业务代码优化与系统调度参数调优。

### 5.1 优化手段与验证

针对第4节的三类根因，可按下列手段逐项治理。每项均应先用同一套ftrace采集与`trace_analyze.py`统计建立基线，改造后按相同口径复采，对比`cs_count`、非自愿切换占比与`running_us`、`runnable_us`的变化来判定收益。

1. 线程CPU亲和性绑定（对应根因3）。
   - 绑核对象：数据预处理、算子下发、任务调度这三类高频工作线程。
   - CPU核区间：按实际核数规划，建议每类线程使用独立核段，不与IRQ处理核、NPU轮询核重叠；多NUMA场景下同时约束内存节点，避免跨节点访存。
   - 进程级命令（对整个进程生效）：

     ```bash
     # NUMA感知：CPU与内存同时绑定到节点0
     numactl --cpunodebind=0 --membind=0 <启动命令>
     # 仅按CPU编号绑定
     taskset -c 0-15 <启动命令>
     ```

   - 线程级绑定：`taskset`、`numactl`作用于进程，若要实现“每类线程独立核段”，需按线程号设置，或在业务代码中用`pthread_setaffinity_np`固化。

     ```bash
     # 按线程ID绑定，<tid>可在trace的thread表中查到
     taskset -pc 0-15 <tid>
     ```

   - 预期收益：减少跨核迁移导致的缓存失效与调度队列切换，`cs_count`中迁移相关切换明显下降。
   - 验证方法：复采后对比同一`comm:pid`的`cs_count`；并在`trace_analyze.py`报告的`task_summary`工作表（按`comm`、`pid`、`cpu_id`拆分）中，确认该线程的`cpu_id`是否由多个收敛为固定值。

2. 调度策略与nice值调整（对应根因3）。
   - 对延迟敏感的关键线程改用实时调度策略并提高优先级：

     ```bash
     # -p 表示修改已存在线程，<pid>可换成具体线程ID
     chrt -f -p 40 <pid>
     ```

   - 对可延迟的后台线程降低优先级，让出CPU给关键线程：

     ```bash
     nice -n 10 <启动命令>
     renice -n 10 -p <pid>
     ```

   - 代码内可用`pthread_setschedparam`、`setpriority`固化上述配置，避免依赖外部命令。
   - 预期收益：关键线程被抢占次数减少，非自愿切换占比下降，`runnable_us`（调度延迟）缩短。
   - 验证方法：复采后对比`cs_involuntary_count`与非自愿切换占比（判定口径见第3节“异常位点锁定”），并观察同一线程`runnable_us`是否下降。

   > 实时调度策略注意事项：内核中断处理线程（`irq/*`）默认使用SCHED_FIFO优先级50，业务线程的实时优先级应低于该值（示例取40），否则会与中断线程同级甚至抢占中断处理。SCHED_FIFO没有时间片，只有同级或更高优先级线程才能抢占，需保证线程内存在阻塞点，否则会长期占用CPU。启用实时策略还需要root权限或足够的`RLIMIT_RTPRIO`，并建议通过`sched_rt_runtime_us`（或cgroup的`cpu.rt_runtime_us`）限制实时带宽，避免实时线程占满CPU引发系统异常。

3. 批量任务合并、减少线程创建（对应根因2，收益最大）。
   - 以线程池替代“每任务一线程”的短生命周期模式，避免频繁创建与退出。
   - 将小批量任务攒批后一次性提交，减少线程唤醒次数。
   - 对“唤醒-执行-休眠”轮询线程改用事件通知机制，或适当增大轮询间隔。
   - 预期收益：直接减少线程创建、销毁与唤醒次数，是`cs_count`下降贡献最大的手段。
   - 验证方法：复采后对比`cs_count`总量与线程条数；在`task_summary_by_pid`工作表中筛选`running_us`偏小、`sleeping_us`占比偏高的`comm:pid`，确认短时线程是否减少（当前工具尚未直接输出短时线程占比，需按此口径人工筛选）。

## 6. 对工具的改进建议

当前内核调度排查工具可完整采集线程切换基础行为数据，但业务关联定位能力不足，为进一步提升问题定位效率，降低人工分析成本，提出优化建议：

1. 新增业务模块归属能力：线程名称与线程ID当前已由trace中的`comm`、`tid`覆盖（对应`thread`表的`thread_name`、`tid`列），可在调度日志与可视化结果中直接查看，无需重复建设；但trace无法表达线程所属的业务模块，建议增加业务模块标识，使数据处理、算子下发、任务调度等功能线程可被直接归类，无需人工溯源代码即可快速定位异常功能线程。
2. 补充尚缺的调度统计维度：`trace_analyze.py`已提供单线程切换频次统计（`task_summary_by_pid`的`cs_count`）与全局切换热点聚合（`task_summary_by_comm`），以下维度仍未提供，建议补充：
   - 短时线程占比统计：统计`running_us`低于设定阈值的线程数量及其在总线程数中的占比，用于量化根因2中“大量轻量短时线程”的规模。
   - 跨核切换次数统计：统计单个线程在采集窗口内发生CPU迁移的次数，用于量化根因3中“线程频繁跨核调度”的程度，并作为绑核优化前后的对比指标。
3. 新增调度阈值告警能力：自定义线程切换频次、内核调度开销阈值，自动识别线程频繁切换、调度风暴等异常场景，标记性能风险点，支撑业务常态化性能巡检与问题预判。
