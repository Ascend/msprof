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
#include "analysis/csrc/application/timeline/pcie_assembler.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/pcie_data.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"

using namespace Analysis::Application;
using namespace Analysis::Utils;
using namespace Analysis::Domain;
using namespace Analysis::Application;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Common;

namespace
{
const int DEPTH = 0;
const std::string BASE_PATH = "./pcie_assembler_utest";
const std::string PROF_PATH = File::PathJoin(std::vector<std::string>{BASE_PATH, "PROF_0"});
const std::string DEVICE_PATH = File::PathJoin(std::vector<std::string>{PROF_PATH, "device_0"});
const std::string RESULT_PATH = File::PathJoin(std::vector<std::string>{PROF_PATH, Analysis::Common::OUTPUT_PATH});
}  // namespace

class PCIeAssemblerUTest : public testing::Test
{
   protected:
    static void SetUpTestCase()
    {
        if (File::Check(BASE_PATH))
        {
            File::RemoveDir(BASE_PATH, DEPTH);
        }
        EXPECT_TRUE(File::CreateDir(BASE_PATH));
        EXPECT_TRUE(File::CreateDir(PROF_PATH));
        EXPECT_TRUE(File::CreateDir(DEVICE_PATH));
        EXPECT_TRUE(File::CreateDir(RESULT_PATH));
    }
    static void TearDownTestCase()
    {
        EXPECT_TRUE(File::RemoveDir(BASE_PATH, DEPTH));
        dataInventory_.RemoveRestData({});
        GlobalMockObject::verify();
    }
    virtual void SetUp() {
        DataInventory::GetInstance().Reset();
 GlobalMockObject::verify(); }

   protected:
    static DataInventory& dataInventory_;
};
DataInventory& PCIeAssemblerUTest::dataInventory_ = DataInventory::GetInstance();

static std::vector<PCIeData> GeneratePCIeData()
{
    std::vector<PCIeData> res;
    PCIeData data;
    data.deviceId = 0;                      // device 0
    data.timestamp = 1719621074669030430;   // timestamp 1719621074669030430
    data.txPost.avg = 62 * MICRO_SECOND;    // txPost.avg 62 * MICRO_SECOND
    data.rxPost.avg = 0 * MICRO_SECOND;     // rxPost.avg 0 * MICRO_SECOND
    data.txNonpost.avg = 0 * MICRO_SECOND;  // txNonpost.avg 0 * MICRO_SECOND
    data.rxNonpost.avg = 0 * MICRO_SECOND;  // rxNonpost.avg 0 * MICRO_SECOND
    data.txCpl.avg = 0 * MICRO_SECOND;      // txCpl.avg 0 * MICRO_SECOND
    data.rxCpl.avg = 0 * MICRO_SECOND;      // rxCpl.avg 0 * MICRO_SECOND
    data.txNonpostLatency.avg = 257;        // txNonpostLatency.avg 257
    res.push_back(data);

    data.deviceId = 0;                      // device 0
    data.timestamp = 1719621074688865380;   // timestamp 1719621074688865380
    data.txPost.avg = 77 * MICRO_SECOND;    // txPost.avg 77 * MICRO_SECOND
    data.rxPost.avg = 0 * MICRO_SECOND;     // rxPost.avg 0 * MICRO_SECOND
    data.txNonpost.avg = 0 * MICRO_SECOND;  // txNonpost.avg 0 * MICRO_SECOND
    data.rxNonpost.avg = 0 * MICRO_SECOND;  // rxNonpost.avg 0 * MICRO_SECOND
    data.txCpl.avg = 0 * MICRO_SECOND;      // txCpl.avg 0 * MICRO_SECOND
    data.rxCpl.avg = 0 * MICRO_SECOND;      // rxCpl.avg 0 * MICRO_SECOND
    data.txNonpostLatency.avg = 307;        // txNonpostLatency.avg 307
    res.push_back(data);
    return res;
}

TEST_F(PCIeAssemblerUTest, ShouldReturnTrueWhenDataNotExists)
{
    PCIeAssembler assembler;
    EXPECT_TRUE(assembler.Run(PROF_PATH));
}

TEST_F(PCIeAssemblerUTest, ShouldReturnTrueWhenDataAssembleSuccess)
{
    PCIeAssembler assembler;
    std::shared_ptr<std::vector<PCIeData>> dataS;
    auto data = GeneratePCIeData();
    MAKE_SHARED_NO_OPERATION(dataS, std::vector<PCIeData>, data);
    dataInventory_.Inject(std::move(dataS));
    MOCKER_CPP(&Context::GetPidFromInfoJson).stubs().will(returnValue(2328086));  // pid 2328086
    EXPECT_TRUE(assembler.Run(PROF_PATH));
    auto files = File::GetOriginData(RESULT_PATH, {"msprof"}, {});
    EXPECT_EQ(1ul, files.size());
    FileReader reader(files.back());
    std::vector<std::string> res;
    EXPECT_EQ(Analysis::ANALYSIS_OK, reader.ReadText(res));
    std::string expectStr =
        "{\"name\":\"PCIe_cpl\",\"pid\":2383960800,\"tid\":0,\"ts\":\"1719621074669030.430\",\""
        "ph\":\"C\",\"args\":{\"Rx\":0.0,\"Tx\":0.0}},{\"name\":\"PCIe_nonpost\",\"pid\":"
        "2383960800,\"tid\":0,\"ts\":\"1719621074669030.430\",\"ph\":\"C\",\"args\":{\"Rx\":0.0"
        ",\"Tx\":0.0}},{\"name\":\"PCIe_nonpost_latency\",\"pid\":2383960800,\"tid\":0,\"ts\":\""
        "1719621074669030.430\",\"ph\":\"C\",\"args\":{\"Rx\":0.0,\"Tx\":0.257}},{\"name\":\""
        "PCIe_post\",\"pid\":2383960800,\"tid\":0,\"ts\":\"1719621074669030.430\",\"ph\":\"C\","
        "\"args\":{\"Rx\":0.0,\"Tx\":62.0}},{\"name\":\"PCIe_cpl\",\"pid\":2383960800,"
        "\"tid\":0,\"ts\":\"1719621074688865.380\",\"ph\":\"C\",\"args\":{\"Rx\":0.0,\"Tx\":0.0"
        "}},{\"name\":\"PCIe_nonpost\",\"pid\":2383960800,\"tid\":0,\"ts\":\""
        "1719621074688865.380\",\"ph\":\"C\",\"args\":{\"Rx\":0.0,\"Tx\":0.0}},{\"name\":\""
        "PCIe_nonpost_latency\",\"pid\":2383960800,\"tid\":0,\"ts\":\"1719621074688865.380\",\""
        "ph\":\"C\",\"args\":{\"Rx\":0.0,\"Tx\":0.307}},{\"name\":\"PCIe_post\",\"pid\":2383960800"
        ",\"tid\":0,\"ts\":\"1719621074688865.380\",\"ph\":\"C\",\"args\":{\"Rx\":0.0,\"Tx\":"
        "77.0}},{\"name\":\"process_name\",\"pid\":2383960800,\"tid\":0,\"ph\":\"M\","
        "\"args\":{\"name\":\"PCIe\"}},{\"name\":\"process_labels\",\"pid\":2383960800,\"tid\":0,"
        "\"ph\":\"M\",\"args\":{\"labels\":\"NPU 0\"}},{\"name\":\"process_sort_index\",\"pid\":"
        "2383960800,\"tid\":0,\"ph\":\"M\",\"args\":{\"sort_index\":24}},";
    EXPECT_EQ(std::string("[") + expectStr.substr(0, expectStr.size() - 1), res.back());
}

TEST_F(PCIeAssemblerUTest, ShouldReturnFalseWhenDataAssembleFail)
{
    PCIeAssembler assembler;
    std::shared_ptr<std::vector<PCIeData>> dataS;
    auto data = GeneratePCIeData();
    MAKE_SHARED_NO_OPERATION(dataS, std::vector<PCIeData>, data);
    dataInventory_.Inject(std::move(dataS));
    MOCKER_CPP(&Context::GetPidFromInfoJson).stubs().will(returnValue(2328086));  // pid 2328086
    MOCKER_CPP(&JsonEventSink::empty).stubs().will(returnValue(true));
    EXPECT_FALSE(assembler.Run(PROF_PATH));
}

TEST_F(PCIeAssemblerUTest, LargeBandwidthIsPreservedInTimelineJson)
{
    PCIeAssembler assembler;
    auto data = GeneratePCIeData();
    data.resize(1);
    data.front().txPost.avg = 15754ULL * MICRO_SECOND;
    data.front().rxPost.avg = 32000ULL * MICRO_SECOND;
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    inventory.Inject(std::make_shared<std::vector<PCIeData>>(data));
    MOCKER_CPP(&Context::GetPidFromInfoJson).stubs().will(returnValue(2328086));
    ASSERT_TRUE(assembler.Run(PROF_PATH));
    const auto files = File::GetOriginData(RESULT_PATH, {"msprof"}, {});
    ASSERT_EQ(files.size(), 1UL);
    FileReader reader(files.front());
    std::vector<std::string> lines;
    ASSERT_EQ(Analysis::ANALYSIS_OK, reader.ReadText(lines));
    ASSERT_FALSE(lines.empty());
    // The existing JSON writer leaves the array open until the export is finalized.
    auto text = lines.back();
    if (text.back() != ']')
    {
        text += ']';
    }
    const auto events = nlohmann::json::parse(text);
    bool found = false;
    for (const auto& event : events)
    {
        if (event.at("name") == "PCIe_post")
        {
            EXPECT_DOUBLE_EQ(event.at("args").at("Tx").get<double>(), 15754.0);
            EXPECT_DOUBLE_EQ(event.at("args").at("Rx").get<double>(), 32000.0);
            found = true;
        }
    }
    EXPECT_TRUE(found);
}
