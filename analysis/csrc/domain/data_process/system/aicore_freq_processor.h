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

#ifndef ANALYSIS_APPLICATION_AICORE_FREQ_PROCESSOR_H
#define ANALYSIS_APPLICATION_AICORE_FREQ_PROCESSOR_H

#include <tuple>
#include <vector>

#include "analysis/csrc/domain/data_process/data_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_freq.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/low_power_data.h"
#include "analysis/csrc/infrastructure/utils/time_utils.h"

namespace Analysis
{
namespace Domain
{

// 该类用于定义处理freq.db中FreqParse表
class AicoreFreqProcessor : public DataProcessor
{
    // syscnt, freq
    using OriFreqDataFormat = std::vector<std::tuple<uint64_t, double>>;

   public:
    AicoreFreqProcessor() = default;
    explicit AicoreFreqProcessor(const std::string& profPath);

   private:
    bool Process();
    bool ProcessSingleDevice(const std::string& devicePath, bool skipDetailData,
                             std::vector<LowPowerData>& allProcessedData);
    bool ProcessData(const std::string& devicePath, std::vector<FreqRow>& freqData);
    OriFreqDataFormat LoadData(const std::string& dbPath, DBInfo& freqDB);
    // 中间库行 -> 数据中心业务结构体，保证落库回退路径与数据中心路径共用同一个 FormatData
    static std::vector<FreqRow> ToFreqSamples(const OriFreqDataFormat& oriData);
    bool FormatData(const Utils::LocaltimeContext& localtimeContext, const Utils::SyscntConversionParams& params,
                    const std::vector<FreqRow>& freqData, std::vector<LowPowerData>& processedData);
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_APPLICATION_AICORE_FREQ_PROCESSOR_H
