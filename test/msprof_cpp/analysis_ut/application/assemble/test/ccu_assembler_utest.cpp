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

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/application/timeline/ccu_assembler.h"
#include "analysis/csrc/application/timeline/json_constant.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/ccu_mission_data.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"

using namespace Analysis::Application;
using namespace Analysis::Domain;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;

namespace
{
const int DEPTH = 0;
const uint32_t TEST_PID = 10089;
const std::string BASE_PATH = "./ccu_assembler_test";
const std::string PROF_PATH = File::PathJoin({BASE_PATH, "PROF_0"});
const std::string RESULT_PATH = File::PathJoin({PROF_PATH, Analysis::Common::OUTPUT_PATH});

std::vector<CCUMissionTimelineData> BuildFullData()
{
    std::vector<CCUMissionTimelineData> data;

    CCUMissionTimelineData loop;
    loop.deviceId = 0;
    loop.streamId = 42;
    loop.taskId = 10;
    loop.instructionId = 100;
    loop.timestamp = 1717575960208020758;
    loop.duration = 2000.0;
    loop.timeType = CCU_TIME_TYPE_LOOP_GROUP;
    loop.hasDieId = true;
    loop.dieId = 0;
    loop.hasDataSize = true;
    loop.dataSize = 1024;
    loop.hasBandwidth = true;
    loop.bandwidth = 300.5;
    loop.hasReduceInfo = true;
    loop.reduceOpType = "SUM";
    loop.inputDataType = "FP16";
    loop.outputDataType = "FP16";
    data.push_back(loop);

    CCUMissionTimelineData wait;
    wait.deviceId = 0;
    wait.streamId = 43;
    wait.taskId = 10;
    wait.instructionId = 200;
    wait.notifyRankIds = {17, 0, 17};
    wait.timestamp = 1717575960208120758;
    wait.duration = 1500.0;
    wait.timeType = CCU_TIME_TYPE_WAIT;
    wait.hasDieId = true;
    wait.dieId = 0;
    wait.hasMask = true;
    wait.mask = 255;
    wait.hasDelayChannel = true;
    wait.maxDelayChannel = 4;
    wait.maxChannelDelay = 120;
    data.push_back(wait);

    return data;
}

std::vector<CCUMissionTimelineData> BuildDataWithoutOptionalFields()
{
    std::vector<CCUMissionTimelineData> data;

    CCUMissionTimelineData loop;
    loop.deviceId = 0;
    loop.streamId = 1;
    loop.taskId = 10;
    loop.instructionId = 100;
    loop.timestamp = 1717575960208020758;
    loop.duration = 2000.0;
    loop.timeType = CCU_TIME_TYPE_LOOP_GROUP;
    data.push_back(loop);

    CCUMissionTimelineData wait;
    wait.deviceId = 0;
    wait.streamId = 1;
    wait.taskId = 10;
    wait.instructionId = 200;
    wait.timestamp = 1717575960208120758;
    wait.duration = 1500.0;
    wait.timeType = CCU_TIME_TYPE_WAIT;
    data.push_back(wait);

    return data;
}

std::vector<CCUV62TimelineData> BuildV62Data()
{
    std::vector<CCUV62TimelineData> data;

    CCUV62TimelineData loop;
    loop.timeType = CCU_TIME_TYPE_LOOP_GROUP;
    loop.deviceId = 0;
    loop.taskId = 10;
    loop.instructionId = 300;
    loop.timestamp = 3000000000;
    loop.duration = 700000.0;
    loop.hasDataSize = true;
    loop.dataSize = 4096;
    data.push_back(loop);

    CCUV62TimelineData mission;
    mission.timeType = CCU_TIME_TYPE_SETCKB;
    mission.deviceId = 0;
    mission.taskId = 20;
    mission.instructionId = 400;
    mission.timestamp = 4000000000;
    mission.duration = 200000.0;
    mission.setckbCkbinfo = 0xABCD;
    mission.hasUdf = true;
    mission.udfProfilingData = "hash_abc";
    mission.lpFlg = 0;
    data.push_back(mission);

    CCUV62TimelineData loopSetckb;
    loopSetckb.timeType = CCU_TIME_TYPE_SETCKB;
    loopSetckb.deviceId = 0;
    loopSetckb.taskId = 30;
    loopSetckb.instructionId = 500;
    loopSetckb.timestamp = 5000000000;
    loopSetckb.duration = 900000.0;
    loopSetckb.lpFlg = 1;
    loopSetckb.earliestLoopId = 2;
    loopSetckb.latestLoopId = 5;
    loopSetckb.longestLoopId = 3;
    loopSetckb.longestDuration = 450000.0;
    loopSetckb.hasMask = true;
    loopSetckb.mask = 128;
    loopSetckb.hasDelayChannel = true;
    loopSetckb.maxDelayChannel = 21;
    loopSetckb.maxChannelDelay = 35;
    data.push_back(loopSetckb);

    return data;
}
}  // namespace

class CCUAssemblerUTest : public testing::Test
{
   protected:
    void SetUp() override
    {
        DataInventory::GetInstance().Reset();

        if (File::Check(BASE_PATH))
        {
            File::RemoveDir(BASE_PATH, DEPTH);
        }
        EXPECT_TRUE(File::CreateDir(BASE_PATH));
        EXPECT_TRUE(File::CreateDir(PROF_PATH));
        EXPECT_TRUE(File::CreateDir(RESULT_PATH));
    }

    void TearDown() override
    {
        if (File::Check(BASE_PATH))
        {
            EXPECT_TRUE(File::RemoveDir(BASE_PATH, DEPTH));
        }
        dataInventory_.RemoveRestData({});
        MOCKER_CPP(&Context::GetPidFromInfoJson).reset();
        GlobalMockObject::verify();
    }

    void InjectV61Data(const std::vector<CCUMissionTimelineData> &data)
    {
        std::shared_ptr<std::vector<CCUMissionTimelineData>> ccuData;
        MAKE_SHARED_NO_OPERATION(ccuData, std::vector<CCUMissionTimelineData>, data);
        EXPECT_TRUE(dataInventory_.Inject(std::move(ccuData)));
    }

    void InjectV62Data(const std::vector<CCUV62TimelineData> &data)
    {
        std::shared_ptr<std::vector<CCUV62TimelineData>> ccuData;
        MAKE_SHARED_NO_OPERATION(ccuData, std::vector<CCUV62TimelineData>, data);
        EXPECT_TRUE(dataInventory_.Inject(std::move(ccuData)));
    }

    std::string ReadOutput()
    {
        auto files = File::GetOriginData(RESULT_PATH, {MSPROF_JSON_FILE}, {});
        if (files.empty())
        {
            return "";
        }
        FileReader reader(files.back());
        std::vector<std::string> content;
        if (reader.ReadText(content) != 0 || content.empty())
        {
            return "";
        }
        return content.back();
    }

   protected:
    DataInventory& dataInventory_ = DataInventory::GetInstance();
};

TEST_F(CCUAssemblerUTest, ShouldReturnTrueWhenDataNotExist)
{
    CCUAssembler assembler;
    EXPECT_TRUE(assembler.Run(PROF_PATH));

    EXPECT_TRUE(ReadOutput().empty());
}

TEST_F(CCUAssemblerUTest, ShouldAssembleSuccessWhenDataValid)
{
    InjectV61Data(BuildFullData());
    MOCKER_CPP(&Context::GetPidFromInfoJson).stubs().will(returnValue(TEST_PID));

    CCUAssembler assembler;
    EXPECT_TRUE(assembler.Run(PROF_PATH));

    const std::string jsonContent = ReadOutput();
    ASSERT_FALSE(jsonContent.empty());

    EXPECT_NE(std::string::npos, jsonContent.find("\"name\":\"LoopGroup\""));
    EXPECT_NE(std::string::npos, jsonContent.find("\"name\":\"Wait\""));
    EXPECT_NE(std::string::npos, jsonContent.find("\"Physic Stream Id\":42"));
    EXPECT_NE(std::string::npos, jsonContent.find("\"Physic Stream Id\":43"));
    EXPECT_NE(std::string::npos, jsonContent.find("\"Instruction ID\":100"));
    EXPECT_NE(std::string::npos, jsonContent.find("\"Notify Instruction ID\":200"));
    EXPECT_NE(std::string::npos, jsonContent.find("\"Notify Rank ID\":\"17,0,17\""));
    EXPECT_NE(std::string::npos, jsonContent.find("\"Die Id\":0"));
    EXPECT_NE(std::string::npos, jsonContent.find("\"Data Size\":1024"));
    EXPECT_NE(std::string::npos, jsonContent.find("\"Bandwidth (MB/s)\""));
    EXPECT_NE(std::string::npos, jsonContent.find("\"Reduce Op Type\":\"SUM\""));
    EXPECT_NE(std::string::npos, jsonContent.find("\"Input Data Type\":\"FP16\""));
    EXPECT_NE(std::string::npos, jsonContent.find("\"Output Data Type\":\"FP16\""));
    EXPECT_NE(std::string::npos, jsonContent.find("\"Mask\":255"));
    EXPECT_NE(std::string::npos, jsonContent.find("\"Maximum Delay Channel\":4"));
    EXPECT_NE(std::string::npos, jsonContent.find("\"Maximum Channel Delay\":120"));
    EXPECT_NE(std::string::npos, jsonContent.find("\"name\":\"process_name\""));
    EXPECT_NE(std::string::npos, jsonContent.find("\"name\":\"thread_name\""));
}

TEST_F(CCUAssemblerUTest, ShouldNotDumpOptionalFieldsWhenFlagsAreFalse)
{
    InjectV61Data(BuildDataWithoutOptionalFields());
    MOCKER_CPP(&Context::GetPidFromInfoJson).stubs().will(returnValue(TEST_PID));

    CCUAssembler assembler;
    EXPECT_TRUE(assembler.Run(PROF_PATH));

    const std::string jsonContent = ReadOutput();
    ASSERT_FALSE(jsonContent.empty());

    EXPECT_NE(std::string::npos, jsonContent.find("\"Notify Instruction ID\":200"));
    EXPECT_EQ(std::string::npos, jsonContent.find("\"Notify Rank ID\""));
    EXPECT_EQ(std::string::npos, jsonContent.find("\"Die Id\""));
    EXPECT_EQ(std::string::npos, jsonContent.find("\"Data Size\""));
    EXPECT_EQ(std::string::npos, jsonContent.find("\"Bandwidth (MB/s)\""));
    EXPECT_EQ(std::string::npos, jsonContent.find("\"Reduce Op Type\""));
    EXPECT_EQ(std::string::npos, jsonContent.find("\"Input Data Type\""));
    EXPECT_EQ(std::string::npos, jsonContent.find("\"Output Data Type\""));
    EXPECT_EQ(std::string::npos, jsonContent.find("\"Mask\""));
    EXPECT_EQ(std::string::npos, jsonContent.find("\"Maximum Delay Channel\""));
    EXPECT_EQ(std::string::npos, jsonContent.find("\"Maximum Channel Delay\""));
}

TEST_F(CCUAssemblerUTest, ShouldOutputMetadataForEachDevice)
{
    auto fullData = BuildFullData();
    fullData[0].deviceId = 0;
    fullData[1].deviceId = 1;
    InjectV61Data(fullData);
    MOCKER_CPP(&Context::GetPidFromInfoJson).stubs().will(returnValue(TEST_PID));

    CCUAssembler assembler;
    EXPECT_TRUE(assembler.Run(PROF_PATH));

    const std::string jsonContent = ReadOutput();
    ASSERT_FALSE(jsonContent.empty());

    EXPECT_NE(std::string::npos, jsonContent.find("\"name\":\"process_name\""));
    EXPECT_NE(std::string::npos, jsonContent.find("\"name\":\"process_labels\""));
    EXPECT_NE(std::string::npos, jsonContent.find("\"name\":\"process_sort_index\""));
    EXPECT_NE(std::string::npos, jsonContent.find("\"name\":\"thread_name\""));
    EXPECT_NE(std::string::npos, jsonContent.find("\"name\":\"thread_sort_index\""));
}

TEST_F(CCUAssemblerUTest, ShouldAssembleV62LoopGroupAndSetckbEvents)
{
    InjectV62Data(BuildV62Data());
    MOCKER_CPP(&Context::GetPidFromInfoJson).stubs().will(returnValue(TEST_PID));

    CCUAssembler assembler;
    EXPECT_TRUE(assembler.Run(PROF_PATH));

    const std::string output = ReadOutput();
    ASSERT_FALSE(output.empty());
    // v6_2: no Physic Stream Id
    EXPECT_EQ(std::string::npos, output.find("\"Physic Stream Id\""));
    // LoopGroup v6_2
    EXPECT_NE(std::string::npos, output.find("\"name\":\"LoopGroup\""));
    EXPECT_NE(std::string::npos, output.find("\"Task Id\":10"));
    EXPECT_NE(std::string::npos, output.find("\"Instruction ID\":300"));
    EXPECT_NE(std::string::npos, output.find("\"Data Size\":4096"));
    // SetCKB mission
    EXPECT_NE(std::string::npos, output.find("\"name\":\"SetCKB Mission\""));
    EXPECT_NE(std::string::npos, output.find("\"Task Id\":20"));
    EXPECT_NE(std::string::npos, output.find("\"Instruction ID\":400"));
    EXPECT_NE(std::string::npos, output.find("\"Notify Instruction ID\":400"));
    EXPECT_EQ(std::string::npos, output.find("\"Notify Rank ID\""));
    const auto ckbInfo = output.find("\"CKB Info\":\"1010101111001101\"");  // 0xABCD
    ASSERT_NE(ckbInfo, std::string::npos);
    EXPECT_EQ(output.find("\"CKB Info\""), ckbInfo);
    EXPECT_EQ(output.find("\"CKB Info\"", ckbInfo + 1), std::string::npos);
    EXPECT_NE(std::string::npos, output.find("\"UDF Profiling Data\":\"hash_abc\""));
    // SetCKB loop
    EXPECT_NE(std::string::npos, output.find("\"name\":\"SetCKB Loop\""));
    EXPECT_NE(std::string::npos, output.find("\"Task Id\":30"));
    EXPECT_NE(std::string::npos, output.find("\"Instruction ID\":500"));
    EXPECT_NE(std::string::npos, output.find("\"Earliest Loop Id\":2"));
    EXPECT_NE(std::string::npos, output.find("\"Latest Loop Id\":5"));
    EXPECT_NE(std::string::npos, output.find("\"Longest Duration Loop Id\":3"));
    EXPECT_NE(std::string::npos, output.find("\"Mask\":128"));
    EXPECT_NE(std::string::npos, output.find("\"Maximum Delay Channel\":21"));
    EXPECT_NE(std::string::npos, output.find("\"Maximum Channel Delay\":35"));
}

TEST_F(CCUAssemblerUTest, ShouldAssembleBothV61AndV62Events)
{
    auto v61Data = BuildFullData();
    v61Data.back().notifyRankIds = {15};
    InjectV61Data(v61Data);
    InjectV62Data(BuildV62Data());
    MOCKER_CPP(&Context::GetPidFromInfoJson).stubs().will(returnValue(TEST_PID));

    CCUAssembler assembler;
    EXPECT_TRUE(assembler.Run(PROF_PATH));

    const std::string output = ReadOutput();
    ASSERT_FALSE(output.empty());
    // Both v6_1 and v6_2 features present
    EXPECT_NE(std::string::npos, output.find("\"Notify Rank ID\":15"));
    EXPECT_NE(std::string::npos, output.find("\"Physic Stream Id\":42"));
    EXPECT_NE(std::string::npos, output.find("\"CKB Info\":\"1010101111001101\""));
    // All event types present
    EXPECT_NE(std::string::npos, output.find("\"name\":\"LoopGroup\""));
    EXPECT_NE(std::string::npos, output.find("\"name\":\"Wait\""));
    EXPECT_NE(std::string::npos, output.find("\"name\":\"SetCKB Mission\""));
    EXPECT_NE(std::string::npos, output.find("\"name\":\"SetCKB Loop\""));
}

TEST_F(CCUAssemblerUTest, ShouldUseZeroPidWhenDevicePidIsUnavailable)
{
    MOCKER_CPP(&Context::GetPidFromInfoJson).stubs().will(returnValue(uint32_t{0}));
    InjectV61Data(BuildFullData());

    CCUAssembler assembler;
    EXPECT_TRUE(assembler.Run(PROF_PATH));
    EXPECT_FALSE(ReadOutput().empty());
}
