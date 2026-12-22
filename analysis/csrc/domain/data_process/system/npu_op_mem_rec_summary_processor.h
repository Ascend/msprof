/*
 * -------------------------------------------------------------------------
 * This file is part of the MindStudio project.
 * Copyright (c) 2026 Huawei Technologies Co.,Ltd.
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

#ifndef ANALYSIS_DOMAIN_NPU_OP_MEM_REC_SUMMARY_PROCESSOR_H
#define ANALYSIS_DOMAIN_NPU_OP_MEM_REC_SUMMARY_PROCESSOR_H

#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

#include "analysis/csrc/domain/data_process/data_processor.h"
#include "analysis/csrc/infrastructure/utils/time_utils.h"

namespace Analysis
{
namespace Domain
{
// 算子内存记录数据，用于导出 memory_record_*.csv。
struct NpuOpMemRecSummaryData
{
    std::string component;
    uint64_t timestamp = 0;  // 本地时间，单位 ns
    uint64_t totalAllocateMemory = 0;
    uint64_t totalReserveMemory = 0;
    uint16_t deviceId = UINT16_MAX;
    std::string deviceType;
};

class NpuOpMemRecSummaryProcessor : public DataProcessor
{
   public:
    NpuOpMemRecSummaryProcessor() = default;
    explicit NpuOpMemRecSummaryProcessor(const std::string &profPath);

   private:
    // component, timestamp, total_allocate_memory, total_reserve_memory, device_type
    using OriDataFormat = std::vector<std::tuple<std::string, double, uint64_t, uint64_t, std::string>>;

    bool Process() override;
    // 数据中心路径：命中返回 true（oriData 可能为空 → 调用方按空数据跳过）。
    bool LoadFromInventory(OriDataFormat &oriData) const;
    // sqlite 路径（过渡期保留，后续清理时整组删除）。
    bool LoadFromDb(std::string dbPath, OriDataFormat &oriData) const;
    static OriDataFormat LoadData(const DBInfo &npuOpMemRecDB);
    std::vector<NpuOpMemRecSummaryData> FormatData(const OriDataFormat &oriData,
                                                   const Utils::ProfTimeRecord &timeRecord,
                                                   const Utils::SyscntConversionParams &params) const;
};

}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_NPU_OP_MEM_REC_SUMMARY_PROCESSOR_H
