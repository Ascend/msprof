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

#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include "analysis/csrc/domain/data_process/system/dvpp_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_dvpp_data.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/dvpp_data.h"
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "analysis/csrc/infrastructure/db/include/database.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "gtest/gtest.h"

using namespace Analysis;
using namespace Analysis::Domain;
using namespace Analysis::Infra;

TEST(DvppProcessorUTest, ShouldProduceNothingWhenProfilePathIsEmpty)
{
    DataInventory::GetInstance().Reset();
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    DvppProcessor processor("");
    EXPECT_TRUE(processor.Process());
    EXPECT_EQ(inventory.GetPtr<std::vector<DvppReportData>>(), nullptr);
}

TEST(DvppProcessorUTest, ShouldProduceNothingWhenDeviceHasNoPeripheralDb)
{
    DataInventory::GetInstance().Reset();
    const std::string profPath = "./dvpp_processor_utest_prof";
    ASSERT_TRUE(Analysis::Utils::File::CreateDir(profPath));
    ASSERT_TRUE(Analysis::Utils::File::CreateDir(profPath + "/device_0"));

    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    DvppProcessor processor(profPath);
    EXPECT_TRUE(processor.Process());
    const auto output = inventory.GetPtr<std::vector<DvppReportData>>();
    EXPECT_TRUE(output == nullptr || output->empty());

    (void)Analysis::Utils::File::RemoveDir(profPath, 0);
}

namespace
{
using DvppSampleRow = std::tuple<std::string, std::string, double, std::string, std::string, double, double, std::string,
                                 double, double, std::string, double, double>;

void WriteDvppOriginalData(const std::string &dbPath)
{
    DBRunner db(dbPath);
    ASSERT_TRUE(db.CreateTable("DvppOriginalData",
                               {{"device_id", "TEXT"}, {"dvppid", "TEXT"}, {"timestamp", "NUMERIC"},
                                {"enginetype", "TEXT"}, {"engineid", "TEXT"}, {"alltime", "REAL"},
                                {"allframe", "REAL"}, {"allutilization", "TEXT"}, {"proctime", "REAL"},
                                {"procframe", "REAL"}, {"procutilization", "TEXT"}, {"lasttime", "REAL"},
                                {"lastframe", "REAL"}}));
    const std::vector<DvppSampleRow> rows{
        {"0", "dvpp_0", 1000.0, "1", "0", 10.0, 2.0, "50%", 3.0, 1.0, "20%", 1.0, 1.0}};
    ASSERT_TRUE(db.InsertData("DvppOriginalData", rows));
}
}  // namespace

TEST(DvppProcessorUTest, DbFallbackPublishesHalDvppDataIntoInventory)
{
    DataInventory::GetInstance().Reset();
    const std::string profPath = "./dvpp_processor_utest_prof_db_fallback";
    (void)Analysis::Utils::File::RemoveDir(profPath, 0);
    ASSERT_TRUE(Analysis::Utils::File::CreateDir(profPath));
    ASSERT_TRUE(Analysis::Utils::File::CreateDir(profPath + "/device_0"));
    ASSERT_TRUE(Analysis::Utils::File::CreateDir(profPath + "/device_0/sqlite"));
    ASSERT_NO_FATAL_FAILURE(WriteDvppOriginalData(profPath + "/device_0/sqlite/peripheral.db"));

    DataInventory &inventory = DataInventory::GetInstance();
    inventory.Reset();
    DvppProcessor processor(profPath);
    ASSERT_TRUE(processor.Process());
    // DB 回退读出的 HalDvppData 要按 deviceId 键回填交接层（DvppAssembler / SaveDvppData 走 GetAll<HalDvppData>()）。
    const auto samples = inventory.GetPtr<std::vector<HalDvppData>>(0);
    ASSERT_NE(samples, nullptr);
    ASSERT_EQ(samples->size(), 1U);
    EXPECT_EQ(samples->front().dvppId, "dvpp_0");
    EXPECT_EQ(samples->front().deviceId, 0U);
    EXPECT_EQ(samples->front().engineType, "1");
    EXPECT_DOUBLE_EQ(samples->front().allTime, 10.0);
    const auto report = inventory.GetPtr<std::vector<DvppReportData>>();
    ASSERT_NE(report, nullptr);
    EXPECT_EQ(report->size(), 1U);

    (void)Analysis::Utils::File::RemoveDir(profPath, 0);
}

TEST(DvppProcessorUTest, InventoryHitBuildsReportWithoutDb)
{
    DataInventory::GetInstance().Reset();
    const std::string profPath = "./dvpp_processor_utest_prof_inventory_hit";
    (void)Analysis::Utils::File::RemoveDir(profPath, 0);
    ASSERT_TRUE(Analysis::Utils::File::CreateDir(profPath));
    ASSERT_TRUE(Analysis::Utils::File::CreateDir(profPath + "/device_0"));
    ASSERT_TRUE(Analysis::Utils::File::CreateDir(profPath + "/device_0/sqlite"));

    DataInventory &inventory = DataInventory::GetInstance();
    inventory.Reset();
    HalDvppData sample;
    sample.deviceId = 0;
    sample.dvppId = "dvpp_inventory";
    sample.engineType = "1";
    sample.engineId = "2";
    sample.timestamp = 1000.0;
    sample.allTime = 8.0;
    sample.allFrame = 1.0;
    sample.allUtilization = "50%";
    auto samples = std::make_shared<std::vector<HalDvppData>>();
    samples->push_back(sample);
    ASSERT_TRUE(inventory.Inject(std::move(samples), 0));

    DvppProcessor processor(profPath);
    ASSERT_TRUE(processor.Process());
    const auto report = inventory.GetPtr<std::vector<DvppReportData>>();
    ASSERT_NE(report, nullptr);
    ASSERT_EQ(report->size(), 1U);
    EXPECT_EQ(report->front().dvppId, "dvpp_inventory");
    EXPECT_EQ(report->front().engineId, "2");

    (void)Analysis::Utils::File::RemoveDir(profPath, 0);
}
