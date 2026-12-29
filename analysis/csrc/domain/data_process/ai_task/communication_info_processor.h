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
#ifndef ANALYSIS_DOMAIN_COMMUNICATION_INFO_PROCESSOR_H
#define ANALYSIS_DOMAIN_COMMUNICATION_INFO_PROCESSOR_H

#include <map>
#include <tuple>
#include <unordered_map>
#include <vector>

#include "analysis/csrc/application/timeline/connection_id_pool.h"
#include "analysis/csrc/domain/data_process/data_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_ai_task.h"
#include "analysis/csrc/domain/entities/hal/include/hal_hccl.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/communication_info_data.h"

namespace Analysis
{
namespace Domain
{
using GeHashMap = std::unordered_map<std::string, std::string>;
// 中间库 HCCLTaskSingleDevice / KfcTask 的 SELECT 列序：
// model_id, hccl_name, group_name, plane_id, stream_id, task_id, local_rank, remote_rank,
// transport_type, size, data_type, link_type, context_id, notify_id, batch_id, rdma_type, timestamp, duration,
// op_id, bandwidth, is_master, iter_id, source
// 末尾 source 仅 KfcTask 表有该列；HCCLTaskSingleDevice 表 SELECT 不含 source 时该元素恒为 0(=HCCL)
using HcclTaskFormat = std::tuple<uint32_t, std::string, std::string, int32_t, uint32_t, uint32_t, int64_t, int64_t,
                                  std::string, uint64_t, std::string, std::string, uint32_t, std::string, uint32_t,
                                  std::string, double, double, int64_t, double, uint16_t, uint32_t, int32_t>;
using OriTaskDataFormat = std::vector<HcclTaskFormat>;
// 中间库 HCCLOpSingleDevice / KfcOP 的 SELECT 列序：
// connection_id, op_name, relay, retry, data_type, alg_type, count, group_name, op_type, model_id, rank_size,
// start, end, iter_id, source（source 语义同 HcclTaskFormat 末尾）
using HcclOpFormat = std::tuple<int64_t, std::string, int32_t, int32_t, std::string, std::string, uint64_t, std::string,
                                std::string, uint32_t, int64_t, double, double, uint32_t, int32_t>;
using OriOpDataFormat = std::vector<HcclOpFormat>;

// 该类用于依据HCCLSingleDevice库生成COMMUNICATION_TASK_INFO(通信小算子)和COMMUNICATION_OP表(通信大算子)
class CommunicationInfoProcessor : public DataProcessor
{
   public:
    struct CommunicationData
    {
        std::vector<CommunicationTaskData> resTaskData;
        std::vector<CommunicationOpData> resOpData;
        uint16_t deviceId = UINT16_MAX;
        Utils::ProfTimeRecord timeRecord;
        GeHashMap hashMap;
    };
    // 数据中心已产出的明细按 deviceId 暂存：设备循环时按原顺序取用，
    // 保证「数据中心 + 中间库」混合场景下的输出行序与全读中间库时一致
    // （HCCLTaskSingleDevice / KfcTask 各自独立回退，不能先整体追加 HCCL 再追加 KFC）。
    struct InventoryHcclData
    {
        std::map<uint16_t, std::vector<CommunicationTaskData>> taskData;
        std::map<uint16_t, std::vector<CommunicationOpData>> opData;
        // KfcTask / KfcOP：与 HCCL 明细同样按 deviceId 暂存，行序上排在 HCCL 明细之后
        std::map<uint16_t, std::vector<CommunicationTaskData>> kfcTaskData;
        std::map<uint16_t, std::vector<CommunicationOpData>> kfcOpData;
    };
    explicit CommunicationInfoProcessor(const std::string& profPaths);
    virtual ~CommunicationInfoProcessor() = default;

   protected:
    bool FormatTaskData(const std::vector<HcclTaskRow>& taskSamples, std::vector<CommunicationTaskData>& taskFormatData,
                        CommunicationData& communicationData, HcclType type);
    bool FormatOpData(const std::vector<HcclOpRow>& opSamples, std::vector<CommunicationOpData>& opFormatData,
                      CommunicationData& communicationData, HcclType type);
    bool FormatTaskData(const std::vector<KfcTaskRow>& taskSamples, std::vector<CommunicationTaskData>& taskFormatData,
                        CommunicationData& communicationData, HcclType type);
    bool FormatOpData(const std::vector<KfcOpRow>& opSamples, std::vector<CommunicationOpData>& opFormatData,
                      CommunicationData& communicationData, HcclType type);

   private:
    bool Process() override;
    OriOpDataFormat LoadOpData(const DBInfo& hcclSingleDeviceDB, bool needSource);
    OriTaskDataFormat LoadTaskData(const DBInfo& hcclSingleDeviceDB, bool needSource);
    // 中间库行 -> 数据中心交接结构体：回退路径先把 tuple 转成结构体，后续只保留一份映射逻辑
    static std::vector<HcclTaskRow> ToTaskSamples(const OriTaskDataFormat& oriTaskData);
    static std::vector<HcclOpRow> ToOpSamples(const OriOpDataFormat& oriOpData);
    // KfcTask/KfcOP 的中间库行同样先转成与数据中心一致的交接结构体
    static std::vector<KfcTaskRow> ToKfcTaskSamples(const OriTaskDataFormat& oriTaskData);
    static std::vector<KfcOpRow> ToKfcOpSamples(const OriOpDataFormat& oriOpData);
    // 一次性取出数据中心中全部设备的 HCCL / KFC 明细，逐设备补时间上下文并格式化
    bool LoadInventoryData(CommunicationData& communicationData, InventoryHcclData& inventory);
    // 数据中心有数据但本地无对应设备目录时，仍需把这些设备的数据导出，避免丢数据
    void AppendInventoryOnlyData(CommunicationData& communicationData, InventoryHcclData& inventory);
    bool ProcessOneDevice(const std::string& devicePath, CommunicationData& communicationData,
                          InventoryHcclData& inventory);
    CommunicationTaskData UpdateTaskInfo(const HcclTaskRow& oriData, CommunicationData& communicationData,
                                         HcclType type);
    CommunicationOpData UpdateOpInfo(const HcclOpRow& oriData, CommunicationData& communicationData, HcclType type);
    CommunicationTaskData UpdateTaskInfo(const KfcTaskRow& oriData, CommunicationData& communicationData,
                                         HcclType type);
    CommunicationOpData UpdateOpInfo(const KfcOpRow& oriData, CommunicationData& communicationData, HcclType type);
    // 单张数据表独立处理：谁有谁处理；缺表/空表不影响后续业务；损坏才视为失败
    // needSource=true 时 SELECT 末尾追加 source 列（KfcTask/KfcOP 才有），false 时该元素恒为 0(=HCCL)
    bool ProcessTaskTable(const std::string& devicePath, const std::string& dbName, const std::string& tableName,
                          std::vector<CommunicationTaskData>& taskFormatData, CommunicationData& communicationData,
                          HcclType type, bool needSource);
    bool ProcessOpTable(const std::string& devicePath, const std::string& dbName, const std::string& tableName,
                        std::vector<CommunicationOpData>& opFormatData, CommunicationData& communicationData,
                        HcclType type, bool needSource);
    // KfcTask / KfcOP 的回退读库（SQL 与行结构保留）；source 由数据本身给出，type 仅在 source 缺失时兜底
    bool ProcessKfcTaskTable(const std::string& devicePath, std::vector<CommunicationTaskData>& taskFormatData,
                             CommunicationData& communicationData);
    bool ProcessKfcOpTable(const std::string& devicePath, std::vector<CommunicationOpData>& opFormatData,
                           CommunicationData& communicationData);
    // 数据中心已提供明细的表不再回退读中间库
    bool ProcessHcclData(const std::string& devicePath, std::vector<CommunicationTaskData>& taskData,
                         std::vector<CommunicationOpData>& opData, CommunicationData& communicationData,
                         bool taskFromInventory, bool opFromInventory);
    bool ProcessKfcData(const std::string& devicePath, std::vector<CommunicationTaskData>& taskData,
                        std::vector<CommunicationOpData>& opFormatData, CommunicationData& communicationData,
                        bool taskFromInventory, bool opFromInventory);
    // 连线结尾端：notify id 在约定区间内即设置，是否连得上由 dpu 侧是否设置起点决定
    void FillDpuHcclFlowId(std::vector<CommunicationTaskData>& taskFormatData);
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_COMMUNICATION_INFO_PROCESSOR_H
