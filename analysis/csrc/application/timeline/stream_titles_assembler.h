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

#ifndef ANALYSIS_APPLICATION_STREAM_TITLES_ASSEMBLER_H
#define ANALYSIS_APPLICATION_STREAM_TITLES_ASSEMBLER_H

#include <map>
#include <string>
#include <unordered_map>
#include <utility>

#include "analysis/csrc/application/timeline/json_assembler.h"

namespace Analysis
{
namespace Application
{
// Base of every assembler that draws device stream tracks. It owns the "display track -> device stream" map and
// writes the thread titles in place when the derived assembler finishes: no shared inventory payload and no second
// pass, so an assembler only ever names the tracks it produced itself.
class StreamTitlesAssembler : public JsonAssembler
{
   protected:
    StreamTitlesAssembler(const std::string &name, std::unordered_map<std::string, FileCategory> &&files)
        : JsonAssembler(name, std::move(files))
    {
    }

    void ClearStreamLanes();
    // A track claimed twice by different streams cannot identify a unique stream and keeps the default title.
    void RecordStreamLane(StreamTrack track, DeviceStream stream);
    bool WriteStreamTitles(DataInventory &dataInventory);

   private:
    struct StreamLane
    {
        explicit StreamLane(DeviceStream source) : stream(source) {}
        DeviceStream stream;
        bool ambiguous = false;
    };

    std::map<StreamTrack, StreamLane> lanes_;
};
}  // namespace Application
}  // namespace Analysis
#endif  // ANALYSIS_APPLICATION_STREAM_TITLES_ASSEMBLER_H
