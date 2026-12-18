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
#include "analysis/csrc/application/summary/npu_op_mem_summary_assembler.h"
#include "analysis/csrc/application/summary/summary_constant.h"
#include "analysis/csrc/domain/data_process/system/npu_op_mem_summary_processor.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/utils/file.h"

namespace Analysis
{
namespace Application
{
namespace
{
const std::string ROOT = "./npu_op_mem_summary_assembler_utest";
const std::string OUTPUT = Utils::File::PathJoin({ROOT, Common::OUTPUT_PATH});
const std::string HEADER =
    "Device_id,Name,Size(KB),Allocation Time(us),Duration(us),Allocation Total Allocated(KB),Allocation Total Reserved(KB),"
    "Release Total Allocated(KB),Release Total Reserved(KB),Device";

class NpuOpMemSummaryAssemblerUTest : public testing::Test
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

    void ExpectCsv(const std::vector<Domain::NpuOpMemSummaryData> &data, const std::vector<std::string> &expected)
    {
        Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
        inventory.Reset();
        ASSERT_TRUE(inventory.Inject(std::make_shared<std::vector<Domain::NpuOpMemSummaryData>>(data)));
        NpuOpMemSummaryAssembler assembler(PROCESSOR_NAME_NPU_OP_MEM_SUMMARY, ROOT);
        ASSERT_TRUE(assembler.Run());
        const auto files = Utils::File::GetOriginData(OUTPUT, {OPERATOR_MEMORY_NAME}, {});
        ASSERT_EQ(1U, files.size());
        Utils::FileReader reader(files[0]);
        std::vector<std::string> lines;
        ASSERT_EQ(ANALYSIS_OK, reader.ReadText(lines));
        EXPECT_EQ(expected, lines);
    }
};

TEST_F(NpuOpMemSummaryAssemblerUTest, ExportsHeaderAndLifecycleRow)
{
    Domain::NpuOpMemSummaryData data;
    data.name = "MatMul";
    data.size = 1024;
    data.allocationTime = 1000000;  // 1000us
    data.duration = 3500;           // 3.5us
    data.allocationTotalAllocated = 2048;
    data.allocationTotalReserved = 4096;
    data.releaseTotalAllocated = 1024;
    data.releaseTotalReserved = 2048;
    data.deviceId = 1;
    data.deviceType = "NPU:1";
    const std::vector<std::string> expected{HEADER, "1,MatMul,1,1000.000\t,3.5,2,4,1,2,NPU:1"};
    ASSERT_NO_FATAL_FAILURE(ExpectCsv({data}, expected));
}

TEST_F(NpuOpMemSummaryAssemblerUTest, MissingAndEmptyInventoryProduceNoCsv)
{
    NpuOpMemSummaryAssembler assembler(PROCESSOR_NAME_NPU_OP_MEM_SUMMARY, ROOT);
    Infra::DataInventory& inventory = Infra::DataInventory::GetInstance();
    inventory.Reset();
    EXPECT_TRUE(assembler.Run());
    EXPECT_TRUE(Utils::File::GetOriginData(OUTPUT, {OPERATOR_MEMORY_NAME}, {}).empty());
    ASSERT_TRUE(inventory.Inject(std::make_shared<std::vector<Domain::NpuOpMemSummaryData>>()));
    EXPECT_TRUE(assembler.Run());
    EXPECT_TRUE(Utils::File::GetOriginData(OUTPUT, {OPERATOR_MEMORY_NAME}, {}).empty());
}
}  // namespace
}  // namespace Application
}  // namespace Analysis
