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
#include <tuple>
#include <utility>
#include <vector>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/data_process/ai_task/host_task_processor.h"
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "analysis/csrc/infrastructure/db/include/database.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"

using namespace Analysis::Domain;
using namespace Analysis::Utils;
using namespace Analysis::Common;
using namespace Analysis::Infra;

namespace
{
const int DEPTH = 0;
const std::string HOST_TASK_PATH = "./host_task";
const std::string DB_SUFFIX = "runtime.db";
const std::string TABLE_NAME = "HostTask";

// HostTask 表建表/插入列序：model_id, request_id, stream_id, task_id, context_ids, batch_id,
// task_type, kernel_name, device_id, timestamp, connection_id, thread_id
// 读方 SQL 列序：stream_id, request_id, batch_id, task_id, context_ids, model_id, task_type,
// kernel_name, connection_id, device_id（与落库列序不同，故样本必须按读方列序注入）
using HostTaskDbFormat = std::vector<std::tuple<uint32_t, int32_t, uint32_t, uint32_t, std::string, uint32_t,
                                                std::string, std::string, uint16_t, double, int64_t, double>>;

// 每行使用互不相同的 TaskId（streamId, batchId, taskId, contextId），输出顺序由 map 键排序决定，
// 从而不依赖 SQLite 无 ORDER BY 时的扫描顺序。
const HostTaskDbFormat DATA{{1, 0, 100, 1, "2", 0, "ffts", "kernel_a", 0, 1701069400000.0, 5, 0},
                            {1, 7, 100, 4, "2", 0, "ffts", "kernel_b", 0, 1701069400001.0, 5, 0},
                            {2, 0, 200, 2, "3", 1, "aicpu", "kernel_c", 0, 1701069400002.0, -1, 0}};

// 落库行 -> 数据中心交接结构体（按读方 SQL 列序，与 DB 路径拿到完全相同的输入）
std::vector<HostRuntimeTaskRow> ToHostRuntimeSamples()
{
    std::vector<HostRuntimeTaskRow> samples;
    samples.reserve(DATA.size());
    for (const auto &row : DATA)
    {
        HostRuntimeTaskRow sample;
        sample.streamId = std::get<2>(row);
        sample.requestId = std::get<1>(row);
        sample.batchId = std::get<5>(row);
        sample.taskId = std::get<3>(row);
        sample.contextIds = std::get<4>(row);
        sample.modelId = std::get<0>(row);
        sample.taskType = std::get<6>(row);
        sample.kernelName = std::get<7>(row);
        sample.connectionId = std::get<10>(row);
        sample.deviceId = std::get<8>(row);
        samples.emplace_back(std::move(sample));
    }
    return samples;
}
}  // namespace

class HostTaskProcessorUTest : public testing::Test
{
   protected:
    static void SetUpTestCase()
    {
        GlobalMockObject::verify();
        if (File::Check(HOST_TASK_PATH))
        {
            File::RemoveDir(HOST_TASK_PATH, DEPTH);
        }
        EXPECT_TRUE(File::CreateDir(HOST_TASK_PATH));
    }

    static void TearDownTestCase()
    {
        EXPECT_TRUE(File::RemoveDir(HOST_TASK_PATH, DEPTH));
        GlobalMockObject::verify();
    }

    static bool CreateHostTaskDB(const std::string &dbPath)
    {
        std::shared_ptr<RuntimeDB> database;
        MAKE_SHARED0_RETURN_VALUE(database, RuntimeDB, false);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VALUE(dbRunner, DBRunner, false, dbPath);
        EXPECT_TRUE(dbRunner->CreateTable(TABLE_NAME, database->GetTableCols(TABLE_NAME)));
        EXPECT_TRUE(dbRunner->InsertData(TABLE_NAME, DATA));
        return true;
    }
};

// P0：数据中心命中路径与中间库回退路径的输出必须逐字段一致
TEST_F(HostTaskProcessorUTest, InventoryHitMatchesDbPath)
{
    DataInventory::GetInstance().Reset();
    const std::string profPath = File::PathJoin({HOST_TASK_PATH, "PROF_inventory_hit"});
    const std::string hostPath = File::PathJoin({profPath, HOST});
    const std::string sqlitePath = File::PathJoin({hostPath, SQLITE});
    const std::string dbPath = File::PathJoin({sqlitePath, DB_SUFFIX});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(hostPath));
    ASSERT_TRUE(File::CreateDir(sqlitePath));
    ASSERT_TRUE(CreateHostTaskDB(dbPath));

    // 1) 中间库回退路径基线
    HostTaskProcessor dbProcessor(profPath);
    DataInventory& dbInventory = DataInventory::GetInstance();
    dbInventory.Reset();
    ASSERT_TRUE(dbProcessor.Run(PROCESSOR_HOST_TASK));
    const auto dbData = dbInventory.GetPtr<std::vector<HostTask>>(HOST_ID);
    ASSERT_NE(nullptr, dbData);
    // 先硬断言基线条数，避免「两条路径都为空」时比较失去意义
    ASSERT_EQ(DATA.size(), dbData->size());

    // 2) 数据中心命中路径：删掉中间库目录后注入与中间库完全同内容的样本
    ASSERT_TRUE(File::RemoveDir(sqlitePath, DEPTH));
    ASSERT_FALSE(File::Exist(dbPath));
    auto samples = std::make_shared<std::vector<HostRuntimeTaskRow>>(ToHostRuntimeSamples());
    DataInventory& dcInventory = DataInventory::GetInstance();
    dcInventory.Reset();
    ASSERT_TRUE(dcInventory.Inject(std::move(samples), HOST_ID));
    HostTaskProcessor dcProcessor(profPath);
    ASSERT_TRUE(dcProcessor.Run(PROCESSOR_HOST_TASK));
    const auto dcData = dcInventory.GetPtr<std::vector<HostTask>>(HOST_ID);
    ASSERT_NE(nullptr, dcData);

    ASSERT_EQ(dbData->size(), dcData->size());
    for (std::size_t i = 0; i < dbData->size(); ++i)
    {
        const auto &expected = dbData->at(i);
        const auto &actual = dcData->at(i);
        EXPECT_EQ(expected.taskId, actual.taskId);
        EXPECT_EQ(expected.batchId, actual.batchId);
        EXPECT_EQ(expected.deviceId, actual.deviceId);
        EXPECT_EQ(expected.requestId, actual.requestId);
        EXPECT_EQ(expected.streamId, actual.streamId);
        EXPECT_EQ(expected.contextId, actual.contextId);
        EXPECT_EQ(expected.connectionId, actual.connectionId);
        EXPECT_EQ(expected.modelId, actual.modelId);
        EXPECT_EQ(expected.threadId, actual.threadId);
        EXPECT_EQ(expected.taskTypeStr, actual.taskTypeStr);
        EXPECT_EQ(expected.kernelNameStr, actual.kernelNameStr);
    }
    EXPECT_TRUE(File::RemoveDir(profPath, DEPTH));
}

// P1：注入命中后即使中间库文件不存在，Run 仍应成功且输出非空（证明没有依赖 DB）
TEST_F(HostTaskProcessorUTest, InventoryHitOmitsDbRead)
{
    DataInventory::GetInstance().Reset();
    const std::string profPath = File::PathJoin({HOST_TASK_PATH, "PROF_inventory_hit_no_db"});
    ASSERT_TRUE(File::CreateDir(profPath));
    // 故意不建 host/sqlite/runtime.db
    const std::string dbPath = File::PathJoin({profPath, HOST, SQLITE, DB_SUFFIX});
    ASSERT_FALSE(File::Exist(dbPath));

    auto samples = std::make_shared<std::vector<HostRuntimeTaskRow>>(ToHostRuntimeSamples());
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(inventory.Inject(std::move(samples), HOST_ID));

    HostTaskProcessor processor(profPath);
    EXPECT_TRUE(processor.Run(PROCESSOR_HOST_TASK));
    const auto res = inventory.GetPtr<std::vector<HostTask>>(HOST_ID);
    ASSERT_NE(nullptr, res);
    EXPECT_EQ(DATA.size(), res->size());
    EXPECT_TRUE(File::RemoveDir(profPath, DEPTH));
}
