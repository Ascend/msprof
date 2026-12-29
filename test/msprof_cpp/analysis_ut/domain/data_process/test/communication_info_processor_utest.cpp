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
#include <algorithm>
#include <utility>
#include <vector>
#include <set>
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"
#include "analysis/csrc/domain/data_process/ai_task/communication_info_processor.h"
#include "analysis/csrc/application/credential/id_pool.h"
#include "analysis/csrc/infrastructure/utils/thread_pool.h"
#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "reserve_mock_utils.h"

using namespace Analysis::Domain;
using namespace Analysis::Application::Credential;
using namespace Analysis::Utils;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Test;
using namespace Analysis::Common;
using namespace Analysis;
namespace {
const int DEPTH = 0;
const size_t TASK_NUM = 5;
const size_t TASK_NAME_NUM = 4;
const size_t OP_NUM = 3;
const size_t CONNECTION_ID_NUM = 3;
const std::string COMMUNICATION_TASK_PATH = "./task_path";
const std::string DEVICE_SUFFIX = "device_0";
const std::string DB_SUFFIX = "hccl_single_device.db";
const std::string PROF_PATH_A = File::PathJoin({COMMUNICATION_TASK_PATH,
                                                   "./PROF_000001"});
const std::string PROF_PATH_B = File::PathJoin({COMMUNICATION_TASK_PATH,
                                                   "./PROF_000002"});
const std::set<std::string> PROF_PATHS = {PROF_PATH_A, PROF_PATH_B};
const std::string TASK_TABLE_NAME = "HCCLTaskSingleDevice";
const std::string OP_TABLE_NAME = "HCCLOpSingleDevice";
const std::string KFC_TASK_TABLE_NAME = "KfcTask";
const std::string KFC_OP_TABLE_NAME = "KfcOP";

// 与 device_hccl_persistence.cpp 中 SaveHcclTaskData 写入顺序一致：
// modelId, indexId, hcclName, groupName, planeId, timestamp, duration,
// opId, isMaster, streamId, taskId, contextId, batchId, size, bandwidth,
// localRank, remoteRank, rankSize, transportType, dataType, linkType, rdmaType, notifyId, iterId
using HcclTaskSingleDeviceFormat = std::vector<std::tuple<uint64_t, int32_t, std::string, std::string, int32_t,
    double, double, int64_t, uint16_t, uint32_t, uint32_t, uint32_t, uint32_t, double, double, int64_t, int64_t,
    int64_t, std::string, std::string, std::string, std::string, std::string, uint32_t>>;

// 与 device_hccl_persistence.cpp 中 SaveHcclOpData 写入顺序一致：
// modelId, indexId, opName, taskType, opType, start, end, relay, retry, dataType, algType, count, groupName,
// connectionId, rankSize, iterId
using HcclOpSingleDeviceFormat = std::vector<std::tuple<uint64_t, int32_t, std::string, std::string, std::string,
    uint64_t, uint64_t, int32_t, int32_t, std::string, std::string, int32_t, std::string, int64_t, int64_t, uint32_t>>;

// KfcTask 与 HCCLTaskSingleDevice 结构一致，末尾多一列 source
using KfcTaskFormat = std::vector<std::tuple<uint64_t, int32_t, std::string, std::string, int32_t,
    double, double, int64_t, uint16_t, uint32_t, uint32_t, uint32_t, uint32_t, double, double, int64_t, int64_t,
    int64_t, std::string, std::string, std::string, std::string, std::string, uint32_t, uint32_t>>;

// KfcOP 列序与 HCCLOpSingleDevice 不同：无 task_type，group_name 靠前，末尾有 source
using KfcOpFormat = std::vector<std::tuple<uint64_t, int32_t, std::string, uint64_t, uint64_t, std::string,
    int64_t, std::string, int32_t, int32_t, std::string, std::string, int32_t, int64_t, uint32_t, uint32_t>>;

const HcclTaskSingleDeviceFormat DATA_A{
    {4294967295, -1, "hcom_allReduce_360", "group_1", 0, 781687236999151.0, 2994.875, 100, 1, 11, 1, 0, 1,
        262144.0, 87.53, 0, 1, 8, "SDMA", "FP16", "HCCS", "INVALID_TYPE", "4294967692", 1},
    {4294967295, -1, "hcom_allReduce_832", "group_1", 0, 781687236999152.0, 2994.875, 100, 0, 11, 2, 0, 1,
        262144.0, 87.53, 1, 0, 8, "SDMA", "FP32", "HCCS", "INVALID_TYPE", "4294967692", 2},
};
const HcclOpSingleDeviceFormat DATA_OP_A{
    {4294967295, -1, "hcom_allReduce_", "HCCL", "hcom_allReduce_", 781687236999151, 781687237000000, 0, 1,
        "FP16", "HD-NB", 3021, "group_1", 100, 8, 1},
};
const HcclTaskSingleDeviceFormat DATA_B{
    {4294967295, -1, "hcom_allReduce_233", "group_1", 0, 781687236999153.0, 2994.875, 300, 1, 11, 3, 0, 1,
        262144.0, 87.53, 2, 3, 8, "SDMA", "FP16", "HCCS", "INVALID_TYPE", "4294967693", 3},
    {4294967295, -1, "hcom_allReduce_832", "group_1", 0, 781687236999154.0, 2994.875, 300, 0, 11, 4, 0, 1,
        262144.0, 87.53, 3, 2, 8, "SDMA", "FP32", "HCCS", "INVALID_TYPE", "4294967693", 4},
};
const HcclOpSingleDeviceFormat DATA_OP_B{
    {4294967295, -1, "hcom_allReduce_", "HCCL", "hcom_allReduce_", 781687236999155, 781687237000000, 1, 1,
        "FP32", "HD-NHR", 4921, "group_1", 300, 8, 2},
};

const KfcTaskFormat DATA_KFC_A{
    {4294967295, -1, "allreduceAicpuKernel_360", "group_1", 0, 781687236999156.0, 20.0, 200, 1, 69, 0, 0, 0,
        1024.0, 3.12, 5, 6, 8, "SDMA", "INT8", "HCCS", "INVALID_TYPE", "102", 0, 1},
};
const KfcOpFormat DATA_KFC_OP_A{
    {4294967295, -1, "hcom_allReduce_360", 781687236999151, 35092402526, "group_1",
        200, "AicpuKernel", 0, 1, "INT8", "HD-NB", 3021, 8, 0, 1},
};
// KfcTask/KfcOP 的 source 列同时存在 HCCL(0) 与 MC2(1) 的行，末尾元素即 source
const KfcTaskFormat DATA_KFC_MIXED_SOURCE{
    {4294967295, -1, "allreduceAicpuKernel_100", "group_1", 0, 781687236999156.0, 20.0, 200, 1, 69, 0, 0, 0,
        1024.0, 3.12, 5, 6, 8, "SDMA", "INT8", "HCCS", "INVALID_TYPE", "102", 0, 0},  // source=0 => HCCL
    {4294967295, -1, "allreduceAicpuKernel_200", "group_1", 0, 781687236999157.0, 20.0, 200, 1, 69, 0, 0, 0,
        1024.0, 3.12, 5, 6, 8, "SDMA", "INT8", "HCCS", "INVALID_TYPE", "102", 0, 1},  // source=1 => MC2
};
const KfcOpFormat DATA_KFC_OP_MIXED_SOURCE{
    {4294967295, -1, "hcom_allReduce_100", 781687236999151, 35092402526, "group_1",
        200, "AicpuKernel", 0, 1, "INT8", "HD-NB", 3021, 8, 0, 0},  // source=0 => HCCL
    {4294967295, -1, "hcom_allReduce_200", 781687236999152, 35092402526, "group_1",
        200, "AicpuKernel", 0, 1, "INT8", "HD-NB", 3021, 8, 0, 1},  // source=1 => MC2
};
}

class CommunicationInfoProcessorUTest : public testing::Test {
protected:
    virtual void SetUp()
    {
        DataInventory::GetInstance().Reset();

        if (File::Exist(COMMUNICATION_TASK_PATH)) {
            File::RemoveDir(COMMUNICATION_TASK_PATH, DEPTH);
        }
        EXPECT_TRUE(File::CreateDir(COMMUNICATION_TASK_PATH));
        EXPECT_TRUE(File::CreateDir(PROF_PATH_A));
        EXPECT_TRUE(File::CreateDir(PROF_PATH_B));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_B, DEVICE_SUFFIX})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_B, DEVICE_SUFFIX, SQLITE})));
        CreateHcclTaskSingleDevice(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE, DB_SUFFIX}), DATA_A);
        CreateHcclTaskSingleDevice(File::PathJoin({PROF_PATH_B, DEVICE_SUFFIX, SQLITE, DB_SUFFIX}), DATA_B);
        CreateHcclOpSingleDevice(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE, DB_SUFFIX}), DATA_OP_A);
        CreateHcclOpSingleDevice(File::PathJoin({PROF_PATH_B, DEVICE_SUFFIX, SQLITE, DB_SUFFIX}), DATA_OP_B);
        CreateKfcTask(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE, DB_SUFFIX}), DATA_KFC_A);
        CreateKfcOP(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE, DB_SUFFIX}), DATA_KFC_OP_A);
        nlohmann::json record = {
            {"startCollectionTimeBegin", "1701069324370978"},
            {"endCollectionTimeEnd", "1701069338159976"},
            {"startClockMonotonicRaw", "36471129942580"},
            {"pid", "10"},
            {"hostCntvct", "65177261204177"},
            {"CPU", {{{"Frequency", "100.000000"}}}},
            {"hostMonotonic", "651599377155020"},
        };
        MOCKER_CPP(&Analysis::Domain::Environment::Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    }
    virtual void TearDown()
    {
        EXPECT_TRUE(File::RemoveDir(COMMUNICATION_TASK_PATH, DEPTH));
        MOCKER_CPP(&Analysis::Domain::Environment::Context::GetProfTimeRecordInfo).reset();
    }
    static void CreateHcclTaskSingleDevice(const std::string& dbPath, HcclTaskSingleDeviceFormat data)
    {
        std::shared_ptr<HCCLSingleDeviceDB> database;
        MAKE_SHARED0_RETURN_VOID(database, HCCLSingleDeviceDB);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dbPath);
        auto cols = database->GetTableCols(TASK_TABLE_NAME);
        dbRunner->CreateTable(TASK_TABLE_NAME, cols);
        dbRunner->InsertData(TASK_TABLE_NAME, data);
    }
    static void CreateHcclOpSingleDevice(const std::string& dbPath, HcclOpSingleDeviceFormat data)
    {
        std::shared_ptr<HCCLSingleDeviceDB> database;
        MAKE_SHARED0_RETURN_VOID(database, HCCLSingleDeviceDB);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dbPath);
        auto cols = database->GetTableCols(OP_TABLE_NAME);
        dbRunner->CreateTable(OP_TABLE_NAME, cols);
        dbRunner->InsertData(OP_TABLE_NAME, data);
    }
    static void CreateKfcTask(const std::string& dbPath, KfcTaskFormat data)
    {
        std::shared_ptr<HCCLSingleDeviceDB> database;
        MAKE_SHARED0_RETURN_VOID(database, HCCLSingleDeviceDB);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dbPath);
        auto cols = database->GetTableCols(KFC_TASK_TABLE_NAME);
        dbRunner->CreateTable(KFC_TASK_TABLE_NAME, cols);
        dbRunner->InsertData(KFC_TASK_TABLE_NAME, data);
    }
    static void CreateKfcOP(const std::string& dbPath, KfcOpFormat data)
    {
        std::shared_ptr<HCCLSingleDeviceDB> database;
        MAKE_SHARED0_RETURN_VOID(database, HCCLSingleDeviceDB);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dbPath);
        auto cols = database->GetTableCols(KFC_OP_TABLE_NAME);
        dbRunner->CreateTable(KFC_OP_TABLE_NAME, cols);
        dbRunner->InsertData(KFC_OP_TABLE_NAME, data);
    }
    // 建一张 0 行的空表（表存在但无数据），用于验证"无数据即跳过"而非"报失败"
    static void CreateEmptyTable(const std::string& dbPath, const std::string& tableName)
    {
        std::shared_ptr<HCCLSingleDeviceDB> database;
        MAKE_SHARED0_RETURN_VOID(database, HCCLSingleDeviceDB);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dbPath);
        auto cols = database->GetTableCols(tableName);
        dbRunner->CreateTable(tableName, cols);
    }
    // 删除指定表，模拟"表缺失"，用于验证四表独立处理、谁有谁处理
    static void DropTableFromDb(const std::string& dbPath, const std::string& tableName)
    {
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED0_NO_OPERATION(dbRunner, DBRunner, dbPath);
        dbRunner->DropTable(tableName);
    }
};

static void CheckTaskInfo(std::vector<CommunicationTaskData> data)
{
    // 通信 task 处理后：taskType 与 hcclName 相同；transportType/dataType/linkType/rdmaType 均为字符串
    EXPECT_EQ(data.size(), TASK_NUM);
    std::set<std::string> hcclNameSet;
    std::set<std::string> dataTypeSet;
    for (auto item : data) {
        hcclNameSet.insert(item.hcclName);
        dataTypeSet.insert(item.dataType);
        EXPECT_EQ(item.taskType, item.hcclName);
        EXPECT_EQ(item.transportType, "SDMA");
        EXPECT_EQ(item.linkType, "HCCS");
        EXPECT_EQ(item.rdmaType, "INVALID_TYPE");
    }
    EXPECT_EQ(hcclNameSet.size(), TASK_NAME_NUM);
    EXPECT_EQ(dataTypeSet.size(), static_cast<size_t>(3));  // FP16 / FP32 / INT8
}

static void CheckOpInfo(std::vector<CommunicationOpData> data)
{
    EXPECT_EQ(data.size(), OP_NUM);
    std::set<int64_t> connectionIdSet;
    std::set<std::string> opNameSet;
    for (auto item : data) {
        connectionIdSet.insert(item.connectionId);
        opNameSet.insert(item.opName);
    }
    EXPECT_EQ(connectionIdSet.size(), CONNECTION_ID_NUM);
    EXPECT_EQ(opNameSet.size(), static_cast<size_t>(2));  // hcom_allReduce_ / hcom_allReduce_360
}

TEST_F(CommunicationInfoProcessorUTest, TestRunShouldReturnTrueWhenProcessorRunSuccess)
{
    std::vector<CommunicationTaskData> taskResult;
    std::vector<CommunicationOpData> opResult;
    std::string processorName = "COMMUNICATION_TASK_INFO";
    std::vector<CommunicationTaskData> taskRes;
    std::vector<CommunicationOpData> opRes;
    GeHashMap geHashMap = {{"key1", "value1"}};
    for (auto path : PROF_PATHS) {
        auto processor = CommunicationInfoProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        dataInventory.Inject(std::make_shared<GeHashMap>(GeHashMap{{"key1", "value1"}}), HOST_ID);
        EXPECT_TRUE(processor.Run(processorName));
        taskResult = *dataInventory.GetPtr<std::vector<CommunicationTaskData>>();
        taskRes.insert(taskRes.end(), taskResult.begin(), taskResult.end());
        opResult = *dataInventory.GetPtr<std::vector<CommunicationOpData>>();
        opRes.insert(opRes.end(), opResult.begin(), opResult.end());
    }
    CheckOpInfo(opRes);
    CheckTaskInfo(taskRes);
}

// 命中 DPU 连线约定（notify id 在 (0xFFFF, 0xFFFFFFFF] 内）的通信任务在导出前回填 flowId，
// 供 HcclAssembler 输出 HostToDevice(DPU) 连线终点
TEST_F(CommunicationInfoProcessorUTest, TestRunShouldFillDpuFlowIdWhenNotifyIdInRange)
{
    auto dbPath = File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE, DB_SUFFIX});
    DropTableFromDb(dbPath, TASK_TABLE_NAME);
    auto row = DATA_A[0];
    std::get<7>(row) = 5000;      // opId
    std::get<22>(row) = "70000";  // notify_id 在 DPU 连线区间内
    std::get<23>(row) = 2;        // iterId
    CreateHcclTaskSingleDevice(dbPath, HcclTaskSingleDeviceFormat{row});

    auto processor = CommunicationInfoProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    dataInventory.Inject(std::make_shared<GeHashMap>(GeHashMap{{"key1", "value1"}}), HOST_ID);
    EXPECT_TRUE(processor.Run("COMMUNICATION_TASK_INFO"));

    auto taskRes = dataInventory.GetPtr<std::vector<CommunicationTaskData>>();
    ASSERT_NE(taskRes, nullptr);
    bool found = false;
    for (const auto& task : *taskRes)
    {
        if (task.notifyId == "70000")
        {
            EXPECT_EQ("5000-2-70000", task.flowId);
            found = true;
        }
    }
    EXPECT_TRUE(found);
}

TEST_F(CommunicationInfoProcessorUTest, TestRunShouldReadKfcSourceFromData)
{
    // KfcTask/KfcOP 的 source 应从数据中来：数据里既有 source=hccl 也有 source=mc2 的行，
    // 处理结果必须各自保持，不能一律硬标成 mc2（回归：曾对所有 Kfc 行默认标 MC2）
    auto dbPath = File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE, DB_SUFFIX});
    DropTableFromDb(dbPath, KFC_TASK_TABLE_NAME);
    DropTableFromDb(dbPath, KFC_OP_TABLE_NAME);
    CreateKfcTask(dbPath, DATA_KFC_MIXED_SOURCE);
    CreateKfcOP(dbPath, DATA_KFC_OP_MIXED_SOURCE);

    std::string processorName = "COMMUNICATION_TASK_INFO";
    GeHashMap geHashMap = {{"key1", "value1"}};
    std::shared_ptr<GeHashMap> geHashMapPtr;
    MAKE_SHARED0_NO_OPERATION(geHashMapPtr, GeHashMap, std::move(geHashMap));
    auto processor = CommunicationInfoProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    dataInventory.Inject(std::move(geHashMapPtr), HOST_ID);
    EXPECT_TRUE(processor.Run(processorName));

    auto taskResPtr = dataInventory.GetPtr<std::vector<CommunicationTaskData>>();
    ASSERT_TRUE(taskResPtr != nullptr);
    bool foundHcclTask = false;
    bool foundMc2Task = false;
    for (const auto& item : *taskResPtr) {
        if (item.hcclName == "allreduceAicpuKernel_100") {
            EXPECT_EQ(item.source, HcclType::HCCL);
            foundHcclTask = true;
        } else if (item.hcclName == "allreduceAicpuKernel_200") {
            EXPECT_EQ(item.source, HcclType::MC2);
            foundMc2Task = true;
        }
    }
    EXPECT_TRUE(foundHcclTask);
    EXPECT_TRUE(foundMc2Task);

    auto opResPtr = dataInventory.GetPtr<std::vector<CommunicationOpData>>();
    ASSERT_TRUE(opResPtr != nullptr);
    bool foundHcclOp = false;
    bool foundMc2Op = false;
    for (const auto& item : *opResPtr) {
        if (item.opName == "hcom_allReduce_100") {
            EXPECT_EQ(item.source, HcclType::HCCL);
            foundHcclOp = true;
        } else if (item.opName == "hcom_allReduce_200") {
            EXPECT_EQ(item.source, HcclType::MC2);
            foundMc2Op = true;
        }
    }
    EXPECT_TRUE(foundHcclOp);
    EXPECT_TRUE(foundMc2Op);
}

TEST_F(CommunicationInfoProcessorUTest, TestRunShouldReturnTrueWhenSourceTableNotExist)
{
    auto dbPath = File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE, DB_SUFFIX});
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED0_NO_OPERATION(dbRunner, DBRunner, dbPath);
    dbRunner->DropTable(TASK_TABLE_NAME);
    dbPath = File::PathJoin({PROF_PATH_B, DEVICE_SUFFIX, SQLITE, DB_SUFFIX});
    MAKE_SHARED0_NO_OPERATION(dbRunner, DBRunner, dbPath);
    dbRunner->DropTable(TASK_TABLE_NAME);
    std::string processorName = "COMMUNICATION_TASK_INFO";
    GeHashMap geHashMap = {{"key1", "value1"}};
    for (auto path : PROF_PATHS) {
        auto processor = CommunicationInfoProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        dataInventory.Inject(std::make_shared<GeHashMap>(GeHashMap{{"key1", "value1"}}), HOST_ID);
        EXPECT_TRUE(processor.Run(processorName));
    }
}

TEST_F(CommunicationInfoProcessorUTest, TestRunShouldReturnTrueWhenTableEmpty)
{
    // 表存在但 0 行：HCCL/KFC 均应"跳过"而非"报失败"，Run 返回 true 且不产生任何数据
    // HCCL 表在 SetUp 中 A/B 均已创建，统一清空；KFC 表仅在 A 创建，B 走 NOT_EXIST 跳过
    auto dbPathA = File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE, DB_SUFFIX});
    std::shared_ptr<DBRunner> dbRunnerA;
    MAKE_SHARED0_NO_OPERATION(dbRunnerA, DBRunner, dbPathA);
    dbRunnerA->DropTable(TASK_TABLE_NAME);
    dbRunnerA->DropTable(OP_TABLE_NAME);
    dbRunnerA->DropTable(KFC_TASK_TABLE_NAME);
    dbRunnerA->DropTable(KFC_OP_TABLE_NAME);
    CreateEmptyTable(dbPathA, TASK_TABLE_NAME);
    CreateEmptyTable(dbPathA, OP_TABLE_NAME);
    CreateEmptyTable(dbPathA, KFC_TASK_TABLE_NAME);
    CreateEmptyTable(dbPathA, KFC_OP_TABLE_NAME);

    auto dbPathB = File::PathJoin({PROF_PATH_B, DEVICE_SUFFIX, SQLITE, DB_SUFFIX});
    std::shared_ptr<DBRunner> dbRunnerB;
    MAKE_SHARED0_NO_OPERATION(dbRunnerB, DBRunner, dbPathB);
    dbRunnerB->DropTable(TASK_TABLE_NAME);
    dbRunnerB->DropTable(OP_TABLE_NAME);
    CreateEmptyTable(dbPathB, TASK_TABLE_NAME);
    CreateEmptyTable(dbPathB, OP_TABLE_NAME);

    std::string processorName = "COMMUNICATION_TASK_INFO";
    GeHashMap geHashMap = {{"key1", "value1"}};
    for (auto path : PROF_PATHS) {
        auto processor = CommunicationInfoProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        dataInventory.Inject(std::make_shared<GeHashMap>(GeHashMap{{"key1", "value1"}}), HOST_ID);
        EXPECT_TRUE(processor.Run(processorName));
        EXPECT_TRUE(dataInventory.GetPtr<std::vector<CommunicationTaskData>>() == nullptr);
        EXPECT_TRUE(dataInventory.GetPtr<std::vector<CommunicationOpData>>() == nullptr);
    }
}

TEST_F(CommunicationInfoProcessorUTest, TestRunShouldReturnFalseWhenCheckPathFailed)
{
    MOCKER_CPP(&Analysis::Utils::File::Check)
    .stubs()
    .will(returnValue(false));
    std::string processorName = "COMMUNICATION_TASK_INFO";
    for (auto path : PROF_PATHS) {
        auto processor = CommunicationInfoProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        EXPECT_FALSE(processor.Run(processorName));
    }
    MOCKER_CPP(&Analysis::Utils::File::Check).reset();
}

TEST_F(CommunicationInfoProcessorUTest, TestRunShouldReturnFalseWhenInsertDataFailed)
{
    auto id{TableColumn("Id", "INTEGER")};
    auto name{TableColumn("Name", "INTEGER")};
    std::vector<TableColumn> cols{id, name};
    MOCKER_CPP(&Analysis::Domain::Database::GetTableCols)
    .stubs()
    .will(returnValue(cols));
    std::string processorName = "COMMUNICATION_TASK_INFO";
    for (auto path: PROF_PATHS) {
        auto processor = CommunicationInfoProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        EXPECT_FALSE(processor.Run(processorName));
    }
    MOCKER_CPP(&Analysis::Domain::Database::GetTableCols).reset();
}

TEST_F(CommunicationInfoProcessorUTest, TestRunShouldReturnFalseWhenReserveFailedThenDataIsEmpty)
{
    StubReserveFailureForVector<std::vector<CommunicationTaskData>>();
    std::string processorName = "COMMUNICATION_TASK_INFO";
    for (auto path : PROF_PATHS) {
        auto processor = CommunicationInfoProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        EXPECT_FALSE(processor.Run(processorName));
    }
    ResetReserveFailureForVector<std::vector<CommunicationTaskData>>();
}

TEST_F(CommunicationInfoProcessorUTest, TestRunShouldReturnTrueWhenNoDb)
{
    std::vector<std::string> deviceList = {File::PathJoin({COMMUNICATION_TASK_PATH, "test", "device_1"})};
    MOCKER_CPP(&Utils::File::GetFilesWithPrefix)
    .stubs()
    .will(returnValue(deviceList));
    GeHashMap geHashMap = {{"key1", "value1"}};
    std::shared_ptr<GeHashMap> geHashMapPtr;
    MAKE_SHARED0_NO_OPERATION(geHashMapPtr, GeHashMap, std::move(geHashMap));
    auto processor = CommunicationInfoProcessor({File::PathJoin({COMMUNICATION_TASK_PATH, "test"})});
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    dataInventory.Inject(std::move(geHashMapPtr), HOST_ID);
    std::string processorName = "COMMUNICATION_TASK_INFO";
    EXPECT_TRUE(processor.Run(processorName));
    MOCKER_CPP(&Utils::File::GetFilesWithPrefix).reset();
}

TEST_F(CommunicationInfoProcessorUTest, TestShouldReturnFalseWhenHashMapIsNullptr)
{
    std::vector<std::string> deviceList = {File::PathJoin({COMMUNICATION_TASK_PATH, "test", "device_1"})};
    MOCKER_CPP(&Utils::File::GetFilesWithPrefix)
    .stubs()
    .will(returnValue(deviceList));
    std::shared_ptr<GeHashMap> geHashMapPtr;
    auto processor = CommunicationInfoProcessor({File::PathJoin({COMMUNICATION_TASK_PATH, "test"})});
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    dataInventory.Inject(std::move(geHashMapPtr), HOST_ID);
    std::string processorName = "COMMUNICATION_TASK_INFO";
    EXPECT_FALSE(processor.Run(processorName));
    MOCKER_CPP(&Utils::File::GetFilesWithPrefix).reset();
}

TEST_F(CommunicationInfoProcessorUTest, TestRunShouldReturnTrueWhenSaveCommunicationTaskDataFailed)
{
    std::vector<CommunicationTaskData> taskResult;
    std::vector<CommunicationOpData> opResult;
    std::string processorName = "COMMUNICATION_TASK_INFO";
    std::vector<CommunicationTaskData> taskRes;
    std::vector<CommunicationOpData> opRes;
    GeHashMap geHashMap = {{"key1", "value1"}};
    std::shared_ptr<GeHashMap> geHashMapPtr;
    MAKE_SHARED0_NO_OPERATION(geHashMapPtr, GeHashMap, std::move(geHashMap));
    auto processor = CommunicationInfoProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    dataInventory.Inject(std::move(geHashMapPtr), HOST_ID);
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<CommunicationTaskData>)
    .stubs()
    .will(returnValue(false));
    EXPECT_FALSE(processor.Run(processorName));
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<CommunicationTaskData>).reset();
}

TEST_F(CommunicationInfoProcessorUTest, TestRunShouldReturnTrueWhenSaveCommunicationOpDataFailed)
{
    std::vector<CommunicationTaskData> taskResult;
    std::vector<CommunicationOpData> opResult;
    std::string processorName = "COMMUNICATION_TASK_INFO";
    std::vector<CommunicationTaskData> taskRes;
    std::vector<CommunicationOpData> opRes;
    GeHashMap geHashMap = {{"key1", "value1"}};
    std::shared_ptr<GeHashMap> geHashMapPtr;
    MAKE_SHARED0_NO_OPERATION(geHashMapPtr, GeHashMap, std::move(geHashMap));
    auto processor = CommunicationInfoProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    dataInventory.Inject(std::move(geHashMapPtr), HOST_ID);
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<CommunicationOpData>)
    .stubs()
    .will(returnValue(false));
    EXPECT_FALSE(processor.Run(processorName));
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<CommunicationOpData>).reset();
}

TEST_F(CommunicationInfoProcessorUTest, TestRunShouldReturnFalseWhenGetProfTimeRecordInfoFailed)
{
    auto processor = CommunicationInfoProcessor(PROF_PATH_A);
    std::string processorName = "COMMUNICATION_TASK_INFO";
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    MOCKER_CPP(&Context::GetProfTimeRecordInfo)
    .stubs()
    .will(returnValue(false));
    EXPECT_FALSE(processor.Run(processorName));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();
}

TEST_F(CommunicationInfoProcessorUTest, TestRunShouldExportTaskDataWhenOpTableNotExist)
{
    // 所有 op 表缺失时，task 表数据仍应正常导出（四表独立，谁有谁处理）
    auto dbPathA = File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE, DB_SUFFIX});
    DropTableFromDb(dbPathA, OP_TABLE_NAME);
    DropTableFromDb(dbPathA, KFC_OP_TABLE_NAME);
    auto dbPathB = File::PathJoin({PROF_PATH_B, DEVICE_SUFFIX, SQLITE, DB_SUFFIX});
    DropTableFromDb(dbPathB, OP_TABLE_NAME);

    std::string processorName = "COMMUNICATION_TASK_INFO";
    std::vector<CommunicationTaskData> taskRes;
    for (auto path : PROF_PATHS) {
        auto processor = CommunicationInfoProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        dataInventory.Inject(std::make_shared<GeHashMap>(GeHashMap{{"key1", "value1"}}), HOST_ID);
        EXPECT_TRUE(processor.Run(processorName));
        auto opResPtr = dataInventory.GetPtr<std::vector<CommunicationOpData>>();
        EXPECT_TRUE(opResPtr == nullptr);  // op 表全缺失，不应注入 op 数据
        auto taskResPtr = dataInventory.GetPtr<std::vector<CommunicationTaskData>>();
        if (taskResPtr != nullptr) {
            taskRes.insert(taskRes.end(), taskResPtr->begin(), taskResPtr->end());
        }
    }
    // HCCL task 4 条（A、B 各 2）+ KfcTask 1 条（仅 A）= 5 条
    EXPECT_EQ(taskRes.size(), TASK_NUM);
}

TEST_F(CommunicationInfoProcessorUTest, TestRunShouldExportOpDataWhenTaskTableNotExist)
{
    // 所有 task 表缺失时，op 表数据仍应正常导出（四表独立，谁有谁处理）
    auto dbPathA = File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE, DB_SUFFIX});
    DropTableFromDb(dbPathA, TASK_TABLE_NAME);
    DropTableFromDb(dbPathA, KFC_TASK_TABLE_NAME);
    auto dbPathB = File::PathJoin({PROF_PATH_B, DEVICE_SUFFIX, SQLITE, DB_SUFFIX});
    DropTableFromDb(dbPathB, TASK_TABLE_NAME);

    std::string processorName = "COMMUNICATION_TASK_INFO";
    std::vector<CommunicationOpData> opRes;
    for (auto path : PROF_PATHS) {
        auto processor = CommunicationInfoProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        dataInventory.Inject(std::make_shared<GeHashMap>(GeHashMap{{"key1", "value1"}}), HOST_ID);
        EXPECT_TRUE(processor.Run(processorName));
        auto taskResPtr = dataInventory.GetPtr<std::vector<CommunicationTaskData>>();
        EXPECT_TRUE(taskResPtr == nullptr);  // task 表全缺失，不应注入 task 数据
        auto opResPtr = dataInventory.GetPtr<std::vector<CommunicationOpData>>();
        if (opResPtr != nullptr) {
            opRes.insert(opRes.end(), opResPtr->begin(), opResPtr->end());
        }
    }
    // HCCL op 2 条（A、B 各 1）+ KfcOP 1 条（仅 A）= 3 条
    CheckOpInfo(opRes);
}

// 逐字段比对「数据中心样本路径」与「中间库回退路径」的输出：
// 任一列宽度/映射（含 size 的 int64->uint64、source 的逐行取值）出现差异都会被捕获。
static void CheckTaskDataEqual(const std::vector<CommunicationTaskData>& expect,
                               const std::vector<CommunicationTaskData>& actual)
{
    ASSERT_EQ(expect.size(), actual.size());
    for (size_t i = 0; i < expect.size(); ++i) {
        SCOPED_TRACE(testing::Message() << "task index: " << i);
        EXPECT_EQ(expect[i].timestamp, actual[i].timestamp);
        EXPECT_EQ(expect[i].deviceId, actual[i].deviceId);
        EXPECT_EQ(expect[i].isMaster, actual[i].isMaster);
        EXPECT_EQ(expect[i].source, actual[i].source);
        EXPECT_EQ(expect[i].planeId, actual[i].planeId);
        EXPECT_EQ(expect[i].modelId, actual[i].modelId);
        EXPECT_EQ(expect[i].streamId, actual[i].streamId);
        EXPECT_EQ(expect[i].taskId, actual[i].taskId);
        EXPECT_EQ(expect[i].contextId, actual[i].contextId);
        EXPECT_EQ(expect[i].batchId, actual[i].batchId);
        EXPECT_EQ(expect[i].srcRank, actual[i].srcRank);
        EXPECT_EQ(expect[i].dstRank, actual[i].dstRank);
        EXPECT_EQ(expect[i].opId, actual[i].opId);
        EXPECT_EQ(expect[i].iterId, actual[i].iterId);
        EXPECT_EQ(expect[i].size, actual[i].size);
        EXPECT_DOUBLE_EQ(expect[i].duration, actual[i].duration);
        EXPECT_DOUBLE_EQ(expect[i].bandwidth, actual[i].bandwidth);
        EXPECT_EQ(expect[i].hcclName, actual[i].hcclName);
        EXPECT_EQ(expect[i].transportType, actual[i].transportType);
        EXPECT_EQ(expect[i].dataType, actual[i].dataType);
        EXPECT_EQ(expect[i].linkType, actual[i].linkType);
        EXPECT_EQ(expect[i].rdmaType, actual[i].rdmaType);
        EXPECT_EQ(expect[i].taskType, actual[i].taskType);
        EXPECT_EQ(expect[i].groupName, actual[i].groupName);
        EXPECT_EQ(expect[i].notifyId, actual[i].notifyId);
    }
}

static void CheckOpDataEqual(const std::vector<CommunicationOpData>& expect,
                             const std::vector<CommunicationOpData>& actual)
{
    ASSERT_EQ(expect.size(), actual.size());
    for (size_t i = 0; i < expect.size(); ++i) {
        SCOPED_TRACE(testing::Message() << "op index: " << i);
        EXPECT_EQ(expect[i].timestamp, actual[i].timestamp);
        EXPECT_EQ(expect[i].end, actual[i].end);
        EXPECT_EQ(expect[i].deviceId, actual[i].deviceId);
        EXPECT_EQ(expect[i].source, actual[i].source);
        EXPECT_EQ(expect[i].rankSize, actual[i].rankSize);
        EXPECT_EQ(expect[i].relay, actual[i].relay);
        EXPECT_EQ(expect[i].retry, actual[i].retry);
        EXPECT_EQ(expect[i].modelId, actual[i].modelId);
        EXPECT_EQ(expect[i].connectionId, actual[i].connectionId);
        EXPECT_EQ(expect[i].iterId, actual[i].iterId);
        EXPECT_EQ(expect[i].count, actual[i].count);
        EXPECT_EQ(expect[i].dataType, actual[i].dataType);
        EXPECT_EQ(expect[i].opName, actual[i].opName);
        EXPECT_EQ(expect[i].groupName, actual[i].groupName);
        EXPECT_EQ(expect[i].algType, actual[i].algType);
        EXPECT_EQ(expect[i].opType, actual[i].opType);
    }
}

// P0：KFC 数据中心命中（GetAll 命中样本）与 KFC 中间库回退两条路径输出必须逐字段一致。
// 同一用例内跑两遍：
//   ① 不注入任何样本 -> HCCL + KFC 全部走中间库（基线）；
//   ② 只注入 KfcTaskRow / KfcOpRow -> KFC 走数据中心、HCCL 仍走中间库。
// 同时验证「HCCL 与 KFC 两表独立回退」：只注入 KFC 样本时 HCCL 明细必须仍来自中间库，
// 且总输出（行数、行序、逐字段）与基线完全一致。
TEST_F(CommunicationInfoProcessorUTest, KfcInventoryHitMatchesDbPath)
{
    const std::string processorName = "COMMUNICATION_TASK_INFO";
    // ① 基线：不注入样本，HCCL 与 KFC 全部读中间库
    std::vector<CommunicationTaskData> dbTaskData;
    std::vector<CommunicationOpData> dbOpData;
    {
        auto processor = CommunicationInfoProcessor(PROF_PATH_A);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        dataInventory.Inject(std::make_shared<GeHashMap>(GeHashMap{{"key1", "value1"}}), HOST_ID);
        ASSERT_TRUE(processor.Run(processorName));
        auto taskPtr = dataInventory.GetPtr<std::vector<CommunicationTaskData>>();
        auto opPtr = dataInventory.GetPtr<std::vector<CommunicationOpData>>();
        ASSERT_NE(taskPtr, nullptr);
        ASSERT_NE(opPtr, nullptr);
        dbTaskData = *taskPtr;
        dbOpData = *opPtr;
    }
    // PROF_PATH_A/device_0 上有 HCCL task 2 条 + KfcTask 1 条、HCCL op 1 条 + KfcOP 1 条
    ASSERT_EQ(dbTaskData.size(), static_cast<size_t>(3));
    ASSERT_EQ(dbOpData.size(), static_cast<size_t>(2));

    // ② 数据中心路径：只注入 KFC 样本，HCCL 样本保持缺失（继续回退中间库）
    //    同时删掉 KFC 的两张中间库表：命中数据中心样本时不应再读库（若仍回退读库，
    //    KFC 行会全部缺失，总行数/逐字段比对必然不符）；HCCL 表保留，验证两表独立回退。
    auto dbPathA = File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE, DB_SUFFIX});
    DropTableFromDb(dbPathA, KFC_TASK_TABLE_NAME);
    DropTableFromDb(dbPathA, KFC_OP_TABLE_NAME);
    // 设备号与处理器内部保持一致：从 device 目录名解析（device_0 -> 0）
    const uint16_t deviceId = GetDeviceIdByDevicePath(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX}));
    // 样本字段序 = 读方 SELECT 列序（见 hal_ai_task.h KfcTaskRow），取值与 DATA_KFC_A 同一行一致
    KfcTaskRow taskSample;
    taskSample.modelId = 4294967295u;
    taskSample.hcclName = "allreduceAicpuKernel_360";
    taskSample.groupName = "group_1";
    taskSample.planeId = 0;
    taskSample.streamId = 69;
    taskSample.taskId = 0;
    taskSample.localRank = 5;
    taskSample.remoteRank = 6;
    taskSample.transportType = "SDMA";
    taskSample.size = 1024;
    taskSample.dataType = "INT8";
    taskSample.linkType = "HCCS";
    taskSample.contextId = 0;
    taskSample.notifyId = "102";
    taskSample.batchId = 0;
    taskSample.rdmaType = "INVALID_TYPE";
    taskSample.timestamp = 781687236999156.0;
    taskSample.duration = 20.0;
    taskSample.opId = 200;
    taskSample.bandwidth = 3.12;
    taskSample.isMaster = 1;
    taskSample.iterId = 0;
    taskSample.source = 1;  // MC2
    std::vector<KfcTaskRow> taskSamples;
    taskSamples.emplace_back(std::move(taskSample));

    // 样本字段序 = 读方 SELECT 列序（见 hal_ai_task.h KfcOpRow），取值与 DATA_KFC_OP_A 同一行一致
    KfcOpRow opSample;
    opSample.connectionId = 200;
    opSample.opName = "hcom_allReduce_360";
    opSample.relay = 0;
    opSample.retry = 1;
    opSample.dataType = "INT8";
    opSample.algType = "HD-NB";
    opSample.count = 3021;
    opSample.groupName = "group_1";
    opSample.opType = "AicpuKernel";
    opSample.modelId = 4294967295u;
    opSample.rankSize = 8;
    opSample.start = 781687236999151.0;
    opSample.end = 35092402526.0;
    opSample.iterId = 0;
    opSample.source = 1;  // MC2
    std::vector<KfcOpRow> opSamples;
    opSamples.emplace_back(std::move(opSample));

    auto processor = CommunicationInfoProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    dataInventory.Inject(std::make_shared<GeHashMap>(GeHashMap{{"key1", "value1"}}), HOST_ID);
    ASSERT_TRUE(
        dataInventory.Inject(std::make_shared<std::vector<KfcTaskRow>>(std::move(taskSamples)), deviceId));
    ASSERT_TRUE(dataInventory.Inject(std::make_shared<std::vector<KfcOpRow>>(std::move(opSamples)), deviceId));
    ASSERT_TRUE(processor.Run(processorName));

    auto taskPtr = dataInventory.GetPtr<std::vector<CommunicationTaskData>>();
    auto opPtr = dataInventory.GetPtr<std::vector<CommunicationOpData>>();
    ASSERT_NE(taskPtr, nullptr);
    ASSERT_NE(opPtr, nullptr);
    CheckTaskDataEqual(dbTaskData, *taskPtr);
    CheckOpDataEqual(dbOpData, *opPtr);
    // KFC 行确实进了输出（source 逐行来自数据，为 MC2；HCCL 行为 HCCL）
    bool foundMc2Task = false;
    for (const auto& item : *taskPtr) {
        if (item.hcclName == "allreduceAicpuKernel_360") {
            EXPECT_EQ(item.source, HcclType::MC2);
            EXPECT_EQ(item.size, static_cast<uint64_t>(1024));
            foundMc2Task = true;
        }
    }
    EXPECT_TRUE(foundMc2Task);
    bool foundMc2Op = false;
    for (const auto& item : *opPtr) {
        if (item.opName == "hcom_allReduce_360") {
            EXPECT_EQ(item.source, HcclType::MC2);
            EXPECT_EQ(item.connectionId, static_cast<int64_t>(200));
            foundMc2Op = true;
        }
    }
    EXPECT_TRUE(foundMc2Op);
}

TEST_F(CommunicationInfoProcessorUTest, TestRunShouldProcessHcclWhenKfcTableMissing)
{
    // Kfc 表全缺失时，HCCL 数据仍正常导出（HCCL 与 KFC 独立处理）
    auto dbPathA = File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE, DB_SUFFIX});
    DropTableFromDb(dbPathA, KFC_TASK_TABLE_NAME);
    DropTableFromDb(dbPathA, KFC_OP_TABLE_NAME);

    std::string processorName = "COMMUNICATION_TASK_INFO";
    std::vector<CommunicationTaskData> taskRes;
    std::vector<CommunicationOpData> opRes;
    for (auto path : PROF_PATHS) {
        auto processor = CommunicationInfoProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        dataInventory.Inject(std::make_shared<GeHashMap>(GeHashMap{{"key1", "value1"}}), HOST_ID);
        EXPECT_TRUE(processor.Run(processorName));
        auto taskResPtr = dataInventory.GetPtr<std::vector<CommunicationTaskData>>();
        if (taskResPtr != nullptr) {
            taskRes.insert(taskRes.end(), taskResPtr->begin(), taskResPtr->end());
        }
        auto opResPtr = dataInventory.GetPtr<std::vector<CommunicationOpData>>();
        if (opResPtr != nullptr) {
            opRes.insert(opRes.end(), opResPtr->begin(), opResPtr->end());
        }
    }
    // HCCL task 4 条（A、B 各 2），Kfc 数据已被 drop
    EXPECT_EQ(taskRes.size(), static_cast<size_t>(4));
    // HCCL op 2 条（A、B 各 1）
    EXPECT_EQ(opRes.size(), static_cast<size_t>(2));
}

namespace
{
// 中间库行 -> 数据中心交接结构体（列序与读方 SELECT 一致），保证两条路径拿到完全相同的输入。
// HCCLTaskSingleDevice 建表/插入列序：model_id, index_id, hccl_name, group_name, plane_id, timestamp,
// duration, op_id, is_master, stream_id, task_id, context_id, batch_id, size, bandwidth, local_rank,
// remote_rank, rank_size, transport_type, data_type, link_type, rdma_type, notify_id, iter_id
std::vector<HcclTaskRow> ToHcclTaskSamples()
{
    std::vector<HcclTaskRow> samples;
    samples.reserve(DATA_A.size());
    for (const auto& row : DATA_A) {
        HcclTaskRow sample;
        sample.modelId = static_cast<uint32_t>(std::get<0>(row));
        sample.hcclName = std::get<2>(row);
        sample.groupName = std::get<3>(row);
        sample.planeId = std::get<4>(row);
        sample.streamId = std::get<9>(row);
        sample.taskId = std::get<10>(row);
        sample.localRank = std::get<15>(row);
        sample.remoteRank = std::get<16>(row);
        sample.transportType = std::get<18>(row);
        sample.size = static_cast<uint64_t>(std::get<13>(row));
        sample.dataType = std::get<19>(row);
        sample.linkType = std::get<20>(row);
        sample.contextId = std::get<11>(row);
        sample.notifyId = std::get<22>(row);
        sample.batchId = std::get<12>(row);
        sample.rdmaType = std::get<21>(row);
        sample.timestamp = std::get<5>(row);
        sample.duration = std::get<6>(row);
        sample.opId = std::get<7>(row);
        sample.bandwidth = std::get<14>(row);
        sample.isMaster = std::get<8>(row);
        sample.iterId = std::get<23>(row);
        // HCCL 表无 source 列，读方该列恒为 HCCL(0)
        sample.source = static_cast<int32_t>(HcclType::HCCL);
        samples.emplace_back(std::move(sample));
    }
    return samples;
}

// HCCLOpSingleDevice 建表/插入列序：model_id, index_id, op_name, task_type, op_type, start, end,
// relay, retry, data_type, alg_type, count, group_name, connection_id, rank_size, iter_id
std::vector<HcclOpRow> ToHcclOpSamples()
{
    std::vector<HcclOpRow> samples;
    samples.reserve(DATA_OP_A.size());
    for (const auto& row : DATA_OP_A) {
        HcclOpRow sample;
        sample.connectionId = std::get<13>(row);
        sample.opName = std::get<2>(row);
        sample.relay = std::get<7>(row);
        sample.retry = std::get<8>(row);
        sample.dataType = std::get<9>(row);
        sample.algType = std::get<10>(row);
        sample.count = static_cast<uint64_t>(std::get<11>(row));
        sample.groupName = std::get<12>(row);
        sample.opType = std::get<4>(row);
        sample.modelId = static_cast<uint32_t>(std::get<0>(row));
        sample.rankSize = std::get<14>(row);
        sample.start = static_cast<double>(std::get<5>(row));
        sample.end = static_cast<double>(std::get<6>(row));
        sample.iterId = std::get<15>(row);
        sample.source = static_cast<int32_t>(HcclType::HCCL);
        samples.emplace_back(std::move(sample));
    }
    return samples;
}
}  // namespace

// P0：HCCL 数据中心命中（GetAll 命中 deviceId）与中间库回退两条路径输出必须逐字段一致。
// 只建 HCCL 两张中间库表（无 KFC 表），删库后仍应完整输出，证明命中后确实没有再读库。
TEST_F(CommunicationInfoProcessorUTest, HcclInventoryHitMatchesDbPath)
{
    const std::string processorName = "COMMUNICATION_TASK_INFO";
    const std::string profPath = File::PathJoin({COMMUNICATION_TASK_PATH, "PROF_inventory_hit"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_SUFFIX});
    const std::string sqlitePath = File::PathJoin({devicePath, SQLITE});
    const std::string dbPath = File::PathJoin({sqlitePath, DB_SUFFIX});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    ASSERT_TRUE(File::CreateDir(sqlitePath));
    CreateHcclTaskSingleDevice(dbPath, DATA_A);
    CreateHcclOpSingleDevice(dbPath, DATA_OP_A);

    // ① 中间库回退路径基线（HOST_ID 上必须有 hash 数据，处理器入口即校验）
    auto dbProcessor = CommunicationInfoProcessor(profPath);
    DataInventory& dbInventory = DataInventory::GetInstance();
    dbInventory.Reset();
    ASSERT_TRUE(dbInventory.Inject(std::make_shared<GeHashMap>(GeHashMap{{"key1", "value1"}}), HOST_ID));
    ASSERT_TRUE(dbProcessor.Run(processorName));
    auto dbTasks = dbInventory.GetPtr<std::vector<CommunicationTaskData>>();
    auto dbOps = dbInventory.GetPtr<std::vector<CommunicationOpData>>();
    ASSERT_NE(dbTasks, nullptr);
    ASSERT_NE(dbOps, nullptr);
    // 先硬断言基线条数，避免「两条路径都为空」时比较失去意义
    ASSERT_EQ(dbTasks->size(), DATA_A.size());
    ASSERT_EQ(dbOps->size(), DATA_OP_A.size());

    // ② 数据中心命中路径：先删中间库目录，再注入与中间库完全同内容的 HCCL 样本
    ASSERT_TRUE(File::RemoveDir(sqlitePath, DEPTH));
    ASSERT_FALSE(File::Exist(dbPath));
    // 设备号与处理器内部保持一致：从 device 目录名解析（device_0 -> 0），不硬编码
    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    ASSERT_EQ(static_cast<uint16_t>(0), deviceId);
    auto taskSamples = std::make_shared<std::vector<HcclTaskRow>>(ToHcclTaskSamples());
    auto opSamples = std::make_shared<std::vector<HcclOpRow>>(ToHcclOpSamples());
    auto dcProcessor = CommunicationInfoProcessor(profPath);
    DataInventory& dcInventory = DataInventory::GetInstance();
    dcInventory.Reset();
    ASSERT_TRUE(dcInventory.Inject(std::make_shared<GeHashMap>(GeHashMap{{"key1", "value1"}}), HOST_ID));
    ASSERT_TRUE(dcInventory.Inject(std::move(taskSamples), deviceId));
    ASSERT_TRUE(dcInventory.Inject(std::move(opSamples), deviceId));
    ASSERT_TRUE(dcProcessor.Run(processorName));
    auto dcTasks = dcInventory.GetPtr<std::vector<CommunicationTaskData>>();
    auto dcOps = dcInventory.GetPtr<std::vector<CommunicationOpData>>();
    ASSERT_NE(dcTasks, nullptr);
    ASSERT_NE(dcOps, nullptr);

    CheckTaskDataEqual(*dbTasks, *dcTasks);
    CheckOpDataEqual(*dbOps, *dcOps);
    EXPECT_TRUE(File::RemoveDir(profPath, DEPTH));
}

// P1：注入命中后即使中间库文件不存在，Run 仍应成功且输出非空（证明没有依赖 DB）
TEST_F(CommunicationInfoProcessorUTest, HcclInventoryHitOmitsDbRead)
{
    const std::string processorName = "COMMUNICATION_TASK_INFO";
    const std::string profPath = File::PathJoin({COMMUNICATION_TASK_PATH, "PROF_inventory_hit_no_db"});
    const std::string devicePath = File::PathJoin({profPath, DEVICE_SUFFIX});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(devicePath));
    // 故意不建 sqlite/hccl_single_device.db
    const std::string dbPath = File::PathJoin({devicePath, SQLITE, DB_SUFFIX});
    ASSERT_FALSE(File::Exist(dbPath));

    const uint16_t deviceId = GetDeviceIdByDevicePath(devicePath);
    auto taskSamples = std::make_shared<std::vector<HcclTaskRow>>(ToHcclTaskSamples());
    auto opSamples = std::make_shared<std::vector<HcclOpRow>>(ToHcclOpSamples());
    auto processor = CommunicationInfoProcessor(profPath);
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(inventory.Inject(std::make_shared<GeHashMap>(GeHashMap{{"key1", "value1"}}), HOST_ID));
    ASSERT_TRUE(inventory.Inject(std::move(taskSamples), deviceId));
    ASSERT_TRUE(inventory.Inject(std::move(opSamples), deviceId));

    EXPECT_TRUE(processor.Run(processorName));
    auto tasks = inventory.GetPtr<std::vector<CommunicationTaskData>>();
    auto ops = inventory.GetPtr<std::vector<CommunicationOpData>>();
    ASSERT_NE(tasks, nullptr);
    ASSERT_NE(ops, nullptr);
    EXPECT_EQ(tasks->size(), DATA_A.size());
    EXPECT_EQ(ops->size(), DATA_OP_A.size());
    EXPECT_TRUE(File::RemoveDir(profPath, DEPTH));
}
