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
 */#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <map>
#include <mutex>
#include <set>
#include <unordered_map>

#include "analysis/csrc/application/credential/id_pool.h"
#include "analysis/csrc/application/database/db_assembler.h"
#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/application/deliverable_consumer.h"
#include "analysis/csrc/application/include/export_manager.h"
#include "analysis/csrc/application/json_event_sink.h"
#include "analysis/csrc/application/pipeline/unified_pipeline.h"
#include "analysis/csrc/application/timeline/timeline_manager.h"
#include "analysis/csrc/application/timeline/json_constant.h"
#include "analysis/csrc/domain/entities/hal/include/ascend_obj.h"
#include "analysis/csrc/domain/entities/hal/include/device_task.h"
#include "analysis/csrc/domain/entities/hal/include/hal_hbm.h"
#include "analysis/csrc/domain/entities/hal/include/hal_llc_pcie.h"
#include "analysis/csrc/domain/entities/hal/include/hal_netdev_stats.h"
#include "analysis/csrc/domain/entities/json_trace/include/meta_data_event.h"
#include "analysis/csrc/domain/services/device_context/device_context.h"
#include "analysis/csrc/domain/services/device_context/load_host_data.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/domain/services/host_worker/kernel_parser_worker.h"
#include "analysis/csrc/domain/valueobject/include/task_id.h"
#include "analysis/csrc/infrastructure/db/include/database.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/dfx/log.h"
#include "analysis/csrc/infrastructure/process/include/process_control.h"
#include "analysis/csrc/infrastructure/process/include/topo_callback_process.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"

using namespace Analysis;
using namespace Analysis::Application;
using namespace Analysis::Infra;
using namespace Analysis::Utils;

namespace
{
// 共用一个数据中心后，各设备的数据必须按 deviceId 区分。Init 被 mock 时 context 拿不到
// info.json，这里按设备目录名补齐，使被测节点与测试断言看到同一个键。
void AssignDeviceIds(const TopoBuildContext& context)
{
    for (const auto& item : context.scopeContexts)
    {
        const auto path = context.scopePaths.find(item.first);
        if (path == context.scopePaths.end() || item.second == nullptr)
        {
            continue;
        }
        item.second->SetDeviceId(GetDeviceIdByDevicePath(path->second));
    }
}
}  // namespace

class UnifiedPipelinePlanUTest : public testing::Test {
protected:
    std::string root = "./PROF_unified_plan_utest";
    void SetUp() override
    {
        // 数据中心为进程级单例：每个用例开始前清空，保证用例间互不影响。
        DataInventory::GetInstance().Reset();
        if (File::Exist(root)) { ASSERT_TRUE(File::RemoveDir(root, 0)); }
        File::CreateDir(root);
        File::CreateDir(File::PathJoin({root, "host"}));
        for (const auto& name : {"device_0", "device_1"}) {
            const auto device = File::PathJoin({root, name});
            File::CreateDir(device);
            File::CreateDir(File::PathJoin({device, "data"}));
            FileWriter(device + "/info.json").WriteText("{\"platform_version\":\"5\"}");
        }
    }
    void TearDown() override
    {
        try { GlobalMockObject::verify(); }
        catch (...) { File::RemoveDir(root, 0); throw; }
        File::RemoveDir(root, 0);
    }
    void ExpectNoUnifiedMarkers() const
    {
        for (const auto& directory : {root, root + "/host/sqlite", root + "/device_0/sqlite", root + "/device_1/sqlite"})
        {
            for (const auto& name : {".unified.complete", ".unified.incomplete"})
            {
                EXPECT_FALSE(File::Exist(File::PathJoin({directory, name})));
            }
        }
    }
    PipelineRequest Request(int flags)
    {
        PipelineRequest request;
        request.profPath = root;
        request.hostPath = File::PathJoin({root, "host"});
        request.devicePath = File::PathJoin({root, "device_0"});
        request.flags = flags;
        return request;
    }
    PipelineRequest StepTraceRequest()
    {
        auto request = Request(0x13);
        request.reportsJson = File::PathJoin({root, "reports.json"});
        FileWriter(request.reportsJson).WriteText("{\"csv_process\":{\"step_trace\":true}}");
        return request;
    }
    bool Build(const PipelineRequest& request, TopoBuildContext& context, TopoNodeCollection& definitions,
               std::vector<TopoNodeId>& roots, RuntimeProcessCollection& graph, TopoGraphBuilder& builder)
    {
        return PlanUnifiedPipeline(request, context, definitions, roots) &&
               builder.Build(context, roots, graph, &definitions);
    }
};

TEST_F(UnifiedPipelinePlanUTest, OnlyHostDataConsumersWaitForHostInPipelineAndLegacyExport)
{
    FileWriter(root + "/device_0/info.json").WriteText(nlohmann::json{{"platform_version", CHIP_V6_1_0}}.dump());
    for (const bool legacyExport : {false, true})
    {
        RuntimeProcessCollection graph;
        TopoGraphBuilder builder;
        ASSERT_TRUE(legacyExport ? builder.Build(root, {ExportMode::DB}, "", graph) : builder.Build(Request(3), graph));
        const auto& keys = builder.GetRuntimeNodeKeys();
        const auto host = keys.at({TopoNodeStage::HOST_PROCESSING, "HostC", "host"});
        for (const auto& name : {"LoadStreamExpandSpec", "LoadHostGlobalData"})
        {
            const auto key = keys.at({TopoNodeStage::HOST_PROCESSING, name, "host"});
            const auto& dependencies = graph.at(key).processDependence;
            EXPECT_NE(std::find(dependencies.begin(), dependencies.end(), host), dependencies.end()) << name;
        }
        for (const auto& scope : {"device_0", "device_1"})
        {
            for (const auto& name : {"Device.Init", "NpuMemParser", "NpuModuleMemParser", "DeviceTaskProcess"})
            {
                const auto key = keys.at({TopoNodeStage::DEVICE_PROCESSING, name, scope});
                const auto& dependencies = graph.at(key).processDependence;
                EXPECT_EQ(std::find(dependencies.begin(), dependencies.end(), host), dependencies.end()) << name;
            }
            const auto load = keys.at({TopoNodeStage::DEVICE_PROCESSING, "LoadHostData", scope});
            if (std::string(scope) == "device_0")
            {
                const auto mission = keys.at({TopoNodeStage::DEVICE_PROCESSING, "CcuMissionParser", scope});
                const auto& inputs = graph.at(mission).processDependence;
                EXPECT_NE(std::find(inputs.begin(), inputs.end(), host), inputs.end());
                EXPECT_EQ(std::find(inputs.begin(), inputs.end(), load), inputs.end());
            }
            const auto model = keys.at({TopoNodeStage::DEVICE_PROCESSING,
                                       std::string(scope) == "device_0" ? "LogModelingV6" : "LogModeling", scope});
            const auto& dependencies = graph.at(load).processDependence;
            EXPECT_NE(std::find(dependencies.begin(), dependencies.end(), host), dependencies.end());
            EXPECT_NE(std::find(dependencies.begin(), dependencies.end(), model), dependencies.end());
            const auto taskInit = keys.at({TopoNodeStage::DEVICE_PROCESSING, "DeviceTaskProcess", scope});
            EXPECT_NE(std::find(dependencies.begin(), dependencies.end(), taskInit), dependencies.end());
        }
    }
}

TEST_F(UnifiedPipelinePlanUTest, DeviceOnlyKeepsHostReadersWithoutSchedulingHost)
{
    FileWriter(root + "/device_0/info.json").WriteText(nlohmann::json{{"platform_version", CHIP_V6_1_0}}.dump());
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(Request(2), graph));
    const auto& keys = builder.GetRuntimeNodeKeys();
    EXPECT_EQ(keys.count({TopoNodeStage::HOST_PROCESSING, "HostC", "host"}), 0U);
    for (const auto& name : {"LoadHostData", "CcuMissionParser"})
    {
        const auto key = keys.at({TopoNodeStage::DEVICE_PROCESSING, name, "device_0"});
        for (const auto dependency : graph.at(key).processDependence)
        {
            EXPECT_NE(graph.at(dependency).processName, "HostC");
        }
    }
    // host 全局加载节点是 HOST 单例节点（device-only 也要加载 GeHashMap 等），且不依赖 HostC。
    for (const auto& name : {"LoadStreamExpandSpec", "LoadHostGlobalData"})
    {
        const auto key = keys.at({TopoNodeStage::HOST_PROCESSING, name, "host"});
        for (const auto dependency : graph.at(key).processDependence)
        {
            EXPECT_NE(graph.at(dependency).processName, "HostC");
        }
    }
}

TEST_F(UnifiedPipelinePlanUTest, LegacySingleDeviceStillBuildsWithoutHostLifecycleBindings)
{
    MOCKER_CPP(&Domain::DeviceContext::Init).expects(once()).will(returnValue(true));
    MOCKER_CPP(&Domain::Environment::Context::Load).expects(never());
    MOCKER_CPP(&Domain::KernelParserWorker::Run).expects(never());
    MOCKER_CPP(static_cast<bool (ProcessControl::*)()>(&ProcessControl::ExecuteProcess))
        .expects(once()).will(returnValue(true));
    MOCKER_CPP(&ProcessControl::GetExecuteStat).stubs().will(returnValue(ExecuteProcessStat{}));
    auto context = Domain::DeviceContext::Create(CHIP_V6_1_0);
        std::string statistics;
    EXPECT_TRUE(Domain::RunSingleDevice(root + "/device_0", *context, statistics));
    EXPECT_FALSE(statistics.empty());
}

TEST_F(UnifiedPipelinePlanUTest, LegacySingleDeviceKeepsPersistenceFailurePolicyWithoutReaderPrecheck)
{
    struct RegistryGuard
    {
        TopoNodeCollection original = TopoNodeRegistry::GetDefinitions();
        ~RegistryGuard() { TopoNodeRegistry::MutableDefinitions() = std::move(original); }
    } guard;
    const auto id = TOPO_NODE(DEVICE_PERSISTENCE, "QosPersistence");
    const auto* registered = TopoNodeRegistry::Find(id);
    ASSERT_NE(registered, nullptr);
    auto persistence = *registered;
    // Isolate the real persistence node with no applicable reader or injected input.
    persistence.dependencyResolver = nullptr;
    TopoNodeRegistry::MutableDefinitions() = {{id, std::move(persistence)}};
    FileWriter(root + "/device_0/data/stars_soc_profile.0.slice_0").WriteText("raw");
    MOCKER_CPP(&Domain::DeviceContext::Init).expects(exactly(2)).will(returnValue(true));
    // The statistics label is stage qualified, and its scope comes from the device directory.
    const std::string persistenceLabel =
        "[" + std::string(TopoStageName(TopoNodeStage::DEVICE_PERSISTENCE)) + "/device_0/QosPersistence]";

    for (const bool mandatory : {false, true})
    {
        SCOPED_TRACE(mandatory ? "mandatory persistence" : "optional persistence");
        TopoNodeRegistry::MutableDefinitions().at(id).mandatory = mandatory;
        auto context = Domain::DeviceContext::Create(CHIP_V4_1_0);
                std::string statistics;
        EXPECT_EQ(Domain::RunSingleDevice(root + "/device_0", *context, statistics), !mandatory);
        EXPECT_NE(statistics.find(persistenceLabel), std::string::npos);
        EXPECT_NE(statistics.find("return: 0x1"), std::string::npos);
    }
}

TEST_F(UnifiedPipelinePlanUTest, IndependentDeviceParsersRunWhileHostIsStillRunning)
{
    for (const auto& scope : {"device_0", "device_1"})
    {
        FileWriter(root + "/" + scope + "/info.json").WriteText(nlohmann::json{{"platform_version", CHIP_V6_1_0}}.dump());
    }
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(Request(3), graph));
    std::mutex mutex;
    std::condition_variable changed;
    bool hostStarted = false;
    bool hostFinished = false;
    size_t independentParsers = 0;
    size_t hostReaders = 0;
    for (auto& entry : graph)
    {
        const auto name = entry.second.processName;
        entry.second.creator = [&, name]() -> std::unique_ptr<Process>
        {
            return std::unique_ptr<Process>(new TopoCallbackProcess([&, name]()
            {
                std::unique_lock<std::mutex> lock(mutex);
                if (name == "HostC")
                {
                    hostStarted = true;
                    changed.notify_all();
                    const bool overlapped = changed.wait_for(lock, std::chrono::seconds(5),
                                                              [&] { return independentParsers == 2; });
                    EXPECT_TRUE(overlapped);
                    hostFinished = true;
                }
                else if (name == "NpuMemParser")
                {
                    const bool started = changed.wait_for(lock, std::chrono::seconds(5), [&] { return hostStarted; });
                    EXPECT_TRUE(started);
                    EXPECT_FALSE(hostFinished);
                    ++independentParsers;
                    changed.notify_all();
                }
                else if (name == "LoadStreamExpandSpec" || name == "LoadHostGlobalData" || name == "LoadHostData" ||
                         name == "CcuMissionParser")
                {
                    EXPECT_TRUE(hostFinished) << name;
                    ++hostReaders;
                }
                return true;
            }));
        };
    }
    ProcessControlOptions options;
    options.maxWorkerThreads = 4;
    options.maxActiveDevices = 2;
    ProcessControl executor(graph, options);
    EXPECT_TRUE(executor.ExecuteProcess());
    EXPECT_EQ(independentParsers, 2U);
    EXPECT_EQ(hostReaders, 6U);
}

TEST_F(UnifiedPipelinePlanUTest, UnrelatedHostDataFailureDoesNotBlockCcuPersistence)
{
    FileWriter(root + "/device_0/info.json").WriteText(nlohmann::json{{"platform_version", CHIP_V6_1_0}}.dump());
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(Request(3), graph));
    const auto& keys = builder.GetRuntimeNodeKeys();
    const auto load = keys.at({TopoNodeStage::DEVICE_PROCESSING, "LoadHostData", "device_0"});
    for (auto& entry : graph)
    {
        const bool ok = entry.first != load;
        entry.second.creator = [ok]() -> std::unique_ptr<Process>
        {
            return std::unique_ptr<Process>(new TopoCallbackProcess([ok]() { return ok; }));
        };
    }
    ProcessControl executor(graph);
    executor.ExecuteProcess();
    const auto results = executor.GetRuntimeResults();
    EXPECT_EQ(results.at(load).state, RuntimeProcessState::FAILED);
    const auto mission = keys.at({TopoNodeStage::DEVICE_PROCESSING, "CcuMissionParser", "device_0"});
    const auto persist = keys.at({TopoNodeStage::DEVICE_PERSISTENCE, "CcuPersistence", "device_0"});
    EXPECT_EQ(results.at(mission).state, RuntimeProcessState::SUCCEEDED);
    EXPECT_EQ(results.at(persist).state, RuntimeProcessState::SUCCEEDED);
}

TEST_F(UnifiedPipelinePlanUTest, HostFailureBlocksItsReadersButIndependentDevicesFinishAndReleaseSlots)
{
    for (const auto& scope : {"device_0", "device_1"})
    {
        FileWriter(root + "/" + scope + "/info.json").WriteText(nlohmann::json{{"platform_version", CHIP_V6_1_0}}.dump());
    }
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(Request(3), graph));
    for (auto& entry : graph)
    {
        const bool host = entry.second.processName == "HostC";
        entry.second.creator = [host]() -> std::unique_ptr<Process>
        {
            return std::unique_ptr<Process>(new TopoCallbackProcess([host]() { return !host; }));
        };
    }
    ProcessControlOptions options;
    options.maxWorkerThreads = 2;
    options.maxActiveDevices = 1;
    ProcessControl executor(graph, options);
    EXPECT_FALSE(executor.ExecuteProcess());
    const auto results = executor.GetRuntimeResults();
    const auto& keys = builder.GetRuntimeNodeKeys();
    for (const auto& scope : {"device_0", "device_1"})
    {
        for (const auto& id : {TOPO_NODE(DEVICE_PROCESSING, "Device.Init"),
                              TOPO_NODE(DEVICE_PROCESSING, "NpuMemParser"),
                              TOPO_NODE(DEVICE_PERSISTENCE, "NpuMemPersistence"),
                              TOPO_NODE(DEVICE_PROCESSING, "CcuChannelParser")})
        {
            EXPECT_EQ(results.at(keys.at({id.stage, id.name, scope})).state,
                      RuntimeProcessState::SUCCEEDED) << id.name;
        }
        for (const auto& name : {"LoadHostData", "CcuMissionParser"})
        {
            EXPECT_EQ(results.at(keys.at({TopoNodeStage::DEVICE_PROCESSING, name, scope})).state,
                      RuntimeProcessState::BLOCKED) << name;
        }
    }
    for (const auto& name : {"LoadStreamExpandSpec", "LoadHostGlobalData"})
    {
        EXPECT_EQ(results.at(keys.at({TopoNodeStage::HOST_PROCESSING, name, "host"})).state,
                  RuntimeProcessState::BLOCKED) << name;
    }
    EXPECT_EQ(results.at(keys.at({TopoNodeStage::FLOW_CONTROL, "Pipeline.Done", "profile"})).state,
              RuntimeProcessState::SUCCEEDED);
}

TEST_F(UnifiedPipelinePlanUTest, PlanningDoesNotCompileAndFinalBuildCompilesEachNodeOnce)
{
    struct RegistryGuard
    {
        TopoNodeCollection original = TopoNodeRegistry::GetDefinitions();
        ~RegistryGuard() { TopoNodeRegistry::MutableDefinitions() = std::move(original); }
    } guard;
    std::unordered_map<TopoNodeId, size_t, TopoNodeIdHash> factoryCalls;
    std::unordered_map<TopoNodeId, size_t, TopoNodeIdHash> resolverCalls;
    for (auto& entry : TopoNodeRegistry::MutableDefinitions())
    {
        auto& definition = entry.second;
        const auto id = definition.id;
        const auto factory = definition.creatorFactory;
        const auto resolver = definition.dependencyResolver;
        definition.creatorFactory = [&, id, factory](const TopoBuildContext& context) -> ProcessCreator
        {
            ++factoryCalls[{id.stage, id.name, context.currentScope}];
            return factory(context);
        };
        definition.dependencyResolver = [&, id, resolver](const TopoBuildContext& context,
                                                         const std::vector<TopoNodeId>& roots)
        {
            ++resolverCalls[{id.stage, id.name, context.currentScope}];
            return resolver ? resolver(context, roots) : std::vector<TopoNodeId>{};
        };
    }
    TopoBuildContext context;
    TopoNodeCollection definitions;
    std::vector<TopoNodeId> roots;
    ASSERT_TRUE(PlanUnifiedPipeline(StepTraceRequest(), context, definitions, roots));
    EXPECT_EQ(roots, (std::vector<TopoNodeId>{{TopoNodeStage::FLOW_CONTROL, "Pipeline.Done", "profile"}}));
    EXPECT_EQ(context.selectedExportRoots,
              (std::vector<TopoNodeId>{{TopoNodeStage::SUMMARY_GENERATION, "STEP_TRACE", "export"}}));
    EXPECT_TRUE(factoryCalls.empty());
    EXPECT_TRUE(resolverCalls.empty());
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(context, roots, graph, &definitions));
    EXPECT_FALSE(factoryCalls.empty());
    EXPECT_EQ(factoryCalls.size(), resolverCalls.size());
    for (const auto& entry : factoryCalls)
    {
        EXPECT_EQ(entry.second, 1U) << entry.first.scope << "/" << entry.first.name;
        EXPECT_EQ(resolverCalls.at(entry.first), 1U);
    }
}

TEST_F(UnifiedPipelinePlanUTest, SinglePipelineRootPreservesSelectedExportDependencies)
{
    // db_topology_register.cpp registers the DB export finalizer under "DB:" + TABLE_NAME_STRING_IDS.
    const std::string stringIdsFinalizer = std::string("DB:") + TABLE_NAME_STRING_IDS;
    for (const auto flags : {PIPELINE_CANN_TRACE, PIPELINE_SUMMARY, PIPELINE_DB | PIPELINE_TIMELINE})
    {
        SCOPED_TRACE(flags);
        auto request = StepTraceRequest();
        request.flags = flags;
        FileWriter(request.reportsJson).WriteText(
            "{\"csv_process\":{\"step_trace\":true},\"json_process\":{\"llc\":true},"
            "\"db_process\":{\"ddr\":true}}");
        TopoBuildContext context;
        TopoNodeCollection definitions;
        std::vector<TopoNodeId> roots;
        RuntimeProcessCollection graph;
        TopoGraphBuilder builder;
        ASSERT_TRUE(Build(request, context, definitions, roots, graph, builder));
        EXPECT_EQ(roots, (std::vector<TopoNodeId>{{TopoNodeStage::FLOW_CONTROL, "Pipeline.Done", "profile"}}));
        if (flags == PIPELINE_CANN_TRACE)
        {
            EXPECT_TRUE(context.selectedExportRoots.empty());
            continue;
        }
        ASSERT_FALSE(context.selectedExportRoots.empty());
        const auto& keys = builder.GetRuntimeNodeKeys();
        size_t dbSavers = 0;
        size_t timelines = 0;
        for (const auto& selected : context.selectedExportRoots)
        {
            dbSavers += selected.stage == TopoNodeStage::DATABASE_PERSISTENCE;
            timelines += selected.stage == TopoNodeStage::TIMELINE_EXPORT;
            EXPECT_EQ(selected.scope, "export");
            ASSERT_EQ(keys.count(selected), 1U);
            if (selected.stage == TopoNodeStage::DATABASE_PERSISTENCE ||
                selected.stage == TopoNodeStage::TIMELINE_EXPORT)
            {
                const auto name = selected.stage == TopoNodeStage::DATABASE_PERSISTENCE
                                      ? stringIdsFinalizer : std::string("TIMELINE:POST_DUMP");
                const auto finalizer = keys.at({TopoNodeStage::FLOW_CONTROL, name, "export"});
                const auto& dependencies = graph.at(finalizer).processDependence;
                EXPECT_EQ(std::count(dependencies.begin(), dependencies.end(), keys.at(selected)), 1);
            }
        }
        if ((flags & PIPELINE_DB) != 0)
        {
            EXPECT_GT(dbSavers, 0U);
            EXPECT_EQ(timelines, 1U);
        }
    }
}

TEST_F(UnifiedPipelinePlanUTest, DeviceFlagIncludesPersistenceOutsideSelectedSummary)
{
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(StepTraceRequest(), graph));
    for (const auto& scope : {"device_0", "device_1"})
    {
        for (const auto& name : {"TracePersistence", "NpuMemPersistence", "QosPersistence", "DeviceHcclPersistence"})
        {
            EXPECT_EQ(std::count_if(graph.begin(), graph.end(), [&](const RuntimeProcessCollection::value_type& node)
            {
                return node.second.scope == scope && node.second.processName == name;
            }), 1) << scope << "/" << name;
        }
    }
}

TEST_F(UnifiedPipelinePlanUTest, FullDeviceRootsAndExportDependenciesExecuteSharedPersistenceOnce)
{
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(StepTraceRequest(), graph));
    std::atomic<size_t> traceCalls{0};
    std::atomic<size_t> memoryCalls{0};
    for (auto& node : graph)
    {
        const auto name = node.second.processName;
        node.second.creator = [&, name]() -> std::unique_ptr<Process>
        {
            return std::unique_ptr<Process>(new TopoCallbackProcess([&, name]()
            {
                if (name == "TracePersistence") { ++traceCalls; }
                if (name == "NpuMemPersistence") { ++memoryCalls; }
                return true;
            }));
        };
    }
    ProcessControlOptions options;
    options.maxActiveDevices = 1;
    options.maxWorkerThreads = 2;
    ProcessControl executor(graph, options);
    EXPECT_TRUE(executor.ExecuteProcess());
    EXPECT_EQ(traceCalls.load(), 2U);
    EXPECT_EQ(memoryCalls.load(), 2U);
}

TEST_F(UnifiedPipelinePlanUTest, SelectedSummaryKeepsExportSelectionAndIncludesDevicePersistence)
{
    TopoBuildContext context;
    TopoNodeCollection definitions;
    std::vector<TopoNodeId> roots;
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(Build(StepTraceRequest(), context, definitions, roots, graph, builder));
    std::map<std::string, std::set<std::string>> names;
    for (const auto& node : graph) {
        names[node.second.scope].insert(node.second.processName);
        EXPECT_NE(node.second.processName, "DeviceC");
        EXPECT_NE(node.second.processName, "Parse.Ready");
        EXPECT_NE(node.second.processName, "DB.Done");
        EXPECT_NE(node.second.processName, "Timeline.Done");
    }
    const std::set<std::string> expected{"Device.Init", "TsTrackParser",
                                         "StepTraceProcess", "TracePersistence", "NpuMemPersistence",
                                         "QosPersistence", "DeviceHcclPersistence"};
    for (const auto& scope : {"device_0", "device_1"})
    {
        EXPECT_TRUE(std::includes(names[scope].begin(), names[scope].end(), expected.begin(), expected.end()));
    }
    EXPECT_EQ(names["host"], (std::set<std::string>{"HostC", "LoadHostGlobalData", "LoadStreamExpandSpec"}));
    EXPECT_EQ(names["export"], (std::set<std::string>{"Export.Init", "STEP_TRACE", "Export.Finalize"}));
    EXPECT_NE(context.scopeContexts.at("device_0"), context.scopeContexts.at("device_1"));
    // 全拓扑共用一个数据中心，设备之间靠 deviceId 切分数据，各 scope 因此绑定同一个实例。
    const auto processor = builder.GetRuntimeNodeKeys().at({TopoNodeStage::DATA_PROCESSING, "STEP_TRACE", "export"});
    for (const auto& scope : {"device_0", "device_1"}) {
        const auto persistence = builder.GetRuntimeNodeKeys().at({TopoNodeStage::DEVICE_PERSISTENCE, "TracePersistence", scope});
        const auto& deps = graph.at(processor).processDependence;
        EXPECT_NE(std::find(deps.begin(), deps.end(), persistence), deps.end());
    }
    EXPECT_FALSE(File::Exist(File::PathJoin({root, "mindstudio_profiler_output"})));
    EXPECT_FALSE(File::Exist(File::PathJoin({root, "device_0", "sqlite"})));
}

TEST_F(UnifiedPipelinePlanUTest, SelectedChainRunsWithOneActiveDeviceAndNoNestedExecutor)
{
    MOCKER_CPP(&Domain::Environment::Context::Load).expects(once()).will(returnValue(true));
    MOCKER_CPP(&Domain::KernelParserWorker::Run).expects(once()).will(returnValue(ANALYSIS_OK));
    MOCKER_CPP(&Domain::DeviceContext::Init).expects(exactly(2)).will(returnValue(true));
    MOCKER(Domain::RunSingleDevice).expects(never());
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(StepTraceRequest(), graph));
    std::atomic<size_t> persisted{0};
    std::atomic<size_t> processed{0};
    const auto processor = builder.GetRuntimeNodeKeys().at({TopoNodeStage::DATA_PROCESSING, "STEP_TRACE", "export"});
    for (auto& node : graph) {
        const auto name = node.second.processName;
        if (node.second.scope.find("device_") == 0 && name != "Device.Init") {
            node.second.creator = [&, name]() -> std::unique_ptr<Process> {
                return std::unique_ptr<Process>(new TopoCallbackProcess([&, name]() {
                    if (name == "TracePersistence") { ++persisted; }
                    return true;
                }));
            };
        }
        if (node.second.scope == "export") {
            const bool isProcessor = node.first == processor;
            node.second.creator = [&, isProcessor]() -> std::unique_ptr<Process> {
                return std::unique_ptr<Process>(new TopoCallbackProcess([&, isProcessor]() {
                    if (isProcessor) { EXPECT_EQ(persisted.load(), 2U); ++processed; }
                    return true;
                }));
            };
        }
    }
    ProcessControlOptions options;
    options.maxActiveDevices = 1;
    options.maxWorkerThreads = 2;
    ProcessControl executor(graph, options);
    EXPECT_TRUE(executor.ExecuteProcess());
    EXPECT_EQ(processed.load(), 1U);
    const auto results = executor.GetRuntimeResults();
    for (const auto& scope : {"device_0", "device_1"})
    {
        const auto persistence = builder.GetRuntimeNodeKeys().at({TopoNodeStage::DEVICE_PERSISTENCE, "TracePersistence", scope});
        EXPECT_EQ(results.at(persistence).state, RuntimeProcessState::SUCCEEDED);
    }
    ExpectNoUnifiedMarkers();
}

TEST_F(UnifiedPipelinePlanUTest, FailedDeviceWorkReleasesSingleSlotWithoutWritingMarkers)
{
    MOCKER_CPP(&Domain::Environment::Context::Load).expects(once()).will(returnValue(true));
    MOCKER_CPP(&Domain::KernelParserWorker::Run).expects(once()).will(returnValue(ANALYSIS_OK));
    MOCKER_CPP(&Domain::DeviceContext::Init).expects(exactly(2)).will(returnValue(true));
    MOCKER(Domain::RunSingleDevice).expects(never());
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(StepTraceRequest(), graph));
    const auto& keys = builder.GetRuntimeNodeKeys();
    const auto failed = keys.at({TopoNodeStage::DEVICE_PERSISTENCE, "TracePersistence", "device_0"});
    const auto next = keys.at({TopoNodeStage::DEVICE_PROCESSING, "Device.Init", "device_1"});
    // Make device_0 acquire the only slot first, without requiring its success for device_1.
    graph.at(next).completionDependence = {failed};
    std::atomic<size_t> persisted{0};
    for (auto& node : graph)
    {
        const auto name = node.second.processName;
        if (node.second.scope.find("device_") != 0 || name == "Device.Init")
        {
            continue;
        }
        const bool fail = node.first == failed;
        node.second.creator = [&, name, fail]() -> std::unique_ptr<Process>
        {
            return std::unique_ptr<Process>(new TopoCallbackProcess([&, name, fail]()
            {
                if (fail) { return false; }
                if (name == "TracePersistence") { ++persisted; }
                return true;
            }));
        };
    }
    ProcessControlOptions options;
    options.maxActiveDevices = 1;
    options.maxWorkerThreads = 2;
    ProcessControl executor(graph, options);
    EXPECT_FALSE(executor.ExecuteProcess());
    const auto results = executor.GetRuntimeResults();
    EXPECT_EQ(persisted.load(), 1U);
    EXPECT_EQ(results.at(keys.at({TopoNodeStage::DEVICE_PERSISTENCE, "TracePersistence", "device_0"})).state,
              RuntimeProcessState::FAILED);
    EXPECT_EQ(results.at(keys.at({TopoNodeStage::DEVICE_PERSISTENCE, "TracePersistence", "device_1"})).state,
              RuntimeProcessState::SUCCEEDED);
    EXPECT_EQ(results.at(keys.at({TopoNodeStage::FLOW_CONTROL, "Pipeline.Done", "profile"})).state,
              RuntimeProcessState::SUCCEEDED);
    EXPECT_EQ(results.at(keys.at({TopoNodeStage::FLOW_CONTROL, "Export.Finalize", "export"})).state,
              RuntimeProcessState::BLOCKED);
    EXPECT_FALSE(File::Exist(root + "/device_0/sqlite/.unified.incomplete"));
    EXPECT_FALSE(File::Exist(root + "/device_0/sqlite/.unified.complete"));
    EXPECT_FALSE(File::Exist(root + "/device_1/sqlite/.unified.incomplete"));
    EXPECT_FALSE(File::Exist(root + "/device_1/sqlite/.unified.complete"));
    EXPECT_FALSE(File::Exist(root + "/.unified.complete"));
}

TEST_F(UnifiedPipelinePlanUTest, RequestBuildIncludesParsingAndExportsWithoutExecutingNodes)
{
    MOCKER_CPP(&Domain::Environment::Context::Load).expects(never());
    MOCKER_CPP(&Domain::KernelParserWorker::Run).expects(never());
    MOCKER_CPP(&Domain::DeviceContext::Init).expects(never());
    const auto registrationCount = TopoNodeRegistry::GetDefinitions().size();
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(StepTraceRequest(), graph));
    const auto& keys = builder.GetRuntimeNodeKeys();
    EXPECT_EQ(keys.count({TopoNodeStage::HOST_PROCESSING, "HostC", "host"}), 1U);
    for (const auto& scope : {"device_0", "device_1"})
    {
        EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PERSISTENCE, "TracePersistence", scope}), 1U);
        EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PROCESSING, "Device.Ready", scope}), 0U);
        EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PROCESSING, "HcclCalculator", scope}), 1U);
    }
    EXPECT_EQ(keys.count({TopoNodeStage::SUMMARY_GENERATION, "STEP_TRACE", "export"}), 1U);
    EXPECT_EQ(TopoNodeRegistry::GetDefinitions().size(), registrationCount);
    EXPECT_FALSE(File::Exist(root + "/host/sqlite"));
    EXPECT_FALSE(File::Exist(root + "/device_0/sqlite"));
    EXPECT_FALSE(File::Exist(root + "/mindstudio_profiler_output"));
    EXPECT_FALSE(File::Exist(root + "/.unified.incomplete"));
}

TEST_F(UnifiedPipelinePlanUTest, ExistingDataExportUsesSameBuilderWithoutParsingOrImplicitDatabase)
{
    auto request = StepTraceRequest();
    request.flags = 0x10;
    // Existing-data export does not inspect raw Device metadata or schedule its parsers.
    FileWriter(root + "/device_0/info.json").WriteText("invalid metadata");
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(request, graph));
    for (const auto& node : builder.GetRuntimeNodeKeys())
    {
        EXPECT_NE(node.first.stage, TopoNodeStage::HOST_PROCESSING);
        EXPECT_NE(node.first.stage, TopoNodeStage::DEVICE_PROCESSING);
        EXPECT_NE(node.first.stage, TopoNodeStage::DEVICE_PERSISTENCE);
        EXPECT_NE(node.first.stage, TopoNodeStage::DATABASE_PERSISTENCE);
    }
    EXPECT_EQ(builder.GetRuntimeNodeKeys().count({TopoNodeStage::SUMMARY_GENERATION, "STEP_TRACE", "export"}), 1U);
    EXPECT_FALSE(File::Exist(root + "/mindstudio_profiler_output"));
}

TEST_F(UnifiedPipelinePlanUTest, DbOnlyExportWritesDatabaseWithoutFileOutputDirectory)
{
    const std::vector<std::pair<bool, int>> cases{
        {false, PIPELINE_DB}, {false, PIPELINE_CANN_TRACE | PIPELINE_DEVICE_DATA | PIPELINE_DB}, {true, PIPELINE_DB}};
    for (const auto& entry : cases)
    {
        SCOPED_TRACE(testing::Message() << "legacyExport=" << entry.first << ", flags=" << entry.second);
        RuntimeProcessCollection graph;
        TopoGraphBuilder builder;
        ASSERT_TRUE(entry.first ? builder.Build(root, {ExportMode::DB}, "", graph)
                                : builder.Build(Request(entry.second), graph));
        for (auto& node : graph)
        {
            if (node.second.processName == "Export.Init" || node.second.processName == "DB:ENUM")
            {
                continue;
            }
            node.second.creator = []() -> std::unique_ptr<Process>
            { return std::unique_ptr<Process>(new TopoCallbackProcess([]() { return true; })); };
        }
        ASSERT_TRUE(ExecuteTopoGraph(builder, graph, root));
        EXPECT_FALSE(File::Exist(root + "/mindstudio_profiler_output"));
        const auto files = File::GetFilesWithPrefix(root, "msprof_");
        ASSERT_EQ(files.size(), 1U);
        DBRunner db(files.front());
        EXPECT_TRUE(db.CheckTableExists(TABLE_NAME_ENUM_API_TYPE));
        EXPECT_TRUE(File::DeleteFile(files.front()));
    }
}

TEST_F(UnifiedPipelinePlanUTest, DisabledSummaryDoesNotSelectSummaryNodesInUnifiedPipeline)
{
    for (const int flags : {PIPELINE_SUMMARY, PIPELINE_TIMELINE | PIPELINE_SUMMARY,
                           PIPELINE_DB | PIPELINE_TIMELINE | PIPELINE_SUMMARY})
    {
        auto request = Request(flags);
        request.reportsJson = File::PathJoin({root, "reports.json"});
        FileWriter(request.reportsJson).WriteText(
            "{\"json_process\":{\"cann\":true},\"csv_process\":{\"op_summary\":false},"
            "\"db_process\":{\"ddr\":true}}");
        RuntimeProcessCollection graph;
        TopoGraphBuilder builder;
        ASSERT_TRUE(builder.Build(request, graph));
        bool timeline = false;
        bool database = false;
        for (const auto &entry : builder.GetRuntimeNodeKeys())
        {
            EXPECT_NE(entry.first.stage, TopoNodeStage::SUMMARY_GENERATION);
            timeline = timeline || entry.first.stage == TopoNodeStage::TIMELINE_EXPORT;
            database = database || entry.first.stage == TopoNodeStage::DATABASE_PERSISTENCE;
        }
        EXPECT_EQ(timeline, (flags & PIPELINE_TIMELINE) != 0);
        EXPECT_EQ(database, (flags & PIPELINE_DB) != 0);
    }
}

TEST_F(UnifiedPipelinePlanUTest, TimelineAndSummaryInitializationStillCreatesFileOutputDirectory)
{
    for (const int flags : {PIPELINE_TIMELINE, PIPELINE_SUMMARY, PIPELINE_DB | PIPELINE_TIMELINE,
                           PIPELINE_DB | PIPELINE_SUMMARY, PIPELINE_DB | PIPELINE_TIMELINE | PIPELINE_SUMMARY})
    {
        SCOPED_TRACE(flags);
        RuntimeProcessCollection graph;
        TopoGraphBuilder builder;
        ASSERT_TRUE(builder.Build(Request(flags), graph));
        const auto init = builder.GetRuntimeNodeKeys().at({TopoNodeStage::FLOW_CONTROL, "Export.Init", "export"});
        auto process = graph.at(init).creator();
        ASSERT_NE(process, nullptr);
                DataInventory& inventory = DataInventory::GetInstance();
                inventory.Reset();
                Infra::Context context;
        EXPECT_EQ(process->Run(context), ANALYSIS_OK);
        const auto output = root + "/mindstudio_profiler_output";
        EXPECT_TRUE(File::Exist(output));
        EXPECT_TRUE(File::RemoveDir(output, 0));
    }
}

TEST_F(UnifiedPipelinePlanUTest, DbOnlyInitializationPreservesExistingFileOutputDirectory)
{
    const auto output = root + "/mindstudio_profiler_output";
    ASSERT_TRUE(File::CreateDir(output));
    const auto existing = File::PathJoin({output, "existing.csv"});
    FileWriter(existing).WriteText("value\n7\n");
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(Request(PIPELINE_DB), graph));
    const auto init = builder.GetRuntimeNodeKeys().at({TopoNodeStage::FLOW_CONTROL, "Export.Init", "export"});
    auto process = graph.at(init).creator();
    ASSERT_NE(process, nullptr);
        DataInventory& inventory = DataInventory::GetInstance();
        inventory.Reset();
        Infra::Context context;
    EXPECT_EQ(process->Run(context), ANALYSIS_OK);
    std::vector<std::string> content;
    ASSERT_EQ(FileReader(existing).ReadText(content), ANALYSIS_OK);
    EXPECT_EQ(content, (std::vector<std::string>{"value", "7"}));
}

TEST_F(UnifiedPipelinePlanUTest, DatabaseSelectionFollowsReportsJsonInsteadOfDefaults)
{
    auto request = Request(0x07);
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    const auto countSavers = [&builder]()
    {
        size_t savers = 0;
        for (const auto& node : builder.GetRuntimeNodeKeys())
        {
            savers += node.first.stage == TopoNodeStage::DATABASE_PERSISTENCE;
        }
        return savers;
    };
    // Without a report config every DB deliverable is kept, the same as the Timeline and Summary defaults.
    ASSERT_TRUE(builder.Build(request, graph));
    EXPECT_GT(countSavers(), 1U);
    request.reportsJson = root + "/reports.json";
    FileWriter(request.reportsJson).WriteText("{\"db_process\":{\"ddr\":true}}");
    ASSERT_TRUE(builder.Build(request, graph));
    EXPECT_EQ(countSavers(), 5U);
    EXPECT_FALSE(File::Exist(root + "/device_0/sqlite"));
}

TEST_F(UnifiedPipelinePlanUTest, CcuReportsShareMissionProcessorAndSelectAssemblersIndependently)
{
    const auto info = nlohmann::json{{"platform_version", CHIP_V6_1_0}}.dump();
    for (const auto& scope : {"device_0", "device_1"})
    {
        FileWriter(root + "/" + scope + "/info.json").WriteText(info);
    }
    auto request = Request(0x1B);
    request.reportsJson = root + "/reports.json";
    for (const auto& selected : {std::make_pair(true, false), std::make_pair(false, true), std::make_pair(true, true)})
    {
        const nlohmann::json reports = {{"json_process", {{"ccu", selected.first}}},
                                        {"csv_process", {{"ccu_mission", selected.second}}}};
        FileWriter(request.reportsJson).WriteText(reports.dump());
        RuntimeProcessCollection graph;
        TopoGraphBuilder builder;
        ASSERT_TRUE(builder.Build(request, graph));
        const auto& keys = builder.GetRuntimeNodeKeys();
        EXPECT_EQ(keys.count({TopoNodeStage::DATA_PROCESSING, "CCU_MISSION", "export"}), 1U);
        EXPECT_EQ(keys.count({TopoNodeStage::TIMELINE_EXPORT, "CCU", "export"}), selected.first ? 1U : 0U);
        EXPECT_EQ(keys.count({TopoNodeStage::SUMMARY_GENERATION, "CCU_MISSION", "export"}), selected.second ? 1U : 0U);
        EXPECT_EQ(keys.count({TopoNodeStage::SUMMARY_GENERATION, "CCU_CHANNEL", "export"}), 0U);
        for (const auto& scope : {"device_0", "device_1"})
        {
            EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PERSISTENCE, "CcuPersistence", scope}), 1U);
        }
    }
}

TEST_F(UnifiedPipelinePlanUTest, ExportManagerWritesCcuTimelineAndBothCsvReportsFromV61Databases)
{
    const nlohmann::json info = {{"platform_version", std::to_string(CHIP_V6_1_0)}, {"pid", "42"},
                                 {"startCollectionTimeBegin", "0"}, {"startClockMonotonicRaw", "0"},
                                 {"hostMonotonic", "0"}, {"devCntvct", "0"}, {"hostCntvct", "0"},
                                 {"CPU", {{{"Frequency", "1000"}}}}, {"DeviceInfo", {{{"hwts_frequency", "1000"}}}}};
    MOCKER_CPP(&Domain::Environment::Context::Load).stubs().will(returnValue(true));
    MOCKER_CPP(&Domain::Environment::Context::GetInfoByDeviceId).stubs().will(returnValue(info));
    for (const auto& scope : {"device_0", "device_1"})
    {
        const auto sqlite = File::PathJoin({root, scope, "sqlite"});
        ASSERT_TRUE(File::CreateDir(sqlite));
        DBRunner device(File::PathJoin({sqlite, DB_NAME_CCU}));
        ASSERT_TRUE(device.CreateTable(TABLE_NAME_CCU_MISSION, CCUDB().GetTableCols(TABLE_NAME_CCU_MISSION)));
        ASSERT_TRUE(device.CreateTable(TABLE_NAME_CCU_CHANNEL, CCUDB().GetTableCols(TABLE_NAME_CCU_CHANNEL)));
        ASSERT_TRUE(device.UpdateData("INSERT INTO OriginMission VALUES(1, 10, 100, 1234, 2456, 200, 2500, 5, 8000)"));
        ASSERT_TRUE(device.UpdateData("INSERT INTO OriginChannel VALUES(4, 1500, 4000, 1000, 3000)"));
    }
    ASSERT_TRUE(File::CreateDir(root + "/host/sqlite"));
    DBRunner host(root + "/host/sqlite/" + DB_NAME_CCU_ADD_INFO);
    ASSERT_TRUE(host.CreateTable(TABLE_NAME_CCU_WAIT_SIGNAL, CCUInfoDB().GetTableCols(TABLE_NAME_CCU_WAIT_SIGNAL)));
    ASSERT_TRUE(host.UpdateData("INSERT INTO CCUWaitSignalInfo (stream_id, task_id, instr_id, die_id, mask, "
                                "channel_id, remote_rank_id) VALUES(1,10,200,0,255,3,17),(1,10,200,0,255,4,0)"));
    const auto reports = root + "/reports.json";
    FileWriter(reports).WriteText(
        R"({"json_process":{"ccu":true},"csv_process":{"ccu_mission":true,"ccu_channel":true}})");
    ASSERT_TRUE(ExportManager(root, reports).Run({ExportMode::TIMELINE, ExportMode::SUMMARY}));
    const auto output = root + "/mindstudio_profiler_output";
    const auto traces = File::GetOriginData(output, {MSPROF_JSON_FILE}, {});
    ASSERT_EQ(1U, traces.size());
    nlohmann::json events;
    ASSERT_EQ(ANALYSIS_OK, FileReader(traces.front()).ReadJson(events));
    ASSERT_TRUE(events.is_array());
    size_t waits = 0;
    for (const auto& event : events)
    {
        if (event.contains("args") && event.at("args").contains("Notify Instruction ID"))
        {
            ++waits;
            EXPECT_EQ(200U, event.at("args").at("Notify Instruction ID"));
            EXPECT_EQ("17,0", event.at("args").at("Notify Rank ID"));
        }
    }
    EXPECT_EQ(2U, waits);
    const std::map<std::string, std::string> expected = {
        {"ccu_mission", ",1,10,100,1.234\t,1.222\t,200,\"17,0\",5.5\t"},
        {"ccu_channel", ",4,1.500\t,4096.0,1024.0,1365.333"}};
    for (const auto& report : expected)
    {
        const auto files = File::GetOriginData(output, {report.first}, {});
        ASSERT_EQ(1U, files.size());
        std::vector<std::string> lines;
        ASSERT_EQ(ANALYSIS_OK, FileReader(files.front()).ReadText(lines));
        ASSERT_EQ(3U, lines.size());
        std::sort(lines.begin() + 1, lines.end());
        EXPECT_EQ("0" + report.second, lines[1]);
        EXPECT_EQ("1" + report.second, lines[2]);
    }
}

TEST_F(UnifiedPipelinePlanUTest, SummaryWithoutReportsIncludesDevicePersistenceWithoutAddingDatabase)
{
    TopoBuildContext context;
    TopoNodeCollection definitions;
    std::vector<TopoNodeId> roots;
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(Build(Request(0x13), context, definitions, roots, graph, builder));
    EXPECT_TRUE(context.dbPath.empty());
    const auto& keys = builder.GetRuntimeNodeKeys();
    EXPECT_EQ(keys.count({TopoNodeStage::SUMMARY_GENERATION, "CCU_MISSION", "export"}), 1U);
    EXPECT_EQ(keys.count({TopoNodeStage::SUMMARY_GENERATION, "CCU_CHANNEL", "export"}), 1U);
    for (const auto& node : keys)
    {
        EXPECT_NE(node.first.stage, TopoNodeStage::DATABASE_PERSISTENCE);
    }
    for (const auto& scope : {"device_0", "device_1"})
    {
        EXPECT_EQ(builder.GetRuntimeNodeKeys().count({TopoNodeStage::DEVICE_PERSISTENCE, "TracePersistence", scope}), 1U);
        EXPECT_EQ(builder.GetRuntimeNodeKeys().count({TopoNodeStage::DEVICE_PERSISTENCE, "QosPersistence", scope}), 1U);
    }
    EXPECT_FALSE(File::Exist(root + "/device_0/sqlite"));
}

TEST_F(UnifiedPipelinePlanUTest, PlanPreparesSessionsWithoutFilesystemWritesOrExecution)
{
    const auto request = StepTraceRequest();
    MOCKER_CPP(&Domain::Environment::Context::Load).expects(never());
    MOCKER_CPP(&Domain::KernelParserWorker::Run).expects(never());
    MOCKER_CPP(&Domain::DeviceContext::Init).expects(never());
    MOCKER_CPP(&File::CreateDir).expects(never());
    ExportManager manager(root, request.reportsJson);
    TopoBuildContext context;
    std::vector<TopoNodeId> roots;
    ASSERT_TRUE(manager.Plan({ExportMode::DB, ExportMode::SUMMARY}, context, roots));
    // The report selects no db table, so the DB deliverable is skipped while planning and prepares no output path.
    EXPECT_TRUE(context.dbPath.empty());
    EXPECT_FALSE(File::Exist(root + "/mindstudio_profiler_output"));
    EXPECT_TRUE(File::GetFilesWithPrefix(root, "msprof_").empty());
    EXPECT_FALSE(File::Exist(root + "/host/sqlite"));
    EXPECT_FALSE(File::Exist(root + "/device_0/sqlite"));
    EXPECT_FALSE(File::Exist(root + "/.unified.incomplete"));
}

TEST_F(UnifiedPipelinePlanUTest, PlanRejectsInvalidReportsBeforePreparingSessions)
{
    const auto request = StepTraceRequest();
    FileWriter(request.reportsJson).WriteText("{\"csv_process\":{\"unknown_deliverable\":true}}");
    ExportManager manager(root, request.reportsJson);
    TopoBuildContext context;
    // A report config given on the command line is validated strictly, so an unknown deliverable aborts the planning.
    context.strictSelection = true;
    std::vector<TopoNodeId> roots;
    EXPECT_FALSE(manager.Plan({ExportMode::DB, ExportMode::SUMMARY}, context, roots));
    EXPECT_TRUE(context.dbPath.empty());
    EXPECT_FALSE(File::Exist(root + "/mindstudio_profiler_output"));
    EXPECT_FALSE(File::Exist(root + "/host/sqlite"));
    EXPECT_FALSE(File::Exist(root + "/device_0/sqlite"));
}

TEST_F(UnifiedPipelinePlanUTest, ExportManagerRunKeepsPlannedSummaryAndExistingDatabaseSkip)
{
    MOCKER(IsTopoGraphDumpEnabled).stubs().will(returnValue(true));
    MOCKER_CPP(&Domain::Environment::Context::Load).expects(once()).will(returnValue(true));
    MOCKER_CPP(&Domain::KernelParserWorker::Run).expects(never());
    MOCKER_CPP(&Domain::DeviceContext::Init).expects(never());
    const auto request = StepTraceRequest();
    {
        DBRunner database(root + "/msprof_123.db");
        ASSERT_TRUE(database.CreateTable("ExistingExport", {{"value", "INTEGER"}}));
    }
    for (const auto& scope : {"host", "device_0", "device_1"})
    {
        const auto sqlite = File::PathJoin({root, scope, "sqlite"});
        ASSERT_TRUE(File::CreateDir(sqlite));
        DBRunner database(File::PathJoin({sqlite, "existing.db"}));
        ASSERT_TRUE(database.CreateTable("ParsedData", {{"value", "INTEGER"}}));
        FileWriter(File::PathJoin({sqlite, "optional.db"})).WriteText("");
        DBRunner emptyDatabase(File::PathJoin({sqlite, "empty_schema.db"}));
        ASSERT_TRUE(emptyDatabase.UpdateData("PRAGMA user_version = 1"));
    }
    struct RegistryGuard
    {
        TopoNodeCollection original = TopoNodeRegistry::GetDefinitions();
        ~RegistryGuard() { TopoNodeRegistry::MutableDefinitions() = std::move(original); }
    } guard;
    // Isolate business data processing while exercising the public entry, graph, initialization and finalization.
    for (const auto stage : {TopoNodeStage::DATA_PROCESSING, TopoNodeStage::SUMMARY_GENERATION})
    {
        auto& definition = TopoNodeRegistry::MutableDefinitions().at({stage, "STEP_TRACE"});
        definition.inputDataTypes.clear();
        definition.creatorFactory = [](const TopoBuildContext&) -> ProcessCreator
        {
            return []() -> std::unique_ptr<Process>
            { return std::unique_ptr<Process>(new TopoCallbackProcess([]() { return true; })); };
        };
    }
    ExportManager manager(root, request.reportsJson);
    const std::set<ExportMode> modes{ExportMode::DB, ExportMode::SUMMARY};
    TopoBuildContext plannedContext;
    std::vector<TopoNodeId> plannedRoots;
    ASSERT_TRUE(manager.Plan(modes, plannedContext, plannedRoots));
    ASSERT_EQ(plannedRoots.size(), 1U);
    EXPECT_EQ(plannedRoots.front().stage, TopoNodeStage::SUMMARY_GENERATION);
    EXPECT_EQ(plannedRoots.front().name, "STEP_TRACE");
    EXPECT_FALSE(File::Exist(root + "/mindstudio_profiler_output"));
    ASSERT_TRUE(manager.Run(modes));
    EXPECT_TRUE(File::Exist(root + "/mindstudio_profiler_log/unified_pipeline_graph.dot"));
    nlohmann::json report;
    FileReader reader(root + "/mindstudio_profiler_log/unified_pipeline_graph.json");
    ASSERT_EQ(reader.ReadJson(report), ANALYSIS_OK);
    bool summaryFound = false;
    size_t hostNodes = 0;
    size_t deviceNodes = 0;
    for (const auto& node : report.at("nodes"))
    {
        EXPECT_EQ(node.at("state"), "SUCCEEDED");
        const auto stage = node.at("stage").get<uint8_t>();
        hostNodes += stage == static_cast<uint8_t>(TopoNodeStage::HOST_PROCESSING);
        if (stage == static_cast<uint8_t>(TopoNodeStage::DEVICE_PROCESSING))
        {
            ++deviceNodes;
            EXPECT_EQ(node.at("name"), "Device.Init");
        }
        EXPECT_NE(stage, static_cast<uint8_t>(TopoNodeStage::DATABASE_PERSISTENCE));
        summaryFound = summaryFound || stage == static_cast<uint8_t>(TopoNodeStage::SUMMARY_GENERATION);
    }
    EXPECT_TRUE(summaryFound);
    EXPECT_EQ(hostNodes, 1U);
    EXPECT_EQ(deviceNodes, 2U);
    EXPECT_FALSE(File::Exist(root + "/.unified.complete"));
    EXPECT_FALSE(File::Exist(root + "/.unified.incomplete"));
    EXPECT_FALSE(File::Exist(root + "/host/sqlite/.unified.incomplete"));
    EXPECT_FALSE(File::Exist(root + "/device_0/sqlite/.unified.incomplete"));
}

TEST_F(UnifiedPipelinePlanUTest, ExportManagerRunRecordsFailedExecutionBeforeReturningFalse)
{
    MOCKER(IsTopoGraphDumpEnabled).stubs().will(returnValue(true));
    MOCKER_CPP(&Domain::Environment::Context::Load).expects(once()).will(returnValue(true));
    const auto request = StepTraceRequest();
    for (const auto& scope : {"host", "device_0", "device_1"})
    {
        const auto sqlite = File::PathJoin({root, scope, "sqlite"});
        ASSERT_TRUE(File::CreateDir(sqlite));
        DBRunner database(File::PathJoin({sqlite, "existing.db"}));
        ASSERT_TRUE(database.CreateTable("ParsedData", {{"value", "INTEGER"}}));
    }
    struct RegistryGuard
    {
        TopoNodeCollection original = TopoNodeRegistry::GetDefinitions();
        ~RegistryGuard() { TopoNodeRegistry::MutableDefinitions() = std::move(original); }
    } guard;
    for (const auto stage : {TopoNodeStage::DATA_PROCESSING, TopoNodeStage::SUMMARY_GENERATION})
    {
        auto& definition = TopoNodeRegistry::MutableDefinitions().at({stage, "STEP_TRACE"});
        definition.inputDataTypes.clear();
        definition.creatorFactory = [stage](const TopoBuildContext&) -> ProcessCreator
        {
            return [stage]() -> std::unique_ptr<Process>
            {
                return std::unique_ptr<Process>(new TopoCallbackProcess(
                    [stage]() { return stage != TopoNodeStage::SUMMARY_GENERATION; }));
            };
        };
    }

    ExportManager manager(root, request.reportsJson);
    EXPECT_FALSE(manager.Run({ExportMode::SUMMARY}));
    nlohmann::json report;
    FileReader reader(root + "/mindstudio_profiler_log/unified_pipeline_graph.json");
    ASSERT_EQ(reader.ReadJson(report), ANALYSIS_OK);
    bool failedSummary = false;
    bool blockedFinalize = false;
    for (const auto& node : report.at("nodes"))
    {
        if (node.at("stage") == static_cast<uint8_t>(TopoNodeStage::SUMMARY_GENERATION))
        {
            failedSummary = node.at("state") == "FAILED" && node.at("return_code") != ANALYSIS_OK;
        }
        if (node.at("name") == "Export.Finalize")
        {
            blockedFinalize = node.at("state") == "BLOCKED";
        }
    }
    EXPECT_TRUE(failedSummary);
    EXPECT_TRUE(blockedFinalize);
    EXPECT_FALSE(File::Exist(root + "/.unified.incomplete"));
    EXPECT_FALSE(File::Exist(root + "/.unified.complete"));
}

TEST_F(UnifiedPipelinePlanUTest, ExportManagerContinuesIndependentSummaryAfterProcessorFailure)
{
    MOCKER(IsTopoGraphDumpEnabled).stubs().will(returnValue(true));
    MOCKER_CPP(&Domain::Environment::Context::Load).expects(once()).will(returnValue(true));
    const auto request = StepTraceRequest();
    FileWriter(request.reportsJson).WriteText(
        "{\"csv_process\":{\"step_trace\":true,\"npu_memory\":true}}");
    for (const auto& scope : {"host", "device_0", "device_1"})
    {
        const auto sqlite = File::PathJoin({root, scope, "sqlite"});
        ASSERT_TRUE(File::CreateDir(sqlite));
        DBRunner database(File::PathJoin({sqlite, "existing.db"}));
        ASSERT_TRUE(database.CreateTable("ParsedData", {{"value", "INTEGER"}}));
    }
    struct RegistryGuard
    {
        TopoNodeCollection original = TopoNodeRegistry::GetDefinitions();
        ~RegistryGuard() { TopoNodeRegistry::MutableDefinitions() = std::move(original); }
    } guard;
    for (const auto stage : {TopoNodeStage::DATA_PROCESSING, TopoNodeStage::SUMMARY_GENERATION})
    {
        for (const std::string name : {"STEP_TRACE", "NPU_MEM"})
        {
            auto& definition = TopoNodeRegistry::MutableDefinitions().at({stage, name});
            definition.inputDataTypes.clear();
            if (stage == TopoNodeStage::DATA_PROCESSING)
            {
                definition.processDependencies.clear();
                definition.dependencyResolver = nullptr;
            }
            const auto artifact = root + "/independent_summary.csv";
            definition.creatorFactory = [stage, name, artifact](const TopoBuildContext&) -> ProcessCreator
            {
                return [stage, name, artifact]() -> std::unique_ptr<Process>
                {
                    return std::unique_ptr<Process>(new TopoCallbackProcess(
                        [stage, name, artifact]()
                        {
                            if (name == "STEP_TRACE") { return false; }
                            if (stage == TopoNodeStage::SUMMARY_GENERATION)
                            {
                                FileWriter writer(artifact);
                                writer.WriteText("value\n1\n");
                                return writer.IsGood();
                            }
                            return true;
                        }));
                };
            };
        }
    }
    auto& independent = TopoNodeRegistry::MutableDefinitions().at({TopoNodeStage::SUMMARY_GENERATION, "NPU_MEM"});
    independent.completionDependencies = {{TopoNodeStage::DATA_PROCESSING, "STEP_TRACE"}};
    ExportManager manager(root, request.reportsJson);
    EXPECT_FALSE(manager.Run({ExportMode::SUMMARY}));
    EXPECT_TRUE(File::Exist(root + "/independent_summary.csv"));
    nlohmann::json report;
    FileReader reader(root + "/mindstudio_profiler_log/unified_pipeline_graph.json");
    ASSERT_EQ(reader.ReadJson(report), ANALYSIS_OK);
    std::map<std::pair<int, std::string>, std::string> states;
    for (const auto& node : report.at("nodes"))
    {
        states[{node.at("stage").get<int>(), node.at("name").get<std::string>()}] =
            node.at("state").get<std::string>();
    }
    EXPECT_EQ(states[std::make_pair(static_cast<int>(TopoNodeStage::DATA_PROCESSING), "STEP_TRACE")], "FAILED");
    EXPECT_EQ(states[std::make_pair(static_cast<int>(TopoNodeStage::SUMMARY_GENERATION), "STEP_TRACE")], "BLOCKED");
    EXPECT_EQ(states[std::make_pair(static_cast<int>(TopoNodeStage::SUMMARY_GENERATION), "NPU_MEM")], "SUCCEEDED");
    EXPECT_EQ(states[std::make_pair(static_cast<int>(TopoNodeStage::FLOW_CONTROL), "Pipeline.Done")], "SUCCEEDED");
    EXPECT_FALSE(File::Exist(root + "/.unified.incomplete"));
    EXPECT_FALSE(File::Exist(root + "/.unified.complete"));
}

TEST_F(UnifiedPipelinePlanUTest, GraphDumpIsDisabledByDefaultWithoutChangingExecutionOrStatistics)
{
    EXPECT_FALSE(IsTopoGraphDumpEnabled());
    MOCKER(DescribeTopoGraph).expects(never());
    MOCKER(RecordProcessStat).expects(exactly(2)).will(invoke(
        +[](const ExecuteProcessStat& stat, const std::string& path, std::string& text)
        {
            EXPECT_FALSE(stat.allLevelStat.empty());
            EXPECT_FALSE(path.empty());
            text = "process statistics retained";
        }));
    for (const bool processSuccess : {true, false})
    {
        RuntimeProcessCollection graph;
        TopoGraphBuilder builder;
        ASSERT_TRUE(builder.Build(Request(1), graph));
        for (auto& entry : graph)
        {
            const bool host = entry.second.processName == "HostC";
            entry.second.creator = [host, processSuccess]() -> std::unique_ptr<Process>
            {
                return std::unique_ptr<Process>(new TopoCallbackProcess([host, processSuccess]()
                {
                    return !host || processSuccess;
                }));
            };
        }
        EXPECT_EQ(ExecuteTopoGraph(builder, graph, root), processSuccess);
        EXPECT_FALSE(File::Exist(root + "/mindstudio_profiler_log/unified_pipeline_graph.json"));
        EXPECT_FALSE(File::Exist(root + "/mindstudio_profiler_log/unified_pipeline_graph.dot"));
    }
}

TEST_F(UnifiedPipelinePlanUTest, ExecuteTopoGraphContinuesIndependentWorkAndKeepsBooleanFailure)
{
    MOCKER(IsTopoGraphDumpEnabled).stubs().will(returnValue(true));
    TopoBuildContext context;
    context.scopeContexts["export"] = std::make_shared<Infra::Context>();
    DataInventory::GetInstance().Reset();
    TopoNodeCollection definitions;
    const TopoNodeId failed{TopoNodeStage::DATA_PROCESSING, "Failed", "export"};
    const TopoNodeId blocked{TopoNodeStage::SUMMARY_GENERATION, "Blocked", "export"};
    const TopoNodeId good{TopoNodeStage::SUMMARY_GENERATION, "Good", "export"};
    std::atomic<size_t> completed{0};
    for (const auto& id : {failed, blocked, good})
    {
        TopoNodeDefinition definition;
        definition.id = id;
        definition.mandatory = true;
        definition.creatorFactory = [&, id](const TopoBuildContext&)
        {
            return [&, id]() -> std::unique_ptr<Process>
            {
                return std::unique_ptr<Process>(new TopoCallbackProcess([&, id]()
                {
                    if (id == good) { ++completed; }
                    return !(id == failed);
                }));
            };
        };
        if (id == blocked) { definition.processDependencies = {failed}; }
        if (id == good) { definition.completionDependencies = {failed}; }
        definitions.emplace(id, std::move(definition));
    }
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(context, {blocked, good}, graph, &definitions));
    EXPECT_FALSE(ExecuteTopoGraph(builder, graph, root));
    EXPECT_EQ(completed.load(), 1U);
    nlohmann::json report;
    FileReader reader(root + "/mindstudio_profiler_log/unified_pipeline_graph.json");
    ASSERT_EQ(reader.ReadJson(report), ANALYSIS_OK);
    for (const auto& node : report.at("nodes"))
    {
        if (node.at("name") == "Blocked")
        {
            EXPECT_EQ(node.at("state"), "BLOCKED");
            EXPECT_EQ(node.at("failed_dependencies"),
                      nlohmann::json::array({builder.GetRuntimeNodeKeys().at(failed)}));
        }
        if (node.at("name") == "Good") { EXPECT_EQ(node.at("state"), "SUCCEEDED"); }
    }
}

TEST_F(UnifiedPipelinePlanUTest, IndependentExportNodesPrepareConcurrentlyAndFinalizeSharedOutputs)
{
    using IdPool = Analysis::Application::Credential::IdPool;
    struct IdPoolGuard
    {
        ~IdPoolGuard() { IdPool::GetInstance().Clear(); }
    } poolGuard;
    MOCKER_CPP(&Domain::Environment::Context::Load).expects(once()).will(returnValue(true));
    TopoBuildContext context;
    TopoNodeCollection definitions;
    std::vector<TopoNodeId> roots;
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(Build(Request(PIPELINE_DB | PIPELINE_TIMELINE), context, definitions, roots, graph, builder));
    ASSERT_FALSE(context.dbPath.empty());
    const auto& dbPath = context.dbPath;
    std::map<RuntimeProcessKey, uint32_t> targets;
    size_t savers = 0;
    size_t assemblers = 0;
    for (const auto& entry : builder.GetRuntimeNodeKeys())
    {
        if (entry.first.stage == TopoNodeStage::DATABASE_PERSISTENCE && savers < 2)
        {
            targets.emplace(entry.second, ++savers);
        }
        if (entry.first.stage == TopoNodeStage::TIMELINE_EXPORT && assemblers < 2)
        {
            targets.emplace(entry.second, 2 + ++assemblers);
        }
    }
    ASSERT_EQ(savers, 2U);
    ASSERT_EQ(assemblers, 2U);
    std::mutex mutex;
    std::condition_variable changed;
    size_t preparing = 0;
    const size_t eventsPerAssembler = 64;
    std::set<std::string> expectedRows;
    for (auto& entry : graph)
    {
        const auto target = targets.find(entry.first);
        if (target == targets.end())
        {
            // Preserve real initialization, STRING_IDS and output finalizers, while isolating
            // the export consumers from parser/processor input requirements.
            if (entry.second.processName == "Environment.Load" || entry.second.processName == "Export.Init" ||
                entry.second.processName == "Export.Finalize" || entry.second.processName == "Pipeline.Done" ||
                entry.second.processName == "DB:STRING_IDS" || entry.second.processName.find("TIMELINE:") == 0)
            {
                continue;
            }
            entry.second.creator = []() -> std::unique_ptr<Process>
            {
                return std::unique_ptr<Process>(new TopoCallbackProcess([]() { return true; }));
            };
            continue;
        }
        const auto id = target->second;
        const auto name = entry.second.processName;
        if (id <= 2) { expectedRows.insert(name); }
        entry.second.creator = [&, id, name]() -> std::unique_ptr<Process>
        {
            return std::unique_ptr<Process>(new TopoCallbackProcess([&, id, name]()
            {
                {
                    std::unique_lock<std::mutex> lock(mutex);
                    ++preparing;
                    changed.notify_all();
                    // Both savers and both assemblers must enter before any starts writing.
                    // A whole-node resource reservation makes this rendezvous time out.
                    if (!changed.wait_for(lock, std::chrono::seconds(5), [&] { return preparing == targets.size(); }))
                    {
                        ADD_FAILURE() << "Independent export nodes did not prepare concurrently: " << name;
                        return false;
                    }
                }
                if (id <= 2)
                {
                    const auto stringId = IdPool::GetInstance().GetUint64Id(name);
                    return DeliverableConsumer::Instance().InsertRows(
                        dbPath, "parallel_rows", {{"string_id", "INTEGER"}, {"name", "TEXT"}},
                        std::vector<std::tuple<uint64_t, std::string>>{{stringId, name}});
                }
                JsonEventSink sink;
                sink.Open({{MSPROF_JSON_FILE, FileCategory::MSPROF}}, root);
                for (size_t i = 0; i < eventsPerAssembler; ++i)
                {
                    sink.push_back(std::make_shared<Domain::DurationEvent>(id, 1, 1.5, "1.0", name));
                }
                sink.Flush();
                sink.Sync();
                return DeliverableConsumer::Instance().Ok();
            }));
        };
    }
    // Exercise four concurrent nodes even on hosts with fewer than four logical CPUs.
    ProcessControlOptions options;
    options.maxWorkerThreads = 4;
    auto& consumer = DeliverableConsumer::Instance();
    consumer.ResetOk();
    ProcessControl executor(graph, options);
    const bool success = executor.ExecuteProcess();
    consumer.FinishTimeline();
    consumer.CloseAllDb();
    ASSERT_TRUE(success && consumer.Ok());
    EXPECT_EQ(preparing, 4U);
    EXPECT_FALSE(File::Exist(root + "/.unified.complete"));
    EXPECT_FALSE(DeliverableConsumer::Instance().HasDbWriterForTest(dbPath));
    DBRunner database(dbPath);
    std::vector<std::tuple<std::string, std::string>> rows;
    ASSERT_TRUE(database.QueryData("SELECT r.name, s.value FROM parallel_rows r "
                                   "JOIN STRING_IDS s ON r.string_id = s.id", rows));
    ASSERT_EQ(rows.size(), 2U);
    std::set<std::string> actualRows;
    for (const auto& row : rows)
    {
        EXPECT_EQ(std::get<0>(row), std::get<1>(row));
        actualRows.insert(std::get<0>(row));
    }
    EXPECT_EQ(actualRows, expectedRows);
    const auto files = File::GetOriginData(root + "/mindstudio_profiler_output", {MSPROF_JSON_FILE}, {});
    ASSERT_EQ(files.size(), 1U);
    nlohmann::json events;
    ASSERT_EQ(FileReader(files.front()).ReadJson(events), ANALYSIS_OK);
    ASSERT_TRUE(events.is_array());
    ASSERT_EQ(events.size(), eventsPerAssembler * 2);
    std::map<uint32_t, size_t> counts;
    for (const auto& event : events) { ++counts[event.at("pid").get<uint32_t>()]; }
    EXPECT_EQ(counts.size(), 2U);
    EXPECT_EQ(counts[3], eventsPerAssembler);
    EXPECT_EQ(counts[4], eventsPerAssembler);
}

TEST_F(UnifiedPipelinePlanUTest, TimelineControlNodesRunAfterInjectedExportInitializationDependencyFails)
{
    MOCKER(IsTopoGraphDumpEnabled).stubs().will(returnValue(true));
    MOCKER_CPP(&Domain::Environment::Context::Load).expects(once()).will(returnValue(true));
    auto request = Request(0x08);
    request.reportsJson = root + "/reports.json";
    FileWriter(request.reportsJson).WriteText("{\"json_process\":{\"npu_mem\":true}}");
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(request, graph));
    const auto& keys = builder.GetRuntimeNodeKeys();
    const auto init = keys.at({TopoNodeStage::FLOW_CONTROL, "Export.Init", "export"});
    const auto output = root + "/mindstudio_profiler_output";
    graph.at(init).creator = [output]() -> std::unique_ptr<Process>
    {
        return std::unique_ptr<Process>(new TopoCallbackProcess([output]()
        {
            EXPECT_TRUE(File::CreateDir(output));
            return false;
        }));
    };
    for (const auto name : {"TIMELINE:PRE_DUMP", "TIMELINE:POST_DUMP"})
    {
        const auto key = keys.at({TopoNodeStage::FLOW_CONTROL, name, "export"});
        EXPECT_TRUE(graph.at(key).runOnDependencyFailure);
        const auto& dependencies = graph.at(key).processDependence;
        EXPECT_NE(std::find(dependencies.begin(), dependencies.end(), init), dependencies.end());
    }
    EXPECT_FALSE(ExecuteTopoGraph(builder, graph, root));
    nlohmann::json report;
    FileReader reader(root + "/mindstudio_profiler_log/unified_pipeline_graph.json");
    ASSERT_EQ(reader.ReadJson(report), ANALYSIS_OK);
    std::map<std::string, std::string> states;
    for (const auto& node : report.at("nodes"))
    {
        const auto name = node.at("name").get<std::string>();
        states[name] = node.at("state").get<std::string>();
        if (name == "TIMELINE:PRE_DUMP" || name == "TIMELINE:POST_DUMP")
        {
            EXPECT_EQ(node.at("run_on_dependency_failure"), true);
        }
    }
    EXPECT_EQ(states["Export.Init"], "FAILED");
    EXPECT_EQ(states["TIMELINE:PRE_DUMP"], "SUCCEEDED");
    EXPECT_EQ(states["TIMELINE:POST_DUMP"], "SUCCEEDED");
    EXPECT_EQ(states["NPU MEM"], "BLOCKED");
    EXPECT_FALSE(File::Exist(root + "/.unified.complete"));
}

TEST_F(UnifiedPipelinePlanUTest, ExportBuildReusesPreparedEnvironmentAndDbPath)
{
    MOCKER_CPP(&Domain::Environment::Context::Load).expects(never());
    ASSERT_TRUE(File::RemoveDir(root + "/host", 0));
    TopoBuildContext context;
    context.profPath = root;
    context.environmentLoaded = true;
    context.dbPath = DBAssembler::MakeDBPath(root);
    struct RegistryGuard
    {
        TopoNodeCollection original = TopoNodeRegistry::GetDefinitions();
        ~RegistryGuard() { TopoNodeRegistry::MutableDefinitions() = std::move(original); }
    } guard;
    std::vector<TopoNodeId> roots;
    for (const auto stage : {TopoNodeStage::DATABASE_PERSISTENCE, TopoNodeStage::TIMELINE_EXPORT})
    {
        TopoNodeDefinition definition;
        definition.id = {stage, "PreparedSession"};
        definition.mandatory = true;
        const auto dbPath = context.dbPath;
        definition.creatorFactory = [dbPath](const TopoBuildContext& bindings) -> ProcessCreator
        {
            const auto boundDbPath = bindings.dbPath;
            return [dbPath, boundDbPath]() -> std::unique_ptr<Process>
            {
                return std::unique_ptr<Process>(new TopoCallbackProcess(
                    [dbPath, boundDbPath]() { return boundDbPath == dbPath; }));
            };
        };
        roots.push_back(definition.id);
        ASSERT_TRUE(TopoNodeRegistry::Register(std::move(definition)));
    }
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.BuildExport(context, roots, graph));
    EXPECT_FALSE(File::Exist(root + "/mindstudio_profiler_output"));
    // Export also drives the complete device persistence chain; this case only judges the prepared
    // environment and sessions, so let device work succeed without real device raw data.
    for (auto& node : graph)
    {
        if (node.second.scope.find("device_") == 0)
        {
            node.second.creator = []() -> std::unique_ptr<Process>
            {
                return std::unique_ptr<Process>(new TopoCallbackProcess([]() { return true; }));
            };
        }
    }
    EXPECT_TRUE(ExecuteTopoGraph(builder, graph, root));
    EXPECT_FALSE(File::Exist(root + "/.unified.complete"));
}

TEST_F(UnifiedPipelinePlanUTest, ExportEntryBuildDiscoversHostAndAllDeviceScopes)
{
    const auto request = StepTraceRequest();
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(root, {ExportMode::SUMMARY}, request.reportsJson, graph));
    const auto& keys = builder.GetRuntimeNodeKeys();
    EXPECT_EQ(keys.count({TopoNodeStage::HOST_PROCESSING, "HostC", "host"}), 1U);
    for (const auto& scope : {"device_0", "device_1"})
    {
        EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PROCESSING, "TsTrackParser", scope}), 1U);
        EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PERSISTENCE, "TracePersistence", scope}), 1U);
        EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PROCESSING, "Device.Ready", scope}), 0U);
        EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PROCESSING, "HcclCalculator", scope}), 1U);
    }
    EXPECT_EQ(keys.count({TopoNodeStage::SUMMARY_GENERATION, "STEP_TRACE", "export"}), 1U);
    for (const auto& node : keys)
    {
        EXPECT_NE(node.first.stage, TopoNodeStage::DATABASE_PERSISTENCE);
    }
    EXPECT_FALSE(File::Exist(root + "/host/sqlite"));
    EXPECT_FALSE(File::Exist(root + "/device_0/sqlite"));
}

TEST_F(UnifiedPipelinePlanUTest, ExportBuildReusesParsedDataWithEmptyOptionalDatabases)
{
    const auto request = StepTraceRequest();
    for (const auto& scope : {"host", "device_0", "device_1"})
    {
        const auto sqlite = File::PathJoin({root, scope, "sqlite"});
        ASSERT_TRUE(File::CreateDir(sqlite));
        DBRunner database(File::PathJoin({sqlite, "existing.db"}));
        ASSERT_TRUE(database.CreateTable("ParsedData", {{"value", "INTEGER"}}));
        FileWriter(File::PathJoin({sqlite, "optional.db"})).WriteText("");
        DBRunner emptyDatabase(File::PathJoin({sqlite, "empty_schema.db"}));
        ASSERT_TRUE(emptyDatabase.UpdateData("PRAGMA user_version = 1"));
    }
    TopoBuildContext context;
    TopoNodeCollection definitions;
    std::vector<TopoNodeId> roots;
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(Build(request, context, definitions, roots, graph, builder));
    for (const auto& scope : {"host", "device_0", "device_1"})
    {
        EXPECT_TRUE(context.scopeReuse.at(scope));
    }
    ASSERT_TRUE(builder.Build(root, {ExportMode::SUMMARY}, request.reportsJson, graph));
    for (const auto& scope : {"device_0", "device_1"})
    {
        EXPECT_EQ(builder.GetRuntimeNodeKeys().count({TopoNodeStage::DEVICE_PROCESSING, "TsTrackParser", scope}), 0U);
    }
}

TEST_F(UnifiedPipelinePlanUTest, EmptyIntermediateDatabasesDoNotMarkScopeAsParsed)
{
    for (const auto& scope : {"host", "device_0", "device_1"})
    {
        const auto sqlite = File::PathJoin({root, scope, "sqlite"});
        ASSERT_TRUE(File::CreateDir(sqlite));
        FileWriter(File::PathJoin({sqlite, "optional.db"})).WriteText("");
        DBRunner emptyDatabase(File::PathJoin({sqlite, "empty_schema.db"}));
        ASSERT_TRUE(emptyDatabase.UpdateData("PRAGMA user_version = 1"));
    }
    TopoBuildContext context;
    TopoNodeCollection definitions;
    std::vector<TopoNodeId> roots;
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(Build(StepTraceRequest(), context, definitions, roots, graph, builder));
    for (const auto& scope : {"host", "device_0", "device_1"})
    {
        EXPECT_FALSE(context.scopeReuse.at(scope));
    }
    EXPECT_EQ(builder.GetRuntimeNodeKeys().count({TopoNodeStage::DEVICE_PROCESSING, "TsTrackParser", "device_0"}), 1U);
}

TEST_F(UnifiedPipelinePlanUTest, PcieStageOnlyDatabaseDoesNotMarkDeviceAsParsed)
{
    const auto sqlite = File::PathJoin({root, "device_0", "sqlite"});
    ASSERT_TRUE(File::CreateDir(sqlite));
    DBRunner database(File::PathJoin({sqlite, "pcie.db"}));
    ASSERT_TRUE(database.CreateTable("PcieOriginalDataStage_999999_1_0", {{"value", "INTEGER"}}));

    TopoBuildContext context;
    TopoNodeCollection definitions;
    std::vector<TopoNodeId> roots;
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(Build(StepTraceRequest(), context, definitions, roots, graph, builder));
    EXPECT_FALSE(context.scopeReuse.at("device_0"));
}

TEST_F(UnifiedPipelinePlanUTest, CorruptedIntermediateDatabaseIsRejected)
{
    const auto sqlite = root + "/device_0/sqlite";
    ASSERT_TRUE(File::CreateDir(sqlite));
    FileWriter(sqlite + "/broken.db").WriteText("not a SQLite database");
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    EXPECT_FALSE(builder.Build(StepTraceRequest(), graph));
    EXPECT_TRUE(graph.empty());
}

TEST_F(UnifiedPipelinePlanUTest, EmptyFinalExportDatabaseIsRejected)
{
    const auto path = root + "/msprof_123.db";
    FileWriter(path).WriteText("");
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    EXPECT_FALSE(builder.Build(StepTraceRequest(), graph));
    EXPECT_TRUE(graph.empty());
    ASSERT_TRUE(File::DeleteFile(path));
    DBRunner emptyDatabase(path);
    ASSERT_TRUE(emptyDatabase.UpdateData("PRAGMA user_version = 1"));
    EXPECT_FALSE(builder.Build(StepTraceRequest(), graph));
    EXPECT_TRUE(graph.empty());
}

TEST_F(UnifiedPipelinePlanUTest, ExportBuildExtendsPreparedRootsWithoutSelectingReportsAgain)
{
    const auto request = StepTraceRequest();
    ExportManager manager(root, request.reportsJson);
    TopoBuildContext context;
    std::vector<TopoNodeId> roots;
    ASSERT_TRUE(manager.Plan({ExportMode::SUMMARY}, context, roots));
    const auto selectedRoots = roots;
    // The export entry owns selection. Graph building must consume that selection, not read the report again.
    FileWriter(request.reportsJson).WriteText("{\"csv_process\":{\"unknown_deliverable\":true}}");
    MOCKER_CPP(&Domain::Environment::Context::Load).expects(never());
    MOCKER_CPP(&Domain::KernelParserWorker::Run).expects(never());
    MOCKER_CPP(&Domain::DeviceContext::Init).expects(never());

    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.BuildExport(context, roots, graph));
    EXPECT_EQ(roots, selectedRoots);
    EXPECT_TRUE(context.scopeContexts.empty());
    const auto& keys = builder.GetRuntimeNodeKeys();
    EXPECT_EQ(keys.count({TopoNodeStage::HOST_PROCESSING, "HostC", "host"}), 1U);
    EXPECT_EQ(keys.count({TopoNodeStage::SUMMARY_GENERATION, "STEP_TRACE", "export"}), 1U);
    for (const auto& scope : {"device_0", "device_1"})
    {
        EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PERSISTENCE, "TracePersistence", scope}), 1U);
        EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PROCESSING, "Device.Ready", scope}), 0U);
        EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PROCESSING, "HcclCalculator", scope}), 1U);
    }
    for (const auto& node : keys)
    {
        EXPECT_NE(node.first.stage, TopoNodeStage::DATABASE_PERSISTENCE);
    }
    EXPECT_FALSE(File::Exist(root + "/host/sqlite"));
    EXPECT_FALSE(File::Exist(root + "/device_0/sqlite"));
    EXPECT_FALSE(File::Exist(root + "/mindstudio_profiler_output"));
}

TEST_F(UnifiedPipelinePlanUTest, ExportBuildRejectsInvalidProfileAndClearsPreviousGraph)
{
    const auto request = StepTraceRequest();
    ExportManager manager(root, request.reportsJson);
    TopoBuildContext context;
    std::vector<TopoNodeId> roots;
    ASSERT_TRUE(manager.Plan({ExportMode::SUMMARY}, context, roots));
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.BuildExport(context, roots, graph));

    context.profPath = File::PathJoin({root, "missing"});
    EXPECT_FALSE(builder.BuildExport(context, roots, graph));
    EXPECT_TRUE(graph.empty());
    EXPECT_TRUE(builder.GetRuntimeNodeKeys().empty());
    EXPECT_FALSE(File::Exist(root + "/host/sqlite"));
}

TEST_F(UnifiedPipelinePlanUTest, EmptyExportSelectionSkipsManagerRunWhileBuilderValidatesExistingDatabase)
{
    MOCKER(&ExecuteTopoGraph).expects(never());
    FileWriter(root + "/msprof_123.db").WriteText("not a SQLite database");
    const auto reportsPath = root + "/reports.json";
    FileWriter(reportsPath).WriteText("{\"csv_process\":{\"op_summary\":false}}");
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    EXPECT_FALSE(builder.Build(root, {ExportMode::DB, ExportMode::SUMMARY}, reportsPath, graph));
    EXPECT_TRUE(graph.empty());
    MOCKER_CPP(&Domain::Environment::Context::Load).expects(once()).will(returnValue(true));
    ExportManager manager(root, reportsPath);
    TopoBuildContext context;
    std::vector<TopoNodeId> roots;
    ASSERT_TRUE(manager.Plan({ExportMode::DB, ExportMode::SUMMARY}, context, roots));
    ASSERT_TRUE(roots.empty());
    // Run skips an empty plan; the builder entry above validates the existing DB even without export roots.
    EXPECT_TRUE(manager.Run({ExportMode::DB, ExportMode::SUMMARY}));
    EXPECT_FALSE(File::Exist(root + "/host/sqlite"));
    EXPECT_FALSE(File::Exist(root + "/device_0/sqlite"));
    EXPECT_FALSE(File::Exist(root + "/device_1/sqlite"));
    ExpectNoUnifiedMarkers();
}

TEST_F(UnifiedPipelinePlanUTest, ExportBuildKeepsExistingDatabaseSkipWithoutAddingExportRoots)
{
    MOCKER_CPP(&Domain::Environment::Context::Load).expects(once()).will(returnValue(true));
    MOCKER_CPP(&Domain::KernelParserWorker::Run).expects(never());
    MOCKER_CPP(&Domain::DeviceContext::Init).expects(never());
    MOCKER(Domain::GetDeviceDirectories).expects(never());
    TopoBuildContext context;
    context.profPath = root;
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    EXPECT_FALSE(builder.BuildExport(context, {}, graph));
    {
        DBRunner database(File::PathJoin({root, "msprof_123.db"}));
        ASSERT_TRUE(database.CreateTable("ExistingExport", {{"value", "INTEGER"}}));
    }
    const nlohmann::json completed = {{"version", 1}, {"sentinel", "preserved"}};
    ASSERT_TRUE(File::WriteTextAtomic(root + "/.unified.complete", completed.dump()));
    // An empty export must not inspect raw Device metadata or prepare a parse graph.
    FileWriter(root + "/device_0/info.json").WriteText("invalid Device metadata");
    ExportManager manager(root);
    std::vector<TopoNodeId> roots;
    ASSERT_TRUE(manager.Plan({ExportMode::DB}, context, roots));
    ASSERT_TRUE(roots.empty());
    ASSERT_TRUE(builder.BuildExport(context, roots, graph));
    EXPECT_TRUE(graph.empty());
    EXPECT_TRUE(builder.GetRuntimeNodeKeys().empty());
    ASSERT_TRUE(manager.Run({ExportMode::DB}));
    nlohmann::json after;
    ASSERT_EQ(FileReader(root + "/.unified.complete").ReadJson(after), ANALYSIS_OK);
    EXPECT_EQ(after, completed);
    EXPECT_FALSE(File::Exist(root + "/.unified.incomplete"));
    EXPECT_FALSE(File::Exist(root + "/host/sqlite"));
    EXPECT_FALSE(File::Exist(root + "/device_0/sqlite"));
    EXPECT_FALSE(File::Exist(root + "/device_1/sqlite"));
    EXPECT_FALSE(File::Exist(root + "/mindstudio_profiler_output"));
}

TEST_F(UnifiedPipelinePlanUTest, EmptyExportIgnoresLegacyMarkersButRejectsUnhealthyExistingDatabase)
{
    TopoBuildContext context;
    context.profPath = root;
    const auto dbPath = root + "/msprof_123.db";
    {
        DBRunner database(dbPath);
        ASSERT_TRUE(database.CreateTable("ExistingExport", {{"value", "INTEGER"}}));
    }
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.BuildExport(context, {}, graph));
    const auto markerPath = root + "/.unified.incomplete";
    FileWriter(markerPath).WriteText("unfinished");
    EXPECT_TRUE(builder.BuildExport(context, {}, graph));
    std::vector<std::string> marker;
    ASSERT_EQ(FileReader(markerPath).ReadText(marker), ANALYSIS_OK);
    EXPECT_EQ(marker, (std::vector<std::string>{"unfinished"}));
    for (const auto& content : {"not a SQLite database", ""})
    {
        ASSERT_TRUE(File::WriteTextAtomic(dbPath, content));
        EXPECT_FALSE(builder.BuildExport(context, {}, graph));
        EXPECT_TRUE(graph.empty());
        EXPECT_TRUE(builder.GetRuntimeNodeKeys().empty());
    }
    EXPECT_FALSE(File::Exist(root + "/.unified.complete"));
    EXPECT_FALSE(File::Exist(root + "/host/sqlite"));
}

TEST_F(UnifiedPipelinePlanUTest, ExplicitHostParseStillRunsWhenExistingDatabaseSkipsDBExport)
{
    MOCKER_CPP(&Domain::Environment::Context::Load).expects(once()).will(returnValue(true));
    MOCKER_CPP(&Domain::KernelParserWorker::Run).expects(once()).will(returnValue(ANALYSIS_OK));
    MOCKER_CPP(&Domain::DeviceContext::Init).expects(never());
    {
        DBRunner database(root + "/msprof_123.db");
        ASSERT_TRUE(database.CreateTable("ExistingExport", {{"value", "INTEGER"}}));
    }
    const auto request = Request(PIPELINE_CANN_TRACE | PIPELINE_DB);
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(request, graph));
    EXPECT_EQ(builder.GetRuntimeNodeKeys().count({TopoNodeStage::HOST_PROCESSING, "HostC", "host"}), 1U);
    for (const auto& node : builder.GetRuntimeNodeKeys())
    {
        EXPECT_NE(node.first.stage, TopoNodeStage::DATABASE_PERSISTENCE);
        EXPECT_NE(node.first.stage, TopoNodeStage::DEVICE_PROCESSING);
        EXPECT_NE(node.first.stage, TopoNodeStage::DEVICE_PERSISTENCE);
    }
    ASSERT_TRUE(ExecuteTopoGraph(builder, graph, root));
    EXPECT_FALSE(File::Exist(root + "/host/sqlite/.unified.complete"));
}

TEST_F(UnifiedPipelinePlanUTest, ExportEntryBuildSupportsProfilesWithoutHost)
{
    const auto request = StepTraceRequest();
    ASSERT_TRUE(File::RemoveDir(root + "/host", 0));
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(root, {ExportMode::SUMMARY}, request.reportsJson, graph));
    for (const auto& node : builder.GetRuntimeNodeKeys())
    {
        EXPECT_NE(node.first.name, "HostC");
    }
    EXPECT_EQ(builder.GetRuntimeNodeKeys().count({TopoNodeStage::DEVICE_PERSISTENCE, "TracePersistence", "device_0"}),
              1U);
}

TEST_F(UnifiedPipelinePlanUTest, ExportEntryRejectsInvalidModesAndClearsPreviousGraph)
{
    const auto request = StepTraceRequest();
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(root, {ExportMode::SUMMARY}, request.reportsJson, graph));
    EXPECT_FALSE(builder.Build(root, {ExportMode::SUMMARY, static_cast<ExportMode>(99)}, request.reportsJson, graph));
    EXPECT_TRUE(graph.empty());
    EXPECT_TRUE(builder.GetRuntimeNodeKeys().empty());
    EXPECT_FALSE(builder.Build(root, {}, request.reportsJson, graph));
    EXPECT_TRUE(graph.empty());
    EXPECT_FALSE(File::Exist(root + "/host/sqlite"));
}

TEST_F(UnifiedPipelinePlanUTest, FailedRequestRebuildClearsPreviouslyBuiltGraphAndKeys)
{
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    const auto valid = StepTraceRequest();
    ASSERT_TRUE(builder.Build(valid, graph));
    auto invalid = valid;
    invalid.flags = 0;
    EXPECT_FALSE(builder.Build(invalid, graph));
    EXPECT_TRUE(graph.empty());
    EXPECT_TRUE(builder.GetRuntimeNodeKeys().empty());

    invalid = valid;
    invalid.flags |= 0x20;
    EXPECT_FALSE(builder.Build(invalid, graph));
    EXPECT_TRUE(graph.empty());
    EXPECT_TRUE(builder.GetRuntimeNodeKeys().empty());

    ASSERT_TRUE(builder.Build(valid, graph));
    FileWriter(valid.reportsJson).WriteText("{\"csv_process\":{\"unknown_deliverable\":true}}");
    EXPECT_FALSE(builder.Build(valid, graph));
    EXPECT_TRUE(graph.empty());
    EXPECT_TRUE(builder.GetRuntimeNodeKeys().empty());
    EXPECT_FALSE(File::Exist(root + "/host/sqlite"));
}

TEST_F(UnifiedPipelinePlanUTest, UnrelatedUnsupportedRawDoesNotExpandSelectedSummary)
{
    const auto request = StepTraceRequest();
    FileWriter(File::PathJoin({root, "device_0", "data", "stars_soc_profile.data.0.slice_0"})).WriteText("raw");
    TopoBuildContext context;
    TopoNodeCollection definitions;
    std::vector<TopoNodeId> roots;
    EXPECT_TRUE(PlanUnifiedPipeline(request, context, definitions, roots));
}

TEST_F(UnifiedPipelinePlanUTest, RequiredMissingProducerFailsBeforeAnyWrites)
{
    struct RegistryGuard
    {
        TopoNodeCollection original = TopoNodeRegistry::GetDefinitions();
        ~RegistryGuard() { TopoNodeRegistry::MutableDefinitions() = std::move(original); }
    } guard;
    TopoNodeRegistry::MutableDefinitions().erase({TopoNodeStage::DEVICE_PROCESSING, "NpuMemParser"});
    auto request = StepTraceRequest();
    FileWriter(request.reportsJson).WriteText("{\"csv_process\":{\"npu_memory\":true}}");
    FileWriter(File::PathJoin({root, "device_0", "data", "npu_mem.data.0.slice_0"})).WriteText("raw");
    TopoBuildContext context;
    TopoNodeCollection definitions;
    std::vector<TopoNodeId> roots;
    ASSERT_TRUE(PlanUnifiedPipeline(request, context, definitions, roots));
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    EXPECT_FALSE(builder.Build(context, roots, graph, &definitions));
    EXPECT_TRUE(graph.empty());
    EXPECT_TRUE(builder.GetRuntimeNodeKeys().empty());
    EXPECT_FALSE(File::Exist(File::PathJoin({root, "device_0", "sqlite"})));
    EXPECT_FALSE(File::Exist(File::PathJoin({root, "host", "sqlite"})));
}

TEST_F(UnifiedPipelinePlanUTest, FullParseIncludesAllSupportedDeviceOperations)
{
    TopoBuildContext context;
    TopoNodeCollection definitions;
    std::vector<TopoNodeId> roots;
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(Build(Request(3), context, definitions, roots, graph, builder));
    for (const auto& scope : {"device_0", "device_1"}) {
        EXPECT_EQ(builder.GetRuntimeNodeKeys().count({TopoNodeStage::DEVICE_PROCESSING, "HcclCalculator", scope}), 1U);
        EXPECT_EQ(builder.GetRuntimeNodeKeys().count({TopoNodeStage::DEVICE_PERSISTENCE, "TracePersistence", scope}), 1U);
        for (const auto& id : {TOPO_NODE(DEVICE_PROCESSING, "StarsSocProfileParser"),
                              TOPO_NODE(DEVICE_PERSISTENCE, "ChipTransPersistence"),
                              TOPO_NODE(DEVICE_PERSISTENCE, "InterSocPersistence"),
                              TOPO_NODE(DEVICE_PERSISTENCE, "SioPersistence")})
        {
            EXPECT_EQ(builder.GetRuntimeNodeKeys().count({id.stage, id.name, scope}), 1U);
        }
        EXPECT_EQ(builder.GetRuntimeNodeKeys().count({TopoNodeStage::DEVICE_PERSISTENCE, "LowPowerPersistence", scope}), 0U);
    }
    for (const auto& node : graph) { EXPECT_NE(node.second.scope, "export"); }
}

TEST_F(UnifiedPipelinePlanUTest, ExplicitFullDBKeepsAllSaverDependencies)
{
    auto request = StepTraceRequest();
    request.flags |= 4;
    // Only a request without a report config keeps every saver; a report config narrows the DB deliverable.
    request.reportsJson.clear();
    TopoBuildContext context;
    TopoNodeCollection definitions;
    std::vector<TopoNodeId> roots;
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(Build(request, context, definitions, roots, graph, builder));
    ASSERT_FALSE(context.dbPath.empty());
    EXPECT_TRUE(File::GetFilesWithPrefix(root, "msprof_").empty());
    EXPECT_FALSE(File::Exist(root + "/mindstudio_profiler_output"));
    size_t savers = 0;
    for (const auto& node : builder.GetRuntimeNodeKeys()) {
        if (node.first.stage == TopoNodeStage::DATABASE_PERSISTENCE) { ++savers; }
    }
    EXPECT_GT(savers, 1U);
}

TEST_F(UnifiedPipelinePlanUTest, InvalidSelectionDoesNotFallBackToFullExport)
{
    auto request = StepTraceRequest();
    request.flags = 0x0b;
    for (const auto& config : {"{", "[]", "{\"json_process\":{\"unknown\":true}}", "{\"json_process\":false}"}) {
        FileWriter(request.reportsJson).WriteText(config);
        TopoBuildContext context;
        TopoNodeCollection definitions;
        std::vector<TopoNodeId> roots;
        EXPECT_FALSE(PlanUnifiedPipeline(request, context, definitions, roots));
    }
}

TEST_F(UnifiedPipelinePlanUTest, LegacyMarkersAloneDoNotMakeIntermediateDataReusable)
{
    for (const auto& scope : {"host", "device_0", "device_1"})
    {
        const auto sqlite = File::PathJoin({root, scope, "sqlite"});
        ASSERT_TRUE(File::CreateDir(sqlite));
        FileWriter(File::PathJoin({sqlite, ".unified.incomplete"})).WriteText("unfinished");
        FileWriter(File::PathJoin({sqlite, ".unified.complete"})).WriteText("invalid marker");
    }
    MOCKER(File::GetMetadata).expects(never());
    TopoBuildContext context;
    TopoNodeCollection definitions;
    std::vector<TopoNodeId> roots;
    ASSERT_TRUE(PlanUnifiedPipeline(Request(3), context, definitions, roots));
    for (const auto& scope : {"host", "device_0", "device_1"})
    {
        EXPECT_FALSE(context.scopeReuse.at(scope));
    }
}

TEST_F(UnifiedPipelinePlanUTest, LegacyUnifiedMarkersDoNotBlockExecutionOrGetModified)
{
    MOCKER_CPP(&Domain::Environment::Context::Load).expects(once()).will(returnValue(true));
    MOCKER_CPP(&Domain::KernelParserWorker::Run).expects(once()).will(returnValue(ANALYSIS_OK));
    MOCKER_CPP(&Domain::DeviceContext::Init).expects(exactly(2)).will(returnValue(true));
    MOCKER(File::GetMetadata).expects(never());
    std::vector<std::string> markerPaths;
    for (const auto& directory : {root, root + "/host/sqlite", root + "/device_0/sqlite", root + "/device_1/sqlite"})
    {
        ASSERT_TRUE(File::CreateDir(directory));
        for (const auto& name : {".unified.complete", ".unified.incomplete"})
        {
            const auto path = File::PathJoin({directory, name});
            FileWriter(path).WriteText("legacy marker");
            markerPaths.push_back(path);
        }
    }
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(StepTraceRequest(), graph));
    for (auto& node : graph)
    {
        const auto name = node.second.processName;
        const bool deviceBusiness = node.second.scope.find("device_") == 0 &&
                                    name != "Device.Init";
        const bool exportBusiness = name == "STEP_TRACE";
        if (deviceBusiness || exportBusiness)
        {
            node.second.creator = []() -> std::unique_ptr<Process>
            { return std::unique_ptr<Process>(new TopoCallbackProcess([]() { return true; })); };
        }
    }
    ASSERT_TRUE(ExecuteTopoGraph(builder, graph, root));
    EXPECT_TRUE(File::Exist(root + "/mindstudio_profiler_output"));
    for (const auto& path : markerPaths)
    {
        std::vector<std::string> content;
        ASSERT_EQ(FileReader(path).ReadText(content), ANALYSIS_OK);
        EXPECT_EQ(content, (std::vector<std::string>{"legacy marker"}));
    }
}

TEST_F(UnifiedPipelinePlanUTest, ExistingDatabasesAreReusedWithoutInputSnapshotChecks)
{
    const auto request = Request(PIPELINE_CANN_TRACE | PIPELINE_DEVICE_DATA);
    for (const auto& scope : {"host", "device_0", "device_1"})
    {
        const auto sqlite = File::PathJoin({root, scope, "sqlite"});
        ASSERT_TRUE(File::CreateDir(sqlite));
        DBRunner db(File::PathJoin({sqlite, "existing.db"}));
        ASSERT_TRUE(db.CreateTable("ParsedData", {{"value", "INTEGER"}}));
        FileWriter(File::PathJoin({sqlite, ".unified.complete"})).WriteText("legacy input snapshot");
    }
    MOCKER(File::GetMetadata).expects(never());
    TopoBuildContext context;
    TopoNodeCollection definitions;
    std::vector<TopoNodeId> roots;
    for (const auto& content : {"before", "after!"})
    {
        FileWriter(root + "/host/input.bin").WriteText(content);
        FileWriter(root + "/device_0/data/raw.slice_0").WriteText(content);
        ASSERT_TRUE(PlanUnifiedPipeline(request, context, definitions, roots));
        for (const auto& scope : {"host", "device_0", "device_1"})
        {
            EXPECT_TRUE(context.scopeReuse.at(scope));
        }
    }
}

TEST_F(UnifiedPipelinePlanUTest, MixedDeviceDatabasesKeepPerScopeReuseWithoutMarkers)
{
    const auto sqlite = root + "/device_0/sqlite";
    ASSERT_TRUE(File::CreateDir(sqlite));
    DBRunner db(sqlite + "/existing.db");
    ASSERT_TRUE(db.CreateTable("ParsedData", {{"value", "INTEGER"}}));
    TopoBuildContext context;
    TopoNodeCollection definitions;
    std::vector<TopoNodeId> roots;
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(Build(Request(PIPELINE_DEVICE_DATA), context, definitions, roots, graph, builder));
    EXPECT_TRUE(context.scopeReuse.at("device_0"));
    EXPECT_FALSE(context.scopeReuse.at("device_1"));
    const auto& keys = builder.GetRuntimeNodeKeys();
    EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PERSISTENCE, "TracePersistence", "device_0"}), 0U);
    EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PERSISTENCE, "TracePersistence", "device_1"}), 1U);
    ExpectNoUnifiedMarkers();
}

TEST_F(UnifiedPipelinePlanUTest, CorruptIntermediateDatabaseIsRejectedDespiteLegacyCompletionMarker)
{
    const auto sqlite = root + "/device_0/sqlite";
    ASSERT_TRUE(File::CreateDir(sqlite));
    FileWriter(sqlite + "/invalid.db").WriteText("not a SQLite database");
    const auto completed = sqlite + "/.unified.complete";
    FileWriter(completed).WriteText("legacy marker");
    TopoBuildContext context;
    TopoNodeCollection definitions;
    std::vector<TopoNodeId> roots;
    EXPECT_FALSE(PlanUnifiedPipeline(Request(PIPELINE_DEVICE_DATA), context, definitions, roots));
    std::vector<std::string> content;
    ASSERT_EQ(FileReader(completed).ReadText(content), ANALYSIS_OK);
    EXPECT_EQ(content, (std::vector<std::string>{"legacy marker"}));
    EXPECT_FALSE(File::Exist(sqlite + "/.unified.incomplete"));
    EXPECT_FALSE(File::Exist(root + "/mindstudio_profiler_output"));
}

TEST_F(UnifiedPipelinePlanUTest, RepeatedSelectedExportsReuseDatabasesWithoutDroppingTables)
{
    const auto request = StepTraceRequest();
    struct RegistryGuard
    {
        TopoNodeCollection original = TopoNodeRegistry::GetDefinitions();
        ~RegistryGuard() { TopoNodeRegistry::MutableDefinitions() = std::move(original); }
    } guard;
    for (auto& entry : TopoNodeRegistry::MutableDefinitions())
    {
        auto& definition = entry.second;
        if (definition.scopeKind != TopoScopeKind::DEVICE || definition.opensDeviceScope)
        {
            continue;
        }
        const auto name = definition.id.name;
        definition.inputDataTypes = {typeid(std::string)};
        definition.creatorFactory = [name](const TopoBuildContext& instanceContext) -> ProcessCreator
        {
            // 共用一个数据中心后，各设备的数据按 deviceId 区分。creatorFactory 在 Build 阶段执行，
            // 而测试在 Build 之后才补齐 deviceId，因此这里捕获 context，执行时再取键。
            const auto scopeContext = instanceContext.scopeContexts.find(instanceContext.currentScope);
            const auto context =
                scopeContext == instanceContext.scopeContexts.end() ? nullptr : scopeContext->second;
            return [name, context]() -> std::unique_ptr<Process>
            {
                return std::unique_ptr<Process>(new TopoCallbackProcess(
                    [name, context]()
                    {
                        DataInventory& data = DataInventory::GetInstance();
                        if (name != "TracePersistence")
                        {
                            return true;
                        }
                        const uint16_t deviceId =
                            context == nullptr ? Common::INVALID_DEVICE_ID : context->GetDeviceId();
                        const auto path = data.GetPtr<std::string>(deviceId);
                        if (!path)
                        {
                            return false;
                        }
                        DBRunner db(File::PathJoin({*path, "sqlite", "trace.db"}));
                        return db.CreateTable("training_trace", {{"value", "INTEGER"}}) &&
                               db.InsertData("training_trace", std::vector<std::tuple<int>>{std::make_tuple(1)});
                    }));
            };
        };
    }
    MOCKER_CPP(&Domain::Environment::Context::Load).stubs().will(returnValue(true));
    MOCKER_CPP(&Domain::KernelParserWorker::Run).stubs().will(returnValue(ANALYSIS_OK));
    MOCKER_CPP(&Domain::DeviceContext::Init).stubs().will(returnValue(true));
    for (size_t run = 0; run < 2; ++run) {
        TopoBuildContext context;
        TopoNodeCollection definitions;
        std::vector<TopoNodeId> roots;
        RuntimeProcessCollection graph;
        TopoGraphBuilder builder;
        ASSERT_TRUE(Build(request, context, definitions, roots, graph, builder));
        AssignDeviceIds(context);
        for (const auto& scope : {"device_0", "device_1"}) {
            EXPECT_EQ(context.scopeReuse.at(scope), run != 0);
            EXPECT_EQ(builder.GetRuntimeNodeKeys().count({TopoNodeStage::DEVICE_PERSISTENCE, "TracePersistence", scope}),
                      run == 0 ? 1U : 0U);
            const auto path = context.scopePaths.at(scope);
            ASSERT_TRUE(DataInventory::GetInstance().Inject(std::make_shared<std::string>(path),
                                                                  context.scopeContexts.at(scope)->GetDeviceId()));
            if (run == 0) {
                ASSERT_TRUE(File::CreateDir(File::PathJoin({path, "sqlite"})));
                DBRunner db(File::PathJoin({path, "sqlite", "trace.db"}));
                ASSERT_TRUE(db.CreateTable("OtherProducer", {{"value", "INTEGER"}}));
                ASSERT_TRUE(db.InsertData("OtherProducer", std::vector<std::tuple<int>>{std::make_tuple(7)}));
            }
        }
        for (auto& node : graph) {
            if (node.second.scope == "export") {
                node.second.creator = []() -> std::unique_ptr<Process> {
                    return std::unique_ptr<Process>(new TopoCallbackProcess([]() { return true; }));
                };
            }
        }
        ProcessControl executor(graph);
        ASSERT_TRUE(executor.ExecuteProcess());
        for (const auto& scope : {"device_0", "device_1"}) {
            DBRunner db(File::PathJoin({root, scope, "sqlite", "trace.db"}));
            std::vector<std::tuple<int>> rows;
            ASSERT_TRUE(db.QueryData("SELECT value FROM training_trace", rows));
            ASSERT_EQ(rows.size(), 1U);
            EXPECT_EQ(std::get<0>(rows.front()), 1);
            rows.clear();
            ASSERT_TRUE(db.QueryData("SELECT value FROM OtherProducer", rows));
            ASSERT_EQ(rows.size(), 1U);
            EXPECT_EQ(std::get<0>(rows.front()), 7);
        }
    }
}

TEST(UnifiedDeviceRegistrationUTest, CentralConfigurationUsesNativeTopoDefinitions)
{
    size_t businessNodes = 0;
    size_t persistenceNodes = 0;
    for (const auto& entry : TopoNodeRegistry::GetDefinitions())
    {
        const auto& definition = entry.second;
        if (definition.scopeKind != TopoScopeKind::DEVICE || definition.opensDeviceScope)
        {
            continue;
        }
        ++businessNodes;
        const bool persistence = definition.id.name.find("Persistence") != std::string::npos;
        EXPECT_EQ(definition.id.stage, persistence ? TopoNodeStage::DEVICE_PERSISTENCE : TopoNodeStage::DEVICE_PROCESSING);
        persistenceNodes += persistence;
        EXPECT_TRUE(definition.id.scope.empty());
        EXPECT_TRUE(static_cast<bool>(definition.creatorFactory));
        const auto& dependencies = definition.processDependencies;
        EXPECT_NE(std::find(dependencies.begin(), dependencies.end(), TOPO_NODE(DEVICE_PROCESSING, "Device.Init")),
                  dependencies.end());
    }
    EXPECT_EQ(businessNodes, 58U);
    EXPECT_EQ(persistenceNodes, 26U);
    const auto* parser = TopoNodeRegistry::Find(TOPO_NODE(DEVICE_PROCESSING, "TsTrackParser"));
    ASSERT_NE(parser, nullptr);
    EXPECT_NE(std::find(parser->processDependencies.begin(), parser->processDependencies.end(),
                        TOPO_NODE(HOST_PROCESSING, "LoadStreamExpandSpec")),
              parser->processDependencies.end());
    const auto* trace = TopoNodeRegistry::Find(TOPO_NODE(DEVICE_PERSISTENCE, "TracePersistence"));
    ASSERT_NE(trace, nullptr);
    EXPECT_NE(std::find(trace->processDependencies.begin(), trace->processDependencies.end(),
                        TOPO_NODE(DEVICE_PROCESSING, "StepTraceProcess")), trace->processDependencies.end());
    const auto* ccu = TopoNodeRegistry::Find(TOPO_NODE(DEVICE_PERSISTENCE, "CcuPersistence"));
    ASSERT_NE(ccu, nullptr);
    EXPECT_EQ(ccu->chipIds, (std::vector<uint32_t>{CHIP_V6_1_0, CHIP_V6_1_1, CHIP_V6_2_0}));
}

TEST_F(UnifiedPipelinePlanUTest, MissingOptionalQosDoesNotFailFullParseOrHoldDeviceSlots)
{
    MOCKER_CPP(&Domain::Environment::Context::Load).expects(once()).will(returnValue(true));
    MOCKER_CPP(&Domain::DeviceContext::Init).expects(exactly(2)).will(returnValue(true));
    MOCKER_CPP(&Domain::KernelParserWorker::Run).expects(never());
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(Request(PIPELINE_DEVICE_DATA), graph));
    const auto& keys = builder.GetRuntimeNodeKeys();
    const auto final = keys.at({TopoNodeStage::FLOW_CONTROL, "Pipeline.Done", "profile"});
    EXPECT_TRUE(graph.at(final).mandatory);
    EXPECT_TRUE(graph.at(final).runOnDependencyFailure);
    for (const auto& scope : {"device_0", "device_1"})
    {
        const auto qos = keys.at({TopoNodeStage::DEVICE_PERSISTENCE, "QosPersistence", scope});
        const auto required = keys.at({TopoNodeStage::DEVICE_PERSISTENCE, "TracePersistence", scope});
        EXPECT_FALSE(graph.at(qos).mandatory);
        EXPECT_TRUE(graph.at(required).mandatory);
        EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PROCESSING, "Device.Ready", scope}), 0U);
    }
    const auto firstQos = keys.at({TopoNodeStage::DEVICE_PERSISTENCE, "QosPersistence", "device_0"});
    const auto nextInit = keys.at({TopoNodeStage::DEVICE_PROCESSING, "Device.Init", "device_1"});
    graph.at(nextInit).completionDependence = {firstQos};
    for (auto& node : graph)
    {
        const auto& name = node.second.processName;
        if (node.second.scope.find("device_") != 0 || name == "Device.Init" ||
            name == "QosPersistence")
        {
            continue;
        }
        // Keep real QoS persistence: no reader injects QoS data, so its existing missing-input path fails.
        node.second.creator = []() -> std::unique_ptr<Process>
        { return std::unique_ptr<Process>(new TopoCallbackProcess([]() { return true; })); };
    }
    ProcessControlOptions options;
    options.maxActiveDevices = 1;
    options.maxWorkerThreads = 2;
    ProcessControl executor(graph, options);
    EXPECT_TRUE(executor.ExecuteProcess());
    const auto results = executor.GetRuntimeResults();
    for (const auto& scope : {"device_0", "device_1"})
    {
        EXPECT_EQ(results.at(keys.at({TopoNodeStage::DEVICE_PERSISTENCE, "QosPersistence", scope})).state,
                  RuntimeProcessState::FAILED);
        EXPECT_EQ(results.at(keys.at({TopoNodeStage::DEVICE_PERSISTENCE, "TracePersistence", scope})).state,
                  RuntimeProcessState::SUCCEEDED);
        EXPECT_FALSE(File::Exist(root + "/" + scope + "/sqlite/.unified.complete"));
        EXPECT_FALSE(File::Exist(root + "/" + scope + "/sqlite/.unified.incomplete"));
    }
    EXPECT_EQ(results.at(final).state, RuntimeProcessState::SUCCEEDED);
}

TEST_F(UnifiedPipelinePlanUTest, PipelineDoneStillHonorsGlobalDfxStop)
{
    class StopContext final : public Context
    {
       public:
        const std::string& GetDfxStopAtName() const override { return stopAt_; }
       private:
        std::string stopAt_ = "HostC";
    };
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(Request(PIPELINE_CANN_TRACE), graph));
    const auto& keys = builder.GetRuntimeNodeKeys();
    const auto host = keys.at({TopoNodeStage::HOST_PROCESSING, "HostC", "host"});
    const auto final = keys.at({TopoNodeStage::FLOW_CONTROL, "Pipeline.Done", "profile"});
    graph.at(host).context = std::make_shared<StopContext>();
    EXPECT_TRUE(graph.at(final).runOnDependencyFailure);
    for (auto& node : graph)
    {
        node.second.creator = []() -> std::unique_ptr<Process>
        { return std::unique_ptr<Process>(new TopoCallbackProcess([]() { return true; })); };
    }
    ProcessControl executor(graph);
    EXPECT_FALSE(executor.ExecuteProcess());
    const auto results = executor.GetRuntimeResults();
    EXPECT_TRUE(results.at(host).statistics.dfxStop);
    EXPECT_EQ(results.at(final).state, RuntimeProcessState::CANCELLED);
}

TEST_F(UnifiedPipelinePlanUTest, MigratedRegistrationKeepsUpstreamV6ReadersAndStreamIdInputs)
{
    FileWriter(root + "/device_1/info.json").WriteText(nlohmann::json{{"platform_version", CHIP_V6_1_0}}.dump());
    TopoBuildContext context;
    TopoNodeCollection definitions;
    std::vector<TopoNodeId> roots;
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(Build(Request(3), context, definitions, roots, graph, builder));
    const auto& keys = builder.GetRuntimeNodeKeys();
    for (const auto& scope : {"device_0", "device_1"})
    {
        for (const auto& id : {TOPO_NODE(DEVICE_PROCESSING, "NpuMemParser"),
                              TOPO_NODE(DEVICE_PROCESSING, "NpuModuleMemParser"),
                              TOPO_NODE(DEVICE_PERSISTENCE, "NpuMemPersistence"),
                              TOPO_NODE(DEVICE_PERSISTENCE, "NpuModuleMemPersistence")})
        {
            EXPECT_EQ(keys.count({id.stage, id.name, scope}), 1U);
        }
        const auto association = keys.at({TopoNodeStage::DEVICE_PROCESSING, "AscendTaskAssociation", scope});
        const auto aicpu = keys.at({TopoNodeStage::DEVICE_PROCESSING, "AicpuParser", scope});
        const auto& dependencies = graph.at(association).processDependence;
        EXPECT_NE(std::find(dependencies.begin(), dependencies.end(), aicpu), dependencies.end());
        const auto& inputs = graph.at(association).paramTypes;
        EXPECT_NE(std::find(inputs.begin(), inputs.end(), typeid(Domain::DeviceStreamInfo)), inputs.end());
    }
    const auto acc = keys.at({TopoNodeStage::DEVICE_PERSISTENCE, "AccPmuPersistence", "device_1"});
    const auto log = keys.at({TopoNodeStage::DEVICE_PROCESSING, "StarsSocParserV6", "device_1"});
    const auto profile = keys.at({TopoNodeStage::DEVICE_PROCESSING, "StarsSocProfileParser", "device_1"});
    const auto& dependencies = graph.at(acc).processDependence;
    EXPECT_NE(std::find(dependencies.begin(), dependencies.end(), log), dependencies.end());
    EXPECT_NE(std::find(dependencies.begin(), dependencies.end(), profile), dependencies.end());
    EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PERSISTENCE, "InterSocPersistence", "device_1"}), 1U);
    for (const auto& id : {TOPO_NODE(DEVICE_PROCESSING, "FreqParser"),
                          TOPO_NODE(DEVICE_PERSISTENCE, "FreqPersistence")})
    {
        const auto* definition = TopoNodeRegistry::Find({id.stage, id.name});
        ASSERT_NE(definition, nullptr);
        EXPECT_TRUE(TopoNodeRegistry::SupportsChip(*definition, CHIP_V6_1_0));
        EXPECT_TRUE(TopoNodeRegistry::SupportsChip(*definition, CHIP_V6_1_1));
        EXPECT_EQ(keys.count({id.stage, id.name, "device_1"}), 1U);
    }
}

TEST_F(UnifiedPipelinePlanUTest, FullParseIncludesHbmAndNetDevProducersOnSupportedChips)
{
    FileWriter(root + "/device_1/info.json").WriteText(nlohmann::json{{"platform_version", CHIP_V6_1_0}}.dump());
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(Request(PIPELINE_DEVICE_DATA), graph));
    const auto& keys = builder.GetRuntimeNodeKeys();
    for (const auto& scope : {"device_0", "device_1"})
    {
        for (const auto& prefix : {"Hbm", "NetDevStats"})
        {
            const std::string parserName = std::string(prefix) + "Parser";
            const std::string persistenceName = std::string(prefix) + "Persistence";
            if (std::string(scope) == "device_1" && std::string(prefix) == "NetDevStats")
            {
                EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PROCESSING, parserName, scope}), 0U);
                EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PERSISTENCE, persistenceName, scope}), 0U);
                continue;
            }
            ASSERT_EQ(keys.count({TopoNodeStage::DEVICE_PROCESSING, parserName, scope}), 1U);
            ASSERT_EQ(keys.count({TopoNodeStage::DEVICE_PERSISTENCE, persistenceName, scope}), 1U);
            const auto parser = keys.at({TopoNodeStage::DEVICE_PROCESSING, parserName, scope});
            const auto persistence = keys.at({TopoNodeStage::DEVICE_PERSISTENCE, persistenceName, scope});
            const auto init = keys.at({TopoNodeStage::DEVICE_PROCESSING, "Device.Init", scope});
            const auto& parserDependencies = graph.at(parser).processDependence;
            EXPECT_NE(std::find(parserDependencies.begin(), parserDependencies.end(), init), parserDependencies.end());
            const auto& dependencies = graph.at(persistence).processDependence;
            EXPECT_NE(std::find(dependencies.begin(), dependencies.end(), parser), dependencies.end());
            EXPECT_TRUE(graph.at(parser).mandatory);
            EXPECT_TRUE(graph.at(persistence).mandatory);
            const std::type_index inputType = std::string(prefix) == "Hbm"
                ? typeid(std::vector<Domain::HalHbmData>) : typeid(std::vector<Domain::HalNetDevStatsData>);
            const auto& inputs = graph.at(persistence).paramTypes;
            EXPECT_NE(std::find(inputs.begin(), inputs.end(), inputType), inputs.end());
        }
    }
}

TEST_F(UnifiedPipelinePlanUTest, HbmOrNetDevFailureFailsPipeline)
{
    MOCKER_CPP(&Domain::Environment::Context::Load).stubs().will(returnValue(true));
    MOCKER_CPP(&Domain::DeviceContext::Init).stubs().will(returnValue(true));
    MOCKER_CPP(&Domain::KernelParserWorker::Run).expects(never());
    for (const auto& failingNode : {"HbmPersistence", "NetDevStatsParser"})
    {
        SCOPED_TRACE(failingNode);
        RuntimeProcessCollection graph;
        TopoGraphBuilder builder;
        ASSERT_TRUE(builder.Build(Request(PIPELINE_DEVICE_DATA), graph));
        const auto& keys = builder.GetRuntimeNodeKeys();
        const auto failedStage = std::string(failingNode) == "HbmPersistence"
            ? TopoNodeStage::DEVICE_PERSISTENCE : TopoNodeStage::DEVICE_PROCESSING;
        const auto failed = keys.at({failedStage, failingNode, "device_0"});
        for (auto& node : graph)
        {
            const auto& name = node.second.processName;
            if (node.second.scope.find("device_") != 0 || name == "Device.Init" || name == "Device.Ready")
            {
                continue;
            }
            const bool fail = node.first == failed;
            node.second.creator = [fail]() -> std::unique_ptr<Process>
            {
                return std::unique_ptr<Process>(new TopoCallbackProcess([fail]() { return !fail; }));
            };
        }
        ProcessControl executor(graph);
        EXPECT_FALSE(executor.ExecuteProcess());
        const auto results = executor.GetRuntimeResults();
        EXPECT_EQ(results.at(failed).state, RuntimeProcessState::FAILED);
        if (std::string(failingNode) == "NetDevStatsParser")
        {
            const auto persistence = keys.at({TopoNodeStage::DEVICE_PERSISTENCE, "NetDevStatsPersistence", "device_0"});
            EXPECT_EQ(results.at(persistence).state, RuntimeProcessState::BLOCKED);
        }
        const auto otherDeviceTrace = keys.at({TopoNodeStage::DEVICE_PERSISTENCE, "TracePersistence", "device_1"});
        EXPECT_EQ(results.at(otherDeviceTrace).state, RuntimeProcessState::SUCCEEDED);
        const auto final = keys.at({TopoNodeStage::FLOW_CONTROL, "Pipeline.Done", "profile"});
        EXPECT_EQ(results.at(final).state, RuntimeProcessState::SUCCEEDED);
    }
}

TEST_F(UnifiedPipelinePlanUTest, FirstExportSelectsHbmAndNetDevProducers)
{
    FileWriter(root + "/device_0/info.json").WriteText(nlohmann::json{{"platform_version", CHIP_V4_1_0}}.dump());
    FileWriter(root + "/device_1/info.json").WriteText(nlohmann::json{{"platform_version", CHIP_V6_1_0}}.dump());
    for (const auto mode : {PIPELINE_TIMELINE, PIPELINE_DB, PIPELINE_SUMMARY})
    {
        SCOPED_TRACE(mode);
        auto request = Request(PIPELINE_DEVICE_DATA | mode);
        if (mode == PIPELINE_TIMELINE)
        {
            request.reportsJson = root + "/reports.json";
            const char* section = "json_process";
            FileWriter(request.reportsJson).WriteText(nlohmann::json{{section, {{"hbm", true}}}}.dump());
        }
        RuntimeProcessCollection graph;
        TopoGraphBuilder builder;
        ASSERT_TRUE(builder.Build(request, graph));
        const auto& keys = builder.GetRuntimeNodeKeys();
        if (mode == PIPELINE_SUMMARY)
        {
            const auto summary = keys.at({TopoNodeStage::SUMMARY_GENERATION, PROCESSOR_NAME_HBM, "export"});
            const auto processor = keys.at({TopoNodeStage::DATA_PROCESSING, PROCESSOR_NAME_HBM, "export"});
            const auto& dependencies = graph.at(summary).processDependence;
            EXPECT_NE(std::find(dependencies.begin(), dependencies.end(), processor), dependencies.end());
        }
        for (const auto& scope : {"device_0", "device_1"})
        {
            SCOPED_TRACE(scope);
            const auto parser = keys.at({TopoNodeStage::DEVICE_PROCESSING, "HbmParser", scope});
            const auto persistence = keys.at({TopoNodeStage::DEVICE_PERSISTENCE, "HbmPersistence", scope});
            const auto processor = keys.at({TopoNodeStage::DATA_PROCESSING, PROCESSOR_NAME_HBM, "export"});
            const auto& inputs = graph.at(persistence).processDependence;
            EXPECT_NE(std::find(inputs.begin(), inputs.end(), parser), inputs.end());
            const auto& dependencies = graph.at(processor).processDependence;
            EXPECT_NE(std::find(dependencies.begin(), dependencies.end(), persistence), dependencies.end());
            EXPECT_FALSE(graph.at(processor).runOnDependencyFailure);
        }
        if (mode == PIPELINE_DB)
        {
            const auto parser = keys.at({TopoNodeStage::DEVICE_PROCESSING, "NetDevStatsParser", "device_0"});
            const auto persistence = keys.at({TopoNodeStage::DEVICE_PERSISTENCE, "NetDevStatsPersistence", "device_0"});
            const auto processor = keys.at({TopoNodeStage::DATA_PROCESSING, PROCESSOR_NAME_NETDEV_STATS, "export"});
            const auto& inputs = graph.at(persistence).processDependence;
            EXPECT_NE(std::find(inputs.begin(), inputs.end(), parser), inputs.end());
            const auto& dependencies = graph.at(processor).processDependence;
            EXPECT_NE(std::find(dependencies.begin(), dependencies.end(), persistence), dependencies.end());
            EXPECT_FALSE(graph.at(processor).runOnDependencyFailure);
            EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PROCESSING, "NetDevStatsParser", "device_1"}), 0U);
        }
    }
}

TEST_F(UnifiedPipelinePlanUTest, HbmAndNetDevNativeOwnershipKeepsChipBoundary)
{
    for (const auto& name : {"HbmParser", "HbmPersistence", "NetDevStatsParser", "NetDevStatsPersistence"})
    {
        const auto stage = std::string(name).find("Persistence") == std::string::npos
            ? TopoNodeStage::DEVICE_PROCESSING : TopoNodeStage::DEVICE_PERSISTENCE;
        const auto* definition = TopoNodeRegistry::Find({stage, name});
        ASSERT_NE(definition, nullptr);
        EXPECT_TRUE(TopoNodeRegistry::SupportsChip(*definition, CHIP_V4_1_0));
        const bool supportsV6 = std::string(name).find("Hbm") == 0;
        EXPECT_EQ(supportsV6, TopoNodeRegistry::SupportsChip(*definition, CHIP_V6_1_0));
        EXPECT_EQ(supportsV6, TopoNodeRegistry::SupportsChip(*definition, CHIP_V6_1_1));
        for (const auto chip : {CHIP_V1_1_1, CHIP_V3_3_0, CHIP_V6_2_0})
        {
            EXPECT_FALSE(TopoNodeRegistry::SupportsChip(*definition, chip));
        }
    }
}

TEST_F(UnifiedPipelinePlanUTest, V61ChipRegistrationsCoverConfiguredNativeParsers)
{
    const std::vector<std::pair<TopoNodeStage, std::string>> nodes = {
        {TopoNodeStage::DEVICE_PROCESSING, "DvppParser"},
        {TopoNodeStage::DEVICE_PERSISTENCE, "DvppPersistence"},
        {TopoNodeStage::DEVICE_PROCESSING, "HbmParser"},
        {TopoNodeStage::DEVICE_PERSISTENCE, "HbmPersistence"},
        {TopoNodeStage::DEVICE_PROCESSING, "L2CacheParser"},
        {TopoNodeStage::DEVICE_PROCESSING, "L2CacheTaskCalculator"},
        {TopoNodeStage::DEVICE_PERSISTENCE, "L2CachePersistence"},
        {TopoNodeStage::DEVICE_PROCESSING, "LlcParser"},
        {TopoNodeStage::DEVICE_PERSISTENCE, "LlcPersistence"},
        {TopoNodeStage::DEVICE_PROCESSING, "NpuMemParser"},
        {TopoNodeStage::DEVICE_PERSISTENCE, "NpuMemPersistence"},
        {TopoNodeStage::DEVICE_PROCESSING, "NpuModuleMemParser"},
        {TopoNodeStage::DEVICE_PERSISTENCE, "NpuModuleMemPersistence"},
        {TopoNodeStage::DEVICE_PROCESSING, "PcieParser"},
        {TopoNodeStage::DEVICE_PERSISTENCE, "PciePersistence"},
        {TopoNodeStage::DEVICE_PROCESSING, "SocPmuParser"},
        {TopoNodeStage::DEVICE_PERSISTENCE, "SocPmuPersistence"},
        {TopoNodeStage::DEVICE_PROCESSING, "StarsSocProfileParser"},
        {TopoNodeStage::DEVICE_PERSISTENCE, "AccPmuPersistence"},
        {TopoNodeStage::DEVICE_PERSISTENCE, "LowPowerPersistence"},
        {TopoNodeStage::DEVICE_PERSISTENCE, "QosPersistence"},
        {TopoNodeStage::DEVICE_PERSISTENCE, "ChipTransPersistence"},
        {TopoNodeStage::DEVICE_PERSISTENCE, "InterSocPersistence"},
        {TopoNodeStage::DEVICE_PERSISTENCE, "SioPersistence"},
    };
    for (const auto& id : nodes)
    {
        const auto* definition = TopoNodeRegistry::Find({id.first, id.second});
        ASSERT_NE(definition, nullptr) << id.second;
        EXPECT_TRUE(TopoNodeRegistry::SupportsChip(*definition, CHIP_V6_1_1)) << id.second;
    }
}

TEST_F(UnifiedPipelinePlanUTest, NoAscendTaskSkipsTaskChainButKeepsApiLayer)
{
    TopoBuildContext context;
    TopoNodeCollection definitions;
    std::vector<TopoNodeId> roots;
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    auto request = Request(PIPELINE_CANN_TRACE | PIPELINE_DEVICE_DATA | PIPELINE_TIMELINE);
    request.reportsJson = root + "/reports.json";
    FileWriter(request.reportsJson).WriteText("{\"json_process\":{\"cann\":true}}");
    ASSERT_TRUE(Build(request, context, definitions, roots, graph, builder));
    AssignDeviceIds(context);
    const auto& keys = builder.GetRuntimeNodeKeys();
    for (const auto& scope : {"device_0", "device_1"})
    {
        for (const auto& name : {"AscendTaskAssociation", "HcclCalculator", "AscendTaskPersistence"})
        {
            const auto stage = std::string(name) == "AscendTaskPersistence"
                                   ? TopoNodeStage::DEVICE_PERSISTENCE : TopoNodeStage::DEVICE_PROCESSING;
            const auto key = keys.at({stage, name, scope});
            EXPECT_FALSE(graph.at(key).runOnDependencyFailure) << name << "@" << scope;
            EXPECT_TRUE(graph.at(key).mandatory);
        }
    }
    const auto task = keys.at({TopoNodeStage::DATA_PROCESSING, PROCESSOR_NAME_TASK, "export"});
    const auto apiProcessor = keys.at({TopoNodeStage::DATA_PROCESSING, PROCESSOR_NAME_API, "export"});
    const auto api = keys.at({TopoNodeStage::TIMELINE_EXPORT, Domain::PROCESS_API, "export"});
    // Only the API export tolerates the skipped task chain; every other node still propagates it.
    EXPECT_FALSE(graph.at(task).runOnDependencyFailure);
    EXPECT_FALSE(graph.at(apiProcessor).runOnDependencyFailure);
    EXPECT_TRUE(graph.at(api).runOnDependencyFailure);
    for (auto& node : graph)
    {
        // Keep the real association: empty task maps are normal no-data and skip the task consumers.
        if (node.second.processName == "AscendTaskAssociation")
        {
            // 共用一个数据中心后，每设备的数据要按各自 deviceId 注入，否则第二个设备会冲突。
            const uint16_t deviceId = node.second.context->GetDeviceId();
            auto hostTasks = std::make_shared<std::map<Domain::TaskId, std::vector<Domain::HostTask>>>();
            ASSERT_TRUE(DataInventory::GetInstance().Inject(std::move(hostTasks), deviceId));
            ASSERT_TRUE(DataInventory::GetInstance().Inject(
                std::make_shared<std::map<Domain::TaskId, std::vector<Domain::DeviceTask>>>(), deviceId));
            continue;
        }
        node.second.creator = []() -> std::unique_ptr<Process>
        { return std::unique_ptr<Process>(new TopoCallbackProcess([]() { return true; })); };
    }
    std::atomic<int> apiRuns{0};
    graph.at(api).creator = [&]() -> std::unique_ptr<Process>
    { return std::unique_ptr<Process>(new TopoCallbackProcess([&]() { ++apiRuns; return true; })); };
    // The executor takes ownership of the process collection, so capture the planned graph before it runs.
    const auto description = DescribeTopoGraph(builder, graph);
    ProcessControl executor(graph);
    EXPECT_TRUE(executor.ExecuteProcess());
    const auto results = executor.GetRuntimeResults();
    for (const auto& scope : {"device_0", "device_1"})
    {
        EXPECT_EQ(results.at(keys.at({TopoNodeStage::DEVICE_PROCESSING, "AscendTaskAssociation", scope})).state,
                  RuntimeProcessState::SKIPPED);
        EXPECT_EQ(results.at(keys.at({TopoNodeStage::DEVICE_PROCESSING, "HcclCalculator", scope})).state,
                  RuntimeProcessState::SKIPPED);
        EXPECT_EQ(results.at(keys.at({TopoNodeStage::DEVICE_PERSISTENCE, "AscendTaskPersistence", scope})).state,
                  RuntimeProcessState::SKIPPED);
    }
    EXPECT_EQ(results.at(task).state, RuntimeProcessState::SKIPPED);
    EXPECT_EQ(results.at(apiProcessor).state, RuntimeProcessState::SUCCEEDED);
    EXPECT_EQ(results.at(api).state, RuntimeProcessState::SUCCEEDED);
    EXPECT_EQ(apiRuns.load(), 1);
    RecordTopoGraphDiagnostics(description, executor, root);
    nlohmann::json report;
    ASSERT_EQ(FileReader(root + "/mindstudio_profiler_log/unified_pipeline_graph.json").ReadJson(report), ANALYSIS_OK);
    for (const auto& node : report.at("nodes"))
    {
        if (node.at("key").get<RuntimeProcessKey>() == task)
        {
            EXPECT_EQ(node.at("state"), "SKIPPED");
        }
    }
}

TEST_F(UnifiedPipelinePlanUTest, FullParseIncludesLlcAndPcieProducersOnSupportedChips)
{
    FileWriter(root + "/device_1/info.json").WriteText(nlohmann::json{{"platform_version", CHIP_V6_1_0}}.dump());
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(Request(PIPELINE_DEVICE_DATA), graph));
    const auto& keys = builder.GetRuntimeNodeKeys();
    for (const auto& scope : {"device_0", "device_1"})
    {
        for (const auto& prefix : {"Llc", "Pcie"})
        {
            const std::string parserName = std::string(prefix) + "Parser";
            const std::string persistenceName = std::string(prefix) + "Persistence";
            ASSERT_EQ(keys.count({TopoNodeStage::DEVICE_PROCESSING, parserName, scope}), 1U);
            ASSERT_EQ(keys.count({TopoNodeStage::DEVICE_PERSISTENCE, persistenceName, scope}), 1U);
            const auto parser = keys.at({TopoNodeStage::DEVICE_PROCESSING, parserName, scope});
            const auto persistence = keys.at({TopoNodeStage::DEVICE_PERSISTENCE, persistenceName, scope});
            const auto init = keys.at({TopoNodeStage::DEVICE_PROCESSING, "Device.Init", scope});
            const auto& parserDependencies = graph.at(parser).processDependence;
            EXPECT_NE(std::find(parserDependencies.begin(), parserDependencies.end(), init), parserDependencies.end());
            const auto& dependencies = graph.at(persistence).processDependence;
            EXPECT_NE(std::find(dependencies.begin(), dependencies.end(), parser), dependencies.end());
            EXPECT_TRUE(graph.at(parser).mandatory);
            EXPECT_TRUE(graph.at(persistence).mandatory);
            const std::type_index inputType = std::string(prefix) == "Llc"
                ? typeid(std::vector<Domain::HalLlcData>) : typeid(std::vector<Domain::HalPcieData>);
            const auto& inputs = graph.at(persistence).paramTypes;
            EXPECT_NE(std::find(inputs.begin(), inputs.end(), inputType), inputs.end());
        }
    }
}

TEST_F(UnifiedPipelinePlanUTest, SelectedLlcAndPcieTimelineIncludesFullDevicePersistence)
{
    FileWriter(root + "/device_1/info.json").WriteText(nlohmann::json{{"platform_version", CHIP_V6_1_0}}.dump());
    for (const auto& report : {"llc", "pcie"})
    {
        SCOPED_TRACE(report);
        auto request = Request(PIPELINE_DEVICE_DATA | PIPELINE_TIMELINE);
        request.reportsJson = root + "/reports.json";
        FileWriter(request.reportsJson).WriteText(nlohmann::json{{"json_process", {{report, true}}}}.dump());
        RuntimeProcessCollection graph;
        TopoGraphBuilder builder;
        ASSERT_TRUE(builder.Build(request, graph));
        const auto& keys = builder.GetRuntimeNodeKeys();
        const bool llc = std::string(report) == "llc";
        const auto processor = keys.at({TopoNodeStage::DATA_PROCESSING, llc ? "LLC" : "PCIE", "export"});
        for (const auto& scope : {"device_0", "device_1"})
        {
            const auto persistence = keys.at({TopoNodeStage::DEVICE_PERSISTENCE,
                                              llc ? "LlcPersistence" : "PciePersistence", scope});
            const auto& dependencies = graph.at(processor).processDependence;
            EXPECT_NE(std::find(dependencies.begin(), dependencies.end(), persistence), dependencies.end());
            EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PROCESSING, llc ? "PcieParser" : "LlcParser", scope}), 1U);
        }
    }
}

TEST_F(UnifiedPipelinePlanUTest, LlcAndPcieNativeOwnershipKeepsChipBoundary)
{
    for (const auto& id : {TOPO_NODE(DEVICE_PROCESSING, "LlcParser"),
                          TOPO_NODE(DEVICE_PERSISTENCE, "LlcPersistence"),
                          TOPO_NODE(DEVICE_PROCESSING, "PcieParser"),
                          TOPO_NODE(DEVICE_PERSISTENCE, "PciePersistence")})
    {
        const auto* definition = TopoNodeRegistry::Find({id.stage, id.name});
        ASSERT_NE(definition, nullptr);
        EXPECT_TRUE(TopoNodeRegistry::SupportsChip(*definition, CHIP_V4_1_0));
        EXPECT_TRUE(TopoNodeRegistry::SupportsChip(*definition, CHIP_V6_1_0));
        EXPECT_TRUE(TopoNodeRegistry::SupportsChip(*definition, CHIP_V6_1_1));
        for (const auto chip : {CHIP_V1_1_1, CHIP_V3_3_0, CHIP_V6_2_0})
        {
            EXPECT_FALSE(TopoNodeRegistry::SupportsChip(*definition, chip));
        }
    }
}

TEST_F(UnifiedPipelinePlanUTest, V62DevicePlansChannelParserWithoutMissionParser)
{
    FileWriter(root + "/device_0/info.json").WriteText(nlohmann::json{{"platform_version", CHIP_V6_2_0}}.dump());
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(Request(2), graph));
    const auto& keys = builder.GetRuntimeNodeKeys();
    const auto channel = keys.at({TopoNodeStage::DEVICE_PROCESSING, "CcuChannelParser", "device_0"});
    EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PROCESSING, "CcuMissionParser", "device_0"}), 0U);
    const auto persistence = keys.at({TopoNodeStage::DEVICE_PERSISTENCE, "CcuPersistence", "device_0"});
    const auto& dependencies = graph.at(persistence).processDependence;
    EXPECT_NE(std::find(dependencies.begin(), dependencies.end(), channel), dependencies.end());
}

TEST_F(UnifiedPipelinePlanUTest, FullParseSelectsChipSpecificDefinitions)
{
    FileWriter(root + "/device_0/info.json").WriteText(nlohmann::json{{"platform_version", CHIP_V6_1_0}}.dump());
    FileWriter(root + "/device_1/info.json").WriteText(nlohmann::json{{"platform_version", CHIP_V6_1_1}}.dump());
    TopoBuildContext context;
    TopoNodeCollection definitions;
    std::vector<TopoNodeId> roots;
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(Build(Request(3), context, definitions, roots, graph, builder));
    const auto& keys = builder.GetRuntimeNodeKeys();
    for (const auto& scope : {"device_0", "device_1"})
    {
        EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PROCESSING, "LogModeling", scope}), 0U);
        ASSERT_EQ(keys.count({TopoNodeStage::DEVICE_PROCESSING, "LogModelingV6", scope}), 1U);
        EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PERSISTENCE, "CcuPersistence", scope}), 1U);
        const auto load = keys.at({TopoNodeStage::DEVICE_PROCESSING, "LoadHostData", scope});
        const auto model = keys.at({TopoNodeStage::DEVICE_PROCESSING, "LogModelingV6", scope});
        const auto& dependencies = graph.at(load).processDependence;
        EXPECT_NE(std::find(dependencies.begin(), dependencies.end(), model), dependencies.end());
    }
    EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PROCESSING, "StarsSocProfileParser", "device_0"}), 1U);
    EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PERSISTENCE, "LowPowerPersistence", "device_0"}), 1U);
    ASSERT_EQ(keys.count({TopoNodeStage::DEVICE_PERSISTENCE, "QosPersistence", "device_0"}), 1U);
    EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PROCESSING, "QosParser", "device_0"}), 0U);
    const auto qos = keys.at({TopoNodeStage::DEVICE_PERSISTENCE, "QosPersistence", "device_0"});
    const auto profile = keys.at({TopoNodeStage::DEVICE_PROCESSING, "StarsSocProfileParser", "device_0"});
    const auto& qosDependencies = graph.at(qos).processDependence;
    EXPECT_NE(std::find(qosDependencies.begin(), qosDependencies.end(), profile), qosDependencies.end());
    EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PROCESSING, "StarsSocProfileParser", "device_1"}), 1U);
    EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PERSISTENCE, "LowPowerPersistence", "device_1"}), 1U);
    EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PERSISTENCE, "QosPersistence", "device_1"}), 1U);
}

TEST_F(UnifiedPipelinePlanUTest, SelectedTaskAndAicpuIncludeTaskInitializationWithoutLogModeling)
{
    const std::map<std::string, uint32_t> chips{{"device_0", CHIP_V6_2_0}, {"device_1", CHIP_V1_1_1}};
    for (const auto& chip : chips)
    {
        FileWriter(root + "/" + chip.first + "/info.json")
            .WriteText(nlohmann::json{{"platform_version", chip.second}}.dump());
    }
    auto request = Request(0x12);
    request.reportsJson = root + "/reports.json";
    for (const auto& report : {"task_time", "aicpu"})
    {
        SCOPED_TRACE(report);
        FileWriter(request.reportsJson).WriteText(nlohmann::json{{"csv_process", {{report, true}}}}.dump());
        RuntimeProcessCollection graph;
        TopoGraphBuilder builder;
        ASSERT_TRUE(builder.Build(request, graph));
        const auto& keys = builder.GetRuntimeNodeKeys();
        for (const auto& chip : chips)
        {
            SCOPED_TRACE(chip.first);
            const TopoNodeId init{TopoNodeStage::DEVICE_PROCESSING, "DeviceTaskProcess", chip.first};
            const TopoNodeId load{TopoNodeStage::DEVICE_PROCESSING, "LoadHostData", chip.first};
            ASSERT_EQ(keys.count(init), 1U);
            ASSERT_EQ(keys.count(load), 1U);
            const auto& dependencies = graph.at(keys.at(load)).processDependence;
            EXPECT_NE(std::find(dependencies.begin(), dependencies.end(), keys.at(init)), dependencies.end());
            EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PROCESSING, "LogModeling", chip.first}), 0U);
            EXPECT_EQ(keys.count({TopoNodeStage::DEVICE_PROCESSING, "LogModelingV6", chip.first}), 0U);
        }
    }
}

TEST_F(UnifiedPipelinePlanUTest, HostDataLoadsWithRealTaskInitializationWithoutLogModeling)
{
    using DeviceTasks = std::map<Domain::TaskId, std::vector<Domain::DeviceTask>>;
    const std::map<std::string, uint32_t> chips{{"device_0", CHIP_V6_2_0}, {"device_1", CHIP_V1_1_1}};
    TopoBuildContext context;
    std::vector<TopoNodeId> roots;
        for (const auto& chip : chips)
        {
            auto device = Domain::DeviceContext::Create(chip.second);
            device->deviceContextInfo.deviceFilePath = root + "/" + chip.first;
            // 数据中心为进程级单例：同一设备目录必须绑定各自的 deviceId，否则两个设备的
            // LoadHostData 会按同一键写入同一份 inventory 而冲突（原来每 scope 一份 inventory 掩盖了这一点）。
            device->SetDeviceId(Analysis::Utils::GetDeviceIdByDevicePath(root + "/" + chip.first));
            context.scopeContexts[chip.first] = device;
            context.scopeChips[chip.first] = chip.second;
            roots.push_back({TopoNodeStage::DEVICE_PROCESSING, "LoadHostData", chip.first});
        }
    // Isolate the real producer/consumer chain from metadata loading and raw parsing.
    TopoNodeDefinition init;
    init.id = TOPO_NODE(DEVICE_PROCESSING, "Device.Init");
    init.scopeKind = TopoScopeKind::DEVICE;
    init.mandatory = true;
    init.creatorFactory = [](const TopoBuildContext&) -> ProcessCreator
    {
        return []() -> std::unique_ptr<Process>
        {
            return std::unique_ptr<Process>(new TopoCallbackProcess([]() { return true; }));
        };
    };
    TopoNodeCollection definitions{{init.id, init}};
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(builder.Build(context, roots, graph, &definitions));
    for (const auto& chip : chips)
    {
        EXPECT_EQ(DataInventory::GetInstance().GetPtr<DeviceTasks>(
                      context.scopeContexts.at(chip.first)->GetDeviceId()),
                  nullptr);
    }
    ProcessControlOptions options;
    options.releaseUnusedData = false;
    options.maxWorkerThreads = 2;
    ProcessControl executor(graph, options);
    EXPECT_TRUE(executor.ExecuteProcess());
    const auto results = executor.GetRuntimeResults();
    for (const auto& chip : chips)
    {
        SCOPED_TRACE(chip.first);
        const auto key = builder.GetRuntimeNodeKeys().at({TopoNodeStage::DEVICE_PROCESSING, "LoadHostData", chip.first});
        EXPECT_EQ(results.at(key).state, RuntimeProcessState::SUCCEEDED);
        const auto tasks = DataInventory::GetInstance().GetPtr<DeviceTasks>(
            context.scopeContexts.at(chip.first)->GetDeviceId());
        ASSERT_NE(tasks, nullptr);
        EXPECT_TRUE(tasks->empty());
        EXPECT_NE(DataInventory::GetInstance().GetPtr<Domain::TaskId2HostTask>(
                      context.scopeContexts.at(chip.first)->GetDeviceId()),
                  nullptr);
    }
    EXPECT_NE(DataInventory::GetInstance().GetPtr<DeviceTasks>(
                  context.scopeContexts.at("device_0")->GetDeviceId()),
              DataInventory::GetInstance().GetPtr<DeviceTasks>(
                  context.scopeContexts.at("device_1")->GetDeviceId()));
}

TEST_F(UnifiedPipelinePlanUTest, SelectedV6TsTrackProducerUsesNativeTopology)
{
    for (const auto chip : {CHIP_V6_1_0, CHIP_V6_1_1, CHIP_V6_2_0})
    {
        const auto request = StepTraceRequest();
        FileWriter(root + "/device_0/info.json").WriteText(nlohmann::json{{"platform_version", chip}}.dump());
        FileWriter(root + "/device_0/data/ts_track.0.slice_0").WriteText("raw");
        RuntimeProcessCollection graph;
        TopoGraphBuilder builder;
        ASSERT_TRUE(builder.Build(request, graph));
        for (const auto& id : {TOPO_NODE(DEVICE_PROCESSING, "TsTrackParser"),
                              TOPO_NODE(DEVICE_PROCESSING, "StepTraceProcess"),
                              TOPO_NODE(DEVICE_PERSISTENCE, "TracePersistence")})
        {
            EXPECT_EQ(builder.GetRuntimeNodeKeys().count({id.stage, id.name, "device_0"}), 1U);
        }
        for (const auto& id : {TOPO_NODE(DEVICE_PROCESSING, "StepTraceProcess"),
                              TOPO_NODE(DEVICE_PERSISTENCE, "StepTracePersistence"),
                              TOPO_NODE(DEVICE_PERSISTENCE, "TracePersistence"),
                              TOPO_NODE(DEVICE_PERSISTENCE, "TsTrackPersistence")})
        {
            const auto* definition = TopoNodeRegistry::Find({id.stage, id.name});
            ASSERT_NE(definition, nullptr);
            EXPECT_TRUE(TopoNodeRegistry::SupportsChip(*definition, chip));
        }
        EXPECT_FALSE(File::Exist(root + "/device_0/sqlite"));
    }
}

TEST_F(UnifiedPipelinePlanUTest, SelectedExternalInputDoesNotBlockExportPlanning)
{
    auto request = StepTraceRequest();
    FileWriter(request.reportsJson).WriteText("{\"csv_process\":{\"page_fault\":true}}");
    FileWriter(root + "/device_0/data/socpmu.0.slice_0").WriteText("raw");
    TopoBuildContext context;
    TopoNodeCollection definitions;
    std::vector<TopoNodeId> roots;
    EXPECT_TRUE(PlanUnifiedPipeline(request, context, definitions, roots));
    EXPECT_FALSE(File::Exist(root + "/device_0/sqlite"));
}

TEST_F(UnifiedPipelinePlanUTest, FusionTaskWithRawDataAndMissingIntermediateUsesExistingNoDataPath)
{
    auto request = Request(PIPELINE_DEVICE_DATA | PIPELINE_TIMELINE);
    request.reportsJson = root + "/reports.json";
    FileWriter(request.reportsJson).WriteText("{\"json_process\":{\"fusion_task\":true}}");
    FileWriter(root + "/device_0/data/stars_soc.0.slice_0").WriteText("raw");
    MOCKER_CPP(&Domain::Environment::Context::Load).expects(once()).will(returnValue(true));
    MOCKER_CPP(&Domain::Environment::Context::GetProfTimeRecordInfo).stubs().will(returnValue(true));

    TopoBuildContext context;
    TopoNodeCollection definitions;
    std::vector<TopoNodeId> roots;
    RuntimeProcessCollection graph;
    TopoGraphBuilder builder;
    ASSERT_TRUE(Build(request, context, definitions, roots, graph, builder));
    EXPECT_FALSE(context.scopeReuse.at("device_0"));
    EXPECT_EQ(builder.GetRuntimeNodeKeys().count(
                  {TopoNodeStage::DATA_PROCESSING, PROCESSOR_NAME_FUSION_TASK, "export"}), 1U);
    // Other parsers may create the sqlite directory without producing optional FusionTask data.
    for (const auto& scope : {"device_0", "device_1"})
    {
        ASSERT_TRUE(File::CreateDir(File::PathJoin({root, scope, "sqlite"})));
        EXPECT_FALSE(File::Exist(File::PathJoin({root, scope, "sqlite", "fusion_task.db"})));
    }
    // Keep the real Processor and Assembler: missing optional data must not fail the export.
    // Device persistence is not under test here; it runs on both scopes only because export requires
    // the complete intermediate databases, so replace it with no-op implementations.
    for (auto& node : graph)
    {
        if (node.second.scope.find("device_") == 0)
        {
            node.second.creator = []() -> std::unique_ptr<Process>
            {
                return std::unique_ptr<Process>(new TopoCallbackProcess([]() { return true; }));
            };
        }
    }
    EXPECT_TRUE(ExecuteTopoGraph(builder, graph, root));
    EXPECT_FALSE(File::Exist(root + "/.unified.complete"));
    EXPECT_TRUE(File::GetFilesWithPrefix(root + "/mindstudio_profiler_output", "msprof_").empty());
}

TEST_F(UnifiedPipelinePlanUTest, StringIdsPersistAfterSaverFailureButDoNotRunAfterDfxStop)
{
    using IdPool = Analysis::Application::Credential::IdPool;
    struct IdPoolGuard
    {
        ~IdPoolGuard() { IdPool::GetInstance().Clear(); }
    } poolGuard;
    class StopContext : public Infra::Context
    {
    public:
        const std::string& GetDfxStopAtName() const override { return name_; }
    private:
        const std::string name_ = "DB:TestFailure";
    };
    for (const bool stop : {false, true})
    {
        SCOPED_TRACE(stop ? "DFX stop" : "saver failure");
        IdPool::GetInstance().Clear();
        const auto directory = root + (stop ? "/dfx" : "/failure");
        ASSERT_TRUE(File::CreateDir(directory));
        TopoBuildContext context;
        context.profPath = directory;
        context.scopeContexts["export"] = std::make_shared<Infra::Context>();
        DataInventory::GetInstance().Reset();
        context.dbPath = DBAssembler::MakeDBPath(directory);
        const TopoNodeId good{TopoNodeStage::DATABASE_PERSISTENCE, "DB:TestSuccess"};
        const TopoNodeId failed{TopoNodeStage::DATABASE_PERSISTENCE, "DB:TestFailure"};
        const TopoNodeId blocked{TopoNodeStage::DATABASE_PERSISTENCE, "DB:TestBlocked"};
        const TopoNodeId stringIds{TopoNodeStage::FLOW_CONTROL, "DB:STRING_IDS"};
        std::atomic<uint64_t> savedId{0};
        TopoNodeCollection definitions;
        for (const auto& id : {good, failed, blocked})
        {
            TopoNodeDefinition definition;
            definition.id = id;
            definition.mandatory = true;
            definition.creatorFactory = [&, id, stop](const TopoBuildContext&)
            {
                return [&, id, stop]() -> std::unique_ptr<Process>
                {
                    return std::unique_ptr<Process>(new TopoCallbackProcess([&, id, stop]()
                    {
                        if (id == good)
                        {
                            savedId = IdPool::GetInstance().GetUint64Id("saved-before-failure");
                            return true;
                        }
                        if (id == failed) { return stop; }
                        ADD_FAILURE() << "A normal saver must stay blocked";
                        return true;
                    }));
                };
            };
            if (id == failed) { definition.processDependencies = {good}; }
            if (id == blocked) { definition.processDependencies = {failed}; }
            definitions.emplace(id, std::move(definition));
        }
        RuntimeProcessCollection graph;
        TopoGraphBuilder builder;
        ASSERT_TRUE(builder.Build(context, {good, failed, blocked, stringIds}, graph, &definitions));
        const auto& keys = builder.GetRuntimeNodeKeys();
        const auto stringKey = keys.at({stringIds.stage, stringIds.name, "export"});
        const auto failedKey = keys.at({failed.stage, failed.name, "export"});
        EXPECT_TRUE(graph.at(stringKey).runOnDependencyFailure);
        EXPECT_EQ(graph.at(stringKey).processDependence.size(), 3U);
        if (stop) { graph.at(failedKey).context = std::make_shared<StopContext>(); }
        ProcessControl executor(graph);
        EXPECT_FALSE(executor.ExecuteProcess());
        const auto results = executor.GetRuntimeResults();
        EXPECT_EQ(results.at(failedKey).state, RuntimeProcessState::FAILED);
        EXPECT_EQ(results.at(keys.at({blocked.stage, blocked.name, "export"})).state, RuntimeProcessState::BLOCKED);
        const auto files = File::GetFilesWithPrefix(directory, "msprof_");
        if (stop)
        {
            EXPECT_EQ(results.at(stringKey).state, RuntimeProcessState::CANCELLED);
            EXPECT_TRUE(files.empty());
            continue;
        }
        EXPECT_EQ(results.at(stringKey).state, RuntimeProcessState::SUCCEEDED);
        ASSERT_EQ(files.size(), 1U);
        DBRunner database(files.front());
        std::vector<std::tuple<uint64_t, std::string>> rows;
        ASSERT_TRUE(database.QueryData("SELECT * FROM STRING_IDS", rows));
        ASSERT_EQ(rows.size(), 1U);
        EXPECT_EQ(std::get<0>(rows.front()), savedId.load());
        EXPECT_EQ(std::get<1>(rows.front()), "saved-before-failure");
    }
}

TEST_F(UnifiedPipelinePlanUTest, ExecutionFinalizesConsumerOnSuccessAndFailure)
{
    const auto output = File::PathJoin({root, Analysis::Common::OUTPUT_PATH});
    ASSERT_TRUE(File::CreateDir(output));
    const auto dbPath = File::PathJoin({root, "consumer.db"});
    for (const bool processSuccess : {true, false})
    {
        RuntimeProcessCollection graph;
        TopoGraphBuilder builder;
        ASSERT_TRUE(builder.Build(Request(1), graph));
        for (auto& entry : graph)
        {
            const bool host = entry.second.processName == "HostC";
            entry.second.creator = [this, dbPath, host, processSuccess]() -> std::unique_ptr<Process>
            {
                return std::unique_ptr<Process>(new TopoCallbackProcess([this, dbPath, host, processSuccess]()
                {
                    if (!host) { return true; }
                    auto& consumer = DeliverableConsumer::Instance();
                    consumer.AcceptJson({MSPROF_JSON_FILE}, root,
                                        {std::make_shared<Domain::DurationEvent>(1, 1, 1.5, "1.0", "op")});
                    EXPECT_TRUE(consumer.RunDb(dbPath, [](DBRunner&) { return true; }));
                    return processSuccess;
                }));
            };
        }
        EXPECT_EQ(ExecuteTopoGraph(builder, graph, root), processSuccess);
        EXPECT_FALSE(DeliverableConsumer::Instance().HasDbWriterForTest(dbPath));
        const auto files = File::GetOriginData(output, {MSPROF_JSON_FILE}, {});
        ASSERT_EQ(files.size(), 1U);
        nlohmann::json content;
        ASSERT_EQ(FileReader(files.front()).ReadJson(content), ANALYSIS_OK);
        ASSERT_TRUE(content.is_array());
        EXPECT_EQ(content.size(), 1U);
    }
}

TEST_F(UnifiedPipelinePlanUTest, ExecutionReportsConsumerFailureAndResetsForNextRun)
{
    const auto blocker = File::PathJoin({root, "write_blocker"});
    { FileWriter file(blocker); file.WriteText("file blocks directory creation"); }
    for (const bool failWrite : {true, false})
    {
        RuntimeProcessCollection graph;
        TopoGraphBuilder builder;
        ASSERT_TRUE(builder.Build(Request(1), graph));
        for (auto& entry : graph)
        {
            const bool host = entry.second.processName == "HostC";
            entry.second.creator = [blocker, host, failWrite]() -> std::unique_ptr<Process>
            {
                return std::unique_ptr<Process>(new TopoCallbackProcess([blocker, host, failWrite]()
                {
                    if (host && failWrite)
                    {
                        DeliverableConsumer::Instance().WriteCsv(blocker + "/report", {"value"}, {{"1"}}, {}, "fixed");
                    }
                    return true;
                }));
            };
        }
        EXPECT_EQ(ExecuteTopoGraph(builder, graph, root), !failWrite);
    }
}
