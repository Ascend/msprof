/*
 * -------------------------------------------------------------------------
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
 * -------------------------------------------------------------------------
 */

#include "analysis/csrc/domain/services/persistence/host/api_event_db_dumper.h"

#include <utility>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_host_ge.h"
#include "analysis/csrc/domain/services/parser/host/cann/hash_data.h"
#include "analysis/csrc/domain/services/parser/host/cann/type_data.h"
#include "analysis/csrc/domain/services/persistence/host/number_mapping.h"
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"

namespace Analysis
{
namespace Domain
{
namespace
{
const uint32_t TWO_BYTES = 16;
}
using HashData = Analysis::Domain::Host::Cann::HashData;
using TypeData = Analysis::Domain::Host::Cann::TypeData;
const std::string GE_STEP_INFO_API_TYPE = "step_info";

ApiEventDBDumper::ApiEventDBDumper(const std::string &hostFilePath)
    : BaseDumper<ApiEventDBDumper>(hostFilePath, "ApiData")
{
    MAKE_SHARED0_NO_OPERATION(database_, ApiEventDB);
}

bool ApiEventDBDumper::DumpData(const ApiData &apiTraces)
{
    std::vector<HostApiEventRow> samples;
    const bool saved = BaseDumper<ApiEventDBDumper>::DumpData(apiTraces, &samples);
    if (!samples.empty())
    {
        // 发布失败只影响优化效果（读方回退读库），不影响落库结果。
        if (!Infra::DataInventory::GetInstance().Inject(
                std::make_shared<std::vector<HostApiEventRow>>(std::move(samples)), Common::HOST_ID))
        {
            ERROR("Inject ApiData samples failed, host data");
        }
    }
    return saved;
}

EventData ApiEventDBDumper::GenerateData(const ApiData &apiTraces, std::vector<HostApiEventRow> *samples)
{
    EventData data;
    if (!Utils::Reserve(data, apiTraces.size()))
    {
        return data;
    }
    for (auto &traceEvent : apiTraces)
    {
        std::string structType;
        std::string id;
        auto trace = traceEvent->apiPtr;
        // 除了acl层数据，其他数据的id设置为"0"
        // 对于acl层数据，type这个字段，高16位表示类型，低16位表示API的hash，所以这里右移
        if (trace->level == MSPROF_REPORT_ACL_LEVEL)
        {
            structType = NumberMapping::Get(NumberMapping::MappingType::ACL_API_TAG, trace->type >> TWO_BYTES);
            id = TypeData::GetInstance().Get(trace->level, trace->type);
        }
        else
        {
            structType = TypeData::GetInstance().Get(trace->level, trace->type);
            id = "0";
        }
        std::string itemId;
        if (trace->level == MSPROF_REPORT_MODEL_LEVEL ||
            (structType == GE_STEP_INFO_API_TYPE && trace->level == MSPROF_REPORT_NODE_LEVEL))
        {
            // node层的step_info以及model层, 原来的itemId出现了60000，
            // 60001等异常（预期为1）情况，所以使用structType作为判断依据
            itemId = std::to_string(trace->itemId);
        }
        else
        {
            itemId = (trace->itemId == 0) ? "0" : HashData::GetInstance().Get(trace->itemId);
        }
        if (trace->beginTime == 0)
        {
            // 过滤开始时间小于0的数据
            WARN("struct_type: %, item_id: %, id: % begin time is %, it will be filtered out", structType, itemId, id,
                 trace->beginTime);
            continue;
        }
        data.emplace_back(structType, id, NumberMapping::Get(NumberMapping::MappingType::LEVEL, trace->level),
                          trace->threadId, itemId, trace->beginTime, trace->endTime, traceEvent->id, traceEvent->key);
    }
    // 与落库行同源同量、零过滤：按读方 SQL 列序生成数据中心样本（GenerateData 已剔除的行不会落库）。
    if (samples != nullptr)
    {
        samples->reserve(data.size());
        for (const auto &row : data)
        {
            // 列序与读方 SQL 一致：struct_type, id, level, thread_id, item_id, start, end, connection_id, key
            std::string structType;
            std::string id;
            std::string level;
            uint32_t threadId = 0;
            std::string itemId;
            uint64_t startTime = 0;
            uint64_t endTime = 0;
            uint32_t connectionId = 0;
            uint64_t key = 0;
            std::tie(structType, id, level, threadId, itemId, startTime, endTime, connectionId, key) = row;
            samples->push_back({structType, id, level, threadId, itemId, startTime, endTime,
                                static_cast<uint64_t>(connectionId), key});
        }
    }
    return data;
}
}  // namespace Domain
}  // namespace Analysis
