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

#include "analysis/csrc/domain/services/parser/parser_item/ddr_parser_item.h"

#include "analysis/csrc/domain/entities/hal/include/hal_ddr.h"
#include "analysis/csrc/domain/services/parser/parser_error_code.h"
#include "analysis/csrc/domain/services/parser/parser_item_factory.h"
#include "analysis/csrc/infrastructure/resource/binary_struct_info.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
namespace
{
#pragma pack(1)
struct DdrRawRecord
{
    uint32_t timestamp;
    uint32_t count;
    uint32_t event;
    uint32_t ddrcId;
    uint32_t fluxId;
};
#pragma pack()
}  // namespace

int DdrParseItem(uint8_t *binaryData, uint32_t binaryDataSize, uint8_t *halData, uint16_t)
{
    if (binaryData == nullptr || halData == nullptr || binaryDataSize != DDR_STRUCT_SIZE)
    {
        return PARSER_ERROR_SIZE_MISMATCH;
    }
    const auto *record = Utils::ReinterpretConvert<const DdrRawRecord *>(binaryData);
    auto *data = Utils::ReinterpretConvert<HalDdrData *>(halData);
    data->timestamp = record->timestamp;
    data->count = record->count;
    data->event = record->event;
    data->ddrcId = record->ddrcId;
    data->fluxId = record->fluxId;
    return ANALYSIS_OK;
}

REGISTER_PARSER_ITEM(DDR_PARSER, DDR_ITEM_TYPE, DdrParseItem);
}  // namespace Domain
}  // namespace Analysis
