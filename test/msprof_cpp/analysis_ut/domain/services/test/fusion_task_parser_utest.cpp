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

#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/fusion_task_data.h"
#include "analysis/csrc/domain/services/device_context/device_context.h"
#include "analysis/csrc/domain/services/parser/log/include/stars_soc_parser.h"
#include "analysis/csrc/domain/services/persistence/device/fusion_task_persistence.h"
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
const std::string ROOT_DIR = "./fusion_task_parser_utest";
const std::string DATA_DIR = Utils::File::PathJoin({ROOT_DIR, "data"});
const std::string SQLITE_DIR = Utils::File::PathJoin({ROOT_DIR, "sqlite"});
const uint16_t FUSION_START_FUNC = 0b010110;
const uint16_t FUSION_END_FUNC = 0b010111;
const uint16_t FUSION_MAGIC = 0x6BD3;

template <typename ValueType>
void WriteLittleEndian(std::vector<uint8_t> &buffer, size_t offset, ValueType value)
{
    for (size_t index = 0; index < sizeof(ValueType); ++index)
    {
        buffer[offset + index] = static_cast<uint8_t>((value >> (index * 8U)) & 0xffU);
    }
}

std::vector<uint8_t> CreateFusionTaskRecord(uint16_t funcType, uint32_t taskId, uint64_t sysCnt, uint16_t taskType,
                                            uint8_t fusionTaskType, uint8_t missionId, uint16_t accId)
{
    std::vector<uint8_t> record(32, 0);
    const uint16_t word0 = static_cast<uint16_t>((funcType & 0x3FU) | ((1U & 0xFU) << 6) |
                                                 ((taskType & 0x3FU) << 10));
    const uint16_t word4 = static_cast<uint16_t>((fusionTaskType & 0x1FU) | ((missionId & 0xFU) << 5));
    WriteLittleEndian(record, 0, word0);
    WriteLittleEndian(record, 2, FUSION_MAGIC);
    WriteLittleEndian(record, 4, taskId);
    WriteLittleEndian(record, 8, sysCnt);
    WriteLittleEndian(record, 16, word4);
    WriteLittleEndian(record, 18, accId);
    return record;
}

DeviceContext CreateContext()
{
    DeviceContext context;
    context.deviceContextInfo.deviceFilePath = ROOT_DIR;
    context.deviceContextInfo.deviceInfo.chipID = CHIP_V6_1_0;
    context.deviceContextInfo.deviceInfo.deviceId = 3;
    context.deviceContextInfo.deviceInfo.hwtsFrequency = 1000;
    context.deviceContextInfo.cpuInfo.frequency = 1000;
    context.deviceContextInfo.hostStartLog.clockMonotonicRaw = 100000;
    context.deviceContextInfo.deviceStart.cntVct = 0;
    return context;
}
}  // namespace

class FusionTaskParserUTest : public testing::Test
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

TEST_F(FusionTaskParserUTest, ParsesAndPairsStartEndTasks)
{
    auto start = CreateFusionTaskRecord(FUSION_START_FUNC, 77, 1000, 2, 1, 3, 8);
    auto end = CreateFusionTaskRecord(FUSION_END_FUNC, 77, 2000, 2, 1, 3, 8);
    std::vector<uint8_t> records = start;
    records.insert(records.end(), end.begin(), end.end());
    ASSERT_TRUE(WriteBin(records, DATA_DIR, "stars_soc.data.0.slice_0"));
    const auto context = CreateContext();

    StarsSocParserV6 parser;
    FusionTaskPersistence persistence;
    ASSERT_EQ(ANALYSIS_OK, parser.Run(context));
    ASSERT_EQ(ANALYSIS_OK, persistence.Run(context));

    auto handoff =
        Infra::DataInventory::GetInstance().GetPtr<std::vector<FusionTaskPersistedData>>(context.GetDeviceId());
    ASSERT_NE(nullptr, handoff);
    ASSERT_EQ(1U, handoff->size());
    EXPECT_EQ(77U, handoff->front().taskId);
    EXPECT_EQ(8U, handoff->front().accId);
    EXPECT_EQ("FUSION", handoff->front().taskType);
    EXPECT_DOUBLE_EQ(101000.0, handoff->front().startTime);
    EXPECT_DOUBLE_EQ(102000.0, handoff->front().endTime);
    EXPECT_EQ("CPU", handoff->front().fusionTaskType);
    EXPECT_EQ(3U, handoff->front().missionId);
    EXPECT_EQ(UINT32_MAX, handoff->front().ccuDieId);

    Infra::DBRunner runner(Utils::File::PathJoin({SQLITE_DIR, "fusion_task.db"}));
    std::vector<std::tuple<uint64_t, uint64_t, uint64_t, std::string, double, double, double, std::string, uint64_t,
                           uint64_t>> rows;
    ASSERT_TRUE(runner.QueryData(
        "SELECT stream_id, task_id, acc_id, task_type, start_time, end_time, task_time, fusion_task_type, "
        "mission_id, ccu_die_id FROM FusionTask",
        rows));
    ASSERT_EQ(1U, rows.size());
    EXPECT_EQ(0U, std::get<0>(rows[0]));
    EXPECT_EQ(77U, std::get<1>(rows[0]));
    EXPECT_EQ(8U, std::get<2>(rows[0]));
    EXPECT_EQ("FUSION", std::get<3>(rows[0]));
    EXPECT_DOUBLE_EQ(101000.0, std::get<4>(rows[0]));
    EXPECT_DOUBLE_EQ(102000.0, std::get<5>(rows[0]));
    EXPECT_DOUBLE_EQ(1000.0, std::get<6>(rows[0]));
    EXPECT_EQ("CPU", std::get<7>(rows[0]));
    EXPECT_EQ(3U, std::get<8>(rows[0]));
    EXPECT_EQ(UINT32_MAX, std::get<9>(rows[0]));
}

TEST_F(FusionTaskParserUTest, PairsOutOfOrderRecordsAndKeepsShortDuration)
{
    auto context = CreateContext();
    context.deviceContextInfo.hostStartLog.clockMonotonicRaw = 9007199254740992ULL;
    auto records = CreateFusionTaskRecord(FUSION_END_FUNC, 77, 1, 2, 16, 3, 8);
    const auto start = CreateFusionTaskRecord(FUSION_START_FUNC, 77, 0, 2, 16, 3, 8);
    records.insert(records.end(), start.begin(), start.end());
    ASSERT_TRUE(WriteBin(records, DATA_DIR, "stars_soc.data.0.slice_0"));

    StarsSocParserV6 parser;
    FusionTaskPersistence persistence;
    ASSERT_EQ(ANALYSIS_OK, parser.Run(context));
    ASSERT_EQ(ANALYSIS_OK, persistence.Run(context));

    const auto handoff =
        Infra::DataInventory::GetInstance().GetPtr<std::vector<FusionTaskPersistedData>>(context.GetDeviceId());
    ASSERT_NE(nullptr, handoff);
    ASSERT_EQ(1U, handoff->size());
    EXPECT_DOUBLE_EQ(1.0, handoff->front().taskTime);
    EXPECT_EQ("CCU", handoff->front().fusionTaskType);
    EXPECT_EQ(1U, handoff->front().ccuDieId);
}
}  // namespace Domain
}  // namespace Analysis
