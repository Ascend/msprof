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
#include <atomic>
#include <memory>
#include <thread>
#include <type_traits>
#include <vector>
#include <string>
#include <gtest/gtest.h>
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"

using namespace std;
using namespace testing;
using namespace Analysis;
using namespace Infra;

class DataInventoryUTest : public Test {
protected:
    void SetUp() override
    {
    }
    void TearDown() override
    {
        dataInventory_.RemoveRestData({});
    }
    DataInventory dataInventory_;
};

TEST_F(DataInventoryUTest, ShouldFailedWhenInputNullptr)
{
    std::shared_ptr<int> null;
    auto ret = dataInventory_.Inject(std::move(null));
    ASSERT_FALSE(ret);

    null.reset(new int);
    ret = dataInventory_.Inject(std::move(null));
    ASSERT_TRUE(ret);
    ASSERT_TRUE(dataInventory_.GetPtr<int>());

// 不支持插入同类型
    null.reset(new int);
    ret = dataInventory_.Inject(std::move(null));
    ASSERT_FALSE(ret);

// 清空
    dataInventory_.RemoveRestData({});

// 清空后查不到
    ASSERT_FALSE(dataInventory_.GetPtr<int>());
}

constexpr uint32_t TEST_DATA_ARR_SZ = 10;
struct TestDataStruct {
    const char* cc;
    int arr[TEST_DATA_ARR_SZ];
};

vector<DataInventory> GetDataInventory()
{
    static vector<DataInventory> dataInventory;
    DataInventory data;
    data.Inject(std::make_shared<int>(100));  // 测试数据100，可以换成其它值
    auto str = std::make_shared<string>("sample");
    data.Inject(std::move(str));
    dataInventory.push_back(move(data));

    data.Inject(std::make_shared<int>(200));  // 测试数据200，可以换成其它值
    auto vec = std::make_shared<vector<int>>();
    vec->push_back(200);  // 测试数据200，可以换成其它值
    data.Inject(std::move(vec));
    dataInventory.push_back(move(data));

    DataInventory dataNew;
    auto tds = make_shared<TestDataStruct>();
    for (uint32_t i = 0; i < TEST_DATA_ARR_SZ; ++i) {
        tds->arr[i] = i + 100;  // 测试数据100，可以换成其它值
    }
    tds->cc = "hello";
    dataNew.Inject(std::move(tds));
    dataNew.Inject(std::make_shared<int>(300));  // 测试数据300，可以换成其它值
    dataInventory.push_back(move(dataNew));

    return move(dataInventory);
}

TEST_F(DataInventoryUTest, ShouldGetDataInventoryFromFunctionReturnByMove)
{
    auto data = GetDataInventory();
    ASSERT_EQ(data.size(), 3ul);  // 测试数据构造为3个

    auto intPtr = data[0].GetPtr<int>();
    auto str = data[0].GetPtr<string>();
    ASSERT_TRUE(intPtr);
    ASSERT_TRUE(str);
    EXPECT_EQ(*intPtr, 100);  // 测试数据100
    EXPECT_EQ(*str, "sample");

    intPtr = data[1].GetPtr<int>();
    auto vec = data[1].GetPtr<vector<int>>();
    ASSERT_TRUE(intPtr);
    ASSERT_TRUE(vec);
    EXPECT_EQ(*intPtr, 200);  // 测试数据200
    ASSERT_EQ(vec->size(), 1ul);
    EXPECT_EQ(vec->at(0), 200);  // 测试数据200

    auto tds = data[2].GetPtr<TestDataStruct>();  // 第2个节点
    intPtr = data[2].GetPtr<int>();  // 第2个节点
    ASSERT_TRUE(tds);
    EXPECT_STREQ(tds->cc, "hello");
    for (uint32_t i = 0; i < TEST_DATA_ARR_SZ; ++i) {
        EXPECT_EQ(tds->arr[i], i + 100);  // 测试数据100
    }
    ASSERT_TRUE(intPtr);
    EXPECT_EQ(*intPtr, 300);  // 测试数据300
}

TEST_F(DataInventoryUTest, ShouldSeparateDataByDeviceId)
{
    ASSERT_TRUE(dataInventory_.Inject(std::make_shared<int>(100), 0));  // 测试数据100
    ASSERT_TRUE(dataInventory_.Inject(std::make_shared<int>(200), 1));  // 测试数据200

    auto device0 = dataInventory_.GetPtr<int>(0);
    auto device1 = dataInventory_.GetPtr<int>(1);
    ASSERT_TRUE(device0);
    ASSERT_TRUE(device1);
    EXPECT_EQ(*device0, 100);  // 测试数据100
    EXPECT_EQ(*device1, 200);  // 测试数据200
    EXPECT_EQ(dataInventory_.Size(), 2ul);  // 两个 device 各一条
}

TEST_F(DataInventoryUTest, ShouldRejectDuplicatedTypeAndDevice)
{
    ASSERT_TRUE(dataInventory_.Inject(std::make_shared<int>(100), 0));  // 测试数据100
    EXPECT_FALSE(dataInventory_.Inject(std::make_shared<int>(200), 0));  // 同类型同 device 拒绝
    EXPECT_TRUE(dataInventory_.Inject(std::make_shared<int>(300), 1));  // 测试数据300

    auto device0 = dataInventory_.GetPtr<int>(0);
    ASSERT_TRUE(device0);
    EXPECT_EQ(*device0, 100);  // 首写值保持不变
}

TEST_F(DataInventoryUTest, ShouldKeepFirstValueWhenInjectIfAbsent)
{
    ASSERT_TRUE(dataInventory_.InjectIfAbsent(std::make_shared<int>(100), 0));  // 测试数据100
    EXPECT_TRUE(dataInventory_.InjectIfAbsent(std::make_shared<int>(200), 0));  // 已存在视为成功

    auto device0 = dataInventory_.GetPtr<int>(0);
    ASSERT_TRUE(device0);
    EXPECT_EQ(*device0, 100);  // 首写生效
}

TEST_F(DataInventoryUTest, ShouldReturnAllDevicesInOrder)
{
    auto device0 = std::make_shared<std::vector<int>>();
    device0->push_back(10);  // 测试数据10
    auto device2 = std::make_shared<std::vector<int>>();
    device2->push_back(30);  // 测试数据30
    ASSERT_TRUE(dataInventory_.Inject(std::move(device0), 0));
    ASSERT_TRUE(dataInventory_.Inject(std::move(device2), 2));

    auto all = dataInventory_.GetAll<std::vector<int>>();
    ASSERT_TRUE(all);
    ASSERT_EQ(all->size(), 2ul);
    auto it = all->begin();
    EXPECT_EQ(it->first, 0);
    EXPECT_EQ(it->second->at(0), 10);  // 测试数据10
    ++it;
    EXPECT_EQ(it->first, 2);
    EXPECT_EQ(it->second->at(0), 30);  // 测试数据30
}

TEST_F(DataInventoryUTest, ShouldReturnNullptrWhenTypeAbsent)
{
    EXPECT_FALSE(dataInventory_.GetAll<std::vector<int>>());

    ASSERT_TRUE(dataInventory_.Inject(std::make_shared<std::vector<double>>(), 0));
    EXPECT_FALSE(dataInventory_.GetAll<std::vector<int>>());  // 类型不同，取不到
}

TEST_F(DataInventoryUTest, ShouldMergeAllDevicesInOrder)
{
    auto device0 = std::make_shared<std::vector<int>>();
    device0->push_back(10);  // 测试数据10
    auto device1 = std::make_shared<std::vector<int>>();
    device1->push_back(20);  // 测试数据20
    device1->push_back(21);  // 测试数据21
    ASSERT_TRUE(dataInventory_.Inject(std::move(device1), 1));
    ASSERT_TRUE(dataInventory_.Inject(std::move(device0), 0));

    auto all = dataInventory_.GetAll<std::vector<int>>();
    ASSERT_TRUE(all);
    std::vector<int> merged;
    MergeAll(*all, merged);
    ASSERT_EQ(merged.size(), 3ul);
    EXPECT_EQ(merged[0], 10);  // device_0 在前
    EXPECT_EQ(merged[1], 20);  // 测试数据20
    EXPECT_EQ(merged[2], 21);  // 测试数据21
}

TEST_F(DataInventoryUTest, ShouldRemoveAllDeviceEntriesOfType)
{
    ASSERT_TRUE(dataInventory_.Inject(std::make_shared<int>(100), 0));  // 测试数据100
    ASSERT_TRUE(dataInventory_.Inject(std::make_shared<int>(200), 1));  // 测试数据200
    ASSERT_TRUE(dataInventory_.Inject(std::make_shared<double>(1.0), 0));

    auto removed = dataInventory_.RemoveRestData({typeid(double)});
    EXPECT_EQ(removed.count(typeid(int)), 1ul);
    EXPECT_FALSE(dataInventory_.GetPtr<int>(0));
    EXPECT_FALSE(dataInventory_.GetPtr<int>(1));
    EXPECT_TRUE(dataInventory_.GetPtr<double>(0));
}

TEST_F(DataInventoryUTest, ShouldResetAllData)
{
    ASSERT_TRUE(dataInventory_.Inject(std::make_shared<int>(100), 0));  // 测试数据100
    ASSERT_TRUE(dataInventory_.Inject(std::make_shared<int>(200), 1));  // 测试数据200
    dataInventory_.Reset();
    EXPECT_EQ(dataInventory_.Size(), 0ul);
    EXPECT_FALSE(dataInventory_.GetPtr<int>(0));
    EXPECT_FALSE(dataInventory_.GetAll<int>());
}

TEST_F(DataInventoryUTest, ShouldKeepDefaultKeyBehaviour)
{
    ASSERT_TRUE(dataInventory_.Inject(std::make_shared<int>(100)));  // 不传 deviceId
    auto defaultValue = dataInventory_.GetPtr<int>();
    ASSERT_TRUE(defaultValue);
    EXPECT_EQ(*defaultValue, 100);  // 测试数据100
    EXPECT_FALSE(dataInventory_.GetPtr<int>(0));  // 缺省键与显式 device 隔离
}

TEST_F(DataInventoryUTest, ShouldExposeReadOnlyViews)
{
    ASSERT_TRUE(dataInventory_.Inject(std::make_shared<std::vector<int>>(std::vector<int>{1, 2}), 0));  // 测试数据

    auto one = dataInventory_.GetPtr<std::vector<int>>(0);
    ASSERT_TRUE(one);
    // 只读契约：GetPtr 返回 shared_ptr<const T>，解引用后必须是 const 限定类型
    static_assert(std::is_const<typename std::remove_reference<decltype(*one)>::type>::value,
                  "GetPtr must expose a read-only view");
    EXPECT_EQ(one->size(), 2ul);

    auto all = dataInventory_.GetAll<std::vector<int>>();
    ASSERT_TRUE(all);
    static_assert(std::is_const<typename std::remove_reference<decltype(*all->at(0))>::type>::value,
                  "GetAll must expose read-only element views");
    EXPECT_EQ(all->at(0)->at(0), 1);  // 测试数据1
}

TEST_F(DataInventoryUTest, ShouldReplaceExistingDataAndInsertAbsentOne)
{
    // 已存在：Replace 覆盖旧对象，读取视图立即看到新内容
    ASSERT_TRUE(dataInventory_.Inject(std::make_shared<std::vector<int>>(std::vector<int>{1}), 0));  // 测试数据1
    ASSERT_TRUE(dataInventory_.Replace(std::make_shared<std::vector<int>>(std::vector<int>{2, 3}), 0));  // 测试数据
    auto replaced = dataInventory_.GetPtr<std::vector<int>>(0);
    ASSERT_TRUE(replaced);
    ASSERT_EQ(replaced->size(), 2ul);
    EXPECT_EQ(replaced->at(0), 2);  // 测试数据2
    EXPECT_EQ(replaced->at(1), 3);  // 测试数据3

    // 不存在：Replace 等价于 Inject
    ASSERT_TRUE(dataInventory_.Replace(std::make_shared<double>(1.5), 1));  // 测试数据1.5
    auto inserted = dataInventory_.GetPtr<double>(1);
    ASSERT_TRUE(inserted);
    EXPECT_DOUBLE_EQ(*inserted, 1.5);  // 测试数据1.5

    // 空指针被拒绝
    EXPECT_FALSE(dataInventory_.Replace(std::shared_ptr<int>(), 0));
}

TEST_F(DataInventoryUTest, ShouldCloneBeforeModifySharedData)
{    ASSERT_TRUE(dataInventory_.Inject(std::make_shared<std::vector<int>>(std::vector<int>{1, 2, 3}), 0));  // 测试数据
    auto view = dataInventory_.GetPtr<std::vector<int>>(0);
    ASSERT_TRUE(view);

    auto owned = dataInventory_.GetCopy<std::vector<int>>(0);
    ASSERT_TRUE(owned);
    owned->push_back(4);  // 测试数据4

    EXPECT_EQ(view->size(), 3ul);  // 修改副本不影响共享数据
    auto stored = dataInventory_.GetPtr<std::vector<int>>(0);
    ASSERT_TRUE(stored);
    EXPECT_EQ(stored->size(), 3ul);
}

TEST_F(DataInventoryUTest, ShouldKeepSingleWinnerUnderConcurrentInjectIfAbsent)
{
    constexpr int kThreads = 8;  // 并发线程数
    std::atomic<int> successCount{0};
    std::vector<std::thread> workers;
    workers.reserve(kThreads);
    for (int i = 0; i < kThreads; ++i)
    {
        workers.emplace_back(
            [this, i, &successCount]()
            {
                if (dataInventory_.InjectIfAbsent(std::make_shared<int>(i), 0))
                {
                    ++successCount;
                }
            });
    }
    for (auto &worker : workers)
    {
        worker.join();
    }

    // 幂等语义：每个调用都视为成功，但同一 (type, deviceId) 只保留首写者
    EXPECT_EQ(successCount.load(), kThreads);
    EXPECT_EQ(dataInventory_.Size(), 1ul);
    auto stored = dataInventory_.GetPtr<int>(0);
    ASSERT_TRUE(stored);
    EXPECT_GE(*stored, 0);
    EXPECT_LT(*stored, kThreads);  // 存下来的必须是某个线程写入的值，没有被并发写坏
}
