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

#include "analysis/csrc/application/timeline/json_constant.h"
#include "analysis/csrc/application/timeline/connection_id_pool.h"
#include "gtest/gtest.h"

using namespace Analysis::Application;

/*
 * DPU 与通信小算子连线的公共约定：两侧各自用本侧数据算出同一个 flow id 并设置连线头/尾。
 * 这里只验证约定本身（区间判定、id 生成、类别名），连线头/尾的输出由 assembler 的用例覆盖。
 */
class ConnectionIdPoolUTest : public testing::Test
{
};

TEST_F(ConnectionIdPoolUTest, IsDpuNotifyIdInRangeShouldReturnFalseWhenNotifyIdNotAboveU16Max)
{
    EXPECT_FALSE(ConnectionIdPool::IsDpuNotifyIdInRange("0"));
    EXPECT_FALSE(ConnectionIdPool::IsDpuNotifyIdInRange("200"));
    EXPECT_FALSE(ConnectionIdPool::IsDpuNotifyIdInRange("65498"));
    EXPECT_FALSE(ConnectionIdPool::IsDpuNotifyIdInRange("65534"));
    EXPECT_FALSE(ConnectionIdPool::IsDpuNotifyIdInRange("65535"));
}

TEST_F(ConnectionIdPoolUTest, IsDpuNotifyIdInRangeShouldReturnTrueWhenNotifyIdInRange)
{
    EXPECT_TRUE(ConnectionIdPool::IsDpuNotifyIdInRange("65536"));
    EXPECT_TRUE(ConnectionIdPool::IsDpuNotifyIdInRange("70000"));
    EXPECT_TRUE(ConnectionIdPool::IsDpuNotifyIdInRange("4294967295"));
}

TEST_F(ConnectionIdPoolUTest, IsDpuNotifyIdInRangeShouldReturnFalseWhenNotifyIdNotANumber)
{
    EXPECT_FALSE(ConnectionIdPool::IsDpuNotifyIdInRange(""));
    EXPECT_FALSE(ConnectionIdPool::IsDpuNotifyIdInRange("N/A"));
    EXPECT_FALSE(ConnectionIdPool::IsDpuNotifyIdInRange("abc"));
    EXPECT_FALSE(ConnectionIdPool::IsDpuNotifyIdInRange("70000abc"));
    EXPECT_FALSE(ConnectionIdPool::IsDpuNotifyIdInRange("4294967296"));
}

TEST_F(ConnectionIdPoolUTest, GetConnectionIdForDpuShouldJoinOpIdIterIdAndNotifyId)
{
    EXPECT_EQ("5000-2-70000", ConnectionIdPool::GetConnectionId(ConnectionCategory::DPU_HCCL, 5000, 2, "70000"));
    EXPECT_EQ("1-0-65536", ConnectionIdPool::GetConnectionId(ConnectionCategory::DPU_HCCL, 1, 0, "65536"));
}

TEST_F(ConnectionIdPoolUTest, GetConnectionIdForDpuShouldBeSameForSameOpInstanceAndNotifyId)
{
    // 两侧独立计算的前提：同样的 (opId, iterId, notifyId) 必须得到同样的 id
    EXPECT_EQ(ConnectionIdPool::GetConnectionId(ConnectionCategory::DPU_HCCL, 5000, 3, "70000"), ConnectionIdPool::GetConnectionId(ConnectionCategory::DPU_HCCL, 5000, 3, "70000"));
    // 迭代不同则 id 不同，避免静态图多次执行时首尾错配
    EXPECT_NE(ConnectionIdPool::GetConnectionId(ConnectionCategory::DPU_HCCL, 5000, 1, "70000"), ConnectionIdPool::GetConnectionId(ConnectionCategory::DPU_HCCL, 5000, 2, "70000"));
    // notify id 不同则 id 不同
    EXPECT_NE(ConnectionIdPool::GetConnectionId(ConnectionCategory::DPU_HCCL, 5000, 1, "70000"), ConnectionIdPool::GetConnectionId(ConnectionCategory::DPU_HCCL, 5000, 1, "70001"));
}

TEST_F(ConnectionIdPoolUTest, GetFlowCategoryNameShouldReturnDpuSuffix)
{
    EXPECT_EQ("HostToDevice(DPU)", GetFlowCategoryName(FlowCategory::DPU));
    EXPECT_EQ("HostToDevice(DPU)", DPU_TO_DEVICE);
}

TEST_F(ConnectionIdPoolUTest, GetFlowCategoryNameShouldKeepDefaultName)
{
    EXPECT_EQ("HostToDevice", GetFlowCategoryName(FlowCategory::DEFAULT));
    EXPECT_EQ("HostToDevice(Kernel)", GetFlowCategoryName(FlowCategory::KERNEL));
    EXPECT_EQ("HostToDevice(Graph)", GetFlowCategoryName(FlowCategory::GRAPH));
    // 未配置映射的取值退化为默认连线名，避免输出非法名称
    EXPECT_EQ("HostToDevice", GetFlowCategoryName(static_cast<FlowCategory>(250)));
}
