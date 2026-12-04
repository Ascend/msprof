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

#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/data_process/system/host_pmu_counter_processor.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/pmu_counter_data.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"

namespace Analysis
{
namespace Domain
{
namespace
{
const std::string TEST_ROOT = "./host_pmu_counter_processor_utest";
const std::string PMU_DIR = TEST_ROOT + "/host/data/pmu";
const std::string HEADER = "#msprof_pmu_v1";
const std::string COLUMNS = "timestamp,cycles/sysfs,instructions/generic";
// anchorMonoNs/anchorEpochNs 是 CLOCK_MONOTONIC 到 epoch 的换算基准
const std::string ANCHOR_INFO = "#pid=123 cpu=0 intervalNs=100000000 anchorMonoNs=1000 anchorEpochNs=2000";
// 老版本采集器不写时钟基准
const std::string NO_ANCHOR_INFO = "#pid=123 cpu=0 intervalNs=100000000";
const std::string SMALL_EPOCH_INFO = "#pid=123 cpu=0 intervalNs=100000000 anchorMonoNs=1000 anchorEpochNs=100";

std::string BuildData(const std::string &info, const std::string &rows)
{
    return HEADER + "\n" + info + "\n" + COLUMNS + "\n" + rows + "\n";
}
}  // namespace

class HostPmuCounterProcessorUTest : public testing::Test
{
   protected:
    void SetUp() override
    {
        if (Utils::File::Exist(TEST_ROOT))
        {
            ASSERT_TRUE(Utils::File::RemoveDir(TEST_ROOT, 0));
        }
        ASSERT_TRUE(Utils::File::CreateDir(TEST_ROOT));
    }

    void TearDown() override
    {
        GlobalMockObject::verify();
        EXPECT_TRUE(Utils::File::RemoveDir(TEST_ROOT, 0));
    }

    static void PreparePmuDir()
    {
        ASSERT_TRUE(Utils::File::CreateDir(TEST_ROOT + "/host"));
        ASSERT_TRUE(Utils::File::CreateDir(TEST_ROOT + "/host/data"));
        ASSERT_TRUE(Utils::File::CreateDir(PMU_DIR));
    }

    static void WriteDataFile(const std::string &name, const std::string &content)
    {
        const std::string path = Utils::File::PathJoin({PMU_DIR, name});
        std::ofstream stream(path, std::ios::out | std::ios::trunc | std::ios::binary);
        stream << content;
        stream.close();
    }

    static bool RunProcessor(Infra::DataInventory &inventory)
    {
        HostPmuCounterProcessor processor(TEST_ROOT);
        return processor.Run(inventory, Application::PROCESSOR_NAME_HOST_PMU_COUNTER);
    }
};

TEST_F(HostPmuCounterProcessorUTest, SkipsWhenNoPmuDirectory)
{
    Infra::DataInventory inventory;
    // 未开启 PMU 采集时没有该目录，属于正常场景而非错误
    EXPECT_TRUE(RunProcessor(inventory));
    EXPECT_EQ(nullptr, inventory.GetPtr<std::vector<PmuCounterBundle>>());
}

TEST_F(HostPmuCounterProcessorUTest, SkipsFileWithoutClockAnchor)
{
    PreparePmuDir();
    WriteDataFile("host_pmu_123.data", BuildData(NO_ANCHOR_INFO, "1500,100,200"));

    Infra::DataInventory inventory;
    EXPECT_TRUE(RunProcessor(inventory));
    EXPECT_EQ(nullptr, inventory.GetPtr<std::vector<PmuCounterBundle>>());
}

TEST_F(HostPmuCounterProcessorUTest, ConvertsSampleTimesToEpochWithAnchor)
{
    PreparePmuDir();
    WriteDataFile("host_pmu_123.data", BuildData(ANCHOR_INFO, "1500,100,200\n1600,110,210"));

    Infra::DataInventory inventory;
    ASSERT_TRUE(RunProcessor(inventory));
    auto data = inventory.GetPtr<std::vector<PmuCounterBundle>>();
    ASSERT_NE(nullptr, data);
    ASSERT_EQ(1U, data->size());
    EXPECT_EQ(123, data->front().pid);
    ASSERT_EQ(2U, data->front().counters.size());
    // 列头格式是 <name>/<source>，解析后 name 不含 source 后缀
    EXPECT_EQ("cycles", data->front().counters[0].name);
    EXPECT_EQ(PmuCounterSource::SYSFS, data->front().counters[0].source);
    ASSERT_EQ(2U, data->front().samples.size());
    // epoch = anchorEpochNs + (rawNs - anchorMonoNs)
    EXPECT_EQ(2500U, data->front().samples[0].timestampNs);
    EXPECT_EQ(2600U, data->front().samples[1].timestampNs);
}

TEST_F(HostPmuCounterProcessorUTest, DropsRowOlderThanAnchorWhenUnderflow)
{
    PreparePmuDir();
    // 行早于 anchor 且差值大于 anchorEpochNs，无法回推 epoch，只能丢弃
    WriteDataFile("host_pmu_123.data", BuildData(SMALL_EPOCH_INFO, "500,100,200"));

    Infra::DataInventory inventory;
    ASSERT_TRUE(RunProcessor(inventory));
    auto data = inventory.GetPtr<std::vector<PmuCounterBundle>>();
    ASSERT_NE(nullptr, data);
    ASSERT_EQ(1U, data->size());
    // 样本全丢时仍保留 bundle 和计数器，用于区分"采到了但没可用样本"
    EXPECT_TRUE(data->front().samples.empty());
    EXPECT_EQ(2U, data->front().counters.size());
}

TEST_F(HostPmuCounterProcessorUTest, DropsRowWhenAnchorOffsetOverflows)
{
    PreparePmuDir();
    const std::string overflowInfo =
        "#pid=123 cpu=0 intervalNs=100000000 anchorMonoNs=1 anchorEpochNs=18446744073709551615";
    WriteDataFile("host_pmu_123.data", BuildData(overflowInfo, "18446744073709551615,100,200"));

    Infra::DataInventory inventory;
    ASSERT_TRUE(RunProcessor(inventory));
    auto data = inventory.GetPtr<std::vector<PmuCounterBundle>>();
    ASSERT_NE(nullptr, data);
    ASSERT_EQ(1U, data->size());
    EXPECT_TRUE(data->front().samples.empty());
}

TEST_F(HostPmuCounterProcessorUTest, KeepsRowsThatStayInsideAnchorRange)
{
    PreparePmuDir();
    // anchor(1000/100)，row 500 早于 anchor 且差值 500 > anchorEpochNs 被丢弃；
    // 其余行保持升序，正常换算成 epoch
    WriteDataFile("host_pmu_123.data", BuildData(SMALL_EPOCH_INFO, "500,100,200\n1050,110,210\n1100,120,220"));

    Infra::DataInventory inventory;
    ASSERT_TRUE(RunProcessor(inventory));
    auto data = inventory.GetPtr<std::vector<PmuCounterBundle>>();
    ASSERT_NE(nullptr, data);
    ASSERT_EQ(1U, data->size());
    ASSERT_EQ(2U, data->front().samples.size());
    EXPECT_EQ(150U, data->front().samples[0].timestampNs);
    EXPECT_EQ(200U, data->front().samples[1].timestampNs);
}

TEST_F(HostPmuCounterProcessorUTest, KeepsParsableBundleWhenSiblingFileFails)
{
    PreparePmuDir();
    WriteDataFile("host_pmu_123.data", BuildData(ANCHOR_INFO, "1500,100,200"));
    WriteDataFile("host_pmu_456.data", HEADER + "\n#pid=456 cpu=0\n" + COLUMNS + "\n1500,100\n");

    Infra::DataInventory inventory;
    ASSERT_TRUE(RunProcessor(inventory));
    auto data = inventory.GetPtr<std::vector<PmuCounterBundle>>();
    ASSERT_NE(nullptr, data);
    ASSERT_EQ(1U, data->size());
    EXPECT_EQ(123, data->front().pid);
}

TEST_F(HostPmuCounterProcessorUTest, ReturnsFalseWhenSaveToInventoryFails)
{
    PreparePmuDir();
    WriteDataFile("host_pmu_123.data", BuildData(ANCHOR_INFO, "1500,100,200"));

    Infra::DataInventory inventory;
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<PmuCounterBundle>).stubs().will(returnValue(false));
    EXPECT_FALSE(RunProcessor(inventory));
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<PmuCounterBundle>).reset();
}
}  // namespace Domain
}  // namespace Analysis
