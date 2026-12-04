/* -------------------------------------------------------------------------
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
 * -------------------------------------------------------------------------*/
/* 非常重要，使用DataInventory缓存的数据，
   如果没有用REGISTER_TOPO_NODE_DEPENDENT_DATA注册，会立即被释放 */

#ifndef ANALYSIS_DEVICE_TASK_DATAINVENTORY_DATA_INVENTORY_H
#define ANALYSIS_DEVICE_TASK_DATAINVENTORY_DATA_INVENTORY_H

#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <typeindex>
#include <utility>

#include "analysis/csrc/infrastructure/utils/common_constant.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

using Analysis::Format;
using Analysis::Log;

namespace Analysis
{
namespace Infra
{

// 未指定设备的缺省键复用 INVALID_DEVICE_ID：存量调用方全部使用该键，读写行为不变。
// 设备维度的数据在迁移时显式传入真实 deviceId，host 侧数据传入 HOST_ID。

struct BaseType
{
    virtual ~BaseType() = default;
};
using BaseTypePtr = std::shared_ptr<BaseType>;

template <typename T>
struct CustomType : public BaseType
{
    std::shared_ptr<T> data;
};

template <typename T>
struct SharedPtrType
{
    using Type = std::shared_ptr<T>;
};

class DataInventory
{
   public:
    /**
     * @brief 将数据存放入DataInventory
     *
     * @tparam T 数据类型
     * @param ptr 数据实例
     * @param deviceId 数据归属设备；不区分设备时使用缺省键
     * @return 成功或失败
     * @note 非常重要：使用本接口缓存的数据，如果没有用REGISTER_TOPO_NODE_DEPENDENT_DATA注册，会立即被释放
     */
    template <typename T>
    bool Inject(std::shared_ptr<T> ptr, uint16_t deviceId = Common::INVALID_DEVICE_ID)
    {
        return Store(ptr, deviceId, false);
    }

    /**
     * @brief 不存在才写入；已存在时视为成功（幂等）
     *
     * @note 用于多入口并发写同一份数据的场景：首写生效，其余跳过。
     */
    template <typename T>
    bool InjectIfAbsent(std::shared_ptr<T> ptr, uint16_t deviceId = Common::INVALID_DEVICE_ID)
    {
        return Store(ptr, deviceId, true);
    }

    /**
     * @brief 按类型和 deviceId 取数据
     *
     * @param deviceId 数据归属设备；不区分设备时使用缺省键
     */
    template <typename T>
    std::shared_ptr<T> GetPtr(uint16_t deviceId = Common::INVALID_DEVICE_ID) const
    {
        return Cast<T>(GetRawPtr(typeid(T), deviceId));
    }

    /**
     * @brief 按类型取出全部设备的数据
     *
     * @return deviceId -> data 的只读映射；该类型没有任何数据时返回 nullptr
     */
    template <typename T>
    std::shared_ptr<const std::map<uint16_t, std::shared_ptr<T>>> GetAll() const
    {
        const std::type_index target(typeid(T));
        auto result = std::make_shared<std::map<uint16_t, std::shared_ptr<T>>>();
        std::lock_guard<std::mutex> lg(mutex_);
        auto it = data_.lower_bound(std::make_pair(target, static_cast<uint16_t>(0)));
        for (; it != data_.end() && it->first.first == target; ++it)
        {
            result->emplace(it->first.second, Cast<T>(it->second));
        }
        if (result->empty())
        {
            return nullptr;
        }
        return result;
    }

    /**
     * @brief 输入需要保留的数据类型，删除其它数据
     *
     * @param keepingDataType 需要保留的数据类型列表
     * @return 释放的类型集合
     */
    std::set<std::type_index> RemoveRestData(const std::set<std::type_index>& keepingDataType);

    /**
     * @brief 清空全部数据，供多次 pipeline 调用与测试使用
     */
    void Reset();

    std::size_t Size() const;

    DataInventory() = default;
    ~DataInventory() = default;
    DataInventory(const DataInventory&) = delete;
    DataInventory& operator=(const DataInventory&) = delete;
    DataInventory(DataInventory&& dataInventory) : data_(std::move(dataInventory.data_)) {}
    DataInventory& operator=(DataInventory&& dataInventory)
    {
        if (&dataInventory == this)
        {
            return *this;
        }
        data_.swap(dataInventory.data_);
        dataInventory.data_.clear();
        return *this;
    }

   private:
    template <typename T>
    bool Store(const std::shared_ptr<T>& ptr, uint16_t deviceId, bool ignoreExisting)
    {
        if (ptr == nullptr)
        {
            return false;
        }
        std::shared_ptr<CustomType<T>> container;
        MAKE_SHARED0_RETURN_VALUE(container, CustomType<T>, false);
        container->data = ptr;
        return InputToData(typeid(T), deviceId, container, ignoreExisting);
    }

    template <typename T>
    std::shared_ptr<T> Cast(const BaseTypePtr& ptr) const
    {
        if (ptr == nullptr)
        {
            return {};
        }
        auto customPtr = std::static_pointer_cast<CustomType<T>>(ptr);
        return customPtr->data;
    }
    bool InputToData(std::type_index idx, uint16_t deviceId, BaseTypePtr ptr, bool ignoreExisting);
    BaseTypePtr GetRawPtr(std::type_index idx, uint16_t deviceId) const;

   private:
    std::map<std::pair<std::type_index, uint16_t>, BaseTypePtr> data_;
    mutable std::mutex mutex_;
};

/**
 * @brief 把 GetAll 返回的全量数据按 deviceId 升序合并进目标容器
 */
template <typename T, typename Out>
void MergeAll(const std::map<uint16_t, std::shared_ptr<T>>& all, Out& out)
{
    for (typename std::map<uint16_t, std::shared_ptr<T>>::const_iterator it = all.begin(); it != all.end(); ++it)
    {
        if (it->second == nullptr)
        {
            continue;
        }
        out.insert(out.end(), it->second->begin(), it->second->end());
    }
}

}  // namespace Infra

}  // namespace Analysis

#endif
