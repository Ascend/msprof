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

#include "analysis/csrc/domain/services/parser/host/cann/msproftx_parser.h"

#include <algorithm>
#include <unordered_map>
#include <utility>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "analysis/csrc/infrastructure/utils/prof_struct.h"
#include "rapidjson/encodings.h"
#include "rapidjson/memorystream.h"
#include "securec.h"

namespace Analysis
{
namespace Domain
{
namespace Host
{
namespace Cann
{
namespace
{
constexpr uint16_t MARK = 0;
constexpr uint16_t MARK_EX = 1;
constexpr uint16_t RESOURCE_NAME = 2;
constexpr uint64_t STREAM_IDENTITY_PRESENT = uint64_t{1} << 63;
constexpr uint32_t DEVICE_ID_SHIFT = 32;

std::string EventName(uint32_t type)
{
    const auto &events = Application::MSTX_EVENT_TYPE_TABLE;
    auto it = std::find_if(events.begin(), events.end(), [type](const std::pair<const std::string, uint16_t> &event)
                           { return event.second == type; });
    return it == events.end() ? "" : it->first;
}

bool DecodeMessage(const MsprofTxInfo &info, std::string &message)
{
    const auto &buffer = info.value.stampInfo.message;
    const size_t length = std::find(buffer, buffer + MAX_MESSAGE_LEN, '\0') - buffer;
    rapidjson::MemoryStream input(buffer, length);
    size_t validStart = 0;
    while (input.Tell() < length)
    {
        const auto start = input.Tell();
        unsigned code = 0;
        if (rapidjson::UTF8<>::Decode(input, &code))
        {
            continue;
        }
        // Only resource names may end mid-character when the collector truncates them.
        if (info.infoType != RESOURCE_NAME)
        {
            WARN("Invalid UTF-8 in TX mark, record discarded.");
            return false;
        }
        message.append(buffer + validStart, start - validStart);
        message += "\xef\xbf\xbd";
        validStart = input.Tell();
    }
    message.append(buffer + validStart, length - validStart);
    return true;
}

void AddResource(const MsprofStampInfo &stamp, std::string name, MsprofTxHostRows &rows)
{
    if (stamp.category < 1 || stamp.category > 7 || stamp.eventType > 1)
    {
        WARN("Skip unknown resource type % or identifier kind %.", stamp.category, stamp.eventType);
        return;
    }
    int64_t deviceId = -1;
    int64_t streamId = -1;
    if (stamp.category == MSTX_STREAM_RESOURCE && stamp.eventType == 1 && (stamp.endTime & STREAM_IDENTITY_PRESENT))
    {
        deviceId = (stamp.endTime & ~STREAM_IDENTITY_PRESENT) >> DEVICE_ID_SHIFT;
        streamId = stamp.endTime & UINT32_MAX;
    }
    rows.resources.push_back({stamp.processId, stamp.threadId, stamp.category, stamp.eventType,
                              std::to_string(stamp.markId), std::to_string(stamp.domain), std::move(name),
                              stamp.startTime, deviceId, streamId});
}

struct ExtendedMark
{
    MsprofStampInfo first;
    uint16_t firstIndex;
    std::vector<std::pair<uint16_t, std::string>> parts;
};

struct TxSegments
{
    // Keep first-seen output order, even when a later slice carries segment zero.
    std::unordered_map<uint64_t, size_t> positions;
    std::vector<ExtendedMark> marks;

    void Add(const MsprofTxInfo &info, std::string message)
    {
        const auto &stamp = info.value.stampInfo;
        auto pos = positions.emplace(stamp.markId, marks.size());
        if (pos.second)
        {
            marks.push_back({stamp, info.segIdx, {}});
        }
        auto &mark = marks[pos.first->second];
        if (info.segIdx < mark.firstIndex)
        {
            mark.first = stamp;
            mark.firstIndex = info.segIdx;
        }
        mark.parts.emplace_back(info.segIdx, std::move(message));
    }

    void Join(const std::unordered_map<uint64_t, std::string> &hashes, OriMsprofTxExHostData &rows)
    {
        using Part = std::pair<uint16_t, std::string>;
        rows.reserve(marks.size());
        for (auto &mark : marks)
        {
            std::stable_sort(mark.parts.begin(), mark.parts.end(),
                             [](const Part &a, const Part &b) { return a.first < b.first; });
            const auto &first = mark.first;
            std::string message;
            uint32_t next = 0;
            for (const auto &part : mark.parts)
            {
                if (part.first > next)
                {
                    WARN("Missing TX segments for mark %, expected %, received %.", first.markId, next, part.first);
                }
                next = part.first + 1;
                message += part.second;
            }
            const auto domain = hashes.find(first.domain);
            rows.emplace_back(first.processId, first.threadId, EventName(first.eventType), first.startTime,
                              first.endTime, first.markId, domain == hashes.end() ? "invalid" : domain->second,
                              std::move(message));
        }
    }
};

bool ReadSlice(const std::string &path, MsprofTxHostRows &rows, TxSegments &segments)
{
    Utils::FileReader file(path, std::ios::in | std::ios::binary);
    MsprofAdditionalInfo raw{};
    size_t bytes = 0;
    while (file.ReadBytes(reinterpret_cast<uint8_t *>(&raw), sizeof(raw), bytes))
    {
        if (bytes != sizeof(raw))
        {
            // Each TX slice starts on a record boundary. Never concatenate an incomplete tail with the next slice.
            if (bytes != 0)
            {
                WARN("Ignoring % trailing bytes in TX slice %.", bytes, path);
            }
            return true;
        }
        if (raw.magicNumber != MSPROF_DATA_HEAD_MAGIC_NUM)
        {
            WARN("Invalid TX record magic in %.", path);
            continue;
        }
        MsprofTxInfo info{};
        if (memcpy_s(&info, sizeof(info), raw.data, sizeof(info)) != EOK)
        {
            ERROR("Copy TX info failed in %.", path);
            return false;
        }
        const auto &stamp = info.value.stampInfo;
        std::string text;
        if (!DecodeMessage(info, text))
        {
            continue;
        }
        switch (info.infoType)
        {
            case MARK:
                rows.marks.emplace_back(stamp.processId, stamp.threadId, stamp.category, EventName(stamp.eventType),
                                        stamp.payloadType, stamp.payload.ullValue, stamp.startTime, stamp.endTime,
                                        stamp.messageType, std::move(text));
                break;
            case MARK_EX:
                segments.Add(info, std::move(text));
                break;
            case RESOURCE_NAME:
                AddResource(stamp, std::move(text), rows);
                break;
            default:
                WARN("Unknown TX info type %.", info.infoType);
        }
    }
    ERROR("Unable to read TX slice %.", path);
    return false;
}
}  // namespace

bool MsprofTxParser::Parse(const std::unordered_map<uint64_t, std::string> &hashes, MsprofTxHostRows &rows) const
{
    const auto files = Utils::File::GetOriginDataBySliceNum(
        dataPath_, {"unaging.additional.msproftx.slice_", "aging.additional.msproftx.slice_"}, {".done", ".complete"});
    TxSegments segments;
    for (const auto &file : files)
    {
        if (Utils::File::Exist(file + ".complete"))
        {
            continue;
        }
        if (!ReadSlice(file, rows, segments))
        {
            return false;
        }
    }
    segments.Join(hashes, rows.extended);
    return true;
}
}  // namespace Cann
}  // namespace Host
}  // namespace Domain
}  // namespace Analysis
