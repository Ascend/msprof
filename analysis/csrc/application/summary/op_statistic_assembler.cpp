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

#include "analysis/csrc/application/summary/op_statistic_assembler.h"

#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"

namespace Analysis
{
namespace Application
{
using namespace Analysis::Utils;
using Context = Analysis::Domain::Environment::Context;

OpStatisticAssembler::OpStatisticAssembler(const std::string& name, const std::string& profPath)
    : SummaryAssembler(name, profPath)
{
    headers_ = {"Device_id",    "OP Type",      "Core Type",    "Count",   "Total Time(us)",
                "Min Time(us)", "Avg Time(us)", "Max Time(us)", "Ratio(%)"};
}
void OpStatisticAssembler::GenerateOpStatistic(const std::vector<OpStatisticData>& opStatisticData)
{
    // 按totalTime降序排序。只排序本地指针数组，不修改数据中心里的数据
    std::vector<const OpStatisticData*> sortedData;
    sortedData.reserve(opStatisticData.size());
    for (const auto& item : opStatisticData)
    {
        sortedData.emplace_back(&item);
    }
    std::sort(sortedData.begin(), sortedData.end(),
              [](const OpStatisticData* a, const OpStatisticData* b)
              {
                  return a->totalTime > b->totalTime;  // 降序排序
              });
    for (const auto* data : sortedData)
    {
        std::vector<std::string> row = {
            std::to_string(data->deviceId), data->opType,           data->coreType,         data->count,
            DoubleToStr(data->totalTime),   DoubleToStr(data->min), DoubleToStr(data->avg), DoubleToStr(data->max),
            DoubleToStr(data->ratio)};
        res_.emplace_back(row);
    }
}

uint8_t OpStatisticAssembler::AssembleData()
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    auto commStatisticData = dataInventory.GetPtr<std::vector<OpStatisticData>>();
    auto isLevel0 = Context::GetInstance().IsLevel0(profPath_);
    if (commStatisticData == nullptr || isLevel0)
    {
        WARN("Op Statistic data not exist.");
        return DATA_NOT_EXIST;
    }
    GenerateOpStatistic(*commStatisticData);
    if (res_.empty())
    {
        ERROR("Can't Generate any Op statistic process data");
        return ASSEMBLE_FAILED;
    }
    WriteToFile(File::PathJoin({profPath_, Analysis::Common::OUTPUT_PATH, OP_STATISTIC_NAME}), {});
    return ASSEMBLE_SUCCESS;
}
}  // namespace Application
}  // namespace Analysis
