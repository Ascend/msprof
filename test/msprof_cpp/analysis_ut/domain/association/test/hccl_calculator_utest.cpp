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
#include <string>
#include <unordered_map>

#define private public
#include "analysis/csrc/domain/services/association/calculator/hccl/include/hccl_calculator.h"
#undef private
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/domain/entities/hal/include/top_down_task.h"
#include "analysis/csrc/domain/services/device_context/device_context.h"
#include "analysis/csrc/infrastructure/utils/utils.h"
#include "mockcpp/mockcpp.hpp"

using namespace Analysis::Domain;
using namespace Analysis::Utils;

// deviceId, modelId, indexId, threadId, opName, taskType, opType, timestamp, duration, isDynamic, connectionId,
// relay, retry, dataType, algType, count, groupName, int32_t
using HcclOpDataFormat = std::vector<std::tuple<uint16_t, uint64_t, int32_t, uint32_t, std::string, std::string,
        std::string, int64_t, int32_t, int32_t, std::string, std::string, uint64_t, std::string>>;
const HcclOpDataFormat HCCL_OP_DATA = {
    {1, 4294967295, -1, 2037145, "hcom_broadcast_", "HCCL", "hcom_broadcast_",
        17, 0, 0, "INT64", "MESH-RING", 5, "559228325453745108"},
    {1, 4294967295, -1, 2037145, "hcom_scatter_AicpuKernel", "HCCL", "hcom_scatter_AicpuKernel",
        11112, 0, 0, "FP32", "RING-HD", 1, "456135115796354833"},
    {1, 4294967295, -1, 2037145, "hcom_allReduce_", "HCCL", "hcom_allReduce_",
        9537, 0, 0, "FP32", "RING-HD", 1, "18121985196749930015"},
    {1, 4294967295, -1, 2037145, "hcom_allGather_AicpuKernel", "HCCL", "hcom_allGather_AicpuKernel",
        11111, 0, 0, "FP32", "RING-HD", 1, "18121985196749930015"},
    {1, 4294967295, -1, 2037145, "hcom_alltoall_AicpuKernel", "HCCL", "hcom_alltoall_AicpuKernel",
        15000, 0, 0, "INT32", "RING-HD", 1, "456135115796354833"},
    {1, 4294967295, -1, 2037145, "hcom_alltoallv_AicpuKernel", "HCCL", "hcom_alltoallv_AicpuKernel",
        16885, 0, 0, "FP16", "RING-HD", 1, "456135115796354833"},
};

// modelId, indexId, name, groupName, planeId, timestamp, streamId, taskId, contextId, batchId,
// deviceId, isMaster, localRank, remoteRank, transportType, size, dataType, linkType, notifyId, rdmaType,
// threadId, rankSize, opId
using HcclTaskDataFormat = std::vector<std::tuple<uint64_t, int32_t, std::string, std::string, int32_t, uint64_t,
        uint32_t, uint32_t, uint32_t, uint32_t, uint16_t, uint16_t, int64_t, int64_t, std::string,
        double, std::string, std::string, std::string, std::string, uint32_t, int64_t, int64_t>>;
const HcclTaskDataFormat HCCL_TASK_DATA = {
    {4294967295, -1, "Notify_Record", "559228325453745108", 0, 8864918631924, 5, 5450, 9, 0, 1, 0, 1, 0,
        "SDMA", 0, "INVALID_TYPE", "INVALID_TYPE", "504", "INVALID_TYPE", 2037145, 8, 17},
    {4294967295, -1, "Notify_Record", "559228325453745108", 0, 8864918631924, 5, 5450, 0, 0, 1, 1, 1, 0,
        "SDMA", 0, "INVALID_TYPE", "INVALID_TYPE", "504", "INVALID_TYPE", 2037145, 8, 17},
    {4294967295, -1, "Notify_Wait", "559228325453745108", 0, 8864918631924, 5, 5450, 1, 0, 1, 1, 1, 0,
        "LOCAL", 0, "INVALID_TYPE", "INVALID_TYPE", "4294967748", "INVALID_TYPE", 2037145, 8, 17},
    {4294967295, -1, "Memcpy", "559228325453745108", 0, 8864918631924, 5, 5450, 2, 0, 1, 1, 1, 0,
        "SDMA", 0, "INVALID_TYPE", "HCCS", "18446744073709551615", "INVALID_TYPE", 2037145, 8, 17},
    {4294967295, -1, "Notify_Record", "559228325453745108", 0, 8864918631924, 5, 5450, 3, 0, 1, 1, 1, 0,
        "SDMA", 0, "INVALID_TYPE", "INVALID_TYPE", "504", "INVALID_TYPE", 2037145, 8, 17},
    {4294967295, -1, "Notify_Wait", "559228325453745108", 0, 8864918631924, 5, 5450, 4, 0, 1, 1, 1, 0,
        "LOCAL", 0, "INVALID_TYPE", "INVALID_TYPE", "4294967756", "INVALID_TYPE", 2037145, 8, 17},
    {4294967295, -1, "Notify_Record", "559228325453745108", 0, 8864918631924, 5, 5450, 5, 0, 1, 1, 1, 7,
        "SDMA", 0, "INVALID_TYPE", "INVALID_TYPE", "30064771576", "INVALID_TYPE", 2037145, 8, 17},
    {4294967295, -1, "Notify_Wait", "559228325453745108", 0, 8864918631924, 5, 5450, 6, 0, 1, 1, 1, 7,
        "LOCAL", 0, "INVALID_TYPE", "INVALID_TYPE", "4294967800", "INVALID_TYPE", 2037145, 8, 17},
    {4294967295, -1, "Notify_Record", "559228325453745108", 0, 8864918631924, 5, 5450, 7, 0, 1, 1, 1, 6,
        "SDMA", 0, "INVALID_TYPE", "INVALID_TYPE", "25769804280", "INVALID_TYPE", 2037145, 8, 17},
    {4294967295, -1, "Notify_Wait", "559228325453745108", 0, 8864918631924, 5, 5450, 8, 0, 1, 1, 1, 6,
        "LOCAL", 0, "INVALID_TYPE", "INVALID_TYPE", "4294967784", "INVALID_TYPE", 2037145, 8, 17},
    {4294967295, -1, "Notify_Record", "456135115796354833", 0, 8864977577019, 7, 980, 0, 0, 1, 0, 1, 0,
        "SDMA", 0, "INVALID_TYPE", "INVALID_TYPE", "504", "INVALID_TYPE", 2037145, 8, 11112},
    {4294967295, -1, "Notify_Wait", "456135115796354833", 0, 8864977597019, 7, 990, 0, 0, 1, 1, 1, 6,
        "LOCAL", 0, "INVALID_TYPE", "INVALID_TYPE", "4294968712", "INVALID_TYPE", 2037145, 8, 11112},
    {4294967295, -1, "Memcpy", "18121985196749930015", 0, 8865013624852, 6, 34, 0, 0, 1, 1, 1, 1,
        "SDMA", 4, "INVALID_TYPE", "ON_CHIP", "18446744073709551615", "INVALID_TYPE", 2037145, 8, 9537},
    {4294967295, -1, "Memcpy", "18121985196749930015", 0, 8865013624852, 6, 34, 1, 0, 1, 1, 1, 1,
        "SDMA", 0, "INVALID_TYPE", "ON_CHIP", "18446744073709551615", "INVALID_TYPE", 2037145, 8, 9537},
    {4294967295, -1, "Memcpy", "18121985196749930015", 0, 8865013624852, 6, 34, 2, 0, 1, 1, 1, 1,
        "SDMA", 0, "INVALID_TYPE", "ON_CHIP", "18446744073709551615", "INVALID_TYPE", 2037145, 8, 9537},
    {4294967295, -1, "RDMASend", "18121985196749930015", 0, 8865013624852, 6, 34, 3, 0, 1, 1, 1, 0,
        "RDMA", 4, "INVALID_TYPE", "ROCE", "1432", "RDMA_SEND_NOTIFY", 2037145, 8, 9537},
    {4294967295, -1, "Notify_Wait", "18121985196749930015", 0, 8865013624852, 6, 34, 4, 0, 1, 1, 1, 0,
        "LOCAL", 0, "INVALID_TYPE", "INVALID_TYPE", "4294968712", "INVALID_TYPE", 2037145, 8, 9537},
    {4294967295, -1, "RDMASend", "18121985196749930015", 0, 8865013624852, 6, 34, 5, 0, 1, 1, 1, 0,
        "RDMA", 4, "INVALID_TYPE", "ROCE", "4294967295", "RDMA_SEND_PAYLOAD", 2037145, 8, 9537},
    {4294967295, -1, "RDMASend", "18121985196749930015", 0, 8865013624852, 6, 34, 6, 0, 1, 1, 1, 0,
        "RDMA", 4, "INVALID_TYPE", "ROCE", "1428", "RDMA_SEND_NOTIFY", 2037145, 8, 9537},
    {4294967295, -1, "Notify_Wait", "18121985196749930015", 0, 8865013624852, 6, 34, 7, 0, 1, 1, 1, 1,
        "LOCAL", 0, "INVALID_TYPE", "INVALID_TYPE", "4294968708", "INVALID_TYPE", 2037145, 8, 9537},
    {4294967295, -1, "Memcpy", "18121985196749930015", 0, 8865013624852, 6, 34, 8, 0, 1, 1, 1, 0,
        "SDMA", 0, "INVALID_TYPE", "ON_CHIP", "18446744073709551615", "INVALID_TYPE", 2037145, 8, 9537},
    {4294967295, -1, "RDMASend", "18121985196749930015", 0, 8865013624852, 6, 34, 9, 0, 1, 1, 1, 0,
        "RDMA", 4, "INVALID_TYPE", "ROCE", "1432", "RDMA_SEND_NOTIFY", 2037145, 8, 9537},
    {4294967295, -1, "Notify_Wait", "18121985196749930015", 0, 8865013624852, 6, 34, 10, 0, 1, 1, 1, 6,
        "LOCAL", 0, "INVALID_TYPE", "INVALID_TYPE", "4294968712", "INVALID_TYPE", 2037145, 8, 9537},
    {4294967295, -1, "RDMASend", "18121985196749930015", 0, 8865013624852, 6, 34, 11, 0, 1, 1, 1, 0,
        "RDMA", 300, "INVALID_TYPE", "ROCE", "4294968712", "RDMA_SEND_PAYLOAD", 2037145, 8, 9537},
    {4294967295, -1, "Notify_Record", "18121985196749930015", 0, 8865013687777, 7, 1000, 0, 0, 1, 0, 1, 0,
        "SDMA", 0, "INVALID_TYPE", "INVALID_TYPE", "504", "INVALID_TYPE", 2037145, 8, 11111},
    {4294967295, -1, "Notify_Wait", "18121985196749930015", 0, 8865013745514, 7, 1010, 0, 0, 1, 1, 1, 6,
        "LOCAL", 0, "INVALID_TYPE", "INVALID_TYPE", "4294968712", "INVALID_TYPE", 2037145, 8, 11111},
    {4294967295, -1, "Notify_Record", "456135115796354833", 0, 8865013806666, 7, 1020, 0, 0, 1, 0, 1, 0,
        "SDMA", 0, "INVALID_TYPE", "INVALID_TYPE", "504", "INVALID_TYPE", 2037145, 8, 15000},
    {4294967295, -1, "Notify_Wait", "456135115796354833", 0, 8865013831941, 7, 1030, 0, 0, 1, 1, 1, 6,
        "LOCAL", 0, "INVALID_TYPE", "INVALID_TYPE", "4294968712", "INVALID_TYPE", 2037145, 8, 15000},
    {4294967295, -1, "Notify_Record", "456135115796354833", 0, 8865013879999, 7, 1040, 0, 0, 1, 0, 1, 0,
        "SDMA", 0, "INVALID_TYPE", "INVALID_TYPE", "504", "INVALID_TYPE", 2037145, 8, 16885},
    {4294967295, -1, "Notify_Wait", "456135115796354833", 0, 8865013894184, 7, 1050, 0, 0, 1, 1, 1, 6,
        "LOCAL", 0, "INVALID_TYPE", "INVALID_TYPE", "4294968712", "INVALID_TYPE", 2037145, 8, 16885},
};

// modelId, indexId, streamId, taskId, contextId, batchId, startTime, duration,
// hostTaskType, deviceTaskType, connectionId
using AscendTaskDataFormat = std::vector<std::tuple<uint32_t, uint32_t, uint16_t, uint16_t, uint32_t, uint16_t,
        double, double, uint16_t, uint16_t, uint32_t>>;
const AscendTaskDataFormat ASCEND_TASK_DATA = {
    // hcom_broadcast_
    {4294967295, -1, 5, 5450, 0, 0, 88511176361580, 88511176362300, 0, 0, 17},
    {4294967295, -1, 5, 5450, 1, 0, 88511176364200, 88511176366660, 0, 0, 17},
    {4294967295, -1, 5, 5450, 2, 0, -1, -1, 0, 0, 17},
    {4294967295, -1, 5, 5450, 3, 0, 88511176367920, 88511176368620, 0, 0, 17},
    {4294967295, -1, 5, 5450, 4, 0, 88511176371560, 88511176395300, 0, 0, 17},
    {4294967295, -1, 5, 5450, 5, 0, 88511176368220, 88511176368920, 0, 0, 17},
    {4294967295, -1, 5, 5450, 6, 0, 88511176372460, 88511176397140, 0, 0, 17},
    {4294967295, -1, 5, 5450, 7, 0, 88511176368520, 88511176369220, 0, 0, 17},
    {4294967295, -1, 5, 5450, 8, 0, 88511176373420, 88511176391480, 0, 0, 17},
    {4294967295, -1, 5, 5450, 9, 0, 88511176361580, 88511176362300, 0, 0, 17},
    // hcom_scatter_AicpuKernel
    {4294967295, -1, 7, 980, 0, 0, 88513176373420, 88513176391480, 0, 0, 11111},
    {4294967295, -1, 7, 990, 0, 0, 88513176443420, 88513176451480, 0, 0, 11111},
    // hcom_allReduce_
    {4294967295, -1, 6, 34, 0, 0, 88512126298900, 88512126299900, 0, 0, 9537},
    {4294967295, -1, 6, 34, 1, 0, -1, -1, 0, 0, 9537},
    {4294967295, -1, 6, 34, 2, 0, -1, -1, 0, 0, 9537},
    {4294967295, -1, 6, 34, 3, 0, 88512126302200, 88512126302520, 0, 0, 9537},
    {4294967295, -1, 6, 34, 4, 0, 88512126304340, 88512126304340, 0, 0, 9537},
    {4294967295, -1, 6, 34, 5, 0, 88512126306820, 88512126307140, 0, 0, 9537},
    {4294967295, -1, 6, 34, 6, 0, 88512126308560, 88512126308880, 0, 0, 9537},
    {4294967295, -1, 6, 34, 7, 0, 88512126310440, 88512126310460, 0, 0, 9537},
    {4294967295, -1, 6, 34, 8, 0, -1, -1, 0, 0, 9537},
    {4294967295, -1, 6, 34, 9, 0, 88512126312900, 88512126313220, 0, 0, 9537},
    {4294967295, -1, 6, 34, 10, 0, 88512126314920, 88512126317880, 0, 0, 9537},
    {4294967295, -1, 6, 34, 11, 0, 88512126316800, 88512126318800, 0, 0, 9537},
    // hcom_allGather_AicpuKernel
    {4294967295, -1, 7, 1000, 0, 0, 88512126318800, 88512126319900, 0, 0, 11111},
    {4294967295, -1, 7, 1010, 0, 0, 88512126320800, 88512126321800, 0, 0, 11111},
    // hcom_alltoall_AicpuKernel
    {4294967295, -1, 7, 1020, 0, 0, 88512126322800, 88512126323800, 0, 0, 15000},
    {4294967295, -1, 7, 1030, 0, 0, 88512126324800, 88512126325800, 0, 0, 15000},
    // hcom_alltoallv_AicpuKernel
    {4294967295, -1, 7, 1040, 0, 0, 88512126326800, 88512126327800, 0, 0, 16885},
    {4294967295, -1, 7, 1050, 0, 0, 88512126328800, 88512126329800, 0, 0, 16885},
};


class HcclCalculatorUTest : public testing::Test {
protected:
    DataInventory dataInventory_;
protected:
    void SetUp() override
    {
        auto hcclOp = GenerateHcclOpData();
        std::shared_ptr<std::vector<HcclOp>> opData;
        MAKE_SHARED0_NO_OPERATION(opData, std::vector<HcclOp>, std::move(hcclOp));
        dataInventory_.Inject(std::move(opData));

        auto hcclTask = GenerateHcclTaskData();
        std::shared_ptr<std::vector<HcclTask>> hcclTaskData;
        MAKE_SHARED0_NO_OPERATION(hcclTaskData, std::vector<HcclTask>, std::move(hcclTask));
        dataInventory_.Inject(std::move(hcclTaskData));

        auto ascendTask = GenerateAscendTaskData();
        std::shared_ptr<std::vector<TopDownTask>> ascendTaskData;
        MAKE_SHARED0_NO_OPERATION(ascendTaskData, std::vector<TopDownTask>, std::move(ascendTask));
        dataInventory_.Inject(std::move(ascendTaskData));
    }

    void TearDown() override
    {
        dataInventory_.RemoveRestData({});
    }

    static std::vector<HcclOp> GenerateHcclOpData()
    {
        std::vector<HcclOp> opData;
        EXPECT_TRUE(Reserve(opData, HCCL_OP_DATA.size()));
        for (const auto& data : HCCL_OP_DATA) {
            HcclOp op;
            std::tie(op.deviceId, op.modelId, op.indexId, op.threadId, op.opName, op.taskType, op.opType,
                     op.connectionId, op.relay, op.retry, op.dataType, op.algType, op.count,
                     op.groupName) = data;
            opData.emplace_back(op);
        }
        return opData;
    }

    static std::vector<HcclTask> GenerateHcclTaskData()
    {
        std::vector<HcclTask> taskData;
        EXPECT_TRUE(Reserve(taskData, HCCL_TASK_DATA.size()));
        for (const auto& data : HCCL_TASK_DATA) {
            HcclTask task;
            std::tie(task.modelId, task.indexId, task.name, task.groupName, task.planeId, task.timestamp,
                     task.streamId, task.taskId, task.contextId, task.batchId, task.deviceId, task.isMaster,
                     task.localRank, task.remoteRank, task.transportType, task.size, task.dataType, task.linkType,
                     task.notifyId, task.rdmaType, task.threadId, task.rankSize, task.opId) = data;
            taskData.emplace_back(task);
        }
        return taskData;
    }

    static std::vector<TopDownTask> GenerateAscendTaskData()
    {
        std::vector<TopDownTask> taskData;
        EXPECT_TRUE(Reserve(taskData, ASCEND_TASK_DATA.size()));
        for (const auto& data : ASCEND_TASK_DATA) {
            TopDownTask task;
            std::tie(task.modelId, task.indexId, task.streamId, task.taskId, task.contextId, task.batchId,
                     task.startTime, task.endTime, task.hostTaskType, task.deviceTaskType, task.connectionId) = data;
            taskData.emplace_back(task);
        }
        return taskData;
    }
};

// UpdateOpNameByGroupName 是 protected static 模板，通过子类 using 暴露供单测直接调用
class TestableHcclCalculator : public HcclCalculator
{
public:
    using HcclCalculator::UpdateOpNameByGroupName;
    using HcclCalculator::FilterRecordsBeforeStartTime;
    using HcclCalculator::MergeHcclTaskData;
};

static DeviceHcclOp MakeDeviceHcclOp(double start, double end, uint32_t iterId, const std::string& opName,
                                     const std::string& groupName, int64_t connectionId)
{
    DeviceHcclOp op;
    op.start = start;
    op.end = end;
    op.iterId = iterId;
    op.opName = opName;
    op.groupName = groupName;
    op.connectionId = connectionId;
    return op;
}

TEST_F(HcclCalculatorUTest, TestProcessEntryWhenProcessSuccessThenReturnOK)
{
    HcclCalculator calculator;
    DeviceContext context;
    // 显式声明采集起始时间(DeviceStartInfo 默认值)：本用例的期望数据都晚于该时间，warmup 过滤不会丢数据。
    // 若以后改成真实时间戳，下面的 expectBandwidth/expectOpName 必须同步调整。
    context.deviceContextInfo.startInfo.clockMonotonicRaw = 0;
    ASSERT_EQ(Analysis::ANALYSIS_OK, calculator.Run(dataInventory_, context));

    auto hcclOpData = dataInventory_.GetPtr<std::vector<HcclOp>>();
    EXPECT_EQ(HCCL_OP_DATA.size(), hcclOpData->size());

    auto hcclTaskData = dataInventory_.GetPtr<std::vector<DeviceHcclTask>>();
    // 去除4条时间为-1的非法数据
    EXPECT_EQ(HCCL_TASK_DATA.size() - 4, hcclTaskData->size());
    std::vector<double> expectBandwidth = {
        0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.004, 0.0125, 0.0,
        0.00036166365280289331, 0.0125, 0.0, 0.0125, 0.0, 0.15, 0.0, 0.0, 0.0,
        0.0, 0.0, 0.0, 0.0, 0.0
    };

    std::vector<std::string> expectOpName = {
        "hcom_broadcast_",
        "hcom_broadcast_",
        "hcom_broadcast_",
        "hcom_broadcast_",
        "hcom_broadcast_",
        "hcom_broadcast_",
        "hcom_broadcast_",
        "hcom_broadcast_",
        "hcom_broadcast_",
        "hcom_allReduce_",
        "hcom_allReduce_",
        "hcom_allReduce_",
        "hcom_allReduce_",
        "hcom_allReduce_",
        "hcom_allReduce_",
        "hcom_allReduce_",
        "hcom_allReduce_",
        "hcom_allReduce_",
        "hcom_allGather_AicpuKernel",
        "hcom_allGather_AicpuKernel",
        "hcom_alltoall_AicpuKernel",
        "hcom_alltoall_AicpuKernel",
        "hcom_alltoallv_AicpuKernel",
        "hcom_alltoallv_AicpuKernel",
        "hcom_scatter_AicpuKernel",
        "hcom_scatter_AicpuKernel",
    };

    size_t i = 0;
    for (const auto& data : *hcclTaskData) {
        EXPECT_DOUBLE_EQ(expectBandwidth[i], data.bandwidth);
        EXPECT_EQ(expectOpName[i], data.opName);
        i++;
    }

    auto hcclStatisticsData = dataInventory_.GetPtr<std::vector<HcclStatistics>>();
    size_t expectStatisticsDataNum = 6;
    EXPECT_EQ(expectStatisticsDataNum, hcclStatisticsData->size());
}

TEST_F(HcclCalculatorUTest, TestProcessEntryShouldReturnErrorWhenAscendTaskDataIsMissing)
{
    dataInventory_.RemoveRestData({});
    HcclCalculator calculator;
    DeviceContext context;
    ASSERT_EQ(Analysis::ANALYSIS_ERROR, calculator.Run(dataInventory_, context));
    // Direct execution without the required inputs must fail instead of silently succeeding.
    EXPECT_EQ(dataInventory_.GetPtr<std::vector<DeviceHcclTask>>(), nullptr);
    EXPECT_EQ(dataInventory_.GetPtr<std::vector<DeviceHcclOp>>(), nullptr);
}

TEST_F(HcclCalculatorUTest, TestProcessEntryShouldReturnErrorWhenOnlyEmptyAscendTaskIsProvided)
{
    dataInventory_.RemoveRestData({});
    std::shared_ptr<std::vector<TopDownTask>> ascendTaskData;
    MAKE_SHARED0_NO_OPERATION(ascendTaskData, std::vector<TopDownTask>);
    dataInventory_.Inject(std::move(ascendTaskData));
    HcclCalculator calculator;
    DeviceContext context;
    ASSERT_EQ(Analysis::ANALYSIS_ERROR, calculator.Run(dataInventory_, context));
    // An empty task list does not waive the requirement for HCCL input containers.
    EXPECT_EQ(dataInventory_.GetPtr<std::vector<DeviceHcclTask>>(), nullptr);
    EXPECT_EQ(dataInventory_.GetPtr<std::vector<DeviceHcclOp>>(), nullptr);
}

TEST_F(HcclCalculatorUTest, TestAllTaskTimeIsEqualZeroThenReturnFalse)
{
    MOCKER(&Analysis::Utils::IsDoubleEqual).stubs().will(returnValue(false)).then(returnValue(true));
    HcclCalculator calculator;
    DeviceContext context;
    ASSERT_EQ(Analysis::ANALYSIS_OK, calculator.Run(dataInventory_, context));
    MOCKER(&Analysis::Utils::IsDoubleEqual).reset();
}

TEST_F(HcclCalculatorUTest, TestGetHcclStatisticsDataShouldBeFilteredWhenProcessSuccessThenReturnOK)
{
    HcclCalculator calculator;
    DeviceContext context;
    context.deviceContextInfo.startInfo.clockMonotonicRaw = 88512126298900;  // warmup过滤的时间，88512126298900
    ASSERT_EQ(Analysis::ANALYSIS_OK, calculator.Run(dataInventory_, context));

    auto hcclOpData = dataInventory_.GetPtr<std::vector<HcclOp>>();
    EXPECT_EQ(HCCL_OP_DATA.size(), hcclOpData->size());

    auto hcclTaskData = dataInventory_.GetPtr<std::vector<DeviceHcclTask>>();
    // 去掉 4 条 startTime 为 -1 的任务，再去掉 9 条结束不晚于采集开始的 broadcast
    EXPECT_EQ(HCCL_TASK_DATA.size() - 4 - 9, hcclTaskData->size());

    std::vector<std::string> expectOpName = {
        "hcom_allReduce_",
        "hcom_allReduce_",
        "hcom_allReduce_",
        "hcom_allReduce_",
        "hcom_allReduce_",
        "hcom_allReduce_",
        "hcom_allReduce_",
        "hcom_allReduce_",
        "hcom_allReduce_",
        "hcom_allGather_AicpuKernel",
        "hcom_allGather_AicpuKernel",
        "hcom_alltoall_AicpuKernel",
        "hcom_alltoall_AicpuKernel",
        "hcom_alltoallv_AicpuKernel",
        "hcom_alltoallv_AicpuKernel",
        "hcom_scatter_AicpuKernel",
        "hcom_scatter_AicpuKernel",
    };

    size_t i = 0;
    for (const auto& data : *hcclTaskData) {
        EXPECT_EQ(expectOpName[i], data.opName);
        i++;
    }

    auto hcclStatisticsData = dataInventory_.GetPtr<std::vector<HcclStatistics>>();
    size_t expectStatisticsDataNum = 5;
    EXPECT_EQ(expectStatisticsDataNum, hcclStatisticsData->size());
}

TEST(TestableHcclCalculatorTest, TestUpdateOpNameByGroupNameShouldAppendLast3CharsAndCountIndexByGroup)
{
    // 输入乱序，验证函数先按 (start, end) 排序后再更新 opName。
    // 同一通信域里 connectionId 第一次出现才递增；再次出现复用自己的 index。end 不大于采集开始时为 -1。
    std::vector<DeviceHcclOp> ops;
    ops.emplace_back(MakeDeviceHcclOp(250, 300, 4, "opD", "group_1", 4));
    ops.emplace_back(MakeDeviceHcclOp(50, 50, 1, "opA", "group_1", 1));
    ops.emplace_back(MakeDeviceHcclOp(10, 20, 5, "opE", "x_y", 5));
    ops.emplace_back(MakeDeviceHcclOp(150, 200, 3, "opC", "group_1", 3));
    ops.emplace_back(MakeDeviceHcclOp(100, 100, 2, "opB", "group_1", 2));
    ops.emplace_back(MakeDeviceHcclOp(400, 500, 6, "opC", "group_1", 3));

    TestableHcclCalculator::UpdateOpNameByGroupName(ops, 100);

    std::unordered_map<uint32_t, std::string> nameByIterId;
    for (const auto& data : ops) {
        nameByIterId[data.iterId] = data.opName;
    }
    // groupName 长度>3 时取末尾3字符拼接："group_1" → "p_1"
    EXPECT_EQ("opA_p_1_-1_1", nameByIterId[1]);
    // end == startTime 严格不大于，不写入映射，index 保持 -1
    EXPECT_EQ("opB_p_1_-1_2", nameByIterId[2]);
    // 不同 connectionId 各占一个 index
    EXPECT_EQ("opC_p_1_0_3", nameByIterId[3]);
    EXPECT_EQ("opD_p_1_1_4", nameByIterId[4]);
    // groupName 长度==3 时不截断，取整串
    EXPECT_EQ("opE_x_y_-1_5", nameByIterId[5]);
    // 同一个 connectionId 再出现，复用第一次的 index
    EXPECT_EQ("opC_p_1_0_6", nameByIterId[6]);
}

TEST(TestableHcclCalculatorTest, TestUpdateOpNameByGroupNameShouldFallbackWhenConnectionIdInvalid)
{
    // connectionId 无效(-1)时无法标识下发：退回按出现顺序自增，避免同域不同算子共用同一 index
    std::vector<DeviceHcclOp> ops;
    ops.emplace_back(MakeDeviceHcclOp(10, 20, 1, "opA", "group_1", INVALID_CONNECTION_ID));
    ops.emplace_back(MakeDeviceHcclOp(30, 40, 1, "opB", "group_1", INVALID_CONNECTION_ID));
    ops.emplace_back(MakeDeviceHcclOp(50, 60, 2, "opA", "group_1", 7));
    ops.emplace_back(MakeDeviceHcclOp(70, 80, 3, "opC", "group_1", 7));

    TestableHcclCalculator::UpdateOpNameByGroupName(ops, 0);

    // 无有效 connectionId 的算子各占一个 index
    EXPECT_EQ("opA_p_1_0_1", ops[0].opName);
    EXPECT_EQ("opB_p_1_1_1", ops[1].opName);
    // 有效 connectionId 首次出现占用下一个 index，再次出现复用
    EXPECT_EQ("opA_p_1_2_2", ops[2].opName);
    EXPECT_EQ("opC_p_1_2_3", ops[3].opName);
}

TEST(TestableHcclCalculatorTest, TestUpdateOpNameByGroupNameShouldHandleShortAndEmptyGroupName)
{
    // groupName 长度 <= 3（含空串）时 subPoint 保持 0，取整串拼接；
    // 若去掉 size() > 3 守卫，size_t 下溢会使 substr(huge) 抛 std::out_of_range 导致 abort
    std::vector<DeviceHcclOp> ops;
    ops.emplace_back(MakeDeviceHcclOp(10, 20, 1, "opA", "ab", 1));
    ops.emplace_back(MakeDeviceHcclOp(30, 40, 2, "opB", "", 2));
    ops.emplace_back(MakeDeviceHcclOp(50, 60, 3, "opC", "abc", 3));

    // startTime 为 0，所有算子都在 warmup 之外，各 group 的 index 从 0 起
    TestableHcclCalculator::UpdateOpNameByGroupName(ops, 0);

    std::unordered_map<uint32_t, std::string> nameByIterId;
    for (const auto& data : ops) {
        nameByIterId[data.iterId] = data.opName;
    }
    EXPECT_EQ("opA_ab_0_1", nameByIterId[1]);
    EXPECT_EQ("opB__0_2", nameByIterId[2]);
    EXPECT_EQ("opC_abc_0_3", nameByIterId[3]);
}

TEST(TestableHcclCalculatorTest, TestFilterRecordsBeforeStartTimeShouldDropWarmupAndKeepLater)
{
    std::vector<DeviceHcclTask> tasks;
    DeviceHcclTask warmup;
    warmup.timestamp = 10;
    warmup.taskId = 1;
    DeviceHcclTask boundary;
    boundary.timestamp = 100;
    boundary.taskId = 2;
    DeviceHcclTask later;
    later.timestamp = 200;
    later.taskId = 3;
    tasks.emplace_back(warmup);
    tasks.emplace_back(boundary);
    tasks.emplace_back(later);

    TestableHcclCalculator::FilterRecordsBeforeStartTime(tasks, 100.0, "hccl task");

    ASSERT_EQ(2u, tasks.size());
    EXPECT_EQ(2u, tasks[0].taskId);
    EXPECT_EQ(3u, tasks[1].taskId);
}

TEST(TestableHcclCalculatorTest, TestFilterRecordsBeforeStartTimeShouldKeepEmpty)
{
    std::vector<DeviceHcclTask> tasks;
    TestableHcclCalculator::FilterRecordsBeforeStartTime(tasks, 100.0, "hccl task");
    EXPECT_TRUE(tasks.empty());
}

TEST(TestableHcclCalculatorTest, TestMergeHcclTaskDataShouldSkipUnmatchedWarmupWithoutDroppingLater)
{
    auto ascendTasks = std::make_shared<std::vector<TopDownTask>>();
    ascendTasks->emplace_back(TopDownTask(false, 10, 0, 1, 0, -1, "device", "host", 4294967295, 0, 1000, 1100));

    auto hcclTasks = std::make_shared<std::vector<HcclTask>>();
    HcclTask warmupUnmatched;
    warmupUnmatched.timestamp = 10;
    warmupUnmatched.streamId = 99;
    warmupUnmatched.taskId = 99;
    warmupUnmatched.contextId = 0;
    warmupUnmatched.batchId = 0;
    warmupUnmatched.name = "warmup";
    HcclTask matched;
    matched.timestamp = 200;
    matched.streamId = 1;
    matched.taskId = 10;
    matched.contextId = 0;
    matched.batchId = 0;
    matched.name = "later";
    hcclTasks->emplace_back(warmupUnmatched);
    hcclTasks->emplace_back(matched);

    std::vector<DeviceHcclTask> deviceHcclTasks;
    TestableHcclCalculator calculator;
    ASSERT_TRUE(calculator.MergeHcclTaskData(ascendTasks, hcclTasks, deviceHcclTasks, 100));
    ASSERT_EQ(1u, deviceHcclTasks.size());
    EXPECT_EQ("later", deviceHcclTasks[0].hcclName);
}

TEST(TestableHcclCalculatorTest, TestMergeHcclTaskDataShouldDropMatchedTaskEndedByCollectStart)
{
    auto ascendTasks = std::make_shared<std::vector<TopDownTask>>();
    ascendTasks->emplace_back(TopDownTask(false, 10, 0, 1, 0, -1, "device", "host", 4294967295, 0, 10, 50));
    ascendTasks->emplace_back(TopDownTask(false, 10, 0, 1, 0, -1, "device", "host", 4294967295, 0, 90, 100));
    ascendTasks->emplace_back(TopDownTask(false, 10, 0, 1, 0, -1, "device", "host", 4294967295, 0, 1000, 1100));

    auto hcclTasks = std::make_shared<std::vector<HcclTask>>();
    HcclTask matched;
    matched.timestamp = 200;
    matched.streamId = 1;
    matched.taskId = 10;
    matched.contextId = 0;
    matched.batchId = 0;
    matched.name = "later";
    hcclTasks->emplace_back(matched);

    std::vector<DeviceHcclTask> deviceHcclTasks;
    TestableHcclCalculator calculator;
    ASSERT_TRUE(calculator.MergeHcclTaskData(ascendTasks, hcclTasks, deviceHcclTasks, 100));
    ASSERT_EQ(1u, deviceHcclTasks.size());
    EXPECT_DOUBLE_EQ(1000, deviceHcclTasks[0].timestamp);
    EXPECT_DOUBLE_EQ(100, deviceHcclTasks[0].duration);
}
