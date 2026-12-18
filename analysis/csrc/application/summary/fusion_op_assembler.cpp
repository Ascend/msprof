/*
 * -------------------------------------------------------------------------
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
 * -------------------------------------------------------------------------
 */

#include "analysis/csrc/application/summary/fusion_op_assembler.h"

#include "analysis/csrc/domain/data_process/ai_task/hash_init_processor.h"
#include "analysis/csrc/infrastructure/db/include/database.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"

namespace Analysis
{
namespace Application
{
using namespace Analysis::Utils;
using namespace Analysis::Domain;
using namespace Analysis::Application;

FusionOpAssembler::FusionOpAssembler(const std::string &name, const std::string &profPath)
    : SummaryAssembler(name, profPath)
{
    headers_ = {"Device_id",         "Model Name",        "Model ID",
                "Fusion Op",         "Original Ops",      "Memory Input(KB)",
                "Memory Output(KB)", "Memory Weight(KB)", "Memory Workspace(KB)",
                "Memory Total(KB)"};
}

void FusionOpAssembler::GenerateFusionOp(const std::vector<FusionOpInfo> &fusionOpData,
                                         const std::vector<ModelName> &modelNameData,
                                         const std::unordered_map<std::string, std::string> &hashMap)
{
    // 名称映射只影响本次输出，改为局部值，不再就地改写入参。
    std::unordered_map<uint32_t, std::string> ids;
    for (const auto &name : modelNameData)
    {
        const std::string modelName = hashMap.count(name.modelName) > 0 ? hashMap.at(name.modelName) : name.modelName;
        ids[name.modelId] = modelName;
    }
    for (const auto &data : fusionOpData)
    {
        const std::string fusionName =
            hashMap.count(data.fusionName) > 0 ? hashMap.at(data.fusionName) : data.fusionName;

        std::stringstream ss(data.opNames);
        std::string item;
        std::vector<std::string> items;
        while (std::getline(ss, item, ','))
        {
            items.push_back(hashMap.count(item) ? hashMap.at(item) : item);
        }

        const std::string opNames = Join(items, ";");
        std::vector<std::string> row = {"host",
                                        ids[data.modelId],
                                        std::to_string(data.modelId),
                                        fusionName,
                                        opNames,
                                        data.memoryInput,
                                        data.memoryOutput,
                                        data.memoryWeight,
                                        data.memoryWorkspace,
                                        data.memoryTotal};
        res_.emplace_back(row);
    }
}

uint8_t FusionOpAssembler::AssembleData()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    auto fusionOpData = dataInventory.GetPtr<std::vector<FusionOpInfo>>();
    auto modelNameData = dataInventory.GetPtr<std::vector<ModelName>>();
    auto hashMap = dataInventory.GetPtr<GeHashMap>(Analysis::Common::HOST_ID);
    if (fusionOpData == nullptr || modelNameData == nullptr || hashMap == nullptr)
    {
        WARN("fusion op data not exist.");
        return DATA_NOT_EXIST;
    }
    GenerateFusionOp(*fusionOpData, *modelNameData, *hashMap);
    std::string fileName = File::PathJoin({profPath_, Analysis::Common::OUTPUT_PATH, FUSION_OP_NAME});
    WriteToFile(fileName, {});
    return ASSEMBLE_SUCCESS;
}

}  // namespace Application
}  // namespace Analysis
