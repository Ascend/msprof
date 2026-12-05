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
#include "analysis/csrc/domain/services/persistence/device/ts_track_persistence.h"
#include "analysis/csrc/infrastructure/resource/chip_id.h"
#include "analysis/csrc/domain/services/parser/track/include/ts_track_parser.h"
#include "analysis/csrc/domain/services/persistence/device/persistence_utils.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"

using namespace testing;
using namespace Analysis::Utils;

namespace Analysis {
using namespace Analysis;
using namespace Analysis::Infra;
using namespace Analysis::Domain;
using namespace Analysis::Utils;

namespace {
// timestamp stream_id task_id task_type task_state
using TaskTypeDataFormat = std::tuple<uint64_t, uint32_t, uint32_t, uint64_t, uint16_t>;
// index_id model_id timestamp stream_id task_id tag_id
using StepTraceDataFormat = std::tuple<uint64_t, uint64_t, uint64_t, uint32_t, uint32_t, uint16_t>;
// timestamp stream_id task_id task_state
using TaskMemcpyDataFormat = std::tuple<uint64_t, uint32_t, uint32_t, uint64_t>;
// timestamp stream_id task_id block_num
using BlockNumDataFormat = std::tuple<uint64_t, uint32_t, uint32_t, uint32_t>;
// stream_id timestamp task_id flip_num
using TaskFlipDataFormat = std::tuple<uint32_t, double, uint32_t, uint16_t>;
const std::string DEVICE_PATH = "./device";
const std::string STEP_TRACE_DB_PATH = File::PathJoin({DEVICE_PATH, "sqlite", "step_trace.db"});
const int BLOCK_NUM_SIZE = 15;
const int TASK_TYPE_SIZE = 10;
const int TS_MEMCPY_SIZE = 9;
const int STEP_TRACE_SIZE = 8;
const int TASK_FLIP_SIZE = 3;
}

class TsTrackPersistenceUtest : public testing::Test {
protected:
    void SetUp() override
    {
        auto halTrackData = std::make_shared<std::vector<HalTrackData>>();
        EXPECT_TRUE(dataInventory_.Inject(std::move(halTrackData)));
        EXPECT_TRUE(File::CreateDir(DEVICE_PATH));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({DEVICE_PATH, "sqlite"})));
    }

    void TearDown() override
    {
        dataInventory_.RemoveRestData({});
        EXPECT_TRUE(File::RemoveDir(DEVICE_PATH, 0));
    }

    std::vector<HalTrackData> CreateHalTaskType()
    {
        std::vector<HalTrackData> ans;
        for (int i = 0; i < TASK_TYPE_SIZE; i++) {
            HalTrackData trackData{};
            trackData.type = HalTrackType::TS_TASK_TYPE;
            trackData.hd.taskId.taskId = i;
            trackData.hd.taskId.streamId = i;
            trackData.taskType.taskType = i;
            trackData.taskType.taskStatus = i;
            ans.emplace_back(std::move(trackData));
        }
        return ans;
    }

    std::vector<HalTrackData> CreateHalTsMemcpy()
    {
        std::vector<HalTrackData> ans;
        for (int i = 0; i < TS_MEMCPY_SIZE; i++) {
            HalTrackData trackData{};
            trackData.type = HalTrackType::TS_MEMCPY;
            trackData.hd.taskId.taskId = i;
            trackData.hd.taskId.streamId = i;
            trackData.taskType.taskStatus = i;
            ans.emplace_back(std::move(trackData));
        }
        return ans;
    }

    std::vector<HalTrackData> CreateHalStepTrace()
    {
        std::vector<HalTrackData> ans;
        for (int i = 0; i < STEP_TRACE_SIZE; i++) {
            HalTrackData trackData{};
            trackData.type = HalTrackType::STEP_TRACE;
            trackData.hd.taskId.taskId = i;
            trackData.hd.taskId.streamId = i;
            trackData.stepTrace.timestamp = i;
            trackData.stepTrace.indexId = i;
            trackData.stepTrace.modelId = i;
            trackData.stepTrace.tagId = i;
            ans.emplace_back(std::move(trackData));
        }
        return ans;
    }

    std::vector<HalTrackData> CreateHalBlockNum()
    {
        std::vector<HalTrackData> ans;
        for (int i = 0; i < BLOCK_NUM_SIZE; i++) {
            HalTrackData trackData{};
            trackData.type = HalTrackType::BLOCK_NUM;
            trackData.hd.taskId.taskId = i;
            trackData.hd.taskId.streamId = i;
            trackData.blockNum.timestamp = i;
            trackData.blockNum.blockNum = i;
            ans.emplace_back(std::move(trackData));
        }
        return ans;
    }

    std::vector<HalTrackData> CreateHalTaskFlip()
    {
        std::vector<HalTrackData> ans;
        for (int i = 0; i < TASK_FLIP_SIZE; i++) {
            HalTrackData trackData{};
            trackData.type = HalTrackType::TS_TASK_FLIP;
            trackData.hd.timestamp = 110 + i;
            trackData.hd.taskId.taskId = 20 + i;
            trackData.hd.taskId.streamId = 30 + i;
            trackData.flip.flipNum = 40 + i;
            ans.emplace_back(std::move(trackData));
        }
        return ans;
    }

protected:
    DataInventory dataInventory_;
};

TEST_F(TsTrackPersistenceUtest, ShouldPreserveV6StepTraceTaskIdInDatabase)
{
    auto data = dataInventory_.GetCopy<std::vector<HalTrackData>>();
    ASSERT_NE(nullptr, data);
    HalTrackData record{};
    record.type = HalTrackType::STEP_TRACE;
    record.hd.timestamp = 100;
    record.hd.taskId.streamId = 0x8123;
    record.hd.taskId.taskId = 0xFEDC5678u;
    record.stepTrace.indexId = 7;
    record.stepTrace.modelId = 8;
    record.stepTrace.tagId = 100;
    data->push_back(record);
    dataInventory_.Replace(std::move(data));

    DeviceContext context;
    context.deviceContextInfo.deviceFilePath = DEVICE_PATH;
    context.deviceContextInfo.deviceInfo.chipID = CHIP_V6_1_0;
    TsTrackPersistence persistence;
    ASSERT_EQ(ANALYSIS_OK, persistence.Run(dataInventory_, context));

    DBRunner runner(STEP_TRACE_DB_PATH);
    std::vector<StepTraceDataFormat> rows;
    ASSERT_TRUE(runner.QueryData("SELECT * FROM StepTrace", rows));
    ASSERT_EQ(1ul, rows.size());
    EXPECT_EQ(7u, std::get<0>(rows.front()));
    EXPECT_EQ(8u, std::get<1>(rows.front()));
    EXPECT_EQ(100u, std::get<2>(rows.front()));
    EXPECT_EQ(0x8123u, std::get<3>(rows.front()));
    EXPECT_EQ(0xFEDC5678u, std::get<4>(rows.front()));
    EXPECT_EQ(100u, std::get<5>(rows.front()));
}

TEST_F(TsTrackPersistenceUtest, ReturnSuccessWhenOnlyTaskType)
{
    auto halTaskType = CreateHalTaskType();
    auto halTrackData = dataInventory_.GetCopy<std::vector<HalTrackData>>();
    halTrackData->swap(halTaskType);
    dataInventory_.Replace(std::move(halTrackData));

    TsTrackPersistence tsTrackPersistence;
    DeviceContext deviceContext;
    deviceContext.deviceContextInfo.deviceFilePath = DEVICE_PATH;
    ASSERT_EQ(ANALYSIS_OK, tsTrackPersistence.Run(dataInventory_, deviceContext));

    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED_NO_OPERATION(dbRunner, DBRunner, STEP_TRACE_DB_PATH);

    std::vector<TaskTypeDataFormat> taskTypeDatas;
    EXPECT_TRUE(dbRunner->QueryData("SELECT * from TaskType", taskTypeDatas));
    ASSERT_EQ(TASK_TYPE_SIZE, taskTypeDatas.size());
}

TEST_F(TsTrackPersistenceUtest, ReturnSuccessWhenOnlyBlockNum)
{
    auto halBlockNum = CreateHalBlockNum();
    auto halTrackData = dataInventory_.GetCopy<std::vector<HalTrackData>>();
    halTrackData->swap(halBlockNum);
    dataInventory_.Replace(std::move(halTrackData));

    TsTrackPersistence tsTrackPersistence;
    DeviceContext deviceContext;
    deviceContext.deviceContextInfo.deviceFilePath = DEVICE_PATH;
    ASSERT_EQ(ANALYSIS_OK, tsTrackPersistence.Run(dataInventory_, deviceContext));

    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED_NO_OPERATION(dbRunner, DBRunner, STEP_TRACE_DB_PATH);

    std::vector<BlockNumDataFormat> blockNumDatas;
    EXPECT_TRUE(dbRunner->QueryData("SELECT * from TsBlockNum", blockNumDatas));
    ASSERT_EQ(BLOCK_NUM_SIZE, blockNumDatas.size());
}

TEST_F(TsTrackPersistenceUtest, ReturnSuccessAndConvertedTimestampWhenOnlyTaskFlip)
{
    auto taskFlip = CreateHalTaskFlip();
    auto halTrackData = dataInventory_.GetCopy<std::vector<HalTrackData>>();
    halTrackData->swap(taskFlip);
    dataInventory_.Replace(std::move(halTrackData));

    TsTrackPersistence tsTrackPersistence;
    DeviceContext deviceContext;
    deviceContext.deviceContextInfo.deviceFilePath = DEVICE_PATH;
    deviceContext.deviceContextInfo.deviceInfo.hwtsFrequency = 1000;
    deviceContext.deviceContextInfo.deviceStart.cntVct = 100;
    deviceContext.deviceContextInfo.hostStartLog.clockMonotonicRaw = 1000;
    ASSERT_EQ(ANALYSIS_OK, tsTrackPersistence.Run(dataInventory_, deviceContext));

    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED_NO_OPERATION(dbRunner, DBRunner, STEP_TRACE_DB_PATH);
    std::vector<TaskFlipDataFormat> taskFlipData;
    EXPECT_TRUE(dbRunner->QueryData(
        "SELECT stream_id, timestamp, task_id, flip_num FROM DeviceTaskFlip ORDER BY task_id", taskFlipData));
    ASSERT_EQ(TASK_FLIP_SIZE, taskFlipData.size());
    EXPECT_EQ(30u, std::get<0>(taskFlipData.front()));
    EXPECT_DOUBLE_EQ(1010.0, std::get<1>(taskFlipData.front()));
    EXPECT_EQ(20u, std::get<2>(taskFlipData.front()));
    EXPECT_EQ(40, std::get<3>(taskFlipData.front()));
}

TEST_F(TsTrackPersistenceUtest, ReturnSuccessWhenMultiTypeData)
{
    auto halTaskType = CreateHalTaskType();
    auto halTsMemcpy = CreateHalTsMemcpy();
    auto halStepTrace = CreateHalStepTrace();
    auto halBlockNum = CreateHalBlockNum();
    auto halTaskFlip = CreateHalTaskFlip();
    halTaskType.insert(halTaskType.begin(), halTsMemcpy.begin(), halTsMemcpy.end());
    halTaskType.insert(halTaskType.begin(), halStepTrace.begin(), halStepTrace.end());
    halTaskType.insert(halTaskType.begin(), halBlockNum.begin(), halBlockNum.end());
    halTaskType.insert(halTaskType.begin(), halTaskFlip.begin(), halTaskFlip.end());
    auto halTrackData = dataInventory_.GetCopy<std::vector<HalTrackData>>();
    halTrackData->swap(halTaskType);
    dataInventory_.Replace(std::move(halTrackData));

    TsTrackPersistence tsTrackPersistence;
    DeviceContext deviceContext;
    deviceContext.deviceContextInfo.deviceFilePath = DEVICE_PATH;
    deviceContext.deviceContextInfo.deviceInfo.hwtsFrequency = 1000;
    deviceContext.deviceContextInfo.deviceStart.cntVct = 100;
    deviceContext.deviceContextInfo.hostStartLog.clockMonotonicRaw = 1000;
    ASSERT_EQ(ANALYSIS_OK, tsTrackPersistence.Run(dataInventory_, deviceContext));

    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED_NO_OPERATION(dbRunner, DBRunner, STEP_TRACE_DB_PATH);

    std::vector<TaskTypeDataFormat> taskTypeDatas;
    EXPECT_TRUE(dbRunner->QueryData("SELECT * from TaskType", taskTypeDatas));
    ASSERT_EQ(TASK_TYPE_SIZE, taskTypeDatas.size());

    std::vector<TaskMemcpyDataFormat> taskMemcpyDatas;
    EXPECT_TRUE(dbRunner->QueryData("SELECT * from TsMemcpy", taskMemcpyDatas));
    ASSERT_EQ(TS_MEMCPY_SIZE, taskMemcpyDatas.size());

    std::vector<StepTraceDataFormat> stepTraceDatas;
    EXPECT_TRUE(dbRunner->QueryData("SELECT * from StepTrace", stepTraceDatas));
    ASSERT_EQ(STEP_TRACE_SIZE, stepTraceDatas.size());

    std::vector<BlockNumDataFormat> blockNumDatas;
    EXPECT_TRUE(dbRunner->QueryData("SELECT * from TsBlockNum", blockNumDatas));
    ASSERT_EQ(BLOCK_NUM_SIZE, blockNumDatas.size());

    std::vector<TaskFlipDataFormat> taskFlipDatas;
    EXPECT_TRUE(dbRunner->QueryData("SELECT * from DeviceTaskFlip", taskFlipDatas));
    ASSERT_EQ(TASK_FLIP_SIZE, taskFlipDatas.size());
}

TEST_F(TsTrackPersistenceUtest, TestRunShouldReturnErrorWhenDataIsNull)
{
    dataInventory_.RemoveRestData({});
    TsTrackPersistence tsTrackPersistence;
    DeviceContext deviceContext;
    deviceContext.deviceContextInfo.deviceFilePath = DEVICE_PATH;
    ASSERT_EQ(ANALYSIS_ERROR, tsTrackPersistence.Run(dataInventory_, deviceContext));
}
}
