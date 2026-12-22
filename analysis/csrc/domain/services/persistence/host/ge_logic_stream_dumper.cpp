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

#include "analysis/csrc/domain/services/persistence/host/ge_logic_stream_dumper.h"

#include <memory>
#include <utility>

#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "analysis/csrc/infrastructure/dfx/log.h"
#include "analysis/csrc/infrastructure/utils/common_constant.h"

namespace Analysis
{
namespace Domain
{
bool FormatLogicStreamInfo(const std::vector<std::shared_ptr<ParserAdditionalInfo>> &records, GeLogicStreamRows &rows)
{
    rows.clear();
    for (const auto &info : records)
    {
        if (!info)
        {
            continue;
        }
        const auto &data = info->logicStreamInfo;
        if (data.physicStreamNum > GE_LOGIC_STREAM_PHYSIC_SLOT)
        {
            ERROR("GE physical stream count exceeds %.", GE_LOGIC_STREAM_PHYSIC_SLOT);
            rows.clear();
            return false;
        }
        for (uint32_t index = 0; index < data.physicStreamNum; ++index)
        {
            rows.emplace_back(data.physicStreamIds[index], data.logicStreamId);
        }
    }
    return true;
}

GeLogicStreamDumper::GeLogicStreamDumper(const std::string &hostPath)
    : BaseDumper<GeLogicStreamDumper>(hostPath, "GeLogicStreamInfo")
{
    MAKE_SHARED0_NO_OPERATION(database_, GeLogicStreamDB);
}

bool GeLogicStreamDumper::DumpData(const GeLogicStreamRows &rows)
{
    StreamMap samples;
    const bool saved = BaseDumper<GeLogicStreamDumper>::DumpData(rows, &samples);
    if (!samples.empty())
    {
        // 发布失败只影响优化效果（读方回退读库），不影响落库结果。
        if (!Infra::DataInventory::GetInstance().Inject(std::make_shared<StreamMap>(std::move(samples)),
                                                        Common::HOST_ID))
        {
            ERROR("Inject StreamMap failed, host data");
        }
    }
    return saved;
}

GeLogicStreamRows GeLogicStreamDumper::GenerateData(const GeLogicStreamRows &rows, StreamMap *samples)
{
    // 与落库行同源同量、零过滤：在 samples 里组装 StreamMap（同一 physic_stream 先出现者生效）。
    if (samples != nullptr)
    {
        for (const auto &row : rows)
        {
            uint32_t physicStream = 0;
            uint32_t logicStream = 0;
            std::tie(physicStream, logicStream) = row;
            if (samples->find(physicStream) == samples->end())
            {
                (*samples)[physicStream] = logicStream;
            }
        }
    }
    return rows;
}
}  // namespace Domain
}  // namespace Analysis
