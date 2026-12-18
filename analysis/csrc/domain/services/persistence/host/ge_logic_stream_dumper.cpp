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

GeLogicStreamDumper::GeLogicStreamDumper(const std::string &hostPath, bool publishInventory)
    : BaseDumper<GeLogicStreamDumper>(hostPath, "GeLogicStreamInfo"), publishInventory_(publishInventory)
{
    MAKE_SHARED0_NO_OPERATION(database_, GeLogicStreamDB);
}

bool GeLogicStreamDumper::DumpData(const GeLogicStreamRows &rows)
{
    pendingSamples_.clear();
    // 落库逻辑完全复用 BaseDumper::DumpData：建表/INSERT 语句与原有行为不变。
    if (!BaseDumper<GeLogicStreamDumper>::DumpData(rows))
    {
        pendingSamples_.clear();
        return false;
    }
    if (publishInventory_ && !pendingSamples_.empty())
    {
        // 发布失败只影响优化效果（读方回退读库），不影响落库结果。
        if (!Infra::DataInventory::GetInstance().Inject(
                std::make_shared<std::vector<HostGeLogicStreamRow>>(std::move(pendingSamples_)), Common::HOST_ID))
        {
            ERROR("Inject GeLogicStreamInfo samples failed, host data");
        }
    }
    pendingSamples_.clear();
    return true;
}

GeLogicStreamRows GeLogicStreamDumper::GenerateData(const GeLogicStreamRows &rows)
{
    // 与落库行同源同量、零过滤：按读方 SQL 列序（physic_stream, logic_stream）生成数据中心样本。
    pendingSamples_.reserve(rows.size());
    for (const auto &row : rows)
    {
        pendingSamples_.push_back(HostGeLogicStreamRow{std::get<0>(row), std::get<1>(row)});
    }
    return rows;
}
}  // namespace Domain
}  // namespace Analysis
