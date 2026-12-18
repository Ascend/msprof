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

#include "analysis/csrc/application/timeline/stream_titles_assembler.h"

#include "analysis/csrc/domain/entities/json_trace/include/meta_data_event.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/mstx_resource_name_data.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Application
{
void StreamTitlesAssembler::ClearStreamLanes() { lanes_.clear(); }

void StreamTitlesAssembler::RecordStreamLane(StreamTrack track, DeviceStream stream)
{
    const auto inserted = lanes_.emplace(track, StreamLane{stream});
    if (!inserted.second && inserted.first->second.stream != stream)
    {
        inserted.first->second.ambiguous = true;
    }
}

bool StreamTitlesAssembler::WriteStreamTitles()
{
    DataInventory &dataInventory = DataInventory::GetInstance();
    const auto names = dataInventory.GetPtr<MstxResourceNameData>();
    for (const auto &lane : lanes_)
    {
        const auto &track = lane.first;
        const auto *name = names != nullptr && !lane.second.ambiguous
                               ? names->FindStreamName(track.first >> HIGH_BIT_OFFSET, lane.second.stream.first,
                                                       lane.second.stream.second)
                               : nullptr;
        std::shared_ptr<MetaDataNameEvent> threadName;
        MAKE_SHARED_RETURN_VALUE(threadName, MetaDataNameEvent, false, track.first, track.second, META_DATA_THREAD_NAME,
                                 name == nullptr ? "Stream " + std::to_string(track.second) : *name);
        events_.push_back(threadName);
        std::shared_ptr<MetaDataIndexEvent> threadIndex;
        MAKE_SHARED_RETURN_VALUE(threadIndex, MetaDataIndexEvent, false, track.first, track.second,
                                 META_DATA_THREAD_INDEX, track.second);
        events_.push_back(threadIndex);
    }
    return true;
}
}  // namespace Application
}  // namespace Analysis
