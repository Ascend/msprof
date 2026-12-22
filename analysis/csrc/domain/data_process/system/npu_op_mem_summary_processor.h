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

#ifndef ANALYSIS_DOMAIN_NPU_OP_MEM_SUMMARY_PROCESSOR_H
#define ANALYSIS_DOMAIN_NPU_OP_MEM_SUMMARY_PROCESSOR_H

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
// 算子内存生命周期数据，用于导出 operator_memory_*.csv。
struct NpuOpMemSummaryData
{
    std::string name;
    int64_t size = 0;
    uint64_t allocationTime = 0;  // 本地时间，单位 ns
    uint64_t duration = 0;        // 单位 ns
    uint64_t allocationTotalAllocated = 0;
    uint64_t allocationTotalReserved = 0;
    uint64_t releaseTotalAllocated = 0;
    uint64_t releaseTotalReserved = 0;
    uint16_t deviceId = UINT16_MAX;
    std::string deviceType;
};

class NpuOpMemSummaryProcessor : public DataProcessor
{
   public:
    NpuOpMemSummaryProcessor() = default;
    explicit NpuOpMemSummaryProcessor(const std::string &profPath);

   private:
    // name, size, allocation_time, duration, allocation_total_allocated, allocation_total_reserved,
    // release_total_allocated, release_total_reserved, device_type
    using OriDataFormat = std::vector<
        std::tuple<std::string, int64_t, double, double, uint64_t, uint64_t, uint64_t, uint64_t, std::string>>;

    bool Process() override;
    // 数据中心路径：命中返回 true（oriData 可能为空 → 调用方按空数据跳过）。
    bool LoadFromInventory(OriDataFormat &oriData) const;
    // sqlite 路径（过渡期保留，后续清理时整组删除）。
    bool LoadFromDb(std::string dbPath, OriDataFormat &oriData) const;
    static OriDataFormat LoadData(const DBInfo &npuOpMemDB);
    std::vector<NpuOpMemSummaryData> FormatData(const OriDataFormat &oriData, const Utils::ProfTimeRecord &timeRecord,
                                                const Utils::SyscntConversionParams &params) const;
};

}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_NPU_OP_MEM_SUMMARY_PROCESSOR_H
