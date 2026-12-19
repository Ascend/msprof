/* -------------------------------------------------------------------------
 * This file is part of the MindStudio project.
 * Copyright (c) 2025 Huawei Technologies Co.,Ltd.
 *
 * MindStudio is licensed under Mulan PSL v2.
 * You can use this software according to the terms and conditions of the Mulan PSL v2.
 * You may obtain a copy of Mulan PSL v2 at:
 *
 *          http://license.coscl.org.cn/MulanPSL2
 *
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
 * EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
 * MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
 * See the Mulan PSL v2 for more details.
 * -------------------------------------------------------------------------*/

#ifndef ANALYSIS_WORKER_HOST_TRACE_THREAD_H
#define ANALYSIS_WORKER_HOST_TRACE_THREAD_H
#include <atomic>
#include <cstdint>
#include <set>
#include <string>
#include <utility>

#include "analysis/csrc/domain/entities/hal/include/hal_host_ge.h"
#include "analysis/csrc/domain/entities/tree/include/tree.h"
#include "analysis/csrc/domain/services/parser/host/cann/cann_warehouse.h"
#include "analysis/csrc/domain/services/parser/host/cann/event_grouper.h"
#include "analysis/csrc/domain/services/persistence/host/capture_stream_info_dumper.h"
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "analysis/csrc/infrastructure/utils/safe_unordered_map.h"
#include "analysis/csrc/infrastructure/utils/thread_pool.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Utils;
using namespace Analysis::Domain::Host::Cann;

// HostTraceWorker负责控制CANN Host侧数据解析->EventQueue->建树->分析树->Dump 流程
// 此流程由Worker拉起
class HostTraceWorker
{
    using TreeNode = Analysis::Domain::TreeNode;
    using CANNWarehouse = Analysis::Domain::Host::Cann::CANNWarehouse;
    using CANNWarehouses = Analysis::Utils::SafeUnorderedMap<uint32_t, CANNWarehouse>;

   public:
    // hostPath为采集侧落盘host二进制数据路径
    // publishInventory为是否把落库数据同时发布到数据中心：挂载在拓扑节点上时传 true，
    // 仅解析（如 Python 侧 init parse）或单测场景传 false，退化为只落库。
    explicit HostTraceWorker(const std::string &hostPath, bool publishInventory = false)
        : hostPath_(hostPath), publishInventory_(publishInventory)
    {
    }
    // 启动整个流程
    bool Run();

   private:
    void AddCheckedTask(ThreadPool &pool, const std::string &step, const Task &task);
    void PrepareLookupData(const std::shared_ptr<EventGrouper> &grouper, CaptureStreamInfoData &formattedCaptureData);
    void PrepareCaptureStreamInfo(const std::shared_ptr<EventGrouper> &grouper,
                                  CaptureStreamInfoData &formattedCaptureData);
    void DumpHostData(const std::shared_ptr<EventGrouper> &grouper, const CaptureStreamInfoData &formattedCaptureData);
    void DumpAsyncHostData(ThreadPool &pool, const std::shared_ptr<EventGrouper> &grouper,
                           const CaptureStreamInfoData &formattedCaptureData);
    void DumpCaptureStreamInfo(ThreadPool &pool, const CaptureStreamInfoData &formattedCaptureData);
    void DumpMc2CommInfo(ThreadPool &pool, const std::shared_ptr<EventGrouper> &grouper,
                         const CaptureStreamInfoData &formattedCaptureData);
    void DumpRtsTrackData(ThreadPool &pool, const std::shared_ptr<EventGrouper> &grouper);
    void DumpRuntimeOpInfo();
    void DumpFlipTask(const std::shared_ptr<EventGrouper> &grouper);
    void DumpApiEvent(ThreadPool &pool, const std::shared_ptr<EventGrouper> &grouper);
    void DumpDpuTaskTrack(ThreadPool &pool, const std::shared_ptr<EventGrouper> &grouper);
    void DumpDpuHcclTrack(const std::shared_ptr<EventGrouper> &grouper);
    void DumpGeLogicStream(ThreadPool &pool, const std::shared_ptr<EventGrouper> &grouper);
    void DumpModelName(ThreadPool &pool, const std::shared_ptr<EventGrouper> &grouper);
    void DumpHostSystemProfileData(ThreadPool &pool);
    bool ParseHostCpuFreq();
    bool ParseHostNetworkUsage();
    bool ParseOsRuntimeStatistic();
    void DumpCcuAddInfo(ThreadPool &pool, const std::shared_ptr<EventGrouper> &grouper);
    void DumpCannTrace(ThreadPool &pool);
    void DumpMemcpyInfo(const std::shared_ptr<EventGrouper> &grouper);
    void DumpStreamExpandSpec(ThreadPool &pool, const std::shared_ptr<EventGrouper> &grouper);
    void DumpStaticOpMem(ThreadPool &pool, const std::shared_ptr<EventGrouper> &grouper);
    void MultiThreadBuildTree();
    void MultiThreadAnalyzeTreeDumpData();
    // 全部落库任务结束后，把 CANN trace 三张表的写侧汇聚样本一次性注入数据中心
    // （多线程 dumper 并行落库，同一类型必须只有一个生产者，故在此统一发布）
    void FlushCannTraceInventory();

   private:
    std::atomic<bool> succeeded_{true};
    const uint32_t poolSize_ = 10;
    std::mutex mutex_;
    std::vector<std::pair<uint32_t, std::shared_ptr<TreeNode>>> treeNodes_;
    std::set<uint32_t> threadIds_;
    std::string hostPath_;
    bool publishInventory_ = false;
    CANNWarehouses cannWarehouses_;
    HostCannTracePublishBufferPtr cannTracePublishBuffer_;
};

}  // namespace Domain
}  // namespace Analysis
#endif  // ANALYSIS_WORKER_HOST_TRACE_THREAD_H
