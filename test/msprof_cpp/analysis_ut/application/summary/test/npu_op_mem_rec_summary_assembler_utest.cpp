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
 * -------------------------------------------------------------------------*/

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

#include "analysis/csrc/application/deliverable_consumer.h"
#include "analysis/csrc/application/summary/npu_op_mem_rec_summary_assembler.h"
#include "analysis/csrc/application/summary/summary_constant.h"
#include "analysis/csrc/domain/data_process/system/npu_op_mem_rec_summary_processor.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/utils/file.h"

namespace Analysis
{
namespace Application
{
namespace
{
const std::string ROOT = "./npu_op_mem_rec_summary_assembler_utest";
const std::string OUTPUT = Utils::File::PathJoin({ROOT, Common::OUTPUT_PATH});
const std::string HEADER = "Device_id,Component,Timestamp(us),Total Allocated(KB),Total Reserved(KB),Device";

class NpuOpMemRecSummaryAssemblerUTest : public testing::Test
{
   protected:
    void SetUp() override
    {
        Infra::DataInventory::GetInstance().Reset();

        DeliverableConsumer::Instance().ResetOk();
        ASSERT_TRUE(Utils::File::CreateDir(ROOT));
        ASSERT_TRUE(Utils::File::CreateDir(OUTPUT));
    }

    void TearDown() override
    {
        EXPECT_TRUE(Utils::File::RemoveDir(ROOT, 0));
        DeliverableConsumer::Instance().ResetOk();
    }

    void ExpectCsv(const std::vector<Domain::NpuOpMemRecSummaryData> &data, const std::vector<std::string> &expected)
    {
        Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
        inventory.Reset();
        ASSERT_TRUE(inventory.Inject(std::make_shared<std::vector<Domain::NpuOpMemRecSummaryData>>(data)));
        NpuOpMemRecSummaryAssembler assembler(PROCESSOR_NAME_NPU_OP_MEM_REC_SUMMARY, ROOT);
        ASSERT_TRUE(assembler.Run());
        const auto files = Utils::File::GetOriginData(OUTPUT, {MEMORY_RECORD_NAME}, {});
        ASSERT_EQ(1U, files.size());
        Utils::FileReader reader(files[0]);
        std::vector<std::string> lines;
        ASSERT_EQ(ANALYSIS_OK, reader.ReadText(lines));
        EXPECT_EQ(expected, lines);
    }
};

TEST_F(NpuOpMemRecSummaryAssemblerUTest, ExportsHeaderAndRecordRow)
{
    Domain::NpuOpMemRecSummaryData data;
    data.component = "GE";
    data.timestamp = 1000000;  // 1000us
    data.totalAllocateMemory = 2048;
    data.totalReserveMemory = 4096;
    data.deviceId = 1;
    data.deviceType = "NPU:1";
    const std::vector<std::string> expected{HEADER, "1,GE,1000.000\t,2,4,NPU:1"};
    ASSERT_NO_FATAL_FAILURE(ExpectCsv({data}, expected));
}

TEST_F(NpuOpMemRecSummaryAssemblerUTest, MissingAndEmptyInventoryProduceNoCsv)
{
    NpuOpMemRecSummaryAssembler assembler(PROCESSOR_NAME_NPU_OP_MEM_REC_SUMMARY, ROOT);
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    EXPECT_TRUE(assembler.Run());
    EXPECT_TRUE(Utils::File::GetOriginData(OUTPUT, {MEMORY_RECORD_NAME}, {}).empty());
    ASSERT_TRUE(inventory.Inject(std::make_shared<std::vector<Domain::NpuOpMemRecSummaryData>>()));
    EXPECT_TRUE(assembler.Run());
    EXPECT_TRUE(Utils::File::GetOriginData(OUTPUT, {MEMORY_RECORD_NAME}, {}).empty());
}
}  // namespace
}  // namespace Application
}  // namespace Analysis
