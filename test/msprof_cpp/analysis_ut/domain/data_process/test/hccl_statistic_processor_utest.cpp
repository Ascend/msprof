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
#include "analysis/csrc/domain//data_process/ai_task/hccl_statistic_processor.h"
#include "analysis/csrc/domain/services/association/calculator/hccl/include/hccl_calculator.h"
#include "analysis/csrc/domain/services/association/calculator/hccl/include/kfc_calculator.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "analysis/csrc/infrastructure/db/include/database.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"
#include "reserve_mock_utils.h"

using namespace Analysis::Domain;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Application;
using namespace Analysis::Test;
using namespace Analysis::Common;
using namespace Analysis;
using ProcessedFormat = std::vector<HcclStatisticData>;

const std::string BASE_PATH = "./hccl_statistic";
const std::string DEVICE_SUFFIX = "device_0";
const std::string SQLITE_SUFFIX = "sqlite";
const std::string PROF_PATH_A = File::PathJoin({BASE_PATH, "PROF_0"});
const std::string PROF_PATH_B = File::PathJoin({BASE_PATH, "PROF_1"});
const std::string DB_SUFFIX = "hccl_single_device.db";
const std::string TABLE_NAME = "HcclOpReport";
const std::set<std::string> PROF_PATHS = {PROF_PATH_A, PROF_PATH_B};

const OriHcclDataFormat HCCL_DATA = {{"hcom_allReduce_", "842", 1227513040, 13420, 1457853.966746, 483539540},
                                     {"hcom_allGather_", "15969", 15251797640, 29880, 955087.835181, 8417640},
                                     {"hcom_broadcast_", "801", 109981840, 52120, 137305.667915, 2484120},
                                     {"hcom_reduceScatter_", "13480", 14584244120, 1000920, 1081917.219585, 1763860}};

class HcclStatisticProcessorUTest : public testing::Test
{
   protected:
    virtual void SetUp()
    {
        DataInventory::GetInstance().Reset();

        if (File::Check(BASE_PATH))
        {
            File::RemoveDir(BASE_PATH, 0);
        }
        EXPECT_TRUE(File::CreateDir(BASE_PATH));
        EXPECT_TRUE(File::CreateDir(PROF_PATH_A));
        EXPECT_TRUE(File::CreateDir(PROF_PATH_B));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_B, DEVICE_SUFFIX})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE_SUFFIX})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_B, DEVICE_SUFFIX, SQLITE_SUFFIX})));
        CreateHcclMetricData(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE_SUFFIX, DB_SUFFIX}), HCCL_DATA);
        CreateHcclMetricData(File::PathJoin({PROF_PATH_B, DEVICE_SUFFIX, SQLITE_SUFFIX, DB_SUFFIX}), HCCL_DATA);
        MOCKER_CPP(&Analysis::Domain::Environment::Context::IsLevel0).stubs().will(returnValue(false));
    }
    virtual void TearDown()
    {
        GlobalMockObject::verify();
        EXPECT_TRUE(File::RemoveDir(BASE_PATH, 0));
    }
    static void CreateHcclMetricData(const std::string &dbPath, OriHcclDataFormat data)
    {
        std::shared_ptr<HCCLSingleDeviceDB> database;
        MAKE_SHARED0_RETURN_VOID(database, HCCLSingleDeviceDB);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dbPath);
        auto cols = database->GetTableCols(TABLE_NAME);
        dbRunner->CreateTable(TABLE_NAME, cols);
        dbRunner->InsertData(TABLE_NAME, data);
    }
};

TEST_F(HcclStatisticProcessorUTest, TestRunShouldReturnTrueWhenProcessorRunSuccess)
{
    for (auto path : PROF_PATHS)
    {
        auto processor = HcclStatisticProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        EXPECT_TRUE(processor.Run(PROCESSOR_NAME_COMM_STATISTIC));
    }
}

TEST_F(HcclStatisticProcessorUTest, TestRunShouldReturnTrueWhenSourceTableNotExist)
{
    auto dbPath = File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE_SUFFIX, DB_SUFFIX});
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED0_NO_OPERATION(dbRunner, DBRunner, dbPath);
    dbRunner->DropTable(TABLE_NAME);
    dbPath = File::PathJoin({PROF_PATH_B, DEVICE_SUFFIX, SQLITE_SUFFIX, DB_SUFFIX});
    MAKE_SHARED0_NO_OPERATION(dbRunner, DBRunner, dbPath);
    dbRunner->DropTable(TABLE_NAME);
    for (auto path : PROF_PATHS)
    {
        auto processor = HcclStatisticProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        EXPECT_TRUE(processor.Run(PROCESSOR_NAME_COMM_STATISTIC));
    }
}

TEST_F(HcclStatisticProcessorUTest, TestRunShouldReturnFalseWhenCheckPathFailed)
{
    MOCKER_CPP(&Analysis::Utils::File::Check).stubs().will(returnValue(false));
    for (auto path : PROF_PATHS)
    {
        auto processor = HcclStatisticProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        EXPECT_FALSE(processor.Run(PROCESSOR_NAME_COMM_STATISTIC));
    }
    MOCKER_CPP(&Analysis::Utils::File::Check).reset();
}

TEST_F(HcclStatisticProcessorUTest, TestRunShouldReturnTrueWhenNoDb)
{
    std::vector<std::string> deviceList = {File::PathJoin({BASE_PATH, "test", "device_1"})};
    MOCKER_CPP(&Utils::File::GetFilesWithPrefix).stubs().will(returnValue(deviceList));
    auto processor = HcclStatisticProcessor({File::PathJoin({BASE_PATH, "test"})});
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_COMM_STATISTIC));
    MOCKER_CPP(&Utils::File::GetFilesWithPrefix).reset();
}

TEST_F(HcclStatisticProcessorUTest, TestRunShouldReturnFalseWhenReserveFailed)
{
    StubReserveFailureForVector<ProcessedFormat>();
    for (auto path : PROF_PATHS)
    {
        auto processor = HcclStatisticProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        EXPECT_FALSE(processor.Run(PROCESSOR_NAME_COMM_STATISTIC));
    }
    ResetReserveFailureForVector<ProcessedFormat>();
}

TEST_F(HcclStatisticProcessorUTest, TestRunShouldReturnFalseWhenConstructDBRunnerFailed)
{
    MOCKER_CPP(&DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    for (auto path : PROF_PATHS)
    {
        auto processor = HcclStatisticProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        EXPECT_FALSE(processor.Run(PROCESSOR_NAME_COMM_STATISTIC));
    }
    MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();
}

TEST_F(HcclStatisticProcessorUTest, TestRunShouldReturnFalseWhenGetDeviceIdByDevicePathFailed)
{
    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).stubs().will(returnValue(static_cast<uint16_t>(INVALID_DEVICE_ID)));
    for (auto path : PROF_PATHS)
    {
        auto processor = HcclStatisticProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        EXPECT_FALSE(processor.Run(PROCESSOR_NAME_COMM_STATISTIC));
    }
    MOCKER_CPP(&Utils::GetDeviceIdByDevicePath).reset();
}

TEST_F(HcclStatisticProcessorUTest, TestRunShouldConvertNanosecondFieldsToMicroseconds)
{
    auto processor = HcclStatisticProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_COMM_STATISTIC));
    auto res = dataInventory.GetPtr<std::vector<HcclStatisticData>>();
    ASSERT_NE(res, nullptr);
    ASSERT_EQ(res->size(), HCCL_DATA.size());

    // hccl_single_device.db 中的时间字段为 ns，处理器通过 SQL 的 "/1000.0 + round(3)" 换算成 us
    size_t matched = 0;
    for (const auto &data : *res)
    {
        EXPECT_EQ(data.deviceId, 0);
        if (data.opType == "hcom_allReduce_")
        {
            EXPECT_EQ(data.count, "842");
            EXPECT_NEAR(data.totalTime, 1227513.040, 1e-3);
            EXPECT_NEAR(data.min, 13.420, 1e-3);
            EXPECT_NEAR(data.avg, 1457.854, 1e-3);
            EXPECT_NEAR(data.max, 483539.540, 1e-3);
            ++matched;
        }
        else if (data.opType == "hcom_allGather_")
        {
            EXPECT_EQ(data.count, "15969");
            EXPECT_NEAR(data.totalTime, 15251797.640, 1e-3);
            EXPECT_NEAR(data.min, 29.880, 1e-3);
            EXPECT_NEAR(data.avg, 955.088, 1e-3);
            EXPECT_NEAR(data.max, 8417.640, 1e-3);
            ++matched;
        }
        else if (data.opType == "hcom_broadcast_")
        {
            EXPECT_EQ(data.count, "801");
            EXPECT_NEAR(data.totalTime, 109981.840, 1e-3);
            EXPECT_NEAR(data.min, 52.120, 1e-3);
            EXPECT_NEAR(data.avg, 137.306, 1e-3);
            EXPECT_NEAR(data.max, 2484.120, 1e-3);
            ++matched;
        }
        else if (data.opType == "hcom_reduceScatter_")
        {
            EXPECT_EQ(data.count, "13480");
            EXPECT_NEAR(data.totalTime, 14584244.120, 1e-3);
            EXPECT_NEAR(data.min, 1000.920, 1e-3);
            EXPECT_NEAR(data.avg, 1081.917, 1e-3);
            EXPECT_NEAR(data.max, 1763.860, 1e-3);
            ++matched;
        }
    }
    EXPECT_EQ(matched, HCCL_DATA.size());
}

TEST_F(HcclStatisticProcessorUTest, TestRunShouldComputeRatioAsPercentageAndSortByTotalTime)
{
    auto processor = HcclStatisticProcessor(PROF_PATH_A);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_COMM_STATISTIC));
    auto res = dataInventory.GetPtr<std::vector<HcclStatisticData>>();
    ASSERT_NE(res, nullptr);
    ASSERT_EQ(res->size(), 4UL);

    // 按 totalTime 降序：allGather > reduceScatter > allReduce > broadcast
    EXPECT_EQ((*res)[0].opType, "hcom_allGather_");
    EXPECT_EQ((*res)[1].opType, "hcom_reduceScatter_");
    EXPECT_EQ((*res)[2].opType, "hcom_allReduce_");
    EXPECT_EQ((*res)[3].opType, "hcom_broadcast_");
    for (size_t i = 1; i < res->size(); ++i)
    {
        EXPECT_GE((*res)[i - 1].totalTime, (*res)[i].totalTime);
    }

    // ratio 为占比百分数（totalTime * 100 / 总和），保留 3 位小数
    EXPECT_NEAR((*res)[0].ratio, 48.925, 1e-3);
    EXPECT_NEAR((*res)[1].ratio, 46.784, 1e-3);
    EXPECT_NEAR((*res)[2].ratio, 3.938, 1e-3);
    EXPECT_NEAR((*res)[3].ratio, 0.353, 1e-3);
    double ratioSum = 0.0;
    for (const auto &data : *res)
    {
        ratioSum += data.ratio;
    }
    EXPECT_NEAR(ratioSum, 100.0, 0.005);
}

TEST_F(HcclStatisticProcessorUTest, TestRunShouldReturnFalseWhenSaveToDataInventoryFailed)
{
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<HcclStatisticData>).stubs().will(returnValue(false));
    for (auto path : PROF_PATHS)
    {
        auto processor = HcclStatisticProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        EXPECT_FALSE(processor.Run(PROCESSOR_NAME_COMM_STATISTIC));
    }
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<HcclStatisticData>).reset();
}

namespace
{
const OriHcclDataFormat KFC_DATA = {{"kfc_db_op", "7", 7000, 100, 1000, 2000}};

void CreateKfcMetricData(const std::string& dbPath, const OriHcclDataFormat& data)
{
    std::shared_ptr<HCCLSingleDeviceDB> database;
    MAKE_SHARED0_RETURN_VOID(database, HCCLSingleDeviceDB);
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dbPath);
    auto cols = database->GetTableCols("KfcOpReport");
    dbRunner->CreateTable("KfcOpReport", cols);
    dbRunner->InsertData("KfcOpReport", data);
}
}  // namespace

// HCCL 数据来自 inventory（命中），KfcOpStatistics 未注入：只回退读 KfcOpReport，不读 HcclOpReport。
TEST_F(HcclStatisticProcessorUTest, InventoryHcclHitFallsBackOnlyKfcReportFromDb)
{
    CreateKfcMetricData(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE_SUFFIX, DB_SUFFIX}), KFC_DATA);

    auto hcclStats = std::make_shared<std::vector<HcclStatistics>>();
    HcclStatistics stat;
    stat.opType = "hccl_inventory_op";
    stat.count = 3;
    stat.totalTime = 3000.0;
    stat.min = 100.0;
    stat.max = 2000.0;
    stat.avg = 1000.0;
    hcclStats->push_back(stat);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    ASSERT_TRUE(dataInventory.Inject(std::move(hcclStats), 0));

    auto processor = HcclStatisticProcessor(PROF_PATH_A);
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_COMM_STATISTIC));
    auto res = dataInventory.GetPtr<std::vector<HcclStatisticData>>();
    ASSERT_NE(res, nullptr);
    ASSERT_EQ(res->size(), 2UL);
    bool hasHcclInventory = false;
    bool hasKfcDb = false;
    bool hasHcclDb = false;
    for (const auto& data : *res)
    {
        if (data.opType == "hccl_inventory_op")
        {
            hasHcclInventory = true;
            EXPECT_EQ(data.count, "3");
            EXPECT_NEAR(data.totalTime, 3.0, 1e-6);
        }
        if (data.opType == "kfc_db_op")
        {
            hasKfcDb = true;
            EXPECT_NEAR(data.totalTime, 7.0, 1e-6);
        }
        if (data.opType == "hcom_allReduce_")
        {
            hasHcclDb = true;
        }
    }
    EXPECT_TRUE(hasHcclInventory);
    EXPECT_TRUE(hasKfcDb);
    EXPECT_FALSE(hasHcclDb);
}

// 空向量按未命中处理：两类都回退 DB，结果与纯 DB 路径一致。
TEST_F(HcclStatisticProcessorUTest, EmptyInventoryVectorsFallBackToDb)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    ASSERT_TRUE(dataInventory.Inject(std::make_shared<std::vector<HcclStatistics>>(), 0));
    ASSERT_TRUE(dataInventory.Inject(std::make_shared<std::vector<KfcOpStatistics>>(), 0));

    auto processor = HcclStatisticProcessor(PROF_PATH_A);
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_COMM_STATISTIC));
    auto res = dataInventory.GetPtr<std::vector<HcclStatisticData>>();
    ASSERT_NE(res, nullptr);
    ASSERT_EQ(res->size(), HCCL_DATA.size());
    bool found = false;
    for (const auto& data : *res)
    {
        if (data.opType == "hcom_allReduce_")
        {
            found = true;
            EXPECT_EQ(data.count, "842");
            EXPECT_NEAR(data.totalTime, 1227513.040, 1e-3);
        }
    }
    EXPECT_TRUE(found);
}

// KFC 数据来自 inventory（命中），HcclStatistics 未注入：只回退读 HcclOpReport。
TEST_F(HcclStatisticProcessorUTest, InventoryKfcHitFallsBackOnlyHcclReportFromDb)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto kfcStats = std::make_shared<std::vector<KfcOpStatistics>>();
    KfcOpStatistics stat;
    stat.opType = "kfc_inventory_op";
    stat.count = 2;
    stat.totalTime = 4000.0;
    stat.min = 100.0;
    stat.max = 1000.0;
    stat.avg = 500.0;
    kfcStats->push_back(stat);
    ASSERT_TRUE(dataInventory.Inject(std::move(kfcStats), 0));

    auto processor = HcclStatisticProcessor(PROF_PATH_A);
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_COMM_STATISTIC));
    auto res = dataInventory.GetPtr<std::vector<HcclStatisticData>>();
    ASSERT_NE(res, nullptr);
    ASSERT_EQ(res->size(), HCCL_DATA.size() + 1);
    bool hasKfcInventory = false;
    bool hasHcclDb = false;
    for (const auto& data : *res)
    {
        if (data.opType == "kfc_inventory_op")
        {
            hasKfcInventory = true;
            EXPECT_NEAR(data.totalTime, 4.0, 1e-6);
        }
        if (data.opType == "hcom_allReduce_")
        {
            hasHcclDb = true;
        }
    }
    EXPECT_TRUE(hasKfcInventory);
    EXPECT_TRUE(hasHcclDb);
}
