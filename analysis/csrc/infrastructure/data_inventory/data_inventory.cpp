/*
 * -------------------------------------------------------------------------
 * This file is part of the MindStudio project.
 * Copyright (c) 2025 Huawei Technologies Co.,Ltd.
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
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"

using namespace Analysis;

namespace Analysis
{

namespace Infra
{

bool DataInventory::InputToData(std::type_index idx, uint16_t deviceId, BaseTypePtr ptr, bool ignoreExisting)
{
    if (ptr == nullptr)
    {
        ERROR("invalid ptr, type name: %", idx.name());
        return false;
    }

    std::lock_guard<std::mutex> lg(mutex_);
    auto ret = data_.emplace(std::make_pair(idx, deviceId), ptr);
    if (!ret.second)
    {
        if (!ignoreExisting)
        {
            WARN("duplicated data type: %, deviceId: %", idx.name(), static_cast<uint32_t>(deviceId));
        }
        return ignoreExisting;
    }
    return true;
}

bool DataInventory::ReplaceRaw(std::type_index idx, uint16_t deviceId, BaseTypePtr ptr)
{
    if (ptr == nullptr)
    {
        ERROR("invalid ptr, type name: %", idx.name());
        return false;
    }

    std::lock_guard<std::mutex> lg(mutex_);
    const auto key = std::make_pair(idx, deviceId);
    auto it = data_.find(key);
    if (it == data_.end())
    {
        // 首次写入：与 Inject 语义一致，仅登记
        data_.emplace(key, ptr);
        INFO("insert data type: %, deviceId: %", idx.name(), static_cast<uint32_t>(deviceId));
        return true;
    }
    // 覆盖已有对象属于「精修写回」，会替换下游正在使用的共享数据，必须留痕以便追溯
    INFO("replace data type: %, deviceId: %", idx.name(), static_cast<uint32_t>(deviceId));
    it->second = ptr;
    return true;
}

std::set<std::type_index> DataInventory::RemoveRestData(const std::set<std::type_index>& keepingDataType)
{
    std::set<std::type_index> removedTypes;
    std::lock_guard<std::mutex> lg(mutex_);
    for (auto it = data_.begin(); it != data_.end();)
    {
        if (keepingDataType.find(it->first.first) == keepingDataType.end())
        {
            removedTypes.insert(it->first.first);
            it = data_.erase(it);
            continue;
        }
        ++it;
    }
    return removedTypes;
}

BaseTypePtr DataInventory::GetRawPtr(std::type_index idx, uint16_t deviceId) const
{
    std::lock_guard<std::mutex> lg(mutex_);
    auto it = data_.find(std::make_pair(idx, deviceId));
    if (it == data_.end())
    {
        return {};
    }

    return it->second;
}

void DataInventory::Reset()
{
    std::lock_guard<std::mutex> lg(mutex_);
    data_.clear();
}

std::size_t DataInventory::Size() const
{
    std::lock_guard<std::mutex> lg(mutex_);
    return data_.size();
}

}  // namespace Infra

}  // namespace Analysis
