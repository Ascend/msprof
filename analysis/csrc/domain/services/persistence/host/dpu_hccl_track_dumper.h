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

#ifndef ANALYSIS_CSRC_DOMAIN_SERVICES_PERSISTENCE_HOST_DPU_HCCL_TRACK_DUMPER_H
#define ANALYSIS_CSRC_DOMAIN_SERVICES_PERSISTENCE_HOST_DPU_HCCL_TRACK_DUMPER_H

#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_host_runtime.h"
#include "analysis/csrc/domain/services/persistence/host/base_dumper.h"
#include "analysis/csrc/infrastructure/utils/parser_struct.h"

namespace Analysis
{
namespace Domain
{
using DpuHcclTrackDbRow =
    std::tuple<uint32_t, uint32_t, uint32_t, uint64_t, uint64_t, std::string, std::string, std::string, uint32_t,
               uint32_t, uint32_t, std::string, std::string, uint64_t, uint32_t, uint32_t, uint32_t, uint32_t,
               std::string, std::string, std::string, std::string, std::string, std::string, std::string, std::string,
               std::string, std::string>;
using DpuHcclTrackDbRows = std::vector<DpuHcclTrackDbRow>;

class DpuHcclTrackDumper : public BaseDumper<DpuHcclTrackDumper>
{
   public:
    // publishInventory 为是否把落库行同步发布到数据中心（false：仅解析不分析、单测等场景不发布）；
    // dpu.db DPUHcclTrack 整个 profile 只有一份，发布键固定为 Common::HOST_ID。
    explicit DpuHcclTrackDumper(const std::string &hostPath, bool publishInventory = false);
    // 落库（INSERT 语句与 BaseDumper 完全一致）并在落库成功后把同一批行发布到数据中心。
    bool DumpData(const std::vector<std::shared_ptr<ParserAdditionalInfo>> &records);
    DpuHcclTrackDbRows GenerateData(const std::vector<std::shared_ptr<ParserAdditionalInfo>> &records);

   private:
    bool publishInventory_ = false;
    // GenerateData 与落库行同源同量生成的样本，落库成功后由 DumpData 发布并清空。
    std::vector<DpuHcclTrackRow> pendingSamples_;
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_CSRC_DOMAIN_SERVICES_PERSISTENCE_HOST_DPU_HCCL_TRACK_DUMPER_H
