/* -------------------------------------------------------------------------
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This file is part of the MindStudio project.
 * MindStudio is licensed under Mulan PSL v2.
 *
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
#include <limits>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/application/summary/hbm_summary_assembler.h"
#include "analysis/csrc/application/summary/summary_constant.h"
#include "analysis/csrc/domain/entities/hal/include/hal_hbm.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "analysis/csrc/infrastructure/utils/file.h"

namespace Analysis
{
namespace Application
{
namespace
{
const std::string BASE_PATH = "./hbm_summary_assembler_utest";
const std::string PROF_PATH = Utils::File::PathJoin({BASE_PATH, "PROF_0"});
const std::string RESULT_PATH = Utils::File::PathJoin({PROF_PATH, Common::OUTPUT_PATH});

// 一条交接层样本（= 中间库 HBMbwData 的一行），summary 完全由这些样本现算。
Domain::HbmBandwidthRow MakeSample(uint32_t hbmId, double bandwidth, const std::string &eventType)
{
    Domain::HbmBandwidthRow sample{};
    sample.timestamp = 1;
    sample.bandwidth = bandwidth;
    sample.hbmId = hbmId;
    sample.eventType = eventType;
    return sample;
}

void InjectSamples(uint16_t deviceId, const std::vector<Domain::HbmBandwidthRow> &samples)
{
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    auto data = std::make_shared<std::vector<Domain::HbmBandwidthRow>>(samples);
    ASSERT_TRUE(inventory.Inject(std::move(data), deviceId));
}

std::vector<std::string> ReadSummaryCsv()
{
    const auto files = Utils::File::GetOriginData(RESULT_PATH, {HBM_SUMMARY_NAME}, {});
    if (files.size() != 1UL)
    {
        ADD_FAILURE() << "expect exactly one hbm csv, actual: " << files.size();
        return {};
    }
    Utils::FileReader reader(files[0]);
    std::vector<std::string> lines;
    EXPECT_EQ(ANALYSIS_OK, reader.ReadText(lines));
    return lines;
}

class HbmSummaryAssemblerUTest : public testing::Test
{
   protected:
    void SetUp() override
    {
        Infra::DataInventory::GetInstance().Reset();

        ASSERT_TRUE(Utils::File::CreateDir(BASE_PATH));
        ASSERT_TRUE(Utils::File::CreateDir(PROF_PATH));
        ASSERT_TRUE(Utils::File::CreateDir(RESULT_PATH));
    }

    void TearDown() override { ASSERT_TRUE(Utils::File::RemoveDir(BASE_PATH, 0)); }
};

TEST_F(HbmSummaryAssemblerUTest, ShouldGeneratePythonCompatibleCsvFromSamples)
{
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    // 样本顺序故意与 hbmId 升序不一致：输出行仍按 hbmId 升序。
    InjectSamples(1, {
        MakeSample(UINT8_MAX, 1.25, "read"),
        MakeSample(0, 44.5701, "read"),
        MakeSample(0, 86.3474, "write"),
        MakeSample(UINT8_MAX, 2.5, "write"),
    });
    HbmSummaryAssembler assembler(PROCESSOR_NAME_HBM, PROF_PATH);

    ASSERT_TRUE(assembler.Run());
    const auto lines = ReadSummaryCsv();
    ASSERT_EQ(4UL, lines.size());
    EXPECT_EQ("Device_id,Metric,Read(MB/s),Write(MB/s)", lines[0]);
    // Average = (各 hbmId 组均值) / 有该方向数据的 hbmId 个数：(44.5701 + 1.25) / 2、(86.3474 + 2.5) / 2
    EXPECT_EQ("1,Average,22.91,44.424", lines[1]);
    EXPECT_EQ("1,0,44.57,86.347", lines[2]);
    EXPECT_EQ("1,255,1.25,2.5", lines[3]);
}

TEST_F(HbmSummaryAssemblerUTest, ShouldSkipMissingDataAndFailOnNoRow)
{
    HbmSummaryAssembler assembler(PROCESSOR_NAME_HBM, PROF_PATH);
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    // 没有交接层样本：DATA_NOT_EXIST 被 Run 视为「无需导出」。
    EXPECT_TRUE(assembler.Run());

    // 样本存在但没有任何 read/write：算不出行，导出失败。
    InjectSamples(1, {MakeSample(0, 7, "unknown")});
    EXPECT_FALSE(assembler.Run());
}

TEST_F(HbmSummaryAssemblerUTest, ShouldExportMissingDirectionAsZero)
{
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    InjectSamples(1, {
        MakeSample(0, 88, "read"),
        MakeSample(1, 12, "write"),
        MakeSample(2, 0, "read"),
        MakeSample(2, 0, "write"),
    });
    HbmSummaryAssembler assembler(PROCESSOR_NAME_HBM, PROF_PATH);
    ASSERT_TRUE(assembler.Run());

    const auto lines = ReadSummaryCsv();
    ASSERT_EQ(5UL, lines.size());
    // Average：读方向有数据的 hbmId 是 0 和 2 => (88 + 0) / 2；写方向是 1 和 2 => (12 + 0) / 2。
    EXPECT_EQ("1,Average,44,6", lines[1]);
    // 各 hbmId 只输出自己有数据的方向，另一方向补 0。
    EXPECT_EQ("1,0,88,0", lines[2]);
    EXPECT_EQ("1,1,0,12", lines[3]);
    EXPECT_EQ("1,2,0,0", lines[4]);
}

// 均值口径：先按 hbmId 求组均值，再对有该方向数据的 hbmId 求平均（不是逐样本平均）。
// hbmId0 读带宽 100/200（组均值 150）、hbmId1 读带宽 600（组均值 600）=> Average (150+600)/2 = 375。
TEST_F(HbmSummaryAssemblerUTest, AverageUsesPerHbmIdMeans)
{
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    InjectSamples(0, {
        MakeSample(0, 100, "read"),
        MakeSample(0, 200, "read"),
        MakeSample(1, 600, "read"),
    });
    HbmSummaryAssembler assembler(PROCESSOR_NAME_HBM, PROF_PATH);
    ASSERT_TRUE(assembler.Run());

    const auto lines = ReadSummaryCsv();
    ASSERT_EQ(4UL, lines.size());
    EXPECT_EQ("0,Average,375,0", lines[1]);
    EXPECT_EQ("0,0,150,0", lines[2]);
    EXPECT_EQ("0,1,600,0", lines[3]);
}

// 设备按 GetAll 的 deviceId 升序输出；每设备内 Average 行在前、hbmId 升序。
TEST_F(HbmSummaryAssemblerUTest, ShouldOrderDevicesByDeviceId)
{
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    // 先注入大设备号，输出仍按 deviceId 升序。
    InjectSamples(3, {
        MakeSample(1, 10, "read"),
        MakeSample(0, 30, "read"),
    });
    InjectSamples(1, {MakeSample(0, 20, "write")});
    HbmSummaryAssembler assembler(PROCESSOR_NAME_HBM, PROF_PATH);
    ASSERT_TRUE(assembler.Run());

    const auto lines = ReadSummaryCsv();
    ASSERT_EQ(6UL, lines.size());
    EXPECT_EQ("1,Average,0,20", lines[1]);
    EXPECT_EQ("1,0,0,20", lines[2]);
    EXPECT_EQ("3,Average,20,0", lines[3]);
    EXPECT_EQ("3,0,30,0", lines[4]);
    EXPECT_EQ("3,1,10,0", lines[5]);
}

// hbmId 越界（交付结构 HbmData.hbmId 为 uint8）的样本丢弃，不产生行也不影响 Average。
TEST_F(HbmSummaryAssemblerUTest, ShouldIgnoreOutOfRangeHbmId)
{
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    InjectSamples(0, {
        MakeSample(0, 10, "read"),
        MakeSample(256, 100, "read"),
    });
    HbmSummaryAssembler assembler(PROCESSOR_NAME_HBM, PROF_PATH);
    ASSERT_TRUE(assembler.Run());

    const auto lines = ReadSummaryCsv();
    ASSERT_EQ(3UL, lines.size());
    EXPECT_EQ("0,Average,10,0", lines[1]);
    EXPECT_EQ("0,0,10,0", lines[2]);
}

// 混合复用：device_0 只有中间库（本次未跑 persistence），device_1 有交接层样本。
// 逐设备择优后两台设备都要出行（改造前整层判断会静默丢掉 device_0 的行）。
TEST_F(HbmSummaryAssemblerUTest, MixedReuseFallsBackToIntermediateDbPerDevice)
{
    const std::string dev0 = Utils::File::PathJoin({PROF_PATH, "device_0"});
    const std::string dev0Sqlite = Utils::File::PathJoin({dev0, "sqlite"});
    ASSERT_TRUE(Utils::File::CreateDir(dev0));
    ASSERT_TRUE(Utils::File::CreateDir(dev0Sqlite));
    {
        Infra::DBRunner runner(Utils::File::PathJoin({dev0Sqlite, "hbm.db"}));
        ASSERT_TRUE(runner.UpdateData("CREATE TABLE HBMbwData(hbmid INTEGER, event_type TEXT, bandwidth REAL)"));
        ASSERT_TRUE(runner.UpdateData("INSERT INTO HBMbwData VALUES (1, 'read', 10.0), (1, 'write', 20.0)"));
    }
    const std::string dev1 = Utils::File::PathJoin({PROF_PATH, "device_1"});
    ASSERT_TRUE(Utils::File::CreateDir(dev1));

    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    InjectSamples(1, {MakeSample(2, 100, "read")});
    HbmSummaryAssembler assembler(PROCESSOR_NAME_HBM, PROF_PATH);
    ASSERT_TRUE(assembler.Run());

    const auto lines = ReadSummaryCsv();
    ASSERT_EQ(5UL, lines.size());
    EXPECT_EQ("Device_id,Metric,Read(MB/s),Write(MB/s)", lines[0]);
    // 设备块顺序沿用旧实现（GetFilesWithPrefix 的目录枚举序，未排序、跨文件系统不确定），
    // 因此这里只断言两台设备的行都在（各自的 Average 行 + hbmId 行），不断言设备块先后。
    const std::set<std::string> body(lines.begin() + 1, lines.end());
    const std::set<std::string> expected = {"0,Average,10,20", "0,1,10,20", "1,Average,100,0", "1,2,100,0"};
    EXPECT_EQ(expected, body);
}
}  // namespace
}  // namespace Application
}  // namespace Analysis
