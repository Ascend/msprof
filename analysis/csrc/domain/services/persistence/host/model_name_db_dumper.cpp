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
#include "analysis/csrc/domain/services/persistence/host/model_name_db_dumper.h"

#include <utility>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_host_ge.h"
#include "analysis/csrc/domain/services/parser/host/cann/hash_data.h"
#include "analysis/csrc/domain/services/persistence/host/number_mapping.h"
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"

namespace Analysis
{
namespace Domain
{
using HashData = Analysis::Domain::Host::Cann::HashData;
ModelNameDBDumper::ModelNameDBDumper(const std::string &hostFilePath, bool publishInventory)
    : BaseDumper<ModelNameDBDumper>(hostFilePath, "ModelName"), publishInventory_(publishInventory)
{
    MAKE_SHARED0_NO_OPERATION(database_, GeModelInfoDB);
}

bool ModelNameDBDumper::DumpData(const GraphIdMaps &graphIdMaps)
{
    pendingSamples_.clear();
    // 落库逻辑完全复用 BaseDumper::DumpData：建表/INSERT 语句与原有行为不变。
    if (!BaseDumper<ModelNameDBDumper>::DumpData(graphIdMaps))
    {
        pendingSamples_.clear();
        return false;
    }
    if (publishInventory_ && !pendingSamples_.empty())
    {
        // 发布失败只影响优化效果（读方回退读库），不影响落库结果。
        if (!Infra::DataInventory::GetInstance().Inject(
                std::make_shared<std::vector<HostGeModelNameRow>>(std::move(pendingSamples_)), Common::HOST_ID))
        {
            ERROR("Inject ModelName samples failed, host data");
        }
    }
    pendingSamples_.clear();
    return true;
}

ModelNameData ModelNameDBDumper::GenerateData(const GraphIdMaps &graphIdMaps)
{
    ModelNameData data;
    if (Utils::Reserve(data, graphIdMaps.size()))
    {
        for (auto &graphIdMap : graphIdMaps)
        {
            auto idMapStruct = graphIdMap->graphIdInfo;
            auto modelId = idMapStruct.modelId;
            auto modelName = (idMapStruct.modelName == 0) ? "0" : HashData::GetInstance().Get(idMapStruct.modelName);
            data.emplace_back(modelId, modelName);
        }
    }
    // 与落库行同源同量、零过滤：按读方 SQL 列序生成数据中心样本
    // （中间库按 uint32 绑定，读方按 uint64 读取，这里保持 uint64）。
    pendingSamples_.clear();
    if (!Utils::Reserve(pendingSamples_, data.size()))
    {
        ERROR("Reserve for ModelName samples failed.");
        return data;
    }
    for (const auto &row : data)
    {
        pendingSamples_.push_back({static_cast<uint64_t>(std::get<0>(row)), std::get<1>(row)});
    }
    return data;
}
}  // namespace Domain
}  // namespace Analysis
