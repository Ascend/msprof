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
#ifndef ANALYSIS_CSRC_VIEWER_DATABASE_MEMCPY_INFO_DUMPER_H
#define ANALYSIS_CSRC_VIEWER_DATABASE_MEMCPY_INFO_DUMPER_H

#include <memory>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_host_runtime.h"
#include "analysis/csrc/domain/services/persistence/host/base_dumper.h"
#include "analysis/csrc/infrastructure/utils/parser_struct.h"

namespace Analysis
{
namespace Domain
{
using MemcpyInfoData = std::vector<std::tuple<uint32_t, uint32_t, uint32_t, uint32_t, uint16_t, int64_t, uint16_t>>;
using MemcpyInfos = std::vector<std::shared_ptr<ParserCompactInfo>>;
struct MemcpyAsyncTask
{
    uint32_t threadId;
    uint64_t timestamp;
    uint32_t streamId;
    uint32_t taskId;
    uint32_t batchId;
    uint16_t deviceId;
    MemcpyAsyncTask()
        : threadId(UINT32_MAX),
          timestamp(0),
          streamId(UINT32_MAX),
          taskId(UINT32_MAX),
          batchId(UINT32_MAX),
          deviceId(UINT16_MAX)
    {
    }
};

class MemcpyInfoDumper : public BaseDumper<MemcpyInfoDumper>
{
   public:
    // publishInventory 为是否把落库行同步发布到数据中心（false：仅解析不分析、单测等场景不发布）；
    // runtime.db MemcpyInfo 整个 profile 只有一份，发布键固定为 Common::HOST_ID。
    explicit MemcpyInfoDumper(const std::string &hostPath, bool publishInventory = false);
    // 落库（INSERT 语句与 BaseDumper 完全一致）并在落库成功后把同一批行发布到数据中心。
    bool DumpData(const MemcpyInfos &memcpyInfos);
    MemcpyInfoData GenerateData(const MemcpyInfos &memcpyInfos);

   private:
    std::vector<MemcpyAsyncTask> GetMemcpyAsyncTasks();

    bool publishInventory_ = false;
    // GenerateData 与落库行同源同量生成的样本，落库成功后由 DumpData 发布并清空。
    std::vector<MemcpyInfoRow> pendingSamples_;
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_CSRC_VIEWER_DATABASE_MEMCPY_INFO_DUMPER_H
