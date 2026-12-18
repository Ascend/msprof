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

#include <gtest/gtest.h>
#include <gmock/gmock.h>
#include <map>
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "analysis/csrc/domain/services/association/include/ascend_task_association.h"
#include "analysis/csrc/domain/services/device_context/device_context.h"
#include "analysis/csrc/domain/entities/hal/include/device_task.h"
#include "analysis/csrc/domain/entities/hal/include/top_down_task.h"
#include "analysis/csrc/domain/entities/hal/include/ascend_obj.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/resource/chip_id.h"
#include "analysis/csrc/domain/services/device_context/load_host_data.h"

using namespace testing;
using namespace Analysis::Infra;

namespace Analysis {
namespace Domain {
const int TEST_ID = 1;
class AscendTaskAssociationUTest : public Test {
protected:
    void SetUp()
    {
        DataInventory::GetInstance().Reset();

        auto data = std::make_shared<std::map<TaskId, std::vector<HostTask>>>();
        dataInventory_.Inject(std::move(data));
        auto deviceTask = std::make_shared<std::map<TaskId, std::vector<DeviceTask>>>();
        dataInventory_.Inject(std::move(deviceTask));
        auto streamInfo = std::make_shared<HostStreamInfo>();
        dataInventory_.Inject(std::move(streamInfo));
    }

    void TearDown()
    {
        dataInventory_.RemoveRestData({});
    }

protected:
    DataInventory& dataInventory_ = DataInventory::GetInstance();
};

static std::map<TaskId, std::vector<DeviceTask>> GenerateDeviceTask()
{
    std::map<TaskId, std::vector<DeviceTask>> deviceTask;
    auto &res1 = deviceTask[{1, 1, 1, 1}];
    res1.emplace_back();
    res1.back().taskEnd = 11000;  // 测试结束时间11000
    res1.back().taskStart = 10000;  // 测试开始时间10000
    auto &res2 = deviceTask[{1, 2, 1, 1}];
    res2.emplace_back();
    res2.back().taskStart = 20000;  // 测试结束时间20000
    res2.back().taskEnd = 22000;   // 测试开始时间22000
    return deviceTask;
}

static std::map<TaskId, std::vector<HostTask>> GeneratorHostTask()
{
    std::map<TaskId, std::vector<HostTask>> hostTask;
    auto &res1 = hostTask[{1, 1, 1, 1}];
    res1.emplace_back();
    res1.back().modelId = TEST_ID;
    res1.back().connectionId = 1234;  // 测试connectionId 1234
    res1.back().taskTypeStr = "KERNEL_AICPU";
    res1.back().streamId = TEST_ID;
    res1.back().contextId = TEST_ID;
    res1.back().taskId = TEST_ID;
    res1.back().batchId = TEST_ID;
    res1.back().requestId = TEST_ID;
    auto &res2 = hostTask[{1, 3, 1, 1}];
    res2.emplace_back();
    res2.back().modelId = TEST_ID;
    res2.back().connectionId = 2345;  // 测试connectionId 2345
    res2.back().taskTypeStr = "AI_CORE";
    res2.back().streamId = TEST_ID;
    res2.back().contextId = TEST_ID;
    res2.back().taskId = TEST_ID;
    res2.back().batchId = 3;   // 测试batchId 3
    res2.back().requestId = TEST_ID;
    return hostTask;
}

TEST_F(AscendTaskAssociationUTest, ShouldGenerateAscendTaskWhenProcessRun)
{
    AscendTaskAssociation association;
    DeviceContext context;
    auto hostDataS = dataInventory_.GetCopy<std::map<TaskId, std::vector<HostTask>>>();
    auto deviceDataS = dataInventory_.GetCopy<std::map<TaskId, std::vector<DeviceTask>>>();
    auto hostData = GeneratorHostTask();
    auto deviceData = GenerateDeviceTask();
    deviceDataS->swap(deviceData);
    dataInventory_.Replace(std::move(deviceDataS));
    hostDataS->swap(hostData);
    dataInventory_.Replace(std::move(hostDataS));
    ASSERT_EQ(ANALYSIS_OK, association.Run(context));
    auto result = dataInventory_.GetPtr<std::vector<TopDownTask>>();
    ASSERT_EQ(3ul, result->size());
    for (auto& it : *result) {
        if (it.batchId == 1) {  // 验证batchId 1
            ASSERT_EQ(1234, it.connectionId);  // 预期connectionId 1234
        } else if (it.batchId == 2) {  // 验证batchId 2
            ASSERT_EQ(-1, it.connectionId);  // 预期connectionId -1
        } else if (it.batchId == 3) {   // 验证batchId 3
            ASSERT_EQ(2345, it.connectionId);  // 预期connectionId 2345
        }
    }
}

TEST_F(AscendTaskAssociationUTest, ShouldSelectDeviceSqeTypesByChip)
{
    for (const auto chip : {CHIP_V4_1_0, CHIP_V6_1_0, CHIP_V6_1_1, CHIP_V6_2_0}) {
        DataInventory& inventory = DataInventory::GetInstance();
        inventory.Reset();
        auto hostTasks = std::make_shared<std::map<TaskId, std::vector<HostTask>>>(GeneratorHostTask());
        auto deviceTasks = std::make_shared<std::map<TaskId, std::vector<DeviceTask>>>(GenerateDeviceTask());
        for (auto& entry : *deviceTasks) {
            entry.second.front().logType = ACSQ_LOG;
            entry.second.front().taskType = 1;
        }
        auto streamInfo = std::make_shared<HostStreamInfo>();
        streamInfo->streamIdMap.emplace(1, 1);
        ASSERT_TRUE(inventory.Inject(std::move(hostTasks)));
        ASSERT_TRUE(inventory.Inject(std::move(deviceTasks)));
        ASSERT_TRUE(inventory.Inject(std::move(streamInfo)));
        DeviceContext context;
        context.deviceContextInfo.deviceInfo.chipID = chip;
        AscendTaskAssociation association;
        ASSERT_EQ(ANALYSIS_OK, association.Run(context));
        auto result = inventory.GetPtr<std::vector<TopDownTask>>();
        ASSERT_NE(nullptr, result);
        ASSERT_EQ(3UL, result->size());
        for (const auto& task : *result) {
            if (task.batchId == 1 || task.batchId == 2) {
                EXPECT_EQ(chip == CHIP_V4_1_0 ? "AI_CPU" : "AIV_SQE", task.deviceTaskType);
            }
        }
    }
}

TEST_F(AscendTaskAssociationUTest, ShouldReturnErrorWhenDeviceTaskIsEmpty)
{
    AscendTaskAssociation association;
    DeviceContext context;
    uint64_t diff = 100;
    auto hostDataS = dataInventory_.GetCopy<std::map<TaskId, std::vector<HostTask>>>();
    auto hostData = GeneratorHostTask();
    hostDataS->swap(hostData);
    dataInventory_.Replace(std::move(hostDataS));
    context.deviceContextInfo.hostStartLog.cntVctDiff = diff;
    ASSERT_EQ(ANALYSIS_ERROR, association.Run(context));
}

TEST_F(AscendTaskAssociationUTest, ShouldReturnNoDataWhenDeviceTaskAndHostTaskAreEmpty)
{
    AscendTaskAssociation association;
    DeviceContext context;
    ASSERT_EQ(ANALYSIS_SKIP, association.Run(context));
    const auto result = dataInventory_.GetPtr<std::vector<TopDownTask>>();
    ASSERT_NE(result, nullptr);
    EXPECT_TRUE(result->empty());
}

TEST_F(AscendTaskAssociationUTest, ShouldInjectEmptyResultWhenNoAscendTaskCanBeGenerated)
{
    const TaskId taskId{1, 1, 1, 1};
    auto hostTasks = dataInventory_.GetCopy<std::map<TaskId, std::vector<HostTask>>>();
    auto deviceTasks = dataInventory_.GetCopy<std::map<TaskId, std::vector<DeviceTask>>>();
    hostTasks->emplace(taskId, std::vector<HostTask>(2));
    dataInventory_.Replace(std::move(hostTasks));
    deviceTasks->emplace(taskId, std::vector<DeviceTask>(2));
    dataInventory_.Replace(std::move(deviceTasks));
    AscendTaskAssociation association;
    DeviceContext context;
    // Nothing pairs up, so the association hands an empty list to its consumers instead of failing the chain.
    EXPECT_EQ(ANALYSIS_OK, association.Run(context));
    const auto result = dataInventory_.GetPtr<std::vector<TopDownTask>>();
    ASSERT_NE(result, nullptr);
    EXPECT_TRUE(result->empty());
}

TEST_F(AscendTaskAssociationUTest, TestProcessEntryReturnUnsetStreamIdWhenDeviceTaskIsEmpty)
{
    AscendTaskAssociation association;
    DeviceContext context;
    auto hostDataS = dataInventory_.GetCopy<std::map<TaskId, std::vector<HostTask>>>();
    auto deviceDataS = dataInventory_.GetCopy<std::map<TaskId, std::vector<DeviceTask>>>();
    auto hostData = GeneratorHostTask();
    auto deviceData = GenerateDeviceTask();
    deviceDataS->swap(deviceData);
    dataInventory_.Replace(std::move(deviceDataS));
    hostDataS->swap(hostData);
    dataInventory_.Replace(std::move(hostDataS));
    context.deviceContextInfo.deviceInfo.chipID = 15;
    association.ProcessEntry(context);
    auto deviceDataResult = dataInventory_.GetPtr<std::map<TaskId, std::vector<DeviceTask>>>();
    ASSERT_EQ(deviceDataResult->begin()->first.streamId, TEST_ID);
}

TEST_F(AscendTaskAssociationUTest, TestProcessEntrySetStreamIdSuccessWhenStreamIdInfoEmpty)
{
    AscendTaskAssociation association;
    DeviceContext context;
    auto hostDataS = dataInventory_.GetPtr<std::map<TaskId, std::vector<HostTask>>>();
    auto deviceDataS = dataInventory_.GetCopy<std::map<TaskId, std::vector<DeviceTask>>>();
    TaskId taskId = {(uint16_t)1, (uint16_t)1, (uint16_t)1, 1};
    deviceDataS->emplace(taskId, std::vector<DeviceTask>());
    dataInventory_.Replace(std::move(deviceDataS));
    auto streamIdMap = dataInventory_.GetCopy<HostStreamInfo>();
    streamIdMap->streamIdMap.emplace(TEST_ID, 100);
    dataInventory_.Replace(std::move(streamIdMap));
    context.deviceContextInfo.deviceInfo.chipID = 15;
    association.ProcessEntry(context);
    auto deviceDataResult = dataInventory_.GetPtr<std::map<TaskId, std::vector<DeviceTask>>>();
    ASSERT_EQ(deviceDataResult->begin()->first.streamId, 100);
}
TEST_F(AscendTaskAssociationUTest, ShouldUseKfcStreamIdForDeviceOnlyOutputAcrossChips)
{
    for (const auto chip : {CHIP_V4_1_0, CHIP_V6_1_0}) {
        for (const uint32_t originalStreamId : {0U, 42U, static_cast<uint32_t>(UINT16_MAX)}) {
            // Missing/empty/unmatched KFC, valid stream 0/7, and host priority over KFC.
            for (const int kfcCase : {0, 1, 2, 3, 4, 5}) {
                // AicpuParser fills DeviceStreamInfo only on V6; V4 retains its original stream ID.
                if (chip == CHIP_V4_1_0 && kfcCase >= 2) {
                    continue;
                }
                SCOPED_TRACE(std::to_string(chip) + ":" + std::to_string(originalStreamId) + ":" +
                             std::to_string(kfcCase));
                DataInventory& inventory = DataInventory::GetInstance();
                inventory.Reset();
                auto deviceTasks = std::make_shared<std::map<TaskId, std::vector<DeviceTask>>>();
                (*deviceTasks)[TaskId{originalStreamId, 0, 123, INVALID_CONTEXT_ID}].emplace_back();
                ASSERT_TRUE(inventory.Inject(std::move(deviceTasks)));
                ASSERT_TRUE(inventory.Inject(
                    std::make_shared<std::map<TaskId, std::vector<HostTask>>>(GeneratorHostTask())));
                auto hostStreamInfo = std::make_shared<HostStreamInfo>();
                uint32_t expectedStreamId = originalStreamId;
                if (kfcCase != 0) {
                    auto kfcStreams = std::make_shared<DeviceStreamInfo>();
                    if (kfcCase == 2) {
                        kfcStreams->streamIdMap.emplace(456, 9);
                    } else if (kfcCase >= 3) {
                        const uint32_t kfcStreamId = kfcCase == 3 ? 0U : 7U;
                        if (originalStreamId == UINT16_MAX) {
                            expectedStreamId = kfcStreamId;
                        }
                        kfcStreams->streamIdMap.emplace(123, kfcStreamId);
                    }
                    ASSERT_TRUE(inventory.Inject(std::move(kfcStreams)));
                }
                if (kfcCase == 5) {
                    hostStreamInfo->streamIdMap.emplace(123, 11);
                    if (chip == CHIP_V6_1_0) {
                        expectedStreamId = 11;
                    }
                }
                // 注入转移所有权：必须先填充 hostStreamInfo，再注入，之后不得再访问
                ASSERT_TRUE(inventory.Inject(std::move(hostStreamInfo)));
                DeviceContext context;
                context.deviceContextInfo.deviceInfo.chipID = chip;
                AscendTaskAssociation association;
                ASSERT_EQ(ANALYSIS_OK, association.Run(context));
                const auto deviceTasksView = inventory.GetPtr<std::map<TaskId, std::vector<DeviceTask>>>();
                ASSERT_NE(nullptr, deviceTasksView);
                EXPECT_EQ(chip == CHIP_V6_1_0 && kfcCase == 5 ? 11U : originalStreamId,
                          deviceTasksView->begin()->first.streamId);
                const auto result = inventory.GetPtr<std::vector<TopDownTask>>();
                ASSERT_NE(nullptr, result);
                size_t found = 0;
                for (const auto& task : *result) {
                    if (task.taskId == 123) {
                        EXPECT_EQ(expectedStreamId, task.streamId);
                        ++found;
                    }
                }
                EXPECT_EQ(1UL, found);
            }
        }
    }
}

}
}
