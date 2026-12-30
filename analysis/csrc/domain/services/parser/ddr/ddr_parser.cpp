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

#include "analysis/csrc/domain/services/parser/ddr/include/ddr_parser.h"

#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_ddr.h"
#include "analysis/csrc/domain/services/parser/parser_item/ddr_parser_item.h"
#include "analysis/csrc/domain/services/parser/parser_item_factory.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/resource/binary_struct_info.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
std::vector<std::string> DdrParser::GetFilePattern() { return filePrefix_; }

uint32_t DdrParser::GetTrunkSize() { return DDR_STRUCT_SIZE; }

uint32_t DdrParser::ParseData(const Infra::Context &)
{
    Infra::DataInventory &dataInventory = Infra::DataInventory::GetInstance();
    const auto parserItem = ParserItemFactory::GetParseItem(DDR_PARSER, DDR_ITEM_TYPE);
    if (parserItem == nullptr)
    {
        ERROR("There is no DDR parser item for item type %.", DDR_ITEM_TYPE);
        return ANALYSIS_ERROR;
    }
    const size_t recordCount = binaryDataSize / DDR_STRUCT_SIZE;
    std::vector<HalDdrData> parsedData;
    if (!Utils::Reserve(parsedData, recordCount))
    {
        ERROR("Reserve for DDR data failed.");
        return ANALYSIS_ERROR;
    }
    for (size_t index = 0; index < recordCount; ++index)
    {
        HalDdrData data;
        if (parserItem(&binaryData[index * DDR_STRUCT_SIZE], DDR_STRUCT_SIZE,
                       Utils::ReinterpretConvert<uint8_t *>(&data), 0) != ANALYSIS_OK)
        {
            ERROR("Parse DDR data item failed, index is %.", index);
            return ANALYSIS_ERROR;
        }
        parsedData.emplace_back(data);
    }
    std::shared_ptr<std::vector<HalDdrData>> data;
    MAKE_SHARED_RETURN_VALUE(data, std::vector<HalDdrData>, ANALYSIS_ERROR, std::move(parsedData));
    return dataInventory.Inject(std::move(data), DeviceId()) ? ANALYSIS_OK : ANALYSIS_ERROR;
}

}  // namespace Domain
}  // namespace Analysis
