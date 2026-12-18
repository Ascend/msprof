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

#include <algorithm>

#include "analysis/csrc/application/summary/comm_statistic_assembler.h"
#include "analysis/csrc/application/summary/summary_constant.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/hccl_statistic_data.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"

using namespace Analysis::Application;
using namespace Analysis::Utils;
using namespace Analysis::Domain;
using namespace Analysis::Application;

namespace
{
const int DEPTH = 0;
const std::string BASE_PATH = "./communication_statistic_test";
const std::string PROF_PATH = File::PathJoin({BASE_PATH, "PROF_0"});
const std::string RESULT_PATH = File::PathJoin({PROF_PATH, Analysis::Common::OUTPUT_PATH});
}  // namespace

class CommStatisticAssemblerUTest : public testing::Test
{
    virtual void TearDown()
    {
        EXPECT_TRUE(File::RemoveDir(BASE_PATH, DEPTH));
        GlobalMockObject::verify();
    }
    virtual void SetUp()
    {
        DataInventory::GetInstance().Reset();

        if (File::Check(BASE_PATH))
        {
            File::RemoveDir(BASE_PATH, DEPTH);
        }
        EXPECT_TRUE(File::CreateDir(BASE_PATH));
        EXPECT_TRUE(File::CreateDir(PROF_PATH));
        EXPECT_TRUE(File::CreateDir(RESULT_PATH));
        MOCKER_CPP(&Analysis::Domain::Environment::Context::IsLevel0).stubs().will(returnValue(false));
    }
};

static std::vector<HcclStatisticData> GenerateCommStatisticData()
{
    std::vector<HcclStatisticData> res;
    HcclStatisticData data;
    data.deviceId = 0;            // deviceId 0
    data.opType = "hcom_send_";   // opType hcom_send_
    data.count = "384";           // count 384
    data.totalTime = 5412825240;  // totalTime 5412825240
    data.min = 219280;            // min 219280
    data.avg = 14095899.0625;     // avg 14095899.0625
    data.max = 42146680;          // max 42146680
    data.ratio = 45.69861;        // ratio 45.69861
    res.push_back(data);
    data.opType = "hcom_allGather_";  // opType hcom_allGather_
    data.count = "3202";              // count 3202
    data.totalTime = 771407100;       // totalTime 771407100
    data.min = 35960;                 // min 35960
    data.avg = 240914.1474;           // avg 240914.1474
    data.max = 706500;                // max 706500
    data.ratio = 6.5127;              // ratio 6.5127
    res.push_back(data);
    return res;
}

TEST_F(CommStatisticAssemblerUTest, ShouldReturnTrueWhenDataNotExist)
{
    CommStatisticAssembler assembler(PROCESSOR_NAME_COMM_STATISTIC, PROF_PATH);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(assembler.Run());
    auto files = File::GetOriginData(RESULT_PATH, {COMM_STATISTIC_NAME}, {});
    EXPECT_EQ(0ul, files.size());
}

TEST_F(CommStatisticAssemblerUTest, ShouldReturnTrueWhenCommStatisticExist)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    std::shared_ptr<std::vector<HcclStatisticData>> commStatisticDataS;
    auto commStatisticData = GenerateCommStatisticData();
    MAKE_SHARED_NO_OPERATION(commStatisticDataS, std::vector<HcclStatisticData>, commStatisticData);

    dataInventory.Inject(std::move(commStatisticDataS));

    CommStatisticAssembler assembler(PROCESSOR_NAME_COMM_STATISTIC, PROF_PATH);
    EXPECT_TRUE(assembler.Run());
    auto files = File::GetOriginData(RESULT_PATH, {COMM_STATISTIC_NAME}, {});
    EXPECT_EQ(1ul, files.size());
    FileReader reader(files.back());
    std::vector<std::string> res;
    EXPECT_EQ(Analysis::ANALYSIS_OK, reader.ReadText(res));
    EXPECT_EQ(3ul, res.size());
    std::string expectHeader{"Device_id,OP Type,Count,Total Time(us),Min Time(us),Avg Time(us),Max Time(us),Ratio(%)"};
    EXPECT_EQ(expectHeader, res[0]);  // 0 the header result
    std::string expectRowOne{"0,hcom_send_,384,5412825240,219280,14095899.062,42146680,45.699"};
    EXPECT_EQ(expectRowOne, res[1]);  // 1 the first result
    std::string expectRowTwo{"0,hcom_allGather_,3202,771407100,35960,240914.147,706500,6.513"};
    EXPECT_EQ(expectRowTwo, res[2]);  // 2 the second
}

TEST_F(CommStatisticAssemblerUTest, ShouldKeepInventoryOrderWhenSorting)
{
    // 排序只作用于本地数组：输入升序，装配后 CSV 仍按 totalTime 降序，且数据中心顺序不变
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    auto commStatisticData = GenerateCommStatisticData();
    std::reverse(commStatisticData.begin(), commStatisticData.end());
    std::vector<std::string> inputOrder;
    for (const auto& item : commStatisticData)
    {
        inputOrder.emplace_back(item.opType);
    }
    std::shared_ptr<std::vector<HcclStatisticData>> commStatisticDataS;
    MAKE_SHARED_NO_OPERATION(commStatisticDataS, std::vector<HcclStatisticData>, commStatisticData);
    dataInventory.Inject(std::move(commStatisticDataS));

    CommStatisticAssembler assembler(PROCESSOR_NAME_COMM_STATISTIC, PROF_PATH);
    EXPECT_TRUE(assembler.Run());

    // 1) 装配结果仍按 totalTime 降序
    auto files = File::GetOriginData(RESULT_PATH, {COMM_STATISTIC_NAME}, {});
    ASSERT_EQ(1ul, files.size());
    FileReader reader(files.back());
    std::vector<std::string> res;
    EXPECT_EQ(Analysis::ANALYSIS_OK, reader.ReadText(res));
    ASSERT_EQ(3ul, res.size());
    std::string expectRowOne{"0,hcom_send_,384,5412825240,219280,14095899.062,42146680,45.699"};
    EXPECT_EQ(expectRowOne, res[1]);
    std::string expectRowTwo{"0,hcom_allGather_,3202,771407100,35960,240914.147,706500,6.513"};
    EXPECT_EQ(expectRowTwo, res[2]);

    // 2) 数据中心里的数据顺序未被改动（注入已转移所有权，从清单重新取只读视图）
    const auto commStatisticDataView = dataInventory.GetPtr<std::vector<HcclStatisticData>>();
    ASSERT_NE(nullptr, commStatisticDataView);
    ASSERT_EQ(inputOrder.size(), commStatisticDataView->size());
    for (size_t i = 0; i < inputOrder.size(); ++i)
    {
        EXPECT_EQ(inputOrder[i], commStatisticDataView->at(i).opType) << "inventory order changed at index " << i;
    }
}

TEST_F(CommStatisticAssemblerUTest, ShouldReturnFalseWhenDataExistAndResEmpty)
{
    using ResDataFormat = std::vector<std::vector<std::string>>;
    CommStatisticAssembler assembler(PROCESSOR_NAME_COMM_STATISTIC, PROF_PATH);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    std::shared_ptr<std::vector<HcclStatisticData>> commStatisticDataS;
    auto commStatisticData = GenerateCommStatisticData();
    MAKE_SHARED_NO_OPERATION(commStatisticDataS, std::vector<HcclStatisticData>, commStatisticData);
    dataInventory.Inject(std::move(commStatisticDataS));

    MOCKER_CPP(&ResDataFormat::empty).stubs().will(returnValue(true));
    EXPECT_FALSE(assembler.Run());
    MOCKER_CPP(&ResDataFormat::empty).reset();
}