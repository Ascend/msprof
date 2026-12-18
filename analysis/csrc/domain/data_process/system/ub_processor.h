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
#ifndef MSPROF_ANALYSIS_UB_PROCESSOR_H
#define MSPROF_ANALYSIS_UB_PROCESSOR_H

#include <cstdint>
#include <tuple>
#include <vector>

#include "analysis/csrc/domain/data_process/data_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_ub.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/ub_data.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Utils;

class UbProcessor : public DataProcessor
{
   public:
    // device_id, port_id, time_stamp, udma_rx_bind, udma_tx_bind, rx_port_band_width, tx_port_band_width
    using OriUbFormat = std::vector<std::tuple<uint16_t, uint16_t, uint64_t, uint32_t, uint32_t, uint32_t, uint32_t>>;
    UbProcessor() = default;
    explicit UbProcessor(const std::string &profPath);

   private:
    bool Process() override;
    bool ProcessSingleDevice(const std::string &devicePath, bool skipDetailData, std::vector<UbData> &allProcessedData);
    bool GetLocaltimeContext(uint16_t deviceId, LocaltimeContext &localtimeContext) const;
    // 中间库行 -> 数据中心结构体，复用同一份 FormatData 逻辑
    static std::vector<HalUbBwData> ToSamples(const OriUbFormat &oriData);
    std::vector<UbData> FormatData(const std::vector<HalUbBwData> &samples, const LocaltimeContext &localtimeContext);
};
}  // namespace Domain
}  // namespace Analysis

#endif  // MSPROF_ANALYSIS_UB_PROCESSOR_H
