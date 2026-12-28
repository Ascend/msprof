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

#include <cstdint>
#include <utility>
#include <vector>

#include "gtest/gtest.h"

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/data_process/ai_task/overlap_analysis_processor.h"

using namespace Analysis::Application;
using namespace Analysis::Domain;
using namespace Analysis::Infra;

TEST(OverlapAnalysisProcessorUTest, WideMc2StreamIdShouldNotFilterDifferentUint16TaskStream)
{
    DataInventory::GetInstance().Reset();
    AscendTaskData ascendTask;
    ascendTask.deviceId = 0;
    ascendTask.streamId = 4467;
    ascendTask.taskId = 1;
    ascendTask.contextId = 2;
    ascendTask.batchId = 3;
    ascendTask.timestamp = 10;
    ascendTask.duration = 10;

    TaskInfoData computeTask;
    computeTask.deviceId = ascendTask.deviceId;
    computeTask.streamId = ascendTask.streamId;
    computeTask.taskId = ascendTask.taskId;
    computeTask.contextId = ascendTask.contextId;
    computeTask.batchId = ascendTask.batchId;
    computeTask.opName = "compute_op";

    MC2CommInfoData mc2CommInfo;
    mc2CommInfo.aiCpuKfcStreamId = 70003;

    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    ASSERT_TRUE(dataInventory.Inject(std::make_shared<std::vector<AscendTaskData>>(1, ascendTask)));
    ASSERT_TRUE(dataInventory.Inject(std::make_shared<std::vector<TaskInfoData>>(1, computeTask)));
    ASSERT_TRUE(dataInventory.Inject(std::make_shared<std::vector<MC2CommInfoData>>(1, mc2CommInfo)));

    OverlapAnalysisProcessor processor;
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_OVERLAP_ANALYSIS));
    auto result = dataInventory.GetPtr<std::vector<OverlapAnalysisData>>();
    ASSERT_TRUE(result);
    ASSERT_EQ(1UL, result->size());
    EXPECT_EQ(OverlapAnalysisType::COMPUTE, result->front().type);
    EXPECT_EQ(10UL, result->front().timestamp);
    EXPECT_EQ(10UL, result->front().duration);
}

TEST(OverlapAnalysisProcessorUTest, TailLoopShouldPreserveLastRecordEndAcrossCoveredCommunication)
{
    AscendTaskData ascendTask;
    ascendTask.deviceId = 0;
    ascendTask.streamId = 1;
    ascendTask.taskId = 1;
    ascendTask.contextId = 0;
    ascendTask.batchId = 0;
    ascendTask.timestamp = 15;
    ascendTask.duration = 15;

    TaskInfoData computeTask;
    computeTask.deviceId = ascendTask.deviceId;
    computeTask.streamId = ascendTask.streamId;
    computeTask.taskId = ascendTask.taskId;
    computeTask.contextId = ascendTask.contextId;
    computeTask.batchId = ascendTask.batchId;
    computeTask.opName = "compute_op";

    CommunicationOpData commOp1;
    commOp1.deviceId = 0;
    commOp1.timestamp = 10;
    commOp1.end = 20;
    commOp1.opName = "comm_1";

    CommunicationOpData commOp2;
    commOp2.deviceId = 0;
    commOp2.timestamp = 22;
    commOp2.end = 24;
    commOp2.opName = "comm_2";

    CommunicationOpData commOp3;
    commOp3.deviceId = 0;
    commOp3.timestamp = 26;
    commOp3.end = 35;
    commOp3.opName = "comm_3";

    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    ASSERT_TRUE(dataInventory.Inject(std::make_shared<std::vector<AscendTaskData>>(1, ascendTask)));
    ASSERT_TRUE(dataInventory.Inject(std::make_shared<std::vector<TaskInfoData>>(1, computeTask)));
    auto commOps = std::make_shared<std::vector<CommunicationOpData>>();
    commOps->push_back(commOp1);
    commOps->push_back(commOp2);
    commOps->push_back(commOp3);
    ASSERT_TRUE(dataInventory.Inject(std::move(commOps)));

    OverlapAnalysisProcessor processor;
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_OVERLAP_ANALYSIS));
    auto result = dataInventory.GetPtr<std::vector<OverlapAnalysisData>>();
    ASSERT_TRUE(result);

    std::vector<std::pair<uint64_t, uint64_t>> notOverlapped;
    for (const auto& item : *result) {
        if (item.type == OverlapAnalysisType::COMM_NOT_OVERLAP_COMP) {
            notOverlapped.emplace_back(item.timestamp, item.duration);
        }
    }
    ASSERT_EQ(2UL, notOverlapped.size());
    EXPECT_EQ(10UL, notOverlapped[0].first);
    EXPECT_EQ(5UL, notOverlapped[0].second);
    EXPECT_EQ(30UL, notOverlapped[1].first);
    EXPECT_EQ(5UL, notOverlapped[1].second);
}
