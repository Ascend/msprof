/* -------------------------------------------------------------------------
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

#include <algorithm>

#include "analysis/csrc/application/summary/summary_factory.h"
#include "analysis/csrc/application/summary/summary_manager.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/ascend_task_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/msprof_tx_host_data.h"
#include "analysis/csrc/infrastructure/process/include/process_control.h"
#include "analysis/csrc/infrastructure/process/include/topo_callback_process.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "gtest/gtest.h"

using namespace Analysis::Application;
using namespace Analysis::Common;
using namespace Analysis::Domain;
using namespace Analysis::Infra;
using namespace Analysis::Utils;

namespace
{
const std::string PROF = "./msprof_tx_summary_export_test";
const std::string HEADER =
    "Device_id,pid,tid,category,event_type,payload_type,payload_value,Start_time(us),End_time(us),"
    "message_type,message,domain,Device Start_time(us),Device End_time(us)";

class MsprofTxSummaryUTest : public testing::Test
{
   protected:
    void SetUp() override
    {
        inventory.Reset();
        ASSERT_TRUE(File::CreateDir(PROF));
        ASSERT_TRUE(File::CreateDir(File::PathJoin({PROF, OUTPUT_PATH})));
        DeliverableConsumer::Instance().ResetOk();
    }

    void TearDown() override
    {
        inventory.Reset();
        DeliverableConsumer::Instance().ResetOk();
        EXPECT_TRUE(File::RemoveDir(PROF, 0));
    }

    void CheckCsv(const std::vector<std::string> &expected)
    {
        auto assembler = SummaryFactory::GetAssemblerByName(PROCESSOR_NAME_MSTX, PROF);
        ASSERT_NE(nullptr, assembler);
        ASSERT_TRUE(assembler->Run());
        CheckCsvContent(expected);
    }

    void CheckCsvContent(const std::vector<std::string> &expected)
    {
        const auto files = File::GetOriginData(File::PathJoin({PROF, OUTPUT_PATH}), {"msprof_tx"}, {});
        if (expected.empty())
        {
            EXPECT_TRUE(files.empty());
            return;
        }
        ASSERT_EQ(1U, files.size());
        std::vector<std::string> lines;
        ASSERT_EQ(Analysis::ANALYSIS_OK, FileReader(files.front()).ReadText(lines));
        EXPECT_EQ(expected, lines);
    }

    DataInventory &inventory = DataInventory::GetInstance();
};

TEST_F(MsprofTxSummaryUTest, RegistersOneRootForDefaultAndSelectedSummary)
{
    const TopoNodeId root{TopoNodeStage::SUMMARY_GENERATION, PROCESSOR_NAME_MSTX};
    std::vector<TopoNodeId> roots;
    ASSERT_TRUE(SummaryManager::GetTopologyRoots({}, roots));
    EXPECT_EQ(1, std::count(roots.begin(), roots.end(), root));
    roots.clear();
    ASSERT_TRUE(SummaryManager::GetTopologyRoots({"msprof_tx"}, roots));
    EXPECT_EQ((std::vector<TopoNodeId>{root}), roots);
}

TEST_F(MsprofTxSummaryUTest, KeepsOrdinaryHostFieldsWithoutDeviceData)
{
    auto hosts = std::make_shared<std::vector<MsprofTxHostData>>(1);
    auto &host = hosts->front();
    host.pid = 101;
    host.tid = 102;
    host.category = 7;
    host.eventType = 0;
    host.payloadType = 2;
    host.payloadValue = 12;
    host.messageType = 1;
    host.message = "mark";
    host.timestamp = 1234;
    host.end = 1234;
    ASSERT_TRUE(inventory.Inject(std::move(hosts), Analysis::Common::HOST_ID));
    CheckCsv({HEADER, "host,101,102,7,marker,2,12,1.234\t,1.234\t,1,mark,N/A,N/A,N/A"});
}

TEST_F(MsprofTxSummaryUTest, ExportsHostRowAndReportsFailureWhenDeviceProcessorFails)
{
    TopoBuildContext context;
    context.profPath = PROF;
    context.scopeContexts["export"] = std::make_shared<Analysis::Infra::Context>();
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    std::vector<TopoNodeId> roots;
    ASSERT_TRUE(SummaryManager::GetTopologyRoots({"msprof_tx"}, roots));
    ASSERT_TRUE(builder.Build(context, roots, graph));

    auto hosts = std::make_shared<std::vector<MsprofTxHostData>>(1);
    auto &host = hosts->front();
    host.pid = 8;
    host.tid = 9;
    host.eventType = 2;
    host.timestamp = 3000;
    host.end = 4000;
    host.connectionId = START_CONNECTION_ID_MSTX + 1;
    host.message = "range";
    host.domain = "test";
    ASSERT_TRUE(inventory.Inject(std::move(hosts), Analysis::Common::HOST_ID));

    const auto &keys = builder.GetRuntimeNodeKeys();
    graph.at(keys.at({TopoNodeStage::DATA_PROCESSING, PROCESSOR_NAME_MSTX, "export"})).creator = []
    { return std::unique_ptr<Process>(new TopoCallbackProcess([] { return true; })); };
    graph.at(keys.at({TopoNodeStage::DATA_PROCESSING, PROCESSOR_NAME_DEVICE_TX, "export"})).creator = []
    { return std::unique_ptr<Process>(new TopoCallbackProcess([] { return false; })); };
    ProcessControl executor(graph);
    EXPECT_FALSE(executor.ExecuteProcess());
    CheckCsvContent({HEADER, "host,8,9,N/A,start/end,N/A,N/A,3.000\t,4.000\t,N/A,range,test,N/A,N/A"});
}

TEST_F(MsprofTxSummaryUTest, OrdersHostEventsAndEmitsEachMatchingDeviceWithoutDroppingUnmatchedHost)
{
    auto hosts = std::make_shared<std::vector<MsprofTxHostData>>(2);
    auto &host = hosts->front();
    host.pid = 8;
    host.tid = 9;
    host.eventType = 2;
    host.timestamp = 5000;
    host.end = 6000;
    host.connectionId = START_CONNECTION_ID_MSTX + 1;
    host.message = "a,\"b\"";
    host.domain = "test,domain";
    auto &other = hosts->back();
    other = host;
    other.timestamp = 3000;
    other.end = 4000;
    other.connectionId = START_CONNECTION_ID_MSTX + 2;
    other.message = "other";
    other.domain = "test";
    auto devices = std::make_shared<std::vector<MsprofTxDeviceData>>(2);
    auto &device = devices->front();
    device.connectionId = host.connectionId;
    device.deviceId = 1;
    device.timestamp = 5555;
    device.duration = 250;
    devices->back() = device;
    devices->back().deviceId = 0;
    devices->back().timestamp = 5100;
    ASSERT_TRUE(inventory.Inject(std::move(hosts), Analysis::Common::HOST_ID));
    ASSERT_TRUE(inventory.Inject(std::move(devices)));
    const std::string common = ",8,9,N/A,start/end,N/A,N/A,5.000\t,6.000\t,N/A,\"a,\"\"b\"\"\",\"test,domain\",";
    CheckCsv({HEADER, "host,8,9,N/A,start/end,N/A,N/A,3.000\t,4.000\t,N/A,other,test,N/A,N/A",
              "0" + common + "5.100\t,5.350\t", "1" + common + "5.555\t,5.805\t"});
}

TEST_F(MsprofTxSummaryUTest, PreservesEqualTimeHostOrderAcrossCsvBatches)
{
    auto hosts = std::make_shared<std::vector<MsprofTxHostData>>(CSV_ROW_BATCH + 1);
    std::vector<std::string> expected{HEADER};
    for (size_t i = 0; i < hosts->size(); ++i)
    {
        auto &host = hosts->at(i);
        host.pid = 9;
        host.tid = 7;
        host.eventType = 3;
        host.timestamp = 1000;
        host.end = 1000;
        host.message = std::to_string(i);
        host.domain = "domain";
        host.connectionId = START_CONNECTION_ID_MSTX + i;
        expected.emplace_back("host,9,7,N/A,marker_ex,N/A,N/A,1.000\t,1.000\t,N/A," + std::to_string(i) +
                              ",domain,N/A,N/A");
    }
    ASSERT_TRUE(inventory.Inject(std::move(hosts), Analysis::Common::HOST_ID));
    CheckCsv(expected);
}

TEST_F(MsprofTxSummaryUTest, SkipsDeviceOnlyRecords)
{
    auto devices = std::make_shared<std::vector<MsprofTxDeviceData>>(1);
    ASSERT_TRUE(inventory.Inject(std::move(devices)));
    CheckCsv({});
}
}  // namespace
