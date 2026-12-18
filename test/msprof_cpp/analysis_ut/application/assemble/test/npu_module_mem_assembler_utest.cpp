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
#include <iostream>
#include <sstream>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/application/summary/npu_module_mem_assembler.h"
#include "analysis/csrc/application/summary/summary_constant.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/npu_module_mem_data.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"

using namespace Analysis::Application;
using namespace Analysis::Domain;
using namespace Analysis::Utils;
using namespace Analysis::Application;

namespace
{
const int DEPTH = 0;
const std::string BASE_PATH = "./npu_module_mem_test";
const std::string PROF_PATH = File::PathJoin({BASE_PATH, "PROF_0"});
const std::string RESULT_PATH = File::PathJoin({PROF_PATH, Analysis::Common::OUTPUT_PATH});
}  // namespace

class NpuModuleMemAssemblerUTest : public testing::Test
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
    }
};

static std::string GetCsvField(const std::string &line, size_t index)
{
    std::vector<std::string> fields;
    std::stringstream stream(line);
    std::string field;
    while (std::getline(stream, field, ','))
    {
        fields.emplace_back(field);
    }
    return index < fields.size() ? fields[index] : std::string();
}

static std::vector<NpuModuleMemData> GenerateTaskData()
{
    std::vector<NpuModuleMemData> res;
    NpuModuleMemData data;
    data.deviceId = 0;                     // deviceId 0
    data.moduleId = 0;                     // moduleId 0
    data.timestamp = 1730343450971455530;  // timestamp 1730343450971455530
    data.totalReserved = 0;                // totalReserved 0
    data.deviceType = "NPU:0";             // deviceType "NPU:0"
    res.push_back(data);                   // 有taskInfo

    data.deviceId = 0;                     // deviceId 0
    data.moduleId = 7;                     // moduleId 7
    data.timestamp = 1730343451031527250;  // timestamp 1730343451031527250
    data.totalReserved = 44417024;         // totalReserved 44417024
    data.deviceType = "NPU:0";             // deviceType "NPU:0"
    res.push_back(data);                   // 有taskInfo

    data.deviceId = 0;                     // deviceId 0
    data.moduleId = 59;                    // moduleId 59, PYPTO
    data.timestamp = 1730343451031527250;  // timestamp 1730343451031527250
    data.totalReserved = 33554432;         // totalReserved 33554432
    data.deviceType = "NPU:0";             // deviceType "NPU:0"
    res.push_back(data);                   // 有taskInfo

    data.deviceId = 0;                     // deviceId 0
    data.moduleId = 78;                    // moduleId 78 未登记，落兜底名，与 moduleId 0 同名
    data.timestamp = 1730343451031527250;  // timestamp 1730343451031527250
    data.totalReserved = 1048576;          // totalReserved 1048576
    data.deviceType = "NPU:0";             // deviceType "NPU:0"
    res.push_back(data);                   // 有taskInfo
    return res;
}

/**
 * test successful
 */
TEST_F(NpuModuleMemAssemblerUTest, ShouldReturnTrueSuccessful)
{
    NpuModuleMemAssembler assembler(PROCESSOR_NAME_NPU_MEM, PROF_PATH);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    std::vector<NpuModuleMemData> data = GenerateTaskData();
    std::shared_ptr<std::vector<NpuModuleMemData>> dataS;
    MAKE_SHARED_NO_OPERATION(dataS, std::vector<NpuModuleMemData>, data);
    dataInventory.Inject(std::move(dataS));
    EXPECT_TRUE(assembler.Run());
    auto files = File::GetOriginData(RESULT_PATH, {NPU_MODULE_MEMORY_NAME}, {});
    EXPECT_EQ(1ul, files.size());
    FileReader reader(files.back());
    std::vector<std::string> res;
    EXPECT_EQ(0ul, reader.ReadText(res));
    EXPECT_EQ(5ul, res.size());
    std::string expectHeader{"Device_id,Component,Timestamp(us),Total Reserved(KB),Device"};
    EXPECT_EQ(expectHeader, res[0]);
    // Component 列由 MODULE_NAME_TABLE 映射；未登记的 moduleId 落兜底名，与 moduleId 0 同名
    const size_t COMPONENT_INDEX = 1;
    EXPECT_EQ("UNKNOWN", GetCsvField(res[1], COMPONENT_INDEX));
    EXPECT_EQ("RUNTIME", GetCsvField(res[2], COMPONENT_INDEX));
    EXPECT_EQ("PYPTO", GetCsvField(res[3], COMPONENT_INDEX));
    EXPECT_EQ("UNKNOWN", GetCsvField(res[4], COMPONENT_INDEX));
}

/**
 * test: 排序只作用于本地数组，不修改数据中心里的数据
 * 输入按 moduleId 逆序，装配结果仍按 (moduleId, timestamp) 升序，且数据中心里的顺序保持不变
 * (同一份数据会被 DB 落盘节点 DB:npu_module_mem 读取，两个节点同级、可能并发)
 */
TEST_F(NpuModuleMemAssemblerUTest, ShouldKeepInventoryOrderWhenSorting)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    std::vector<NpuModuleMemData> data = GenerateTaskData();
    std::reverse(data.begin(), data.end());
    std::vector<uint32_t> inputOrder;
    for (const auto &item : data)
    {
        inputOrder.emplace_back(item.moduleId);
    }
    std::shared_ptr<std::vector<NpuModuleMemData>> dataS;
    MAKE_SHARED_NO_OPERATION(dataS, std::vector<NpuModuleMemData>, data);
    dataInventory.Inject(std::move(dataS));

    NpuModuleMemAssembler assembler(PROCESSOR_NAME_NPU_MODULE_MEM, PROF_PATH);
    EXPECT_TRUE(assembler.Run());

    // 1) 装配结果仍按 (moduleId, timestamp) 升序
    auto files = File::GetOriginData(RESULT_PATH, {NPU_MODULE_MEMORY_NAME}, {});
    ASSERT_EQ(1ul, files.size());
    FileReader reader(files.back());
    std::vector<std::string> res;
    EXPECT_EQ(0ul, reader.ReadText(res));
    ASSERT_EQ(5ul, res.size());
    const size_t COMPONENT_INDEX = 1;
    EXPECT_EQ("UNKNOWN", GetCsvField(res[1], COMPONENT_INDEX));
    EXPECT_EQ("RUNTIME", GetCsvField(res[2], COMPONENT_INDEX));
    EXPECT_EQ("PYPTO", GetCsvField(res[3], COMPONENT_INDEX));
    EXPECT_EQ("UNKNOWN", GetCsvField(res[4], COMPONENT_INDEX));

    // 2) 数据中心里的数据顺序未被改动（注入已转移所有权，从清单重新取只读视图）
    const auto dataView = dataInventory.GetPtr<std::vector<NpuModuleMemData>>();
    ASSERT_NE(nullptr, dataView);
    ASSERT_EQ(inputOrder.size(), dataView->size());
    for (size_t i = 0; i < inputOrder.size(); ++i)
    {
        EXPECT_EQ(inputOrder[i], dataView->at(i).moduleId) << "inventory order changed at index " << i;
    }
}

/**
 * test no data
 */
TEST_F(NpuModuleMemAssemblerUTest, ShouldReturnTrueWhenDataNotExist)
{
    NpuModuleMemAssembler assembler(PROCESSOR_NAME_NPU_MEM, PROF_PATH);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(assembler.Run());
    auto files = File::GetOriginData(RESULT_PATH, {NPU_MEMORY_NAME}, {});
    EXPECT_EQ(0ul, files.size());
}

/**
 * test empty data
 */
TEST_F(NpuModuleMemAssemblerUTest, ShouldReturnFalseWhenDataEmpty)
{
    NpuModuleMemAssembler assembler(PROCESSOR_NAME_NPU_MODULE_MEM, PROF_PATH);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    std::vector<NpuModuleMemData> emptyData;
    std::shared_ptr<std::vector<NpuModuleMemData>> dataS;
    MAKE_SHARED_NO_OPERATION(dataS, std::vector<NpuModuleMemData>, emptyData);
    dataInventory.Inject(std::move(dataS));
    EXPECT_FALSE(assembler.Run());
    auto files = File::GetOriginData(RESULT_PATH, {NPU_MEMORY_NAME}, {});
    EXPECT_EQ(0ul, files.size());
}