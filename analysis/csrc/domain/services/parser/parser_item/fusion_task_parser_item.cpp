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

#include "analysis/csrc/domain/services/parser/parser_item/fusion_task_parser_item.h"

#include "analysis/csrc/domain/services/parser/parser_error_code.h"
#include "analysis/csrc/domain/services/parser/parser_item_factory.h"
#include "analysis/csrc/infrastructure/dfx/log.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Utils;
namespace
{
const uint32_t FUSION_TASK_MAGIC = 0x6BD3;
}  // namespace

int FusionTaskParseItem(uint8_t *binaryData, uint32_t binaryDataSize, uint8_t *halUniData, uint16_t)
{
    if (binaryData == nullptr || halUniData == nullptr || binaryDataSize < sizeof(FusionTaskLog))
    {
        ERROR("FusionTask binary data size is invalid: %.", binaryDataSize);
        return PARSER_ERROR_SIZE_MISMATCH;
    }
    const auto *log = ReinterpretConvert<const FusionTaskLog *>(binaryData);
    if (log->magic != FUSION_TASK_MAGIC)
    {
        WARN("Fusion task magic mismatch, expected 0x%X, got 0x%X.", FUSION_TASK_MAGIC, log->magic);
        return ANALYSIS_OK;
    }
    auto *unionData = ReinterpretConvert<HalLogData *>(halUniData);
    unionData->type = FUSION_TASK;
    unionData->hd.taskId.streamId = 0;
    unionData->hd.taskId.batchId = 0;
    unionData->hd.taskId.taskId = log->taskId;
    unionData->hd.taskId.contextId = INVALID_CONTEXT_ID;
    unionData->hd.timestamp = log->sysCnt;
    unionData->fusionTask = HalFusionTaskLog{};
    unionData->fusionTask.isEndTimestamp = log->funcType != PARSER_ITEM_FUSION_TASK_START;
    unionData->fusionTask.taskType = log->taskType;
    unionData->fusionTask.accId = log->accId;
    unionData->fusionTask.fusionTaskType = static_cast<uint8_t>(log->fusionTaskType);
    unionData->fusionTask.missionId = static_cast<uint8_t>(log->missionId);
    return log->cnt;
}

REGISTER_PARSER_ITEM(LOG_PARSER, PARSER_ITEM_FUSION_TASK_START, FusionTaskParseItem);
REGISTER_PARSER_ITEM(LOG_PARSER, PARSER_ITEM_FUSION_TASK_END, FusionTaskParseItem);
REGISTER_PARSER_ITEM(LOG_PARSER_V6, PARSER_ITEM_FUSION_TASK_START, FusionTaskParseItem);
REGISTER_PARSER_ITEM(LOG_PARSER_V6, PARSER_ITEM_FUSION_TASK_END, FusionTaskParseItem);
}  // namespace Domain
}  // namespace Analysis
