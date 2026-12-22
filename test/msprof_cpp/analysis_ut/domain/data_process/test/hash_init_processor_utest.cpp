/*
 * -------------------------------------------------------------------------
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
 * -------------------------------------------------------------------------
 */

#include <memory>

#include "analysis/csrc/domain/data_process/ai_task/hash_init_processor.h"
#include "gtest/gtest.h"

using namespace Analysis::Domain;
using namespace Analysis::Common;

namespace
{
const std::string PROF_PATH = "./hash/PROF_0";
const std::string PROCESS_HASH = "Hash";
}  // namespace

class HashInitProcessorUTest : public testing::Test
{
   protected:
    void SetUp() override { DataInventory::GetInstance().Reset(); }
};

// host 全局数据已由 HOST 阶段的 LoadHostGlobalData 节点统一加载注册；HASH_INIT 改为依赖锚点。
// 没有注册数据时本节点返回失败（丢失失败信号的问题），也不再自行读库/注册数据。
TEST_F(HashInitProcessorUTest, ProcessReturnsFalseWithoutLoadingData)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    auto processor = HashInitProcessor(PROF_PATH);
    EXPECT_FALSE(processor.Run(PROCESS_HASH));
    EXPECT_EQ(dataInventory.GetPtr<GeHashMap>(HOST_ID), nullptr);
    EXPECT_EQ(dataInventory.GetPtr<StreamMap>(HOST_ID), nullptr);
}

// 前置节点已注册的全局数据保持不变，本节点不覆盖也不重复注册。
TEST_F(HashInitProcessorUTest, KeepsExistingGlobalData)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    auto hashMap = std::make_shared<GeHashMap>();
    (*hashMap)["k"] = "v";
    ASSERT_TRUE(dataInventory.Inject(std::move(hashMap), HOST_ID));
    auto streamMap = std::make_shared<StreamMap>();
    (*streamMap)[1] = 2;
    ASSERT_TRUE(dataInventory.Inject(std::move(streamMap), HOST_ID));

    auto processor = HashInitProcessor(PROF_PATH);
    EXPECT_TRUE(processor.Run(PROCESS_HASH));
    auto storedHash = dataInventory.GetPtr<GeHashMap>(HOST_ID);
    ASSERT_NE(storedHash, nullptr);
    EXPECT_EQ(storedHash->size(), 1ul);
    EXPECT_EQ(storedHash->at("k"), "v");
    auto storedStream = dataInventory.GetPtr<StreamMap>(HOST_ID);
    ASSERT_NE(storedStream, nullptr);
    EXPECT_EQ(storedStream->at(1), 2u);
}
