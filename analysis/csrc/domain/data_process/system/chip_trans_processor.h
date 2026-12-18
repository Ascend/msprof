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

#ifndef ANALYSIS_DOMAIN_CHIP_TRANS_PROCESSOR_H
#define ANALYSIS_DOMAIN_CHIP_TRANS_PROCESSOR_H

#include <string>
#include <vector>

#include "analysis/csrc/domain/data_process/data_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_log.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/chip_trans_data.h"
#include "chip_trans_v6_processor.h"

namespace Analysis
{
namespace Domain
{
class ChipTransProcessor : public DataProcessor
{
   public:
    struct ChipTransData
    {
        std::vector<PaLinkInfoData> resPaData;
        std::vector<PcieInfoData> resPcieData;
        // 中间库行与数据中心业务结构体形状一致，落库回退路径与数据中心路径共用同一个 FormatData
        std::vector<ChipTransPaLinkRow> oriPaData;
        std::vector<ChipTransPcieRow> oriPcieData;
        Utils::SyscntConversionParams params;
    };
    ChipTransProcessor() = default;
    explicit ChipTransProcessor(const std::string& profPaths);
    virtual ~ChipTransProcessor() = default;

   private:
    bool Process() override;
    std::vector<ChipTransPaLinkRow> LoadPaData(const DBInfo& paLinkInfo);
    std::vector<ChipTransPcieRow> LoadPcieData(const DBInfo& pcieInfo);
    bool ProcessOneDevice(const std::string& devicePath, bool skipDetailData, ChipTransData& chipTransData);
    bool FormatData(std::vector<PaLinkInfoData>& paFormatData, std::vector<PcieInfoData>& pcieFormatData,
                    const std::vector<ChipTransPaLinkRow>& oriPaData, const std::vector<ChipTransPcieRow>& oriPcieData,
                    const Utils::LocaltimeContext& localtimeContext);
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_CHIP_TRANS_PROCESSOR_H
