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
#include <map>
#include <memory>
#include <stdexcept>
#include <tuple>
#include <typeindex>
#include <utility>

#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"
#include "nlohmann/json.hpp"

#include "analysis/csrc/application/deliverable_consumer.h"
#include "analysis/csrc/application/include/report_map.h"
#include "analysis/csrc/application/timeline/ascend_hardware_assembler.h"
#include "analysis/csrc/application/timeline/cann_assembler.h"
#include "analysis/csrc/application/timeline/device_tx_assembler.h"
#include "analysis/csrc/application/timeline/json_constant.h"
#include "analysis/csrc/application/timeline/msprof_tx_assembler.h"
#include "analysis/csrc/application/timeline/timeline_factory.h"
#include "analysis/csrc/application/timeline/timeline_manager.h"
#include "analysis/csrc/domain/data_process/ai_task/hash_init_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/mstx_resource_name_processor.h"
#include "analysis/csrc/domain/entities/json_trace/include/meta_data_event.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/api_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/msprof_tx_host_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/mstx_resource_name_data.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/context/include/context.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/process/include/process_control.h"
#include "analysis/csrc/infrastructure/process/include/topo_callback_process.h"
#include "analysis/csrc/infrastructure/utils/file.h"

using namespace Analysis::Application;
using namespace Analysis::Domain;
using namespace Analysis::Infra;

namespace
{
const std::string PROF_PATH = "./timeline_test/PROF_0";

template <typename T, typename U>
bool HasInput(const std::vector<T>& inputs, const U& value)
{
    return std::find(inputs.begin(), inputs.end(), value) != inputs.end();
}

class TopologyRegistryGuard
{
   public:
    TopologyRegistryGuard() : backup_(TopoNodeRegistry::GetDefinitions()) {}
    ~TopologyRegistryGuard() { TopoNodeRegistry::MutableDefinitions() = backup_; }

   private:
    TopoNodeCollection backup_;
};
}  // namespace

TEST(TimelineManagerUTest, ShouldBuildSelectedNodesWithPreAndPostDump)
{
    const std::vector<std::string> selection{"npu_mem"};
    std::vector<TopoNodeId> roots;
    TimelineManager::GetTopologyRoots(selection, roots);
    ASSERT_EQ(roots.size(), 2UL);
    EXPECT_EQ(roots[0], (TopoNodeId{TopoNodeStage::TIMELINE_EXPORT, PROCESS_NPU_MEM}));
    EXPECT_EQ(roots[1], (TopoNodeId{TopoNodeStage::FLOW_CONTROL, "TIMELINE:POST_DUMP"}));

    TopoBuildContext context;
    context.scopeContexts["export"] = std::make_shared<Analysis::Infra::Context>();
    context.scopeContexts["host"] = std::make_shared<Analysis::Infra::Context>();
    DataInventory::GetInstance().Reset();
    context.profPath = PROF_PATH;
    RuntimeProcessCollection processes;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(context, roots, processes));
    const auto& keys = builder.GetRuntimeNodeKeys();
    EXPECT_EQ(keys.count({TopoNodeStage::DATA_PROCESSING, PROCESSOR_NAME_MSTX_RESOURCE_NAME, "export"}), 0U);

    RuntimeProcessCollection::const_iterator pre = processes.end();
    RuntimeProcessCollection::const_iterator timeline = processes.end();
    const RuntimeProcessInfo* postDump = nullptr;
    for (const auto& process : processes)
    {
        if (process.second.processName == "TIMELINE:PRE_DUMP")
        {
            pre = processes.find(process.first);
        }
        else if (process.second.processName == PROCESS_NPU_MEM && process.second.paramTypes.size() == 1UL)
        {
            timeline = processes.find(process.first);
            EXPECT_EQ(process.second.paramTypes.size(), 1UL);
        }
        else if (process.second.processName == "TIMELINE:POST_DUMP")
        {
            postDump = &process.second;
        }
    }
    ASSERT_NE(pre, processes.end());
    ASSERT_NE(timeline, processes.end());
    ASSERT_NE(postDump, nullptr);
    const RuntimeProcessKey preKey = pre->first;
    const RuntimeProcessKey timelineKey = timeline->first;
    EXPECT_TRUE(pre->second.runOnDependencyFailure);
    EXPECT_FALSE(timeline->second.runOnDependencyFailure);
    EXPECT_TRUE(postDump->runOnDependencyFailure);
    EXPECT_NE(std::find(timeline->second.processDependence.begin(), timeline->second.processDependence.end(), preKey),
              timeline->second.processDependence.end());
    EXPECT_NE(std::find(postDump->processDependence.begin(), postDump->processDependence.end(), preKey),
              postDump->processDependence.end());
    EXPECT_NE(std::find(postDump->processDependence.begin(), postDump->processDependence.end(), timelineKey),
              postDump->processDependence.end());
    EXPECT_TRUE(postDump->completionDependence.empty());
}

TEST(TimelineManagerUTest, ShouldBuildOnlySelectedReports)
{
    std::vector<TopoNodeId> roots;
    TimelineManager::GetTopologyRoots({"ascend"}, roots);
    ASSERT_EQ(roots.size(), 2UL);
    EXPECT_EQ(roots.front(), (TopoNodeId{TopoNodeStage::TIMELINE_EXPORT, PROCESS_TASK}));
}

TEST(TimelineManagerUTest, ResourceNamesAreOnlyInputToTheSelectedAssemblers)
{
    TopoBuildContext context;
    context.scopeContexts["export"] = std::make_shared<Analysis::Infra::Context>();
    context.scopeContexts["host"] = std::make_shared<Analysis::Infra::Context>();
    DataInventory::GetInstance().Reset();
    TimelineManager::GetTopologyRoots({"ascend", "device_tx", "cann", "msproftx"}, context.selectedExportRoots);
    // The unified pipeline passes the selected reports separately from the graph entry point.
    const TopoNodeId post{TopoNodeStage::FLOW_CONTROL, TIMELINE_POST_DUMP, "export"};
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(context, {post}, graph));
    const auto& keys = builder.GetRuntimeNodeKeys();
    const auto names = keys.at({TopoNodeStage::DATA_PROCESSING, PROCESSOR_NAME_MSTX_RESOURCE_NAME, "export"});
    EXPECT_FALSE(graph.at(names).mandatory);
    // The reader must wait for the map and keep it alive until it has indexed the names.
    EXPECT_TRUE(HasInput(graph.at(names).processDependence,
                         keys.at({TopoNodeStage::DATA_PROCESSING, PROCESSOR_NAME_HASH, "export"})));
    EXPECT_TRUE(HasInput(graph.at(names).paramTypes, typeid(StreamMap)));
    for (const auto& layer : {PROCESS_TASK, PROCESS_DEVICE_TX, PROCESS_API, PROCESS_MSPROFTX})
    {
        SCOPED_TRACE(layer);
        const auto key = keys.at({TopoNodeStage::TIMELINE_EXPORT, layer, "export"});
        EXPECT_FALSE(HasInput(graph.at(key).completionDependence, names));
        EXPECT_TRUE(HasInput(graph.at(key).processDependence, names));
        EXPECT_TRUE(HasInput(graph.at(key).paramTypes, typeid(MstxResourceNameData)));
    }
    // Stream titles are written by the two assemblers themselves, so no extra writer node may reappear.
    EXPECT_EQ(keys.count({TopoNodeStage::TIMELINE_EXPORT, "TIMELINE:STREAM_NAME", "export"}), 0U);
    EXPECT_TRUE(graph.at(keys.at(post)).paramTypes.empty());
}

TEST(TimelineManagerUTest, PreDumpShouldOnlyWaitForMsprofTxHostData)
{
    TopoBuildContext context;
    context.scopeContexts["export"] = std::make_shared<Analysis::Infra::Context>();
    context.scopeContexts["host"] = std::make_shared<Analysis::Infra::Context>();
    DataInventory::GetInstance().Reset();
    const std::vector<TopoNodeId> npuMemRoots{{TopoNodeStage::TIMELINE_EXPORT, PROCESS_NPU_MEM}};
    EXPECT_TRUE(TimelineManager::ResolveTimelinePreDumpDependencies(context, npuMemRoots).empty());

    const std::vector<TopoNodeId> msprofTxRoots{{TopoNodeStage::TIMELINE_EXPORT, PROCESS_MSPROFTX}};
    const std::vector<TopoNodeId> dependencies =
        TimelineManager::ResolveTimelinePreDumpDependencies(context, msprofTxRoots);
    ASSERT_EQ(dependencies.size(), 1UL);
    EXPECT_EQ(dependencies.front(), (TopoNodeId{TopoNodeStage::DATA_PROCESSING, PROCESSOR_NAME_MSTX}));
}

TEST(TimelineManagerUTest, PreDumpShouldDeclareMsprofTxHostData)
{
    const TopoNodeDefinition* definition =
        TopoNodeRegistry::Find({TopoNodeStage::FLOW_CONTROL, "TIMELINE:PRE_DUMP"});
    ASSERT_NE(definition, nullptr);
    EXPECT_EQ(definition->inputDataTypes, std::vector<std::type_index>{typeid(std::vector<MsprofTxHostData>)});
    EXPECT_NE(definition->dependencyResolver, nullptr);
    EXPECT_EQ(definition->completionDependencyResolver, nullptr);
    EXPECT_TRUE(definition->runOnDependencyFailure);
}

TEST(TimelineManagerUTest, FailedMsprofTxProcessorDoesNotBlockOtherLayersOrJsonFinalization)
{
    const std::string output = "./timeline_branch_isolation_test";
    if (File::Exist(output))
    {
        ASSERT_TRUE(File::RemoveDir(output, 0));
    }
    ASSERT_TRUE(File::CreateDir(output));
    struct OutputGuard
    {
        std::string path;
        ~OutputGuard() { File::RemoveDir(path, 0); }
    } outputGuard{output};
    TopologyRegistryGuard registryGuard;
    auto& processor = TopoNodeRegistry::MutableDefinitions().at({TopoNodeStage::DATA_PROCESSING, PROCESSOR_NAME_MSTX});
    processor.processDependencies.clear();
    processor.dependencyResolver = nullptr;
    processor.inputDataTypes.clear();
    processor.creatorFactory = [](const TopoBuildContext&)
    {
        return []() -> std::unique_ptr<Process>
        {
            return std::unique_ptr<Process>(new TopoCallbackProcess([]() { return false; }));
        };
    };
    const TopoNodeId good{TopoNodeStage::TIMELINE_EXPORT, PROCESS_NPU_MEM};
    auto& layer = TopoNodeRegistry::MutableDefinitions().at(good);
    layer.processDependencies = {{TopoNodeStage::FLOW_CONTROL, "TIMELINE:PRE_DUMP"}};
    layer.inputDataTypes.clear();
    // Keep the real NPU memory assembler: it contributes no events without input data.
    TopoBuildContext context;
    context.profPath = PROF_PATH;
    context.scopeContexts["export"] = std::make_shared<Analysis::Infra::Context>();
    context.scopeContexts["host"] = std::make_shared<Analysis::Infra::Context>();
    DataInventory::GetInstance().Reset();
    std::vector<TopoNodeId> roots;
    TimelineManager::GetTopologyRoots({"msproftx", "npu_mem"}, roots);
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(context, roots, graph));
    ProcessControl executor(graph);
    EXPECT_FALSE(executor.ExecuteProcess());
    const auto results = executor.GetRuntimeResults();
    const auto& keys = builder.GetRuntimeNodeKeys();
    EXPECT_EQ(results.at(keys.at({TopoNodeStage::DATA_PROCESSING, PROCESSOR_NAME_MSTX, "export"})).state,
              RuntimeProcessState::FAILED);
    EXPECT_EQ(results.at(keys.at({TopoNodeStage::TIMELINE_EXPORT, PROCESS_MSPROFTX, "export"})).state,
              RuntimeProcessState::BLOCKED);
    EXPECT_EQ(results.at(keys.at({good.stage, good.name, "export"})).state, RuntimeProcessState::SUCCEEDED);
    EXPECT_EQ(results.at(keys.at({TopoNodeStage::FLOW_CONTROL, "TIMELINE:POST_DUMP", "export"})).state,
              RuntimeProcessState::SUCCEEDED);
    const auto files = File::GetOriginData(output, {MSPROF_JSON_FILE}, {});
    EXPECT_TRUE(files.empty());
}

TEST(TimelineManagerUTest, PostDumpRunsAfterPreDumpFailureWithoutCreatingEmptyFiles)
{
    const std::string output = "./timeline_pre_failure_cleanup_test";
    if (File::Exist(output)) { ASSERT_TRUE(File::RemoveDir(output, 0)); }
    ASSERT_TRUE(File::CreateDir(output));
    struct OutputGuard
    {
        std::string path;
        ~OutputGuard() { File::RemoveDir(path, 0); }
    } outputGuard{output};
    TopologyRegistryGuard registryGuard;
    auto& definitions = TopoNodeRegistry::MutableDefinitions();
    const TopoNodeId pre{TopoNodeStage::FLOW_CONTROL, "TIMELINE:PRE_DUMP"};
    definitions.at(pre).creatorFactory = [](const TopoBuildContext&)
    {
        return []() -> std::unique_ptr<Process>
        {
            return std::unique_ptr<Process>(new TopoCallbackProcess([]()
            {
                // Simulate initialization failing before any assembler contributes events.
                EXPECT_TRUE(TimelineManager::PreDumpJson());
                return false;
            }));
        };
    };
    const TopoNodeId layer{TopoNodeStage::TIMELINE_EXPORT, PROCESS_NPU_MEM};
    definitions.at(layer).processDependencies = {pre};
    definitions.at(layer).inputDataTypes.clear();
    TopoBuildContext context;
    context.profPath = PROF_PATH;
    context.scopeContexts["export"] = std::make_shared<Analysis::Infra::Context>();
    context.scopeContexts["host"] = std::make_shared<Analysis::Infra::Context>();
    DataInventory::GetInstance().Reset();
    std::vector<TopoNodeId> roots;
    TimelineManager::GetTopologyRoots({"npu_mem"}, roots);
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(context, roots, graph));
    ProcessControl executor(graph);
    EXPECT_FALSE(executor.ExecuteProcess());
    const auto results = executor.GetRuntimeResults();
    const auto& keys = builder.GetRuntimeNodeKeys();
    EXPECT_EQ(results.at(keys.at({pre.stage, pre.name, "export"})).state, RuntimeProcessState::FAILED);
    EXPECT_EQ(results.at(keys.at({layer.stage, layer.name, "export"})).state, RuntimeProcessState::BLOCKED);
    EXPECT_EQ(results.at(keys.at({TopoNodeStage::FLOW_CONTROL, "TIMELINE:POST_DUMP", "export"})).state,
              RuntimeProcessState::SUCCEEDED);
    const auto files = File::GetOriginData(output, {MSPROF_JSON_FILE}, {});
    EXPECT_TRUE(files.empty());
}

TEST(TimelineManagerUTest, ShouldBuildAllRegisteredReports)
{
    std::vector<TopoNodeId> roots;
    TimelineManager::GetTopologyRoots(GetAllTimelineJsonKeys(), roots);
    ASSERT_FALSE(roots.empty());
    EXPECT_EQ(roots.back(), (TopoNodeId{TopoNodeStage::FLOW_CONTROL, "TIMELINE:POST_DUMP"}));
    for (std::vector<TopoNodeId>::const_iterator it = roots.begin(); it != roots.end() - 1; ++it)
    {
        EXPECT_EQ(it->stage, TopoNodeStage::TIMELINE_EXPORT);
        EXPECT_NE(TopoNodeRegistry::Find(*it), nullptr);
    }
}

TEST(TimelineManagerUTest, ShouldSkipExecutionListNodeWithoutRegistration)
{
    TopologyRegistryGuard guard;
    TopoNodeRegistry::MutableDefinitions().erase({TopoNodeStage::TIMELINE_EXPORT, PROCESS_NPU_MEM});
    std::vector<TopoNodeId> roots;
    TimelineManager::GetTopologyRoots({"npu_mem"}, roots);
    ASSERT_EQ(roots.size(), 1UL);
    EXPECT_EQ(roots.front(), (TopoNodeId{TopoNodeStage::FLOW_CONTROL, "TIMELINE:POST_DUMP"}));
}

TEST(TimelineManagerUTest, ShouldNotCreateJsonWhenNoAssemblerWritesEvents)
{
    const std::string basePath = "./timeline_empty_json_test";
    const std::string profPath = File::PathJoin({basePath, "PROF_0"});
    const std::string outputPath = File::PathJoin({profPath, Analysis::Common::OUTPUT_PATH});
    if (File::Exist(basePath))
    {
        ASSERT_TRUE(File::RemoveDir(basePath, 0));
    }
    ASSERT_TRUE(File::CreateDir(basePath));
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(outputPath));

    ASSERT_TRUE(TimelineManager::PreDumpJson());
    ASSERT_TRUE(TimelineManager::PostDumpJson());

    const std::vector<std::string> files = File::GetOriginData(outputPath, {MSPROF_JSON_FILE}, {});
    EXPECT_TRUE(files.empty());
    EXPECT_TRUE(File::RemoveDir(basePath, 0));
}

class TimelineResourceNamesUTest : public testing::Test
{
   protected:
    using NameRow = std::tuple<int, int, int, int, std::string, std::string, std::string, uint64_t, int, int>;
    const std::string profPath = "./PROF_timeline_resource_names";
    const std::string output = File::PathJoin({profPath, Analysis::Common::OUTPUT_PATH});
    const std::string dbPath = File::PathJoin({profPath, "host", "sqlite", "msproftx.db"});

    void SetUp() override
    {
        const auto host = File::PathJoin({profPath, "host"});
        const auto sqlite = File::PathJoin({host, "sqlite"});
        ASSERT_TRUE(File::CreateDir(profPath));
        ASSERT_TRUE(File::CreateDir(host));
        ASSERT_TRUE(File::CreateDir(sqlite));
        ASSERT_TRUE(File::CreateDir(output));
        MOCKER_CPP(&Analysis::Domain::Environment::Context::GetPidFromInfoJson).stubs().will(returnValue(123U));
    }

    void TearDown() override
    {
        GlobalMockObject::verify();
        File::RemoveDir(profPath, 0);
    }

    template <typename T>
    static bool InjectStreamActivity(T activity, uint32_t streamId)
    {
        DataInventory& inventory = DataInventory::GetInstance();
        activity.deviceId = 0;
        activity.streamId = streamId;
        activity.timestamp = 1000;
        activity.duration = 300;
        return inventory.Inject(std::make_shared<std::vector<T>>(1, activity));
    }

    void StoreNames(const std::vector<NameRow>& rows)
    {
        const std::string table = "MstxResourceName";
        DBRunner db(dbPath);
        ASSERT_TRUE(db.CreateTable(table, {{"pid", "INTEGER"},
                                           {"tid", "INTEGER"},
                                           {"resource_type", "INTEGER"},
                                           {"identifier_kind", "INTEGER"},
                                           {"resource_id", "TEXT"},
                                           {"domain_hash", "TEXT"},
                                           {"name", "TEXT"},
                                           {"timestamp", "INTEGER"},
                                           {"device_id", "INTEGER"},
                                           {"stream_id", "INTEGER"}}));
        ASSERT_TRUE(db.InsertData(table, rows));
    }

    void CheckStreamExport(const std::string& report, uint32_t streamId, const std::string& expectedTitle)
    {
        const bool deviceTx = report == "device_tx";
        SCOPED_TRACE(report);
        TopoBuildContext context;
        context.profPath = profPath;
        context.scopeContexts["export"] = std::make_shared<Analysis::Infra::Context>();
        context.scopeContexts["host"] = std::make_shared<Analysis::Infra::Context>();
        DataInventory::GetInstance().Reset();
        std::vector<TopoNodeId> roots;
        TimelineManager::GetTopologyRoots({report}, roots);
        RuntimeProcessCollection graph;
        TopoGraphBuilder builder;
        ASSERT_TRUE(builder.Build(context, roots, graph));
        const auto& keys = builder.GetRuntimeNodeKeys();
        const auto& other = deviceTx ? PROCESS_TASK : PROCESS_DEVICE_TX;
        EXPECT_EQ(keys.count({TopoNodeStage::TIMELINE_EXPORT, other, "export"}), 0U);

        // Supply device activity, but let the real processors load the stream map and names from SQLite.
        AscendTaskData task;
        task.hostType = "KERNEL_AICORE";
        ASSERT_TRUE(deviceTx ? InjectStreamActivity(MsprofTxDeviceData{}, streamId)
                             : InjectStreamActivity(task, streamId));
        for (auto& node : graph)
        {
            auto& process = node.second;
            if (process.stage == TopoNodeStage::DATA_PROCESSING &&
                process.processName != PROCESSOR_NAME_HASH && process.processName != PROCESSOR_NAME_MSTX_RESOURCE_NAME)
            {
                process.creator = []() -> std::unique_ptr<Process>
                {
                    return std::unique_ptr<Process>(new TopoCallbackProcess([]() { return true; }));
                };
            }
        }
        ProcessControl executor(graph);
        ASSERT_TRUE(executor.ExecuteProcess());
        const auto reader = keys.at({TopoNodeStage::DATA_PROCESSING, PROCESSOR_NAME_MSTX_RESOURCE_NAME, "export"});
        EXPECT_EQ(executor.GetRuntimeResults().at(reader).state, RuntimeProcessState::SUCCEEDED);
        const auto files = File::GetOriginData(output, {MSPROF_JSON_FILE}, {});
        ASSERT_EQ(files.size(), deviceTx ? 2U : 1U);
        EXPECT_EQ(File::GetOriginData(output, {MSPROF_TX_FILE}, {}).size(), deviceTx ? 1U : 0U);
        for (const auto& file : files)
        {
            nlohmann::json events;
            ASSERT_EQ(FileReader(file).ReadJson(events), Analysis::ANALYSIS_OK);
            std::vector<std::string> labels;
            for (const auto& event : events)
            {
                if (event.at("name") == META_DATA_THREAD_NAME)
                {
                    labels.push_back(event.at("args").at("name").get<std::string>());
                }
            }
            EXPECT_EQ(labels, std::vector<std::string>{expectedTitle});
            ASSERT_TRUE(File::DeleteFile(file));
        }
    }
};

TEST_F(TimelineResourceNamesUTest, WritesNamingCallsWithoutOrdinaryTxInBothTimelines)
{
    const uint64_t timeNs = 1717575960208020758ULL;
    const std::string handle = "18446744073709551615";
    const std::vector<NameRow> rows{
        {123, 99, 5, 0, "42", "17", "default category", timeNs, -1, -1},
        {123, 99, 5, 0, "42", handle, "other domain", timeNs, -1, -1},
        {123, 99, 7, 1, handle, "17", "context", timeNs, -1, -1},
        {123, 99, 4, 1, handle, "17", "process_name", timeNs, -1, -1},
        {123, 99, 2, 0, "0", "17", "accelerator", timeNs, -1, -1},
        {123, 99, 2, 0, "0", "17", "renamed", timeNs + 1, -1, -1},
    };
    ASSERT_NO_FATAL_FAILURE(StoreNames(rows));
    // Exercise the selected Host graph with valid clock metadata but no MsprofTx or MsprofTxEx table.
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetProfTimeRecordInfo).stubs().will(returnValue(true));
    MOCKER_CPP(&Analysis::Domain::Environment::Context::GetSyscntConversionParams).stubs().will(returnValue(true));
    TopoBuildContext context;
    context.profPath = profPath;
    context.scopeContexts["export"] = std::make_shared<Analysis::Infra::Context>();
    context.scopeContexts["host"] = std::make_shared<Analysis::Infra::Context>();
    DataInventory::GetInstance().Reset();
    std::vector<TopoNodeId> roots;
    TimelineManager::GetTopologyRoots({"msproftx"}, roots);
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(context, roots, graph));
    ProcessControl executor(graph);
    ASSERT_TRUE(executor.ExecuteProcess());

    const auto files = File::GetOriginData(output, {MSPROF_JSON_FILE}, {});
    ASSERT_EQ(files.size(), 2U);
    ASSERT_EQ(File::GetOriginData(output, {MSPROF_TX_FILE}, {}).size(), 1U);
    const uint32_t pid = (123U << HIGH_BIT_OFFSET) | (LAYER_FRAMEWORK_SORT << MIDDLE_BIT_OFFSET) | HOST_PID;
    const std::vector<std::string> types{"Category", "Category", "Context", "Event", "Device", "Device"};
    for (const auto& file : files)
    {
        nlohmann::json events;
        ASSERT_EQ(FileReader(file).ReadJson(events), Analysis::ANALYSIS_OK);
        size_t index = 0;
        size_t titles = 0;
        for (const auto& event : events)
        {
            EXPECT_EQ(event.at("pid"), pid);
            if (event.at("name") == META_DATA_THREAD_NAME)
            {
                EXPECT_EQ(event.at("args").at("name"), "Thread 99");
                ++titles;
            }
            if (event.at("ph") != "X")
            {
                continue;
            }
            ASSERT_LT(index, rows.size());
            const auto& row = rows[index];
            const auto& args = event.at("args");
            EXPECT_EQ(event.at("tid"), 99);
            EXPECT_EQ(event.at("dur"), 0);
            EXPECT_EQ(event.at("ts"), index == 5 ? "1717575960208020.759" : "1717575960208020.758");
            EXPECT_EQ(event.at("name"), "MSTX " + types[index] + ": " + std::get<6>(row));
            EXPECT_EQ(args.at("event_type"), "resource_name");
            EXPECT_EQ(args.at("resource_type"), types[index]);
            EXPECT_EQ(args.at("resource_id"), std::get<4>(row));
            EXPECT_EQ(args.at("domain_hash"), std::get<5>(row));
            EXPECT_EQ(args.at("resource_name"), std::get<6>(row));
            ++index;
        }
        EXPECT_EQ(index, rows.size());
        EXPECT_EQ(titles, 1U);
    }
}

TEST_F(TimelineResourceNamesUTest, SelectedStreamProducerWritesTitlesWithoutEnablingTheOtherReport)
{
    ASSERT_NO_FATAL_FAILURE(StoreNames({{123, 99, 3, 1, "4567", "0", "copy stream", 10, 0, 9}}));
    ASSERT_NO_FATAL_FAILURE(CheckStreamExport("ascend", 9, "copy stream"));
    ASSERT_NO_FATAL_FAILURE(CheckStreamExport("device_tx", 9, "copy stream"));
}

TEST_F(TimelineResourceNamesUTest, SelectedReportResolvesPhysicalStreamFromGeMapping)
{
    ASSERT_NO_FATAL_FAILURE(StoreNames({{123, 99, 3, 1, "4567", "0", "copy stream", 10, 0, 40}}));
    DBRunner db(File::PathJoin({profPath, "host", "sqlite", "ge_logic_stream_info.db"}));
    const std::string table = "GeLogicStreamInfo";
    ASSERT_TRUE(db.CreateTable(table, {{"physic_stream", "INTEGER"}, {"logic_stream", "INTEGER"}}));
    const std::vector<std::tuple<uint32_t, uint32_t>> streams{{11, 40}};
    ASSERT_TRUE(db.InsertData(table, streams));

    // Device TX must retain the map even when the Task report, another consumer of the map, is absent.
    ASSERT_NO_FATAL_FAILURE(CheckStreamExport("device_tx", 11, "copy stream"));
    ASSERT_NO_FATAL_FAILURE(CheckStreamExport("ascend", 11, "copy stream"));
}

TEST_F(TimelineResourceNamesUTest, BrokenNameTableFallsBackToTheDefaultStreamTitle)
{
    DBRunner db(dbPath);
    ASSERT_TRUE(db.CreateTable("MstxResourceName", {{"pid", "INTEGER"}}));
    // An unreadable name table counts as "no naming data", so the report keeps its default title instead of vanishing.
    ASSERT_NO_FATAL_FAILURE(CheckStreamExport("device_tx", 9, "Stream 9"));
}

TEST_F(TimelineResourceNamesUTest, WritesUserNamesToMatchingTracksInMainAndMstxTimelines)
{
    const std::vector<NameRow> rows{
        {123, 99, 1, 0, "12", "0", "worker", 10, -1, -1},
        {123, 99, 3, 1, "4567", "0", "initial", 10, 0, 9},
        {123, 99, 3, 1, "4567", "0", "copy stream", 10, 0, 9},
        {123, 99, 3, 1, "4567", "0", "other device", 10, 1, 9},
        {123, 99, 3, 1, "5510", "0", "first handle", 10, 0, 10},
        {123, 99, 3, 1, "6610", "0", "reused stream ID", 11, 0, 10},
        {123, 99, 3, 1, "5510", "0", "still ambiguous", 12, 0, 10},
        {123, 99, 3, 1, "8901", "0", "ambiguous stream", 10, 0, 40},
        {123, 99, 3, 1, "9012", "0", "other ambiguous stream", 10, 0, 11},
        {123, 99, 3, 1, "9013", "0", "TX only", 10, 0, 12},
        {124, 99, 1, 0, "12", "0", "another process", 20, -1, -1},
        {124, 99, 3, 1, "4567", "0", "another process", 20, 0, 9},
    };
    ASSERT_NO_FATAL_FAILURE(StoreNames(rows));

    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    auto api = std::make_shared<std::vector<ApiData>>(1);
    api->front().threadId = 12;
    api->front().timestamp = 1000;
    api->front().end = 1100;
    api->front().apiName = "launch";
    ASSERT_TRUE(inventory.Inject(std::move(api), Analysis::Common::HOST_ID));

    auto hostTx = std::make_shared<std::vector<MsprofTxHostData>>(1);
    auto& mark = hostTx->front();
    mark.tid = 12;
    mark.timestamp = 1000;
    mark.end = 1250;
    mark.eventType = 0;
    mark.message = "worker mark";
    ASSERT_TRUE(inventory.Inject(std::move(hostTx), Analysis::Common::HOST_ID));

    auto deviceTx = std::make_shared<std::vector<MsprofTxDeviceData>>();
    for (uint32_t streamId : {9U, 10U, 11U, 12U})
    {
        MsprofTxDeviceData task;
        task.deviceId = 0;
        task.streamId = streamId;
        task.timestamp = 1000;
        task.duration = 200;
        deviceTx->push_back(task);
    }
    ASSERT_TRUE(inventory.Inject(std::move(deviceTx)));

    auto hardware = std::make_shared<std::vector<AscendTaskData>>();
    for (uint32_t streamId : {9U, 10U, 40U})
    {
        AscendTaskData task;
        task.deviceId = 0;
        task.streamId = streamId;
        task.timestamp = 1000;
        task.duration = 300;
        task.hostType = "KERNEL_AICORE";
        hardware->push_back(task);
    }
    hardware->push_back(hardware->front());
    hardware->back().deviceId = 1;
    ASSERT_TRUE(inventory.Inject(std::move(hardware)));
    auto streamIds = std::make_shared<StreamMap>();
    streamIds->emplace(40, 11);
    ASSERT_TRUE(inventory.Inject(std::move(streamIds), Analysis::Common::HOST_ID));

    auto assemble = [&]()
    {
        ASSERT_TRUE(CannAssembler().Run(profPath));
        ASSERT_TRUE(MsprofTxAssembler().Run(profPath));
        ASSERT_TRUE(DeviceTxAssembler().Run(profPath));
        ASSERT_TRUE(AscendHardwareAssembler().Run(profPath));
        ASSERT_TRUE(TimelineManager::PostDumpJson());
    };
    ASSERT_TRUE(TimelineManager::PreDumpJson());
    ASSERT_NO_FATAL_FAILURE(assemble());
    const auto baselineFiles = File::GetOriginData(output, {MSPROF_TX_FILE}, {});
    ASSERT_EQ(baselineFiles.size(), 1U);
    nlohmann::json standaloneBaseline;
    ASSERT_EQ(FileReader(baselineFiles.front()).ReadJson(standaloneBaseline), Analysis::ANALYSIS_OK);
    for (const auto& file : File::GetOriginData(output, {MSPROF_JSON_FILE}, {}))
    {
        ASSERT_TRUE(File::DeleteFile(file));
    }

    ASSERT_TRUE(MstxResourceNameProcessor(profPath).Run(PROCESSOR_NAME_MSTX_RESOURCE_NAME));
    const auto names = inventory.GetPtr<MstxResourceNameData>();
    ASSERT_NE(names, nullptr);
    const auto thread = names->FindThreadName(123, 12);
    ASSERT_NE(thread, nullptr);
    EXPECT_EQ(*thread, "worker");
    EXPECT_EQ(names->FindThreadName(123, 99), nullptr);
    EXPECT_EQ(names->FindThreadName(124, 12), nullptr);
    EXPECT_EQ(names->FindStreamName(123, 0, 10), nullptr);
    ASSERT_TRUE(TimelineManager::PreDumpJson());
    ASSERT_NO_FATAL_FAILURE(assemble());

    const auto files = File::GetOriginData(output, {MSPROF_JSON_FILE}, {});
    ASSERT_EQ(files.size(), 2U);
    const uint32_t deviceZeroPid = (123U << HIGH_BIT_OFFSET) | (LAYER_ASCEND_HW_SORT << MIDDLE_BIT_OFFSET);
    const uint32_t deviceOnePid = deviceZeroPid | 1U;
    const uint32_t hostPid = (123U << HIGH_BIT_OFFSET) | (LAYER_FRAMEWORK_SORT << MIDDLE_BIT_OFFSET) | HOST_PID;
    using TrackNames = std::map<StreamTrack, std::vector<std::string>>;
    const uint32_t cannPid = (123U << HIGH_BIT_OFFSET) | (LAYER_CANN_SORT << MIDDLE_BIT_OFFSET) | HOST_PID;
    // Task stream 40 and Device TX stream 11 share display track 11 but have different names.
    // Both reports must keep the default title, regardless of which report writes it first.
    const TrackNames expectedMain{
        {{cannPid, 12}, {"worker"}},
        {{hostPid, 12}, {"worker"}},
        {{deviceZeroPid, 9}, {"copy stream", "copy stream"}},
        {{deviceZeroPid, 10}, {"Stream 10", "Stream 10"}},
        {{deviceZeroPid, 11}, {"Stream 11", "Stream 11"}},
        {{deviceZeroPid, 12}, {"TX only"}},
        {{deviceOnePid, 9}, {"other device"}},
    };
    const TrackNames expectedMstx{
        {{hostPid, 12}, {"worker"}},
        {{deviceZeroPid, 9}, {"copy stream"}},
        {{deviceZeroPid, 10}, {"Stream 10"}},
        {{deviceZeroPid, 11}, {"Stream 11"}},
        {{deviceZeroPid, 12}, {"TX only"}},
    };
    const auto withoutThreadNames = [](const nlohmann::json& events)
    {
        auto unchangedEvents = nlohmann::json::array();
        for (const auto& event : events)
        {
            if (event.at("name") != META_DATA_THREAD_NAME)
            {
                unchangedEvents.push_back(event);
            }
        }
        return unchangedEvents;
    };
    bool comparedStandalone = false;
    for (const auto& file : files)
    {
        const bool standalone = File::BaseName(file).find(MSPROF_TX_FILE + "_") == 0;
        nlohmann::json events;
        ASSERT_EQ(FileReader(file).ReadJson(events), Analysis::ANALYSIS_OK);
        TrackNames labels;
        size_t durationEvents = 0;
        for (const auto& event : events)
        {
            if (event.at("name") == META_DATA_THREAD_NAME)
            {
                labels[{event.at("pid").get<uint32_t>(), event.at("tid").get<uint32_t>()}].push_back(
                    event.at("args").at("name").get<std::string>());
            }
            else if (event.at("ph") == "X")
            {
                ++durationEvents;
            }
        }
        if (standalone)
        {
            EXPECT_FALSE(comparedStandalone);
            EXPECT_EQ(labels, expectedMstx);
            EXPECT_EQ(withoutThreadNames(events), withoutThreadNames(standaloneBaseline));
            comparedStandalone = true;
        }
        else
        {
            EXPECT_EQ(labels, expectedMain);
            EXPECT_EQ(durationEvents, 10U);
        }
    }
    EXPECT_TRUE(comparedStandalone);
}

TEST(TimelineManagerUTest, ShouldReportUnwritableOutputWhenFirstEventsArrive)
{
    const std::string profPath = "./PROF_timeline_write_failure";
    ASSERT_TRUE(File::CreateDir(profPath));
    const auto output = File::PathJoin({profPath, Analysis::Common::OUTPUT_PATH});
    { FileWriter file(output); file.WriteText("file blocks output directory"); }
    auto& consumer = DeliverableConsumer::Instance();
    consumer.ResetOk();
    EXPECT_TRUE(TimelineManager::PreDumpJson());
    consumer.AcceptJson({MSPROF_JSON_FILE}, profPath,
                        {std::make_shared<DurationEvent>(1, 1, 1.5, "1.0", "op")});
    EXPECT_FALSE(TimelineManager::PostDumpJson());
    consumer.ResetOk();
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}

TEST(TimelineManagerUTest, ShouldReportAsyncWriterFailureAtPostDump)
{
    const std::string profPath = "./PROF_timeline_post_failure";
    ASSERT_TRUE(File::CreateDir(profPath));
    const auto output = File::PathJoin({profPath, Analysis::Common::OUTPUT_PATH});
    ASSERT_TRUE(File::CreateDir(output));
    auto& consumer = DeliverableConsumer::Instance();
    consumer.ResetOk();
    consumer.SetBeforeWriteForTest([] { throw std::runtime_error("injected write failure"); });
    EXPECT_TRUE(TimelineManager::PreDumpJson());
    consumer.AcceptJson({MSPROF_JSON_FILE}, profPath,
                        {std::make_shared<DurationEvent>(1, 1, 1.5, "1.0", "op")});
    EXPECT_FALSE(TimelineManager::PostDumpJson());
    consumer.SetBeforeWriteForTest({});
    consumer.ResetOk();
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}
