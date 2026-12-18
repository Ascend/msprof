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

#ifndef ANALYSIS_VIEWER_DATABASE_DPU_TASK_TRACK_DB_DUMPER_H
#define ANALYSIS_VIEWER_DATABASE_DPU_TASK_TRACK_DB_DUMPER_H

#include <memory>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_host_runtime.h"
#include "analysis/csrc/domain/services/persistence/host/base_dumper.h"
#include "analysis/csrc/infrastructure/db/include/database.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/utils/parser_struct.h"

namespace Analysis
{
namespace Domain
{

using DpuTaskTrackData =
    std::vector<std::tuple<uint32_t, uint32_t, uint64_t, uint64_t, std::string, uint32_t, uint32_t, std::string>>;

class DpuTaskTrackDBDumper final : public BaseDumper<DpuTaskTrackDBDumper>
{
    using DpuTrackInfos = std::vector<std::shared_ptr<ParserCompactInfo>>;

   public:
    // publishInventory 为是否把落库行同步发布到数据中心（false：仅解析不分析、单测等场景不发布）；
    // dpu.db DPUTaskTrack 整个 profile 只有一份，发布键固定为 Common::HOST_ID。
    explicit DpuTaskTrackDBDumper(const std::string &hostFilePath, bool publishInventory = false);
    // 落库（INSERT 语句与 BaseDumper 完全一致）并在落库成功后把同一批行发布到数据中心。
    bool DumpData(const std::vector<std::shared_ptr<ParserCompactInfo>> &dpuTrackInfos);
    DpuTaskTrackData GenerateData(const DpuTrackInfos &dpuTrackInfos);
    void SetKernelNameMap(const std::unordered_map<uint64_t, uint64_t> &map) { kernelNameMap_ = map; }
    std::unordered_map<uint64_t, uint64_t> kernelNameMap_;

   private:
    bool publishInventory_ = false;
    // GenerateData 与落库行同源同量生成的样本，落库成功后由 DumpData 发布并清空。
    std::vector<DpuTaskTrackRow> pendingSamples_;
};

}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_VIEWER_DATABASE_DPU_TASK_TRACK_DB_DUMPER_H
