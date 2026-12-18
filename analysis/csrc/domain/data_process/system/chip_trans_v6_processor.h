/* -------------------------------------------------------------------------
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

#ifndef ANALYSIS_DOMAIN_CHIP_TRANS_V6_PROCESSOR_H
#define ANALYSIS_DOMAIN_CHIP_TRANS_V6_PROCESSOR_H

#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

#include "analysis/csrc/domain/data_process/data_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_log.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/chip_trans_data.h"

namespace Analysis
{
namespace Domain
{
// die_id, pcie_write_bandwidth, pcie_read_bandwidth, sys_time(REAL)
// 首字段按落库列（整型）统一为 int32_t；sys_time 保持 REAL 的 double，由 FormatData 按历史整型规则截断。
using OriPcieV6Format = std::vector<std::tuple<int32_t, uint64_t, uint64_t, double>>;

class ChipTransV6Processor : public DataProcessor
{
   public:
    struct ChipTransV6Data
    {
        std::vector<PcieInfoV6Data> resPcieV6Data;
        // 中间库行与数据中心业务结构体形状一致，落库回退路径与数据中心路径共用同一个 FormatData
        std::vector<ChipTransPcieV6Row> oriPcieV6Data;
        Utils::SyscntConversionParams params;
    };
    ChipTransV6Processor() = default;
    explicit ChipTransV6Processor(const std::string& profPaths);
    virtual ~ChipTransV6Processor() = default;

   private:
    friend class ChipTransProcessor;
    bool Process() override;
    std::vector<ChipTransPcieV6Row> LoadPcieV6Data(const DBInfo& pcieInfo);
    bool ProcessOneDevice(const std::string& devicePath, bool skipDetailData, ChipTransV6Data& chipTransV6Data);
    bool FormatData(std::vector<PcieInfoV6Data>& pcieV6FormatData, const std::vector<ChipTransPcieV6Row>& oriPcieV6Data,
                    const Utils::LocaltimeContext& localtimeContext);
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_CHIP_TRANS_V6_PROCESSOR_H
