/* -------------------------------------------------------------------------
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This file is part of the MindStudio project.
 *
 * MindStudio is licensed under Mulan PSL v2.
 * You can use this software according to the terms and conditions of the Mulan PSL v2.
 * You may obtain a copy of Mulan PSL v2 at:
 *
 *    http://license.coscl.org.cn/MulanPSL2
 *
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
 * EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
 * MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
 * See the Mulan PSL v2 for more details.
 * -------------------------------------------------------------------------*/

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include "analysis/csrc/domain/data_process/system/soc_pmu_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_soc_pmu.h"
#include "analysis/csrc/infrastructure/db/include/database.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/utils/file.h"

namespace Analysis
{
namespace Domain
{
namespace
{
using SummaryRow = std::tuple<uint32_t, uint32_t, double, double>;
using OpRow = std::tuple<std::string, uint32_t, uint32_t, uint16_t>;
constexpr uint32_t WIDE_TASK_ID = 0xf1234567U;

class SocPmuProcessorUTest : public testing::Test
{
   protected:
    const std::string root = "./soc_pmu_processor_utest";

    void SetUp() override
    {
        Infra::DataInventory::GetInstance().Reset();

        ASSERT_TRUE(Utils::File::CreateDir(root));
        ASSERT_TRUE(Utils::File::CreateDir(root + "/device_0"));
        ASSERT_TRUE(Utils::File::CreateDir(root + "/device_0/sqlite"));
        ASSERT_TRUE(Utils::File::CreateDir(root + "/host"));
        ASSERT_TRUE(Utils::File::CreateDir(root + "/host/sqlite"));
    }

    void TearDown() override { EXPECT_TRUE(Utils::File::RemoveDir(root, 0)); }

    bool WriteSummary(const std::string &device, const std::vector<SummaryRow> &rows)
    {
        Infra::DBRunner db(root + "/" + device + "/sqlite/soc_pmu.db");
        const Infra::TableColumns columns{{"stream_id", Infra::SQL_NUMERIC_TYPE},
                                          {"task_id", Infra::SQL_NUMERIC_TYPE},
                                          {"hit_rate", Infra::SQL_NUMERIC_TYPE},
                                          {"miss_rate", Infra::SQL_NUMERIC_TYPE}};
        return db.CreateTable("SocPmuSummary", columns) && (rows.empty() || db.InsertData("SocPmuSummary", rows));
    }

    bool WriteOps(const std::string &scope, const std::vector<OpRow> &rows)
    {
        Infra::DBRunner db(root + "/" + scope + "/sqlite/ge_info.db");
        const Infra::TableColumns columns{{"op_name", Infra::SQL_TEXT_TYPE},
                                          {"task_id", Infra::SQL_NUMERIC_TYPE},
                                          {"stream_id", Infra::SQL_NUMERIC_TYPE},
                                          {"device_id", Infra::SQL_NUMERIC_TYPE}};
        return db.CreateTable("TaskInfo", columns) && db.InsertData("TaskInfo", rows);
    }

    void ExpectRows(const std::vector<std::vector<std::string>> &rows, bool hasNames)
    {
        SocPmuProcessor processor(root);
        Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
        inventory.Reset();
        ASSERT_TRUE(processor.Run(Application::PROCESSOR_NAME_SOC_PMU));
        const auto data = inventory.GetPtr<std::vector<SocPmuSummaryData>>();
        ASSERT_NE(nullptr, data);
        ASSERT_EQ(1U, data->size());
        EXPECT_EQ(0U, data->front().deviceId);
        EXPECT_EQ(hasNames, data->front().hasOpName);
        EXPECT_EQ(rows, data->front().rows);
    }

    void ExpectNoData()
    {
        SocPmuProcessor processor(root);
        Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
        inventory.Reset();
        EXPECT_TRUE(processor.Run(Application::PROCESSOR_NAME_SOC_PMU));
        EXPECT_EQ(nullptr, inventory.GetPtr<std::vector<SocPmuSummaryData>>());
    }
};

TEST_F(SocPmuProcessorUTest, PreservesWideTaskIdRatesAndIntegerZeroWithoutOpNames)
{
    ASSERT_TRUE(WriteSummary("device_0", {{11, WIDE_TASK_ID, 0.8, 0.2}, {3, 4, 0.0, 0.0}}));
    const std::vector<std::vector<std::string>> expected{{"11", "4045620583", "0.8", "0.2"}, {"3", "4", "0", "0"}};
    ASSERT_NO_FATAL_FAILURE(ExpectRows(expected, false));
}

TEST_F(SocPmuProcessorUTest, DeviceOpNamesOverrideHostAndLastMatchingRowWins)
{
    ASSERT_TRUE(WriteSummary("device_0", {{11, WIDE_TASK_ID, 0.8, 0.2}, {3, 4, 0.0, 0.0}}));
    ASSERT_TRUE(WriteOps("device_0", {{"old", WIDE_TASK_ID, 11, 0}, {"MatMul", WIDE_TASK_ID, 11, 0}}));
    ASSERT_TRUE(WriteOps("host", {{"host_op", WIDE_TASK_ID, 11, 0}, {"host_only", 4, 3, 0}}));
    const std::vector<std::vector<std::string>> expected{{"11", "4045620583", "0.8", "0.2", "MatMul"},
                                                         {"3", "4", "0", "0", "N/A"}};
    ASSERT_NO_FATAL_FAILURE(ExpectRows(expected, true));
}

TEST_F(SocPmuProcessorUTest, HostOpNamesAreFilteredByDeviceId)
{
    ASSERT_TRUE(WriteSummary("device_0", {{11, WIDE_TASK_ID, 0.8, 0.2}, {3, 4, 0.0, 0.0}}));
    ASSERT_TRUE(WriteOps(
        "host", {{"MatMul", WIDE_TASK_ID, 11, 0}, {"other_device", WIDE_TASK_ID, 11, 1}, {"other_task", 4, 3, 1}}));
    const std::vector<std::vector<std::string>> expected{{"11", "4045620583", "0.8", "0.2", "MatMul"},
                                                         {"3", "4", "0", "0", "N/A"}};
    ASSERT_NO_FATAL_FAILURE(ExpectRows(expected, true));
}

TEST_F(SocPmuProcessorUTest, KeepsRowsAndOpNamesSeparatedAcrossDevices)
{
    ASSERT_TRUE(Utils::File::CreateDir(root + "/device_1"));
    ASSERT_TRUE(Utils::File::CreateDir(root + "/device_1/sqlite"));
    ASSERT_TRUE(WriteSummary("device_0", {{1, 2, 0.8, 0.2}}));
    ASSERT_TRUE(WriteSummary("device_1", {{1, 2, 0.6, 0.4}}));
    ASSERT_TRUE(WriteOps("host", {{"device_zero", 2, 1, 0}, {"device_one", 2, 1, 1}}));
    SocPmuProcessor processor(root);
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(processor.Run(Application::PROCESSOR_NAME_SOC_PMU));
    const auto data = inventory.GetPtr<std::vector<SocPmuSummaryData>>();
    ASSERT_NE(nullptr, data);
    ASSERT_EQ(2U, data->size());
    for (const auto &device : *data)
    {
        ASSERT_LE(device.deviceId, 1U);
        EXPECT_TRUE(device.hasOpName);
        const std::vector<std::vector<std::string>> expected =
            device.deviceId == 0 ? std::vector<std::vector<std::string>>{{"1", "2", "0.8", "0.2", "device_zero"}}
                                 : std::vector<std::vector<std::string>>{{"1", "2", "0.6", "0.4", "device_one"}};
        EXPECT_EQ(expected, device.rows);
    }
    EXPECT_NE(data->at(0).deviceId, data->at(1).deviceId);
}

TEST_F(SocPmuProcessorUTest, MissingDatabaseSkipsWithoutInjectingData) { ASSERT_NO_FATAL_FAILURE(ExpectNoData()); }

TEST_F(SocPmuProcessorUTest, MissingSummaryTableSkipsWithoutInjectingData)
{
    Infra::DBRunner db(root + "/device_0/sqlite/soc_pmu.db");
    const Infra::TableColumns columns{{"task_id", Infra::SQL_NUMERIC_TYPE}};
    ASSERT_TRUE(db.CreateTable("SocPmu", columns));
    ASSERT_NO_FATAL_FAILURE(ExpectNoData());
}

TEST_F(SocPmuProcessorUTest, EmptySummaryTableSkipsWithoutInjectingData)
{
    ASSERT_TRUE(WriteSummary("device_0", {}));
    ASSERT_NO_FATAL_FAILURE(ExpectNoData());
}

TEST_F(SocPmuProcessorUTest, InvalidSummarySchemaFailsWithoutInjectingData)
{
    Infra::DBRunner db(root + "/device_0/sqlite/soc_pmu.db");
    const Infra::TableColumns columns{{"stream_id", Infra::SQL_NUMERIC_TYPE},
                                      {"task_id", Infra::SQL_NUMERIC_TYPE},
                                      {"hit_rate", Infra::SQL_NUMERIC_TYPE}};
    ASSERT_TRUE(db.CreateTable("SocPmuSummary", columns));
    SocPmuProcessor processor(root);
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    EXPECT_FALSE(processor.Run(Application::PROCESSOR_NAME_SOC_PMU));
    EXPECT_EQ(nullptr, inventory.GetPtr<std::vector<SocPmuSummaryData>>());
}

// inventory 命中（SocPmuSummaryRow）与 DB 回退路径产出的 summary 行应一致。
TEST_F(SocPmuProcessorUTest, InventoryHitMatchesDbPath)
{
    ASSERT_TRUE(WriteSummary("device_0", {{11, WIDE_TASK_ID, 0.8, 0.2}, {3, 4, 0.0, 0.0}}));
    const std::vector<std::vector<std::string>> expected{{"11", "4045620583", "0.8", "0.2"}, {"3", "4", "0", "0"}};
    SocPmuProcessor processor(root);
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(processor.Run(Application::PROCESSOR_NAME_SOC_PMU));
    const auto dbData = inventory.GetPtr<std::vector<SocPmuSummaryData>>();
    ASSERT_NE(dbData, nullptr);
    ASSERT_EQ(dbData->size(), 1U);
    EXPECT_EQ(expected, dbData->front().rows);
    EXPECT_FALSE(dbData->front().hasOpName);

    inventory.Reset();
    auto rows = std::make_shared<std::vector<SocPmuSummaryRow>>();
    SocPmuSummaryRow first;
    first.taskType = 0;
    first.streamId = 11;
    first.taskId = WIDE_TASK_ID;
    first.hitRate = 0.8;
    first.missRate = 0.2;
    rows->push_back(first);
    SocPmuSummaryRow second;
    second.taskType = 0;
    second.streamId = 3;
    second.taskId = 4;
    second.hitRate = 0.0;
    second.missRate = 0.0;
    rows->push_back(second);
    ASSERT_TRUE(inventory.Inject(std::move(rows), 0));

    ASSERT_TRUE(processor.Run(Application::PROCESSOR_NAME_SOC_PMU));
    const auto invData = inventory.GetPtr<std::vector<SocPmuSummaryData>>();
    ASSERT_NE(invData, nullptr);
    ASSERT_EQ(invData->size(), 1U);
    EXPECT_EQ(invData->front().deviceId, dbData->front().deviceId);
    EXPECT_EQ(invData->front().hasOpName, dbData->front().hasOpName);
    EXPECT_EQ(invData->front().rows, expected);
}
}  // namespace
}  // namespace Domain
}  // namespace Analysis
