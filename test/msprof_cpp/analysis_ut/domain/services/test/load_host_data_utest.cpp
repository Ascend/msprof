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

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <iostream>
#include <unordered_map>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/ascend_obj.h"
#include "analysis/csrc/domain/entities/hal/include/device_task.h"
#include "analysis/csrc/domain/services/device_context/device_context.h"
#include "analysis/csrc/domain/services/device_context/load_host_data.h"
#include "analysis/csrc/domain/valueobject/include/task_id.h"
#include "analysis/csrc/infrastructure/db/include/database.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/resource/chip_id.h"
#include "analysis/csrc/infrastructure/utils/file.h"

namespace Analysis
{
using namespace Analysis;
using namespace Analysis::Domain;
using namespace Analysis::Infra;
using namespace Analysis::Domain;
using namespace Analysis::Utils;

namespace
{
using runTimeData = std::vector<std::tuple<uint32_t, int32_t, uint32_t, uint32_t, uint32_t, uint32_t, std::string,
                                           std::string, uint32_t, uint32_t, uint32_t, uint32_t>>;
using OriDataFormat = std::vector<
    std::tuple<uint32_t, std::string, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, std::string, std::string,
               uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, std::string, std::string, std::string, std::string,
               std::string, std::string, uint32_t, uint32_t, std::string, std::string, std::string, std::string>>;
using HcclOpOriDataFormat =
    std::vector<std::tuple<uint16_t, uint64_t, int32_t, uint32_t, std::string, std::string, std::string, int64_t,
                           std::string, int32_t, int32_t, std::string, std::string, uint64_t, std::string>>;
using HcclTaskOriDataFormat =
    std::vector<std::tuple<uint32_t, uint32_t, std::string, std::string, uint32_t, uint64_t, uint32_t, uint32_t,
                           uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, std::string, double, std::string,
                           std::string, std::string, std::string, uint32_t, uint32_t, int64_t>>;

const uint64_t START_TIME = 100;
const uint64_t END_TIME = 200;
const std::string HOST_PATH = "./host";
const std::string GEDB_PATH = File::PathJoin({HOST_PATH, "sqlite", "ge_info.db"});
const std::string RUNDB_PATH = File::PathJoin({HOST_PATH, "sqlite", "runtime.db"});
const std::string HCCLDB_PATH = File::PathJoin({HOST_PATH, "sqlite", "hccl.db"});
const OriDataFormat DATA_A{{0,
                            "Default/network/network/bert/bert/bert_embedding_postprocessor/StridedSliceD-op6673",
                            1,
                            1,
                            32,
                            0,
                            0,
                            "AI_CORE",
                            "StridedSliceD",
                            0,
                            120040,
                            458597374830,
                            1,
                            2,
                            "DEFAULT_",
                            "INT32_",
                            "1,512",
                            "DEFAULT_",
                            "INT32_",
                            "1,512",
                            0,
                            1,
                            "1",
                            "123",
                            "N/A",
                            "N/A"},
                           {0,
                            "Default/network/network/bert/bert/bert_embedding_postprocessor/StridedSliceD-op6673",
                            1,
                            2,
                            32,
                            0,
                            0,
                            "AI_CORE",
                            "StridedSliceD",
                            0,
                            120040,
                            458597374830,
                            1,
                            2,
                            "DEFAULT_",
                            "INT32_",
                            "1,512",
                            "DEFAULT_",
                            "INT32_",
                            "1,512",
                            0,
                            1,
                            "1",
                            "123",
                            "N/A",
                            "N/A"}};
const runTimeData DATA_B{
    {4294967295, -1, 65535, 0, 4294967295, 0, "PROFILING_ENABLE", "aclnn", 0, 397936887714, -1, 1},
    {4294967295, -1, 65535, 0, 4294967295, 0, "PROFILING_ENABLE", "aclnn", 0, 397936887714, -1, 1}};
const HcclOpOriDataFormat DATA_HCCL_OP{
    {0, 3, 0, 121639, "Default/network/AllReduce-op0", "HCCL", "HcomAllReduce", 33558, "", -1, -1, "", "", 1, ""}};
const HcclTaskOriDataFormat DATA_HCCL_TASK{{3,
                                            0,
                                            "Memcpy",
                                            "7415574198778220483",
                                            3,
                                            9897976501291,
                                            29,
                                            386,
                                            4294967295,
                                            1,
                                            0,
                                            0,
                                            0,
                                            4,
                                            "SDMA",
                                            5904896,
                                            "INVALID_TYPE",
                                            "PCIE",
                                            "18446744073709551615",
                                            "INVALID_TYPE",
                                            123,
                                            64,
                                            33558}};
}  // namespace

class LoadHostDataUtest : public testing::Test
{
   protected:
    void SetUp() override
    {
        DataInventory::GetInstance().Reset();

        auto ptr = std::make_shared<std::map<TaskId, std::vector<DeviceTask>>>();
        dataInventory_.Inject(std::move(ptr));
        EXPECT_TRUE(File::CreateDir(HOST_PATH));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({HOST_PATH, "sqlite"})));
    }

    void CreateHostData()
    {
        GEInfoDB geInfoDb;
        std::string geInfoDbName = "TaskInfo";
        CreateDB(geInfoDb, geInfoDbName, GEDB_PATH, DATA_A);

        RuntimeDB runtimeDb;
        std::string runtimeDbName = "HostTask";
        CreateDB(runtimeDb, runtimeDbName, RUNDB_PATH, DATA_B);

        HCCLDB hcclDb;
        std::string hcclDbName = "HCCLTask";
        CreateDB(hcclDb, hcclDbName, HCCLDB_PATH, DATA_HCCL_TASK);

        std::string hcclOpName = "HCCLOP";
        CreateDB(hcclDb, hcclOpName, HCCLDB_PATH, DATA_HCCL_OP);
    }

    void TearDown() override { File::RemoveDir(HOST_PATH, 0); }

    template <typename T>
    void CreateDB(Database db, const std::string& tableName, const std::string& dpPath, T data)
    {
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dpPath);
        auto cols = db.GetTableCols(tableName);
        EXPECT_TRUE(dbRunner->CreateTable(tableName, cols));
        EXPECT_TRUE(dbRunner->InsertData(tableName, data));
    }

    void DropTable(const std::string& dpPath, const std::string& tableName) const
    {
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dpPath);
        EXPECT_TRUE(dbRunner->DropTable(tableName));
    }

    static std::map<TaskId, std::vector<DeviceTask>> GenerateDeviceTask()
    {
        std::map<TaskId, std::vector<DeviceTask>> deviceTask;
        auto& res1 = deviceTask[{1, 1, 1, 1}];
        res1.emplace_back();
        res1.back().taskStart = START_TIME;
        auto& res2 = deviceTask[{1, 1, 2, 1}];
        res2.emplace_back();
        res2.back().taskStart = END_TIME;
        return deviceTask;
    }

   protected:
    DataInventory& dataInventory_ = DataInventory::GetInstance();
};

TEST_F(LoadHostDataUtest, InjectDataReturnSuccess)
{
    DeviceContext deviceContext;
    deviceContext.deviceContextInfo.deviceFilePath = HOST_PATH;

    auto ptr = std::make_shared<std::map<TaskId, std::vector<DeviceTask>>>();
    dataInventory_.Inject(std::move(ptr), deviceContext.GetDeviceId());
    CreateHostData();
    std::vector<uint32_t> expectBlockNum{32, 32};
    auto deviceTask = GenerateDeviceTask();
    auto deviceTaskS = dataInventory_.GetCopy<std::map<TaskId, std::vector<Domain::DeviceTask>>>(deviceContext.GetDeviceId());
    deviceTaskS->swap(deviceTask);
    dataInventory_.Replace(std::move(deviceTaskS), deviceContext.GetDeviceId());
    LoadHostData loadHostData;
    ASSERT_EQ(ANALYSIS_OK, loadHostData.Run(deviceContext));
    // LoadHostData 以克隆写回新对象，断言需从清单重新取只读视图
    auto deviceTaskResult = dataInventory_.GetPtr<std::map<TaskId, std::vector<Domain::DeviceTask>>>(deviceContext.GetDeviceId());
    ASSERT_EQ(deviceTaskResult->at({1, 1, 1, 1})[0].blockNum, expectBlockNum[0]);
    ASSERT_EQ(deviceTaskResult->at({1, 1, 2, 1})[0].blockNum, expectBlockNum[1]);
}

TEST_F(LoadHostDataUtest, InjectDataReturnSuccessForChipV6)
{
    DeviceContext deviceContext;
    deviceContext.deviceContextInfo.deviceInfo.deviceId = 1;
    deviceContext.deviceContextInfo.deviceInfo.chipID = CHIP_V6_1_0;
    deviceContext.deviceContextInfo.deviceFilePath = HOST_PATH;
    auto ptr = std::make_shared<std::map<TaskId, std::vector<DeviceTask>>>();
    dataInventory_.Inject(std::move(ptr), deviceContext.GetDeviceId());
    CreateHostData();
    ASSERT_TRUE(DBRunner(GEDB_PATH).UpdateData("UPDATE TaskInfo SET device_id = 1, mix_block_num = 16"));
    auto deviceTaskS = dataInventory_.GetCopy<std::map<TaskId, std::vector<Domain::DeviceTask>>>(deviceContext.GetDeviceId());
    // chipV6 只按 taskId 匹配：同一 taskId 在不同 streamId 下的节点、同一节点的多个 task 都要被写入
    (*deviceTaskS)[{1, 1, 1, 1, 1}].emplace_back();
    auto& sameTaskIdVec = (*deviceTaskS)[{2, 1, 2, 1, 1}];
    sameTaskIdVec.emplace_back();
    sameTaskIdVec.emplace_back();
    (*deviceTaskS)[{1, 1, 2, 1, 1}].emplace_back();
    dataInventory_.Replace(std::move(deviceTaskS), deviceContext.GetDeviceId());





    LoadHostData loadHostData;
    ASSERT_EQ(ANALYSIS_OK, loadHostData.Run(deviceContext));

    auto deviceTaskResult = dataInventory_.GetPtr<std::map<TaskId, std::vector<Domain::DeviceTask>>>(deviceContext.GetDeviceId());
    ASSERT_EQ(1u, deviceTaskResult->at({1, 1, 1, 1, 1}).size());
    ASSERT_EQ(2u, deviceTaskResult->at({2, 1, 2, 1, 1}).size());
    ASSERT_EQ(1u, deviceTaskResult->at({1, 1, 2, 1, 1}).size());
    for (const auto& entry : *deviceTaskResult)
    {
        for (const auto& task : entry.second)
        {
            EXPECT_EQ(32u, task.blockNum);
            EXPECT_EQ(16u, task.mixBlockNum);
        }
    }
}

TEST_F(LoadHostDataUtest, ReturnOKWhenTaskInfoNotMatchDeviceTaskForChipV6)
{
    DeviceContext deviceContext;
    deviceContext.deviceContextInfo.deviceInfo.chipID = CHIP_V6_1_0;
    deviceContext.deviceContextInfo.deviceFilePath = HOST_PATH;

    auto ptr = std::make_shared<std::map<TaskId, std::vector<DeviceTask>>>();
    dataInventory_.Inject(std::move(ptr), deviceContext.GetDeviceId());
    CreateHostData();
    auto deviceTaskS = dataInventory_.GetCopy<std::map<TaskId, std::vector<Domain::DeviceTask>>>(deviceContext.GetDeviceId());
    // map 中的 taskId 与 TaskInfo 无交集，应正常返回且不改写 blockNum
    (*deviceTaskS)[{1, 1, 999, 1}].emplace_back();
    dataInventory_.Replace(std::move(deviceTaskS), deviceContext.GetDeviceId());

    LoadHostData loadHostData;
    ASSERT_EQ(ANALYSIS_OK, loadHostData.Run(deviceContext));

    auto deviceTaskResult = dataInventory_.GetPtr<std::map<TaskId, std::vector<Domain::DeviceTask>>>(deviceContext.GetDeviceId());
    ASSERT_EQ(1u, deviceTaskResult->at({1, 1, 999, 1}).size());
    EXPECT_EQ(0u, deviceTaskResult->at({1, 1, 999, 1})[0].blockNum);
    EXPECT_EQ(0u, deviceTaskResult->at({1, 1, 999, 1})[0].mixBlockNum);
}

TEST_F(LoadHostDataUtest, ReturnOKWhenWithOutDeviceTask)
{
    DeviceContext deviceContext;
    deviceContext.deviceContextInfo.deviceFilePath = HOST_PATH;

    CreateHostData();
    auto deviceTaskS = dataInventory_.GetPtr<std::map<TaskId, std::vector<Domain::DeviceTask>>>(deviceContext.GetDeviceId());
    LoadHostData loadHostData;
    ASSERT_EQ(ANALYSIS_OK, loadHostData.Run(deviceContext));
}

TEST_F(LoadHostDataUtest, ReturnOKWhenTaskInfo)
{
    DeviceContext deviceContext;
    deviceContext.deviceContextInfo.deviceFilePath = HOST_PATH;

    GEInfoDB geInfoDb;
    std::string geInfoDbName = "TaskInfo";
    CreateDB(geInfoDb, geInfoDbName, GEDB_PATH, DATA_A);
    auto ptr = std::make_shared<std::map<TaskId, std::vector<DeviceTask>>>();
    dataInventory_.Inject(std::move(ptr), deviceContext.GetDeviceId());

    auto deviceTaskS = dataInventory_.GetPtr<std::map<TaskId, std::vector<Domain::DeviceTask>>>(deviceContext.GetDeviceId());
    LoadHostData loadHostData;

    ASSERT_EQ(ANALYSIS_OK, loadHostData.Run(deviceContext));
}

TEST_F(LoadHostDataUtest, ReturnOKWhenHcclOpAndHcclTask)
{
    HCCLDB hcclDb;
    std::string hcclOpDbName = "HCCLOP";
    std::string hcclTaskDbName = "HCCLTask";
    CreateDB(hcclDb, hcclOpDbName, RUNDB_PATH, DATA_HCCL_OP);
    CreateDB(hcclDb, hcclTaskDbName, RUNDB_PATH, DATA_HCCL_TASK);
    DeviceContext deviceContext;
    deviceContext.deviceContextInfo.deviceFilePath = HOST_PATH;
    LoadHostData loadHostData;

    ASSERT_EQ(ANALYSIS_OK, loadHostData.Run(deviceContext));
}

TEST_F(LoadHostDataUtest, ReturnOKWhenWithoutHostTask)
{
    DeviceContext deviceContext;
    deviceContext.deviceContextInfo.deviceFilePath = HOST_PATH;

    RuntimeDB runtimeDb;
    std::string runtimeDbName = "HostTask";
    CreateDB(runtimeDb, runtimeDbName, RUNDB_PATH, DATA_B);
    auto ptr = std::make_shared<std::map<TaskId, std::vector<DeviceTask>>>();
    dataInventory_.Inject(std::move(ptr), deviceContext.GetDeviceId());

    auto deviceTaskS = dataInventory_.GetPtr<std::map<TaskId, std::vector<Domain::DeviceTask>>>(deviceContext.GetDeviceId());
    LoadHostData loadHostData;

    ASSERT_EQ(ANALYSIS_OK, loadHostData.Run(deviceContext));
}

TEST_F(LoadHostDataUtest, ReturnOKWhenNoTable)
{
    RuntimeDB runtimeDb;
    std::string runtimeDbName = "HostTask";
    CreateDB(runtimeDb, runtimeDbName, RUNDB_PATH, DATA_B);
    DropTable(RUNDB_PATH, runtimeDbName);
    DeviceContext deviceContext;
    deviceContext.deviceContextInfo.deviceFilePath = HOST_PATH;
    LoadHostData loadHostData;

    ASSERT_EQ(ANALYSIS_OK, loadHostData.Run(deviceContext));
}

TEST_F(LoadHostDataUtest, TestProcessEntryReadHostRuntimeSuccess)
{
    DeviceContext deviceContext;
    deviceContext.deviceContextInfo.deviceInfo.chipID = 15;
    deviceContext.deviceContextInfo.deviceFilePath = HOST_PATH;

    CreateHostData();
    auto deviceTaskS = dataInventory_.GetPtr<std::map<TaskId, std::vector<Domain::DeviceTask>>>(deviceContext.GetDeviceId());
    LoadHostData loadHostData;
    loadHostData.ProcessEntry(deviceContext);
    auto streamInfo_ = dataInventory_.GetPtr<HostStreamInfo>();
    ASSERT_EQ(1u, streamInfo_->streamIdMap.size());
}
}  // namespace Analysis
