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

#ifndef MSPROF_ANALYSIS_HBM_PARSER_ITEM_H
#define MSPROF_ANALYSIS_HBM_PARSER_ITEM_H

#include <cstdint>

namespace Analysis
{
namespace Domain
{
#pragma pack(push, 1)
struct HbmV1RawData
{
    uint64_t timestamp;
    uint64_t count;
    uint32_t eventId;
    uint32_t hbmId;
};

struct HbmV2RawData
{
    uint32_t reserved[2];
    uint32_t eventId;
    uint32_t hbmId;
    uint64_t count;
    uint64_t timestamp;
};
#pragma pack(pop)

int HbmV1ParseItem(uint8_t *binaryData, uint32_t binaryDataSize, uint8_t *halData, uint16_t expandStatus);
int HbmV2ParseItem(uint8_t *binaryData, uint32_t binaryDataSize, uint8_t *halData, uint16_t expandStatus);
}  // namespace Domain
}  // namespace Analysis

#endif  // MSPROF_ANALYSIS_HBM_PARSER_ITEM_H
