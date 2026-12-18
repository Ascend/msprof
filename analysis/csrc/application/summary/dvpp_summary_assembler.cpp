/* -------------------------------------------------------------------------
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This file is part of the MindStudio project.
 *
 * MindStudio is licensed under Mulan PSL v2.
 * You can use this software according to the terms and conditions of the Mulan PSL v2.
 * You may obtain a copy of Mulan PSL v2 at:
 *
 *    http://license.coscl.org.cn/MulanPSL2
 *
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
 * EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
 * MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
 * See the Mulan PSL v2 for more details.
 * -------------------------------------------------------------------------*/

#include "analysis/csrc/application/summary/dvpp_summary_assembler.h"

#include <algorithm>
#include <map>
#include <vector>

#include "analysis/csrc/application/summary/summary_constant.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/dvpp_data.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Application
{
using namespace Analysis::Domain;
DvppSummaryAssembler::DvppSummaryAssembler(const std::string &name, const std::string &profPath)
    : SummaryAssembler(name, profPath)
{
    headers_ = {"Device_id", "Dvpp Id", "Engine Type", "Engine ID", "All Time(us)", "All Frame", "All Utilization(%)"};
}

uint8_t DvppSummaryAssembler::AssembleData()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    const auto data = dataInventory.GetPtr<std::vector<DvppReportData>>();
    if (data == nullptr || data->empty())
    {
        return DATA_NOT_EXIST;
    }
    const std::string fileName = Utils::File::PathJoin({profPath_, Analysis::Common::OUTPUT_PATH, DVPP_SUMMARY_NAME});
    res_.reserve(data->size());
    for (const auto &item : *data)
    {
        res_.emplace_back(std::vector<std::string>{std::to_string(item.deviceId), item.dvppId,
                                                   GetDvppEngineTypeName(item.engineType), item.engineId,
                                                   Utils::DoubleToStr(item.allTime), Utils::DoubleToStr(item.allFrame),
                                                   item.allUtilization.empty() ? "0" : item.allUtilization});
    }
    WriteToFile(fileName, {});
    return ASSEMBLE_SUCCESS;
}
}  // namespace Application
}  // namespace Analysis
