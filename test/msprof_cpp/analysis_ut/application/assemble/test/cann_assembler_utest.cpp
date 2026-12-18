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

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/application/timeline/cann_assembler.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/api_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/ascend_task_data.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"

using namespace Analysis::Application;
using namespace Analysis::Utils;
using namespace Analysis::Domain;
using namespace Analysis::Application;
using namespace Analysis::Domain::Environment;

namespace
{
const int DEPTH = 0;
const std::string BASE_PATH = "./cann_test";
const std::string PROF_PATH = File::PathJoin({BASE_PATH, "PROF_0"});
const std::string RESULT_PATH = File::PathJoin({PROF_PATH, Analysis::Common::OUTPUT_PATH});
}  // namespace

class CannAssemblerUTest : public testing::Test
{
   protected:
    virtual void TearDown()
    {
        EXPECT_TRUE(File::RemoveDir(BASE_PATH, DEPTH));
        dataInventory_.RemoveRestData({});
        GlobalMockObject::verify();
    }
    virtual void SetUp()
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

   protected:
    DataInventory& dataInventory_ = DataInventory::GetInstance();
};

static std::vector<ApiData> GenerateApiData()
{
    std::vector<ApiData> res;
    ApiData data;
    data.apiName = "launch";
    data.connectionId = 2762;  // connectionId 2762
    data.id = "0";
    data.timestamp = 1717575960208020750;  // start 1717575960208020750
    data.itemId = "hcom_broadcast_";
    data.level = MSPROF_REPORT_NODE_LEVEL;
    data.threadId = 87144;           // threadId 87144
    data.end = 1717575960209010750;  // end 1717575960209010750
    data.structType = "launch";
    res.push_back(data);
    return res;
}

static std::vector<ApiData> GenerateMemcpyAsyncApiData()
{
    std::vector<ApiData> res;
    ApiData data;
    data.apiName = "aclrtMemcpyAsync";
    data.connectionId = 22;  // connectionId 22
    data.id = "aclrtMemcpyAsync";
    data.timestamp = 1717575960208020750;  // start 1717575960208020750
    data.itemId = "0";
    data.level = MSPROF_REPORT_ACL_LEVEL;
    data.threadId = 2816340;         // threadId 2816340
    data.end = 1717575960209010750;  // end 1717575960209010750
    data.structType = "ACL_RTS";
    res.push_back(data);
    return res;
}

static std::vector<ApiData> GenerateRecordEventApiData()
{
    std::vector<ApiData> res;
    ApiData data;
    data.apiName = "aclrtRecordEvent";
    data.connectionId = 33;
    data.id = "aclrtRecordEvent";
    data.timestamp = 1717575960208020750;
    data.itemId = "0";
    data.event_id = 123456789;
    data.level = MSPROF_REPORT_ACL_LEVEL;
    data.threadId = 2816340;
    data.end = 1717575960209010750;
    data.structType = "ACL_RTS";
    res.push_back(data);
    return res;
}

static std::vector<ApiData> GenerateWaitEventApiData()
{
    auto res = GenerateRecordEventApiData();
    res.front().apiName = "aclrtStreamWaitEvent";
    res.front().id = "aclrtStreamWaitEvent";
    return res;
}

static std::vector<AscendTaskData> GenerateAscendTaskData()
{
    std::vector<AscendTaskData> res;
    AscendTaskData data;
    data.hostType = "MEMCPY_ASYNC";
    data.connectionId = 22;  // connectionId 22
    res.push_back(data);
    return res;
}

TEST_F(CannAssemblerUTest, ShouldExportEventIdWhenRecordEventHasKey)
{
    CannAssembler assembler;
    std::shared_ptr<std::vector<ApiData>> dataS;
    auto data = GenerateRecordEventApiData();
    MAKE_SHARED_NO_OPERATION(dataS, std::vector<ApiData>, data);
    dataInventory_.Inject(std::move(dataS), Analysis::Common::HOST_ID);
    MOCKER_CPP(&Context::GetPidFromInfoJson).stubs().will(returnValue(1000));  // pid 1000
    EXPECT_TRUE(assembler.Run(PROF_PATH));
    auto files = File::GetOriginData(RESULT_PATH, {"msprof"}, {});
    EXPECT_EQ(1ul, files.size());
    FileReader reader(files.back());
    std::vector<std::string> res;
    EXPECT_EQ(Analysis::ANALYSIS_OK, reader.ReadText(res));
    EXPECT_NE(res.back().find("\"name\":\"AscendCL@aclrtRecordEvent\""), std::string::npos);
    EXPECT_NE(res.back().find("\"event_id\":123456789"), std::string::npos);
}

TEST_F(CannAssemblerUTest, ShouldExportEventIdWhenWaitEventHasKey)
{
    CannAssembler assembler;
    std::shared_ptr<std::vector<ApiData>> dataS;
    auto data = GenerateWaitEventApiData();
    MAKE_SHARED_NO_OPERATION(dataS, std::vector<ApiData>, data);
    dataInventory_.Inject(std::move(dataS), Analysis::Common::HOST_ID);
    MOCKER_CPP(&Context::GetPidFromInfoJson).stubs().will(returnValue(1000)); // pid 1000
    EXPECT_TRUE(assembler.Run(PROF_PATH));
    auto files = File::GetOriginData(RESULT_PATH, {"msprof"}, {});
    EXPECT_EQ(1ul, files.size());
    FileReader reader(files.back());
    std::vector<std::string> res;
    EXPECT_EQ(Analysis::ANALYSIS_OK, reader.ReadText(res));
    EXPECT_NE(res.back().find("\"name\":\"AscendCL@aclrtStreamWaitEvent\""), std::string::npos);
    EXPECT_NE(res.back().find("\"event_id\":123456789"), std::string::npos);
}

TEST_F(CannAssemblerUTest, ShouldReturnTrueWhenDataNotExists)
{
    CannAssembler assembler;
    EXPECT_TRUE(assembler.Run(PROF_PATH));
}

TEST_F(CannAssemblerUTest, ShouldReturnTrueWhenDataAssembleSuccess)
{
    CannAssembler assembler;
    std::shared_ptr<std::vector<ApiData>> dataS;
    auto data = GenerateApiData();
    MAKE_SHARED_NO_OPERATION(dataS, std::vector<ApiData>, data);
    dataInventory_.Inject(std::move(dataS), Analysis::Common::HOST_ID);
    MOCKER_CPP(&Context::GetPidFromInfoJson).stubs().will(returnValue(1000));  // pid 1000
    EXPECT_TRUE(assembler.Run(PROF_PATH));
    auto files = File::GetOriginData(RESULT_PATH, {"msprof"}, {});
    EXPECT_EQ(1ul, files.size());
    FileReader reader(files.back());
    std::vector<std::string> res;
    EXPECT_EQ(Analysis::ANALYSIS_OK, reader.ReadText(res));
    std::string expectStr = "{\"name\":\"process_name\",\"pid\":1024255,\"tid\":0,\"ph\":\"M\",\"args\":{\"name\":"
                            "\"CANN\"}},{\"name\":\"process_labels\",\"pid\":1024255,\"tid\":0,\"ph\":\"M\",\"args\":{"
                            "\"labels\":\"CPU\"}},{\"name\":\"process_sort_index\",\"pid\":1024255,\"tid\":0,\"ph\":"
                            "\"M\",\"args\":{\"sort_index\":7}},{\"name\":\"thread_name\",\"pid\":1024255,\"tid\":"
                            "87144,\"ph\":\"M\",\"args\":{\"name\":\"Thread 87144\"}},{\"name\":\"thread_sort_index\","
                            "\"pid\":1024255,\"tid\":87144,\"ph\":\"M\",\"args\":{\"sort_index\":87144}},{\"name\":"
                            "\"Node@launch\",\"pid\":1024255,\"tid\":87144,\"ts\":\"1717575960208020.750\",\"dur\":"
                            "990.0,\"ph\":\"X\",\"args\":{\"Thread Id\":87144,\"Mode\":\"launch\",\"level\":\"node\","
                            "\"id\":\"0\",\"item_id\":\"hcom_broadcast_\",\"connection_id\":2762}},"
                            "{\"name\":"
                            "\"HostToDevice11862699671552\",\"pid\":1024255,\"tid\":87144,\"ph\":\"s\",\"cat\":"
                            "\"HostToDevice\",\"id\":\"11862699671552\",\"ts\":\"1717575960208020.750\"},";
    EXPECT_EQ(std::string("[") + expectStr.substr(0, expectStr.size() - 1), res.back());
}

TEST_F(CannAssemblerUTest, ShouldReturnFalseWhenDataAssembleFail)
{
    CannAssembler assembler;
    std::shared_ptr<std::vector<ApiData>> dataS;
    auto data = GenerateApiData();
    MAKE_SHARED_NO_OPERATION(dataS, std::vector<ApiData>, data);
    dataInventory_.Inject(std::move(dataS), Analysis::Common::HOST_ID);
    MOCKER_CPP(&Context::GetPidFromInfoJson).stubs().will(returnValue(1000));  // pid 1000
    MOCKER_CPP(&JsonEventSink::empty).stubs().will(returnValue(true));
    EXPECT_FALSE(assembler.Run(PROF_PATH));
}

TEST_F(CannAssemblerUTest, ShouldReturnTrueWhenDataAssembleSuccessCaseMemcpyAsync)
{
    CannAssembler assembler;
    std::shared_ptr<std::vector<ApiData>> dataS;
    auto data = GenerateMemcpyAsyncApiData();
    MAKE_SHARED_NO_OPERATION(dataS, std::vector<ApiData>, data);
    std::shared_ptr<std::vector<AscendTaskData>> dataS1;
    auto data1 = GenerateAscendTaskData();
    MAKE_SHARED_NO_OPERATION(dataS1, std::vector<AscendTaskData>, data1);
    dataInventory_.Inject(std::move(dataS), Analysis::Common::HOST_ID);
    dataInventory_.Inject(std::move(dataS1));
    MOCKER_CPP(&Context::GetPidFromInfoJson).stubs().will(returnValue(1000));  // pid 1000
    EXPECT_TRUE(assembler.Run(PROF_PATH));
    auto files = File::GetOriginData(RESULT_PATH, {"msprof"}, {});
    EXPECT_EQ(1ul, files.size());
    FileReader reader(files.back());
    std::vector<std::string> res;
    EXPECT_EQ(Analysis::ANALYSIS_OK, reader.ReadText(res));
    std::string expectStr = "{\"name\":\"process_name\",\"pid\":1024255,\"tid\":0,\"ph\":\"M\",\"args\":{\"name\":"
                            "\"CANN\"}},{\"name\":\"process_labels\",\"pid\":1024255,\"tid\":0,\"ph\":\"M\",\"args"
                            "\":{\"labels\":\"CPU\"}},{\"name\":\"process_sort_index\",\"pid\":1024255,\"tid\":0,"
                            "\"ph\":\"M\",\"args\":{\"sort_index\":7}},{\"name\":\"thread_name\",\"pid\":1024255,"
                            "\"tid\":2816340,\"ph\":\"M\",\"args\":{\"name\":\"Thread 2816340\"}},{\"name\":\"thr"
                            "ead_sort_index\",\"pid\":1024255,\"tid\":2816340,\"ph\":\"M\",\"args\":{\"sort_index"
                            "\":2816340}},{\"name\":\"AscendCL@aclrtMemcpyAsync\",\"pid\":1024255,\"tid\":2816340,"
                            "\"ts\":\"1717575960208020.750\",\"dur\":990.0,\"ph\":\"X\",\"args\":{\"Thread Id\":"
                            "2816340,\"Mode\":\"ACL_RTS\",\"level\":\"acl\",\"id\":\"aclrtMemcpyAsync\",\"item_id"
                            "\":\"0\",\"connection_id\":22}},{\"name\":\"HostToDevice94489280512\","
                            "\"pid\":1024255,"
                            "\"tid\":2816340,\"ph\":\"s\",\"cat\":\"HostToDevice\",\"id\":\"94489280512\",\"ts\":"
                            "\"1717575960208020.750\"},";
    EXPECT_EQ(std::string("[") + expectStr.substr(0, expectStr.size() - 1), res.back());
}

static std::vector<ApiData> GenerateModelExecuteApiData()
{
    std::vector<ApiData> res;
    ApiData data;
    data.apiName = "aclmdlRIExecuteAsync";
    data.connectionId = 251178;  // connectionId 251178
    data.id = "aclmdlRIExecuteAsync";
    data.timestamp = 1717575960208020750;  // start 1717575960208020750
    data.itemId = "0";
    data.level = MSPROF_REPORT_ACL_LEVEL;
    data.threadId = 3878834;         // threadId 3878834
    data.end = 1717575960209010750;  // end 1717575960209010750
    data.structType = "ACL_RTS";
    res.push_back(data);
    return res;
}

TEST_F(CannAssemblerUTest, ShouldGenerateModelExecuteStartWhenApiIsAclmdlRiExecuteAsync)
{
    CannAssembler assembler;
    std::shared_ptr<std::vector<ApiData>> dataS;
    auto data = GenerateModelExecuteApiData();
    MAKE_SHARED_NO_OPERATION(dataS, std::vector<ApiData>, data);
    dataInventory_.Inject(std::move(dataS), Analysis::Common::HOST_ID);
    MOCKER_CPP(&Context::GetPidFromInfoJson).stubs().will(returnValue(1024255));  // pid 1024255
    EXPECT_TRUE(assembler.Run(PROF_PATH));
    auto files = File::GetOriginData(RESULT_PATH, {"msprof"}, {});
    EXPECT_EQ(1ul, files.size());
    FileReader reader(files.back());
    std::vector<std::string> res;
    EXPECT_EQ(Analysis::ANALYSIS_OK, reader.ReadText(res));
    EXPECT_NE(std::string::npos, res.back().find("\"cat\":\"HostToDevice(Graph)\""));
    EXPECT_NE(std::string::npos, res.back().find("\"ph\":\"s\""));
    EXPECT_NE(std::string::npos, res.back().find("\"id\":\"1078801295474688\""));
}

TEST_F(CannAssemblerUTest, ShouldNotGenerateModelExecuteStartWhenConnectionIdIsInvalid)
{
    CannAssembler assembler;
    std::shared_ptr<std::vector<ApiData>> dataS;
    auto data = GenerateModelExecuteApiData();
    data.front().connectionId = UINT64_MAX;  // 无有效 connection id
    MAKE_SHARED_NO_OPERATION(dataS, std::vector<ApiData>, data);
    dataInventory_.Inject(std::move(dataS), Analysis::Common::HOST_ID);
    MOCKER_CPP(&Context::GetPidFromInfoJson).stubs().will(returnValue(1024255));
    EXPECT_TRUE(assembler.Run(PROF_PATH));
    auto files = File::GetOriginData(RESULT_PATH, {"msprof"}, {});
    EXPECT_EQ(1ul, files.size());
    FileReader reader(files.back());
    std::vector<std::string> res;
    EXPECT_EQ(Analysis::ANALYSIS_OK, reader.ReadText(res));
    // api 事件本身仍输出，但不允许出现 ModelExecute 的 flow 起点
    EXPECT_NE(std::string::npos, res.back().find("aclmdlRIExecuteAsync"));
    EXPECT_EQ(std::string::npos, res.back().find("\"cat\":\"HostToDevice(Graph)\""));
}
