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

#ifndef ANALYSIS_DOMAIN_MSTX_RESOURCE_NAME_DATA_H
#define ANALYSIS_DOMAIN_MSTX_RESOURCE_NAME_DATA_H

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Analysis
{
namespace Domain
{
struct MstxResourceMark
{
    uint32_t pid;
    uint32_t tid;
    uint64_t timestamp;
    std::string type;
    std::string identifier;
    std::string domainHash;
    std::string name;
};

class MstxResourceNameData
{
   public:
    explicit MstxResourceNameData(std::shared_ptr<const std::unordered_map<uint32_t, uint32_t>> physicalToLogical)
        : physicalToLogical_(std::move(physicalToLogical))
    {
    }

    bool Empty() const { return threadNames_.empty() && streamNames_.empty() && marks_.empty(); }
    bool HasStreamNames() const { return !streamNames_.empty(); }
    const std::vector<MstxResourceMark> &Marks() const { return marks_; }

    const std::string *FindThreadName(uint32_t pid, uint32_t tid) const
    {
        const auto it = threadNames_.find({pid, tid});
        return it == threadNames_.end() ? nullptr : &it->second;
    }

    const std::string *FindStreamName(uint32_t pid, uint16_t deviceId, uint32_t streamId) const
    {
        const auto it = streamNames_.find(std::make_tuple(pid, deviceId, LogicalStreamId(streamId)));
        return it == streamNames_.end() || it->second.name.empty() ? nullptr : &it->second.name;
    }

    void AddMark(MstxResourceMark mark) { marks_.push_back(std::move(mark)); }

    void AddThreadName(uint32_t pid, uint32_t tid, std::string name) { threadNames_[{pid, tid}] = std::move(name); }

    void AddStreamName(uint32_t pid, uint16_t deviceId, uint32_t streamId, std::string handle, std::string name)
    {
        const auto key = std::make_tuple(pid, deviceId, LogicalStreamId(streamId));
        const auto it = streamNames_.find(key);
        if (it == streamNames_.end())
        {
            streamNames_.emplace(key, StreamName{std::move(handle), std::move(name)});
        }
        else if (it->second.handle != handle)
        {
            // Different handles on the same logical stream cannot supply a unique title, even after a rename.
            it->second.name.clear();
        }
        else if (!it->second.name.empty())
        {
            it->second.name = std::move(name);
        }
    }

   private:
    // GeLogicStreamInfo maps physical IDs to logical IDs. Use the same key when indexing names and
    // looking up activities so Task and Device TX cannot select different names for the same stream.
    uint32_t LogicalStreamId(uint32_t streamId) const
    {
        if (!physicalToLogical_)
        {
            return streamId;
        }
        const auto it = physicalToLogical_->find(streamId);
        return it == physicalToLogical_->end() ? streamId : it->second;
    }

    struct StreamName
    {
        std::string handle;
        std::string name;
    };
    std::map<std::pair<uint32_t, uint32_t>, std::string> threadNames_;
    std::map<std::tuple<uint32_t, uint16_t, uint32_t>, StreamName> streamNames_;
    std::shared_ptr<const std::unordered_map<uint32_t, uint32_t>> physicalToLogical_;
    std::vector<MstxResourceMark> marks_;
};
}  // namespace Domain
}  // namespace Analysis
#endif  // ANALYSIS_DOMAIN_MSTX_RESOURCE_NAME_DATA_H
