# Frequent Kernel Process Switching

## 1. Background

Linux uses time-slice-based preemptive scheduling and task-priority-based scheduling mechanisms to schedule threads. The kernel can trigger thread context switches when a CPU time slice expires, a task is awakened, resource contention occurs, or an interrupt is triggered. Normal and reasonable thread switching is fundamental to concurrent multitasking and does not affect stable service performance when the switching frequency remains within a reasonable range.

The customer's business model is deployed and runs on a Linux system plus the Ascend platform. The business core includes high-concurrency scenarios such as massive lightweight task scheduling, high-frequency short-duration computation, multithreaded polling and monitoring, and asynchronous data processing. During business execution, the system exhibits a large amount of frequent preemptive scheduling behavior between kernel-mode and user-mode threads, triggering an extremely high frequency of thread context switches. In particular, when abnormal scenarios exist, such as excessively small time-slice allocation, thread overload, frequent task wakeup and sleep, and unreasonable scheduling priorities, a large amount of CPU computing power is consumed on redundant operations such as context saving, register read/write, and scheduling queue updates. This significantly squeezes out the effective computing power of the business, causing a surge in system scheduling overhead and disruption of business execution continuity, ultimately leading to severe degradation of the overall model running performance.

## 2. Symptoms

After the customer's core service was deployed and running on server hardware and the Ascend platform, it exhibited large fluctuations in execution latency, unstable task throughput, real-time response timeouts, low effective CPU compute utilization, and high `sys` overhead, resulting in failure to meet performance targets.

After preliminary service troubleshooting, it was confirmed that the service had no code errors, no operator execution exceptions, no memory leaks, and no hardware resource saturation bottlenecks, ruling out conventional performance issues such as business logic, data links, environment configuration, driver adaptation, and hardware faults. Combined with the analysis of system runtime monitoring characteristics, it was found that the number of global thread context switches increased abnormally, the kernel-mode CPU usage was excessively high, and the task ready queue was backlogged. It was preliminarily determined that the business performance bottleneck was caused by frequent kernel thread switching.

## 3. Troubleshooting Process

To accurately identify the triggering scenarios, switching frequency, overhead, and abnormal threads associated with frequent thread switching, system scheduling monitoring tools, kernel scheduling probes, and service performance profiling tools were used for dedicated data analysis. The complete troubleshooting process is as follows:

1. Collect complete scheduling data.
Use the official ftrace collection tool to collect kernel scheduling data. For tool details, see [ftrace_tools tool](https://gitcode.com/Ascend/msinsight/tree/26.3.0/scripts/ftrace_tools).
2. Joint data analysis.
Cross-reference and correlate thread context-switching data with the service Profiler's profile data, CPU utilization data, task throughput data, and latency fluctuation data to identify the relationship between periods of degraded service performance and periods of frequent thread switching, distinguishing normal scheduling-related context switches from abnormal high-frequency switching.

   The following describes how to collect, store, and align the data required for joint analysis.

   Collect service profiling data: use MindStudio Profiler with `--host-sys=cpu` to enable host-side CPU utilization and frequency collection, so that the profiling data contains time-series CPU utilization.

   ```bash
   msprof --output=./output --application="python3 train.py" --host-sys=cpu
   ```

   Collect kernel scheduling data: set the collection duration to cover the periods of degraded performance, and set the CPU range to the cores actually used by the service.

   ```bash
   sudo python trace_record.py --record_time=30 --cpu=0-15 --output=trace.dat
   ```

   Align the timelines: pass the profiling output directory through `--profiling_data`; for multi-rank scenarios, use the parent directory that contains all ranks. `trace_convert.py` reads `start_info` and `end_info` from that directory and converts ftrace timestamps onto the profiling timeline.

   ```bash
   python trace_convert.py \
     --input=trace.dat \
     --output=ftrace_data.db \
     --format=db \
     --profiling_data=./output
   ```

   Overlay the views: import the profiling data into MindStudio Insight first, then import `ftrace_data.db` into the same project. The CPU utilization curve is then shown on the same timeline, and task throughput and latency fluctuation can be evaluated against the profiling iteration and operator timeline, correlating each period with the thread switch points in the Process Scheduling and CPU Scheduling views.
3. Abnormal site locking.
Accurately identify abnormal behaviors through multi-dimensional data analysis. The service process contains numerous lightweight, short-lived threads that undergo frequent wakeups, sleeps, preemptions, and CPU yields. The number of context switches per second far exceeds reasonable thresholds, driving up kernel scheduling overhead and repeatedly interrupting continuous task execution. This severely compresses effective computation time and fragments task execution, ultimately isolating the core abnormal threads and scheduling logic driving the performance issue.

   Use the following quantitative criteria as the baseline for "reasonable thresholds", and adjust the values according to the measured service baseline:

   - More than 10,000 context switches per second for a single thread indicates abnormally frequent switching.
   - An involuntary switch ratio (`cs_involuntary_count` / `cs_count`) above 50% indicates severe preemption.
   - A thread whose `runnable_us` accounts for a clearly high proportion of the sum of `running_us`, `sleeping_us`, and `runnable_us` is bottlenecked by scheduling latency.

   These metrics come from the Excel report generated by `trace_analyze.py`. The `task_summary_by_pid` worksheet aggregates `cs_count`, `cs_involuntary_count`, `running_us`, `sleeping_us`, and `runnable_us` by `comm:pid`. Compute switches per second by dividing `cs_count` by the collection duration, which is the `--record_time` value passed to `trace_record.py`, and compute the involuntary ratio by dividing `cs_involuntary_count` by `cs_count`.

   You can also query switch hotspots per thread directly from the ftrace DB:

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

   > `cs_count` is counted on `prev_pid`, the thread being switched out, so one switch counts once and the value can be converted directly into switches per second. The `WHERE` conditions exclude idle (`prev_pid=0`) and kernel threads such as `swapper`, `kworker`, and `migration`; otherwise the hotspot ranking would be dominated by kernel threads. `prev_state` uses `LIKE 'R%'` so that both `R` and `R+`, which means preempted while still runnable, are counted. `trace_analyze.py` currently counts only the exact value `R`, so `cs_involuntary_count` from this query can be slightly higher than the reported value; the two are not expected to match row by row.

## 4. Root Causes

1. **Inherent system scheduling characteristics**: To ensure fair multitasking, Linux uses preemptive scheduling based on time slices. Thread context-switching overhead is therefore inherent in highly concurrent multithreaded scenarios, and this overhead can be continuously amplified in scenarios involving a large number of short-duration tasks.
2. **Service thread design defect (core root cause)**: The customer's multithreaded service architecture was not designed appropriately. The service creates a large number of lightweight, short-duration worker threads whose tasks execute for extremely short periods and frequently terminate and restart, or whose threads remain in a continuous "wake-up, execute, sleep" cycle. In addition, no batch task processing mechanism is provided, resulting in continuous kernel thread scheduling and context switching.
3. **Inappropriate system scheduling configuration**: The default time-slice configuration, scheduling priorities, `nice` values, and scheduling policies are not adequately optimized for the workload. A large number of service threads use the standard time-sharing scheduling policy, resulting in uncoordinated thread preemption under high concurrency and exacerbating frequent switching. In addition, the threads are not pinned to CPU cores, resulting in frequent cross-core scheduling and further increasing switching overhead.
4. **Cascading performance impact**: Extremely frequent thread context switching significantly increases kernel scheduling overhead, causing substantial CPU resources to be consumed by ineffective operations such as context saving and restoration, scheduling queue traversal, and thread state transitions. This severely reduces CPU resources available for effective service computation and disrupts task execution continuity, causing latency fluctuations, reduced throughput, low effective compute resource utilization, and failure to meet overall performance targets.

## 5. Methodology Summary

For scenarios in which a service deployed on Linux exhibits high scheduling overhead, significant performance fluctuations, unstable throughput, and low effective CPU utilization, a standardized troubleshooting process can be established to quickly identify performance issues caused by frequent kernel thread switching:

1. **Initial screening**: Monitor the system-wide context-switching frequency and kernel-mode CPU utilization to determine whether scheduling overhead is abnormal, and rule out common performance issues related to hardware bottlenecks, resource limitations, code errors, and environment configuration.
2. **Dedicated data collection**: Use the relevant tools to collect comprehensive scheduling data, including system-wide thread switching frequency, switching duration, thread wake-up and sleep records, and CPU scheduling queue status.
3. **Joint analysis**: Combine the service Profiler's profile data, task duration data, and CPU resource utilization data to correlate peaks in frequent thread switching with periods of degraded service performance, distinguishing normal scheduling overhead from performance bottlenecks caused by abnormal high-frequency switching.
4. **Precise identification**: Identify abnormal threads with the highest switching frequency, frequent wake-up and sleep cycles, or short execution durations. Determine unreasonable thread creation and task scheduling logic in the service code to guide service code optimization and system scheduling parameter tuning.

### 5.1 Optimization Measures and Verification

For the three types of root causes in section 4, apply the following measures. For each measure, first establish a baseline with the same ftrace collection and `trace_analyze.py` statistics, then collect again with the same settings after the change, and compare `cs_count`, the involuntary switch ratio, `running_us`, and `runnable_us` to evaluate the gain.

1. Thread CPU pinning (root cause 3).
   - CPU pinning targets: the three high-frequency thread classes for data preprocessing, operator dispatch, and task scheduling.
   - CPU core ranges: plan according to the actual core count. Use a dedicated core range for each thread class, and avoid overlap with IRQ handling cores and NPU polling cores. In multi-NUMA scenarios, constrain the memory node as well to avoid cross-node access.
   - Process-level commands, which apply to the whole process:

     ```bash
     # NUMA-aware: bind both CPU and memory to node 0
     numactl --cpunodebind=0 --membind=0 <start command>
     # Pin by CPU number only
     taskset -c 0-15 <start command>
     ```

   - Per-thread CPU pinning: `taskset` and `numactl` act on a process. To give each thread class its own core range, pin threads by thread ID, or set the CPU affinity in code with `pthread_setaffinity_np`.

     ```bash
     # Pin by thread ID; <tid> can be found in the thread table of the trace
     taskset -pc 0-15 <tid>
     ```

   - Expected gain: cross-core migration is reduced, so cache invalidation and scheduling queue churn decrease, and the migration-related part of `cs_count` drops noticeably.
   - Verification: compare `cs_count` for the same `comm:pid` after re-collection, and check whether the `cpu_id` values of that thread converge from multiple values to a fixed one in the `task_summary` worksheet of the `trace_analyze.py` report, which is split by `comm`, `pid`, and `cpu_id`.

2. Scheduling policy and nice value tuning (root cause 3).
   - For latency-sensitive critical threads, switch to a real-time scheduling policy and raise the priority:

     ```bash
     # -p modifies an existing thread; <pid> can be a specific thread ID
     chrt -f -p 40 <pid>
     ```

   - For deferrable background threads, lower the priority and yield CPU to the critical threads:

     ```bash
     nice -n 10 <start command>
     renice -n 10 -p <pid>
     ```

   - In code, use `pthread_setschedparam` and `setpriority` to make the settings persistent instead of relying on external commands.
   - Expected gain: critical threads are preempted less often, the involuntary switch ratio decreases, and `runnable_us`, that is the scheduling latency, shortens.
   - Verification: compare `cs_involuntary_count` and the involuntary switch ratio (see section 3, "Abnormal site locking", for the criteria) after re-collection, and check whether `runnable_us` for the same thread decreases.

   > Real-time scheduling caveats: kernel interrupt handling threads (`irq/*`) use SCHED_FIFO priority 50 by default, so the real-time priority of service threads should be lower than that value; the example uses 40. Otherwise a service thread sits at the same level as the interrupt threads, or even preempts interrupt handling. SCHED_FIFO has no time slice, and only a thread of the same or higher priority can preempt it, so the thread must have blocking points; otherwise it holds the CPU indefinitely. Enabling a real-time policy also requires root privileges or a sufficient `RLIMIT_RTPRIO`, and the real-time bandwidth should be limited through `sched_rt_runtime_us` or the cgroup `cpu.rt_runtime_us` to prevent real-time threads from starving the system.

3. Batch task merging and fewer thread creations (root cause 2, largest gain).
   - Replace the short-lived "one thread per task" pattern with a thread pool to avoid frequent creation and exit.
   - Accumulate small tasks into batches and submit them at once to reduce thread wakeups.
   - Replace "wake up, execute, sleep" polling threads with an event notification mechanism, or increase the polling interval.
   - Expected gain: thread creation, destruction, and wakeup counts drop directly, which contributes the most to reducing `cs_count`.
   - Verification: compare the total `cs_count` and the number of threads after re-collection, and filter the `task_summary_by_pid` worksheet for `comm:pid` entries with a small `running_us` and a high share of `sleeping_us` to confirm that short-lived threads are reduced. The tool does not report the proportion of short-lived threads directly yet, so this filtering has to be done manually.

## 6. Suggestions for Tool Improvement

Currently, the kernel scheduling troubleshooting tools can comprehensively collect basic thread-switching behavior data, but their capabilities for correlating switching behavior with service operations are insufficient. To further improve troubleshooting efficiency and reduce manual analysis effort, the following enhancements are recommended:

1. **Adding service-module attribution**: Thread names and thread IDs are already covered by the `comm` and `tid` fields in the trace, which correspond to the `thread_name` and `tid` columns of the `thread` table, and are directly visible in scheduling logs and visualization results, so no new capability is needed there. The trace cannot express which service module a thread belongs to, however, so adding a service module identifier is recommended to group threads by function such as data processing, operator dispatch, and task scheduling. This enables rapid identification of abnormal functional threads without manual code tracing.
2. **Adding the missing scheduling statistics**: `trace_analyze.py` already provides per-thread switching frequency, the `cs_count` column of `task_summary_by_pid`, and global switching hotspot aggregation through `task_summary_by_comm`. The following dimensions are still not provided and are recommended:
   - Proportion of short-lived threads: count the threads whose `running_us` is below a configured threshold and their proportion of all threads, to quantify the "large number of lightweight, short-lived threads" described in root cause 2.
   - Cross-core switch count: count the CPU migrations of a single thread within the collection window, to quantify the "frequent cross-core scheduling" described in root cause 3 and to serve as a before-and-after metric for CPU pinning optimization.
3. **Adding scheduling threshold alerts**: Allow users to configure thresholds for thread switching frequency and kernel scheduling overhead, automatically identify abnormal scenarios such as frequent thread switching and scheduling storms, and flag potential performance risks to support routine service performance monitoring and early issue detection.
