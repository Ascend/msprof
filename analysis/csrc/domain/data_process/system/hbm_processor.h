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
#ifndef ANALYSIS_DOMAIN_HBM_PROCESSOR_H
#define ANALYSIS_DOMAIN_HBM_PROCESSOR_H

#include "analysis/csrc/domain/data_process/data_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_hbm.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/hbm_data.h"
#include "analysis/csrc/infrastructure/utils/time_utils.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Utils;

// timestamp, bandwidth, hbmid, event_type
using OriHbmData = std::vector<std::tuple<double, double, uint32_t, std::string>>;
// 该类用于定义处理hbm.db中HBMbwData表
class HBMProcessor : public DataProcessor
{
   public:
    HBMProcessor() = default;
    explicit HBMProcessor(const std::string &profPath);

   private:
    bool Process() override;
    bool ProcessSingleDevice(const std::string &devicePath, const std::vector<HbmBandwidthRow> *inventorySamples,
                             std::vector<HbmData> &allProcessedData);
    std::vector<HbmData> ProcessData(const DBInfo &hbmDB, LocaltimeContext &localtimeContext);
    OriHbmData LoadData(const DBInfo &hbmDB);
    // 数据中心结构体 -> 中间库行类型，复用既有 FormatData 逻辑
    static OriHbmData ToOriData(const std::vector<HbmBandwidthRow> &bandwidthData);
    std::vector<HbmData> FormatData(const OriHbmData &oriData, const LocaltimeContext &localtimeContext);
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_HBM_PROCESSOR_H
