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

#include "analysis/csrc/domain/entities/hal/include/hal_ddr.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/ddr_data.h"
#include "analysis/csrc/domain/services/device_context/device_context.h"
#include "analysis/csrc/domain/services/parser/ddr/include/ddr_parser.h"
#include "analysis/csrc/domain/services/persistence/device/ddr_persistence.h"
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/resource/chip_id.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "test/msprof_cpp/analysis_ut/domain/services/test/fake_generator.h"

namespace Analysis
{
namespace Domain
{
namespace
{
const std::string ROOT_DIR = "./ddr_parser_utest";
const std::string DATA_DIR = Utils::File::PathJoin({ROOT_DIR, "data"});
const std::string SQLITE_DIR = Utils::File::PathJoin({ROOT_DIR, "sqlite"});
const uint32_t FLUX_ID_INVALID = UINT32_MAX;

template <typename ValueType>
void WriteLittleEndian(std::vector<uint8_t> &buffer, size_t offset, ValueType value)
{
    for (size_t index = 0; index < sizeof(ValueType); ++index)
    {
        buffer[offset + index] = static_cast<uint8_t>((value >> (index * 8U)) & 0xffU);
    }
}

std::vector<uint8_t> CreateDdrRecord(uint32_t timestamp, uint32_t count, uint32_t event, uint32_t ddrcId,
                                     uint32_t fluxId)
{
    std::vector<uint8_t> record(20, 0);
    WriteLittleEndian(record, 0, timestamp);
    WriteLittleEndian(record, 4, count);
    WriteLittleEndian(record, 8, event);
    WriteLittleEndian(record, 12, ddrcId);
    WriteLittleEndian(record, 16, fluxId);
    return record;
}

DeviceContext CreateContext(bool ddrMaster = true)
{
    DeviceContext context;
    context.deviceContextInfo.deviceFilePath = ROOT_DIR;
    context.deviceContextInfo.deviceInfo.chipID = CHIP_V4_1_0;
    context.deviceContextInfo.deviceInfo.deviceId = 3;
    context.deviceContextInfo.deviceStart.clockMonotonicRaw = 100000;
    context.deviceContextInfo.sampleInfo.ddrMaster = ddrMaster;
    return context;
}

std::vector<uint8_t> CreateDdrTestData()
{
    const auto first = CreateDdrRecord(10, 100, 0, 1, FLUX_ID_INVALID);
    const auto second = CreateDdrRecord(10, 50, 1, 1, FLUX_ID_INVALID);
    const auto third = CreateDdrRecord(30, 200, 0, 2, 7);
    const auto fourth = CreateDdrRecord(30, 300, 1, 2, 8);
    std::vector<uint8_t> data = first;
    data.insert(data.end(), second.begin(), second.end());
    data.insert(data.end(), third.begin(), third.end());
    data.insert(data.end(), fourth.begin(), fourth.end());
    return data;
}
}  // namespace

class DdrParserUTest : public testing::Test
{
   protected:
    void SetUp() override
    {
        Infra::DataInventory::GetInstance().Reset();
        ASSERT_TRUE(Utils::File::CreateDir(ROOT_DIR));
        ASSERT_TRUE(Utils::File::CreateDir(DATA_DIR));
        ASSERT_TRUE(Utils::File::CreateDir(SQLITE_DIR));
    }

    void TearDown() override
    {
        Infra::DataInventory::GetInstance().Reset();
        ASSERT_TRUE(Utils::File::RemoveDir(ROOT_DIR, 0));
    }
};

TEST_F(DdrParserUTest, ParsesDdrSlicesAndPersistsPythonCompatibleTables)
{
    auto data = CreateDdrTestData();
    ASSERT_TRUE(WriteBin(data, DATA_DIR, "ddr.data.0.slice_0"));
    const auto context = CreateContext();

    DdrParser parser;
    DdrPersistence persistence;
    ASSERT_EQ(ANALYSIS_OK, parser.Run(context));
    auto parsed = Infra::DataInventory::GetInstance().GetPtr<std::vector<HalDdrData>>(context.GetDeviceId());
    ASSERT_NE(nullptr, parsed);
    ASSERT_EQ(4U, parsed->size());
    EXPECT_EQ(10U, parsed->at(0).timestamp);
    EXPECT_EQ(100U, parsed->at(0).count);
    EXPECT_EQ(FLUX_ID_INVALID, parsed->at(0).fluxId);

    ASSERT_EQ(ANALYSIS_OK, persistence.Run(context));

    auto handoff = Infra::DataInventory::GetInstance().GetPtr<std::vector<DDRMetricRow>>(context.GetDeviceId());
    ASSERT_NE(nullptr, handoff);
    ASSERT_EQ(2U, handoff->size());
    EXPECT_EQ(110000ULL, handoff->at(0).timestamp);
    EXPECT_NEAR(152.587890625, handoff->at(0).fluxRead, 1e-9);
    EXPECT_NEAR(76.2939453125, handoff->at(0).fluxWrite, 1e-9);

    Infra::DBRunner runner(Utils::File::PathJoin({SQLITE_DIR, "ddr.db"}));
    std::vector<std::tuple<double, uint64_t, std::string, std::string>> originalRows;
    ASSERT_TRUE(runner.QueryData(
        "SELECT timestamp, counts, unit, event FROM DDROriginalData ORDER BY timestamp, event", originalRows));
    ASSERT_EQ(4U, originalRows.size());
    EXPECT_DOUBLE_EQ(110000.0, std::get<0>(originalRows[0]));
    EXPECT_EQ(100U, std::get<1>(originalRows[0]));
    EXPECT_EQ("hisi_ddrc1_0", std::get<2>(originalRows[0]));
    EXPECT_EQ("flux_read", std::get<3>(originalRows[0]));

    std::vector<std::tuple<double, double, double, double, double>> metricRows;
    ASSERT_TRUE(runner.QueryData(
        "SELECT timestamp, flux_read, flux_write, fluxid_read, fluxid_write FROM DDRMetricData ORDER BY timestamp",
        metricRows));
    ASSERT_EQ(2U, metricRows.size());
    EXPECT_DOUBLE_EQ(110000.0, std::get<0>(metricRows[0]));
    EXPECT_NEAR(152.587890625, std::get<1>(metricRows[0]), 1e-9);
    EXPECT_NEAR(76.2939453125, std::get<2>(metricRows[0]), 1e-9);
    EXPECT_DOUBLE_EQ(0.0, std::get<3>(metricRows[0]));
    EXPECT_DOUBLE_EQ(0.0, std::get<4>(metricRows[0]));
    EXPECT_DOUBLE_EQ(130000.0, std::get<0>(metricRows[1]));
    EXPECT_DOUBLE_EQ(0.0, std::get<1>(metricRows[1]));
    EXPECT_DOUBLE_EQ(0.0, std::get<2>(metricRows[1]));
    EXPECT_NEAR(152.587890625, std::get<3>(metricRows[1]), 1e-9);
    EXPECT_NEAR(228.8818359375, std::get<4>(metricRows[1]), 1e-9);
}

TEST_F(DdrParserUTest, LeavesFluxIdMetricsNullWhenMasterDisabled)
{
    auto data = CreateDdrTestData();
    ASSERT_TRUE(WriteBin(data, DATA_DIR, "ddr.data.0.slice_0"));
    const auto context = CreateContext(false);

    DdrParser parser;
    DdrPersistence persistence;
    ASSERT_EQ(ANALYSIS_OK, parser.Run(context));
    ASSERT_EQ(ANALYSIS_OK, persistence.Run(context));

    Infra::DBRunner runner(Utils::File::PathJoin({SQLITE_DIR, "ddr.db"}));
    std::vector<std::tuple<uint64_t>> nullRows;
    ASSERT_TRUE(runner.QueryData(
        "SELECT COUNT(*) FROM DDRMetricData WHERE fluxid_read IS NULL AND fluxid_write IS NULL", nullRows));
    ASSERT_EQ(1U, nullRows.size());
    EXPECT_EQ(2U, std::get<0>(nullRows[0]));
}
}  // namespace Domain
}  // namespace Analysis
