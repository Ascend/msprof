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

#include <dirent.h>

#include <chrono>
#include <condition_variable>
#include <iostream>
#include <map>
#include <utility>
#include <vector>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/domain/services/parser/host/cann/hash_data.h"
#include "analysis/csrc/domain/services/parser/host/cann/rt_add_info_center.h"
#include "analysis/csrc/domain/services/persistence/host/cann_trace_db_dumper.h"
#include "analysis/csrc/infrastructure/utils/thread_pool.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"

using namespace Analysis::Utils;
using namespace Analysis::Infra;
using namespace Analysis::Application;
using namespace Analysis::Domain;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Domain::Cann;
using namespace Analysis::Common;
using namespace Analysis;
using TypeData = Analysis::Domain::Host::Cann::TypeData;
using HashData = Analysis::Domain::Host::Cann::HashData;
const std::string TEST_DB_FILE_PATH = "./sqlite";
const uint64_t REFER_HASH = 0xA11;
const uint64_t KERNEL_HASH = 0xB22;
const std::string KERNEL_NAME_STR = "actual_kernel";
const uint32_t TENSOR_NUM_POSITION = 13;
const uint32_t INPUT_DATA_TYPE_POSITION = 15;
const uint32_t INPUT_SHAPE_POSITION = 16;
const uint32_t OUTPUT_SHAPE_POSITION = 19;
const uint32_t GROUP_NAME_POSITION = 3;
const uint32_t THREAD_ID = 1;

namespace
{
struct PreparationBarrier
{
    std::mutex mutex;
    std::condition_variable changed;
    size_t arrived = 0;
    bool timedOut = false;
    HostTasks tasks;
};

PreparationBarrier *preparationBarrier = nullptr;

void WaitForConcurrentCalls()
{
    auto &barrier = *preparationBarrier;
    std::unique_lock<std::mutex> lock(barrier.mutex);
    ++barrier.arrived;
    barrier.changed.notify_all();
    if (!barrier.changed.wait_for(lock, std::chrono::seconds(5), [&barrier] { return barrier.arrived == 2; }))
    {
        barrier.timedOut = true;
    }
}

HostTasks &WaitForConcurrentPreparation(TreeAnalyzer *)
{
    WaitForConcurrentCalls();
    return preparationBarrier->tasks;
}

bool WaitForConcurrentCreate(DBRunner *, const std::string &, const std::vector<TableColumn> &)
{
    WaitForConcurrentCalls();
    return false;
}
}  // namespace

class CannDBDumperUtest : public testing::Test
{
   protected:
    virtual void SetUp()
    {
        File::CreateDir(TEST_DB_FILE_PATH);
        File::CreateDir(TEST_DB_FILE_PATH + "/sqlite");
    }

    virtual void TearDown()
    {
        GlobalMockObject::verify();
        File::RemoveDir(TEST_DB_FILE_PATH, 0);
    }

    static void MockGetHCCLTasks()
    {
        HostTask hcclHostTask;
        auto pMiniOpDesc = std::make_shared<HcclSmallOpDesc>(0, 0, nullptr);
        pMiniOpDesc->ctxId = 0;
        auto hcclInfoData = ParserAdditionalInfo();
        hcclInfoData.hcclInfo.opType = 1;
        pMiniOpDesc->hcclInfo = std::make_shared<ParserAdditionalInfo>(hcclInfoData);
        auto hcclTaskPp = std::make_shared<Operator>(pMiniOpDesc, 0, OpType::OPTYPE_COMPUTE);
        hcclHostTask.op = hcclTaskPp;
        std::shared_ptr<HostTask> hostTaskPointer = std::make_shared<HostTask>(hcclHostTask);
        auto hcclTasks = std::make_shared<HostTasks>();
        hcclTasks->push_back(hostTaskPointer);
        MOCKER_CPP(&TreeAnalyzer::GetHCCLTasks).stubs().will(returnValue(*hcclTasks));
    }

    static void MockGetComputeTasks()
    {
        auto kernelTask = std::make_shared<HostTask>();
        ParserNodeBasicInfo msprofNodeBasicInfo{};
        ParserAttrInfo msprofNodeAttrInfo{};
        auto ctx = std::make_shared<ParserAdditionalInfo>(ParserAdditionalInfo{});
        ctx->threadId = 0;
        auto tensorDesc = std::make_shared<ParserConcatTensorInfo>();
        tensorDesc->tensorNum = 1;
        auto kernelDesc = std::make_shared<OpDesc>();
        kernelDesc->tensorDesc = std::make_shared<ParserConcatTensorInfo>();
        kernelDesc->nodeDesc = std::make_shared<ParserCompactInfo>();
        kernelDesc->nodeDesc->data.nodeBasicInfo = msprofNodeBasicInfo;
        kernelDesc->nodeDesc->data.nodeAttrInfo = msprofNodeAttrInfo;
        auto kernelOp = std::make_shared<Operator>(kernelDesc, 0, OpType::OPTYPE_COMPUTE);
        kernelTask->op = kernelOp;
        std::shared_ptr<HostTask> computeTaskPointer = kernelTask;
        auto kernelTasks = std::make_shared<HostTasks>();
        kernelTasks->push_back(computeTaskPointer);
        MOCKER_CPP(&TreeAnalyzer::GetComputeTasks).stubs().will(returnValue(*kernelTasks));
    }

    static void MockGetComputeTasksWithoutValidData()
    {
        auto kernelTasks = std::make_shared<HostTasks>();
        kernelTasks->push_back(nullptr);
        MOCKER_CPP(&TreeAnalyzer::GetComputeTasks).stubs().will(returnValue(*kernelTasks));
    }

    static void MockGetL0ComputeTasks()
    {
        auto kernelTask = std::make_shared<HostTask>();
        auto tensorDesc = std::make_shared<ParserConcatTensorInfo>();
        tensorDesc->tensorNum = 2;
        ParserTensorData tensorInput = {0, 1, 1, {1, 2, 3, 0}};
        ParserTensorData tensorOutput = {1, 1, 1, {4, 5, 6, 0}};
        tensorDesc->tensorData = {tensorInput, tensorOutput};
        auto kernelDesc = std::make_shared<OpDesc>();
        kernelDesc->tensorDesc = tensorDesc;
        auto kernelOp = std::make_shared<Operator>(kernelDesc, 0, OpType::OPTYPE_COMPUTE);
        kernelTask->op = kernelOp;
        std::shared_ptr<HostTask> computeTaskPointer = kernelTask;
        auto kernelTasks = std::make_shared<HostTasks>();
        kernelTasks->push_back(computeTaskPointer);
        MOCKER_CPP(&TreeAnalyzer::GetComputeTasks).stubs().will(returnValue(*kernelTasks));
    }

    static void MockGetComputeTasksWithMixedRuntimeTracks()
    {
        auto kernelTasks = std::make_shared<HostTasks>();
        auto makeTask = [&](uint64_t taskType, bool isSimt, uint16_t numBlocks, uint8_t ratio, uint16_t gx, uint16_t gy,
                            uint16_t gz, uint16_t bx, uint16_t by, uint16_t bz)
        {
            auto kernelTask = std::make_shared<HostTask>();
            auto kernelDesc = std::make_shared<OpDesc>();
            kernelDesc->tensorDesc = std::make_shared<ParserConcatTensorInfo>();
            kernelDesc->nodeDesc = std::make_shared<ParserCompactInfo>();
            kernelDesc->nodeDesc->data.nodeBasicInfo = ParserNodeBasicInfo{};
            kernelDesc->nodeDesc->data.nodeAttrInfo = ParserAttrInfo{};
            auto runtimeTrackDesc = std::make_shared<ParserCompactInfo>();
            runtimeTrackDesc->dataLen = MSPROF_COMPACT_INFO_DATA_LENGTH;
            runtimeTrackDesc->data.runtimeTrack.taskType = static_cast<uint32_t>(taskType);
            if (isSimt)
            {
                runtimeTrackDesc->data.runtimeTrack.simtKernelInfo.gridDim = {gx, gy, gz};
                runtimeTrackDesc->data.runtimeTrack.simtKernelInfo.blockDim = {bx, by, bz};
            }
            else
            {
                runtimeTrackDesc->data.runtimeTrack.kernelInfo.numBlocks = numBlocks;
                runtimeTrackDesc->data.runtimeTrack.kernelInfo.ratio = ratio;
            }
            kernelDesc->runtimeTrackDesc = runtimeTrackDesc;
            kernelTask->op = std::make_shared<Operator>(kernelDesc, 0, OpType::OPTYPE_COMPUTE);
            kernelTasks->push_back(std::make_shared<HostTask>(*kernelTask));
        };
        makeTask(99, true, 0, 0, 2, 3, 4, 5, 6, 7);
        makeTask(0, false, 100, 3, 0, 0, 0, 0, 0, 0);
        MOCKER_CPP(&TreeAnalyzer::GetComputeTasks).stubs().will(returnValue(*kernelTasks));
    }

    static void MockGetTasks()
    {
        auto pMiniOpDesc = std::make_shared<HcclSmallOpDesc>(0, 0, nullptr);
        std::shared_ptr<Operator> pointer = std::make_shared<Operator>(pMiniOpDesc, 0, OpType::OPTYPE_HCCL_SMALL);
        HostTask task;
        task.op = pointer;
        std::shared_ptr<HostTask> taskPointer = std::make_shared<HostTask>(task);
        auto tasks = std::make_shared<HostTasks>();
        tasks->push_back(taskPointer);
        MOCKER_CPP(&TreeAnalyzer::GetTasks).stubs().will(returnValue(*tasks));
    }

    void MockGetHcclBigOps() const
    {
        auto trace = new ParserCompactInfo;
        auto nodeBasicInfo = new ParserNodeBasicInfo;
        auto nodeAttrInfo = new ParserAttrInfo;
        auto runtime = new ParserRuntimeTrack;

        trace->data.nodeBasicInfo = *nodeBasicInfo;
        trace->data.nodeAttrInfo = *nodeAttrInfo;
        trace->data.runtimeTrack = *runtime;

        auto hcclOp = new ParserHcclOPInfo;
        auto hcclOpCompactInfo = new ParserCompactInfo;
        hcclOpCompactInfo->data.hcclopInfo = *hcclOp;

        auto desc = std::make_shared<HcclBigOpDesc>(1, 1, 1, 1, 1, 1, 1, std::shared_ptr<ParserCompactInfo>(trace),
                                                    std::shared_ptr<ParserCompactInfo>(hcclOpCompactInfo), "");
        auto op = std::make_shared<Operator>(desc, 0, OpType::OPTYPE_HCCL_BIG);
        auto hcclBigOps = std::make_shared<HCCLBigOpDescs>();
        hcclBigOps->emplace_back(op);
        MOCKER_CPP(&TreeAnalyzer::GetHcclBigOps).stubs().will(returnValue(*hcclBigOps));
    }
};

TEST_F(CannDBDumperUtest, ShouldKeepLevel1OpTypeWhenContextWasLoadedWithProfileRoot)
{
    using EnvContext = Analysis::Domain::Environment::Context;
    auto &context = EnvContext::GetInstance();
    struct ContextGuard
    {
        ~ContextGuard() { EnvContext::GetInstance().Clear(); }
    } guard;
    context.Clear();
    context.context_[TEST_DB_FILE_PATH][HOST_ID] = {{"profLevel", "l1"}};
    const auto hostPath = File::PathJoin({TEST_DB_FILE_PATH, "host"});
    ASSERT_TRUE(File::CreateDir(hostPath));
    ASSERT_TRUE(File::CreateDir(hostPath + "/sqlite"));
    MOCKER_CPP(&HashData::Get).stubs().will(returnValue(std::string("MatMul")));
    MOCKER_CPP(&TypeData::Get).stubs().will(returnValue(std::string("KERNEL_AICORE")));
    auto task = std::make_shared<HostTask>();
    auto desc = std::make_shared<OpDesc>();
    desc->nodeDesc = std::make_shared<ParserCompactInfo>();
    desc->nodeDesc->data.nodeBasicInfo = ParserNodeBasicInfo{};
    task->op = std::make_shared<Operator>(desc, 0, OpType::OPTYPE_COMPUTE);
    CANNTraceDBDumper dumper(hostPath);
    dumper.DumpOpDesc({task});
    ASSERT_TRUE(dumper.result_);
    DBRunner runner(File::PathJoin({hostPath, "sqlite", GEInfoDB().GetDBName()}));
    std::vector<std::tuple<std::string, std::string>> rows;
    ASSERT_TRUE(runner.QueryData("SELECT op_type, task_type FROM TaskInfo", rows));
    ASSERT_EQ(rows.size(), 1U);
    EXPECT_EQ(std::get<0>(rows[0]), "MatMul");
    EXPECT_EQ(std::get<1>(rows[0]), TASK_TYPE_AI_CORE);
}

TEST_F(CannDBDumperUtest, ShouldPrepareDifferentDumpDataCallsConcurrently)
{
    PreparationBarrier barrier;
    barrier.tasks.push_back(std::make_shared<HostTask>());
    preparationBarrier = &barrier;
    MOCKER_CPP(&TreeAnalyzer::GetTasks).stubs().will(invoke(WaitForConcurrentPreparation));
    bool results[2] = {false, false};
    std::vector<std::thread> threads;
    for (uint32_t tid = 0; tid < 2; ++tid)
    {
        threads.emplace_back([tid, &results]
                             {
                                 TreeAnalyzer analyzer(std::make_shared<TreeNode>(nullptr), tid);
                                 CANNTraceDBDumper dumper(TEST_DB_FILE_PATH);
                                 results[tid] = dumper.DumpData(analyzer);
                             });
    }
    for (auto &thread : threads)
    {
        thread.join();
    }
    preparationBarrier = nullptr;
    EXPECT_FALSE(barrier.timedOut) << "DumpData calls must overlap before database writes.";
    EXPECT_TRUE(results[0]);
    EXPECT_TRUE(results[1]);
    DBRunner runner(File::PathJoin({TEST_DB_FILE_PATH, "sqlite", RuntimeDB().GetDBName()}));
    std::vector<std::tuple<uint32_t>> rows;
    ASSERT_TRUE(runner.QueryData("SELECT COUNT(*) FROM HostTask", rows));
    ASSERT_EQ(rows.size(), 1U);
    EXPECT_EQ(std::get<0>(rows[0]), 2U);
}

TEST_F(CannDBDumperUtest, ShouldWriteDifferentDatabasePathsConcurrently)
{
    PreparationBarrier barrier;
    preparationBarrier = &barrier;
    MOCKER_CPP(&DBRunner::CreateTable).stubs().will(invoke(WaitForConcurrentCreate));
    CANNTraceDBDumper first(TEST_DB_FILE_PATH);
    CANNTraceDBDumper second(TEST_DB_FILE_PATH + "/other");
    const HostTasks tasks{std::make_shared<HostTask>()};
    std::thread firstThread([&] { first.DumpHostTasks(tasks); });
    std::thread secondThread([&] { second.DumpHostTasks(tasks); });
    firstThread.join();
    secondThread.join();
    preparationBarrier = nullptr;
    EXPECT_FALSE(barrier.timedOut) << "Writes to different database paths must not share a lock.";
    EXPECT_FALSE(first.result_);
    EXPECT_FALSE(second.result_);
}

TEST_F(CannDBDumperUtest, ShouldAppendAllTablesWhenMultipleDumpersShareDatabases)
{
    const uint32_t count = 8;
    std::vector<int> results(count, 0);
    std::vector<std::thread> threads;
    for (uint32_t tid = 0; tid < count; ++tid)
    {
        threads.emplace_back([tid, &results]
                             {
                                 TreeAnalyzer analyzer(std::make_shared<TreeNode>(nullptr), tid);
                                 auto task = std::make_shared<HostTask>();
                                 task->threadId = tid;
                                 auto desc = std::make_shared<OpDesc>();
                                 desc->nodeDesc = std::make_shared<ParserCompactInfo>();
                                 desc->nodeDesc->data.nodeBasicInfo = ParserNodeBasicInfo{};
                                 task->op = std::make_shared<Operator>(desc, 0, OpType::OPTYPE_COMPUTE);
                                 analyzer.GetTasks().push_back(task);
                                 analyzer.GetComputeTasks().push_back(task);
                                 auto hcclTask = std::make_shared<HostTask>();
                                 hcclTask->threadId = tid;
                                 hcclTask->op = std::make_shared<Operator>(
                                     std::make_shared<HcclSmallOpDesc>(0, 0, nullptr), 0, OpType::OPTYPE_HCCL_SMALL);
                                 analyzer.GetHCCLTasks().push_back(hcclTask);
                                 analyzer.GetHcclBigOps().push_back(std::make_shared<Operator>(
                                     std::make_shared<HcclBigOpDesc>(0, 0, 0, tid, 0, 0, tid, nullptr, nullptr, ""),
                                     0, OpType::OPTYPE_HCCL_BIG));
                                 analyzer.GetGeFusionOpInfos().push_back(std::make_shared<GeFusionOpInfo>(
                                     tid, std::make_shared<ParserProfFusionOpInfo>()));
                                 CANNTraceDBDumper dumper(TEST_DB_FILE_PATH);
                                 results[tid] = dumper.DumpData(analyzer) ? 1 : 0;
                             });
    }
    for (auto &thread : threads)
    {
        thread.join();
    }
    for (auto result : results)
    {
        EXPECT_EQ(result, 1);
    }
    const std::vector<std::pair<std::string, std::string>> tables = {
        {HCCLDB().GetDBName(), "HCCLOP"}, {HCCLDB().GetDBName(), "HCCLTask"},
        {RuntimeDB().GetDBName(), "HostTask"}, {GEInfoDB().GetDBName(), "TaskInfo"},
        {GeModelInfoDB().GetDBName(), "GeFusionOpInfo"}};
    for (const auto &table : tables)
    {
        DBRunner runner(File::PathJoin({TEST_DB_FILE_PATH, "sqlite", table.first}));
        std::vector<std::tuple<uint32_t>> rows;
        ASSERT_TRUE(runner.QueryData("SELECT COUNT(*) FROM " + table.second, rows));
        ASSERT_EQ(rows.size(), 1U);
        EXPECT_EQ(std::get<0>(rows[0]), count) << table.second;
    }
    DBRunner runner(File::PathJoin({TEST_DB_FILE_PATH, "sqlite", RuntimeDB().GetDBName()}));
    std::vector<std::tuple<uint32_t>> rows;
    ASSERT_TRUE(runner.QueryData("SELECT thread_id FROM HostTask ORDER BY thread_id", rows));
    ASSERT_EQ(rows.size(), count);
    for (uint32_t tid = 0; tid < count; ++tid)
    {
        EXPECT_EQ(std::get<0>(rows[tid]), tid);
    }
}

TEST_F(CannDBDumperUtest,
       TestCANNDumperShouldReturnTrueWhenAllDataIsCorrectAndDBFunctionsNormalThenQueryDBShouldReturnRecords)
{
    MockGetHCCLTasks();
    MockGetComputeTasks();
    MockGetTasks();
    MockGetHcclBigOps();

    CANNTraceDBDumper cannTraceDbDumper(".");
    auto treeNode = std::make_shared<TreeNode>(nullptr);
    TreeAnalyzer treeAnalyzer(treeNode, THREAD_ID);
    bool ret = cannTraceDbDumper.DumpData(treeAnalyzer);
    EXPECT_TRUE(ret);
    HCCLDB hcclDB;
    std::string hcclTaskDBPath = Utils::File::PathJoin({TEST_DB_FILE_PATH, hcclDB.GetDBName()});
    DBRunner hcclOpDBRunner(hcclTaskDBPath);
    std::vector<std::tuple<uint32_t, uint64_t, int32_t, uint32_t, std::string, std::string, std::string, int64_t,
                           std::string, int32_t, int32_t, std::string, std::string, uint64_t, std::string>>
        hcclOpData;
    hcclOpDBRunner.QueryData("select * from HCCLOP", hcclOpData);
    EXPECT_EQ(hcclOpData.size(), 1);

    RuntimeDB runtimeDB;
    std::string hostTaskDBPath = Utils::File::PathJoin({TEST_DB_FILE_PATH, runtimeDB.GetDBName()});
    DBRunner hostTaskDBRunner(hostTaskDBPath);
    std::vector<std::tuple<uint32_t, int64_t, uint32_t, uint32_t, std::string, uint32_t, std::string, std::string,
                           uint32_t, std::string, int64_t, uint32_t>>
        hostTaskData;
    hostTaskDBRunner.QueryData("select * from HostTask", hostTaskData);
    EXPECT_EQ(hostTaskData.size(), 1);

    GEInfoDB geInfoDB;
    std::string opDescDBPath = Utils::File::PathJoin({TEST_DB_FILE_PATH, geInfoDB.GetDBName()});
    DBRunner opDescDBRunner(opDescDBPath);
    CANNTraceDBDumper::TaskInfoData taskInfoData;
    opDescDBRunner.QueryData("select * from TaskInfo", taskInfoData);
    EXPECT_EQ(taskInfoData.size(), 1);
    EXPECT_EQ(std::get<INPUT_DATA_TYPE_POSITION>(taskInfoData[0]), NA);
    EXPECT_EQ(std::get<24>(taskInfoData[0]), NA);
    EXPECT_EQ(std::get<25>(taskInfoData[0]), NA);

    std::vector<std::tuple<uint32_t, int64_t, std::string, std::string, int64_t, std::string, uint32_t, uint32_t,
                           uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, std::string, double, std::string,
                           std::string, std::string, std::string, uint32_t, uint32_t, int64_t>>
        HCCLTaskData;
    hcclOpDBRunner.QueryData("select * from HCCLTask", HCCLTaskData);
    EXPECT_EQ(HCCLTaskData.size(), 1);
    EXPECT_EQ(std::get<GROUP_NAME_POSITION>(HCCLTaskData[0]), "0");
}

TEST_F(CannDBDumperUtest, ShouldNotCreateTaskInfoTableWhenComputeTasksContainNoValidData)
{
    MockGetHCCLTasks();
    MockGetComputeTasksWithoutValidData();
    MockGetTasks();
    MockGetHcclBigOps();

    CANNTraceDBDumper cannTraceDbDumper(TEST_DB_FILE_PATH);
    auto treeNode = std::make_shared<TreeNode>(nullptr);
    TreeAnalyzer treeAnalyzer(treeNode, THREAD_ID);
    EXPECT_TRUE(cannTraceDbDumper.DumpData(treeAnalyzer));

    GEInfoDB geInfoDB;
    const std::string opDescDBPath = Utils::File::PathJoin({TEST_DB_FILE_PATH, "sqlite", geInfoDB.GetDBName()});
    DBRunner opDescDBRunner(opDescDBPath);
    EXPECT_FALSE(opDescDBRunner.CheckTableExists("TaskInfo"));
}

TEST_F(CannDBDumperUtest, TestCANNDumperShouldReturnTrueWhenComputeTaskDataIsL0ThenQueryDBShouldReturnRecords)
{
    MockGetHCCLTasks();
    MockGetL0ComputeTasks();
    MockGetTasks();
    MockGetHcclBigOps();

    CANNTraceDBDumper cannTraceDbDumper(".");
    auto treeNode = std::make_shared<TreeNode>(nullptr);
    TreeAnalyzer treeAnalyzer(treeNode, THREAD_ID);
    bool ret = cannTraceDbDumper.DumpData(treeAnalyzer);
    EXPECT_TRUE(ret);
    HCCLDB hcclDB;
    std::string hcclTaskDBPath = Utils::File::PathJoin({TEST_DB_FILE_PATH, hcclDB.GetDBName()});
    DBRunner hcclOpDBRunner(hcclTaskDBPath);
    std::vector<std::tuple<uint32_t, uint64_t, int32_t, uint32_t, std::string, std::string, std::string, int64_t,
                           std::string, int32_t, int32_t, std::string, std::string, uint64_t, std::string>>
        hcclOpData;
    hcclOpDBRunner.QueryData("select * from HCCLOP", hcclOpData);
    EXPECT_EQ(hcclOpData.size(), 1);

    RuntimeDB runtimeDB;
    std::string hostTaskDBPath = Utils::File::PathJoin({TEST_DB_FILE_PATH, runtimeDB.GetDBName()});
    DBRunner hostTaskDBRunner(hostTaskDBPath);
    std::vector<std::tuple<uint32_t, int64_t, uint32_t, uint32_t, std::string, uint32_t, std::string, std::string,
                           uint32_t, std::string, int64_t, uint32_t>>
        hostTaskData;
    hostTaskDBRunner.QueryData("select * from HostTask", hostTaskData);
    EXPECT_EQ(hostTaskData.size(), 1);

    GEInfoDB geInfoDB;
    std::string opDescDBPath = Utils::File::PathJoin({TEST_DB_FILE_PATH, geInfoDB.GetDBName()});
    DBRunner opDescDBRunner(opDescDBPath);
    CANNTraceDBDumper::TaskInfoData taskInfoData;
    opDescDBRunner.QueryData("select * from TaskInfo", taskInfoData);
    EXPECT_EQ(taskInfoData.size(), 1);
    EXPECT_EQ(std::get<TENSOR_NUM_POSITION>(taskInfoData[0]), 2);
    EXPECT_EQ(std::get<INPUT_SHAPE_POSITION>(taskInfoData[0]), "\"1,2,3\"");
    EXPECT_EQ(std::get<OUTPUT_SHAPE_POSITION>(taskInfoData[0]), "\"4,5,6\"");
    EXPECT_EQ(std::get<6>(taskInfoData[0]), NA);
    EXPECT_EQ(std::get<7>(taskInfoData[0]), NA);
    EXPECT_EQ(std::get<8>(taskInfoData[0]), NA);
    EXPECT_EQ(std::get<22>(taskInfoData[0]), NA);
    EXPECT_EQ(std::get<23>(taskInfoData[0]), NA);

    std::vector<std::tuple<uint32_t, int64_t, std::string, std::string, int64_t, std::string, uint32_t, uint32_t,
                           uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, std::string, double, std::string,
                           std::string, std::string, std::string, uint32_t, uint32_t, int64_t>>
        HCCLTaskData;
    hcclOpDBRunner.QueryData("select * from HCCLTask", HCCLTaskData);
    EXPECT_EQ(HCCLTaskData.size(), 1);
    EXPECT_EQ(std::get<GROUP_NAME_POSITION>(HCCLTaskData[0]), "0");
}

TEST_F(CannDBDumperUtest,
       TestCANNDumperShouldReturnTrueWhenAllDataIsL0AndDBFunctionsNormalThenQueryDBShouldReturnRecords)
{
    MockGetHCCLTasks();
    MockGetComputeTasks();
    MockGetTasks();
    MockGetHcclBigOps();

    CANNTraceDBDumper cannTraceDbDumper(".");
    auto treeNode = std::make_shared<TreeNode>(nullptr);
    TreeAnalyzer treeAnalyzer(treeNode, THREAD_ID);
    auto computeTasks = treeAnalyzer.GetComputeTasks();
    computeTasks[0]->op->opDesc->tensorDesc = nullptr;
    auto hcclTasks = treeAnalyzer.GetHCCLTasks();
    hcclTasks[0]->op->hcclSmallOpDesc->hcclInfo = nullptr;
    bool ret = cannTraceDbDumper.DumpData(treeAnalyzer);
    EXPECT_TRUE(ret);

    HCCLDB hcclDB;
    std::string hcclTaskDBPath = Utils::File::PathJoin({TEST_DB_FILE_PATH, hcclDB.GetDBName()});
    DBRunner hcclOpDBRunner(hcclTaskDBPath);
    std::vector<std::tuple<uint32_t, uint64_t, int32_t, uint32_t, std::string, std::string, std::string, int64_t,
                           std::string, int32_t, int32_t, std::string, std::string, uint64_t, std::string>>
        hcclOpData;
    hcclOpDBRunner.QueryData("select * from HCCLOP", hcclOpData);
    EXPECT_EQ(hcclOpData.size(), 1);

    RuntimeDB runtimeDB;
    std::string hostTaskDBPath = Utils::File::PathJoin({TEST_DB_FILE_PATH, runtimeDB.GetDBName()});
    DBRunner hostTaskDBRunner(hostTaskDBPath);
    std::vector<std::tuple<uint32_t, int64_t, uint32_t, uint32_t, std::string, uint32_t, std::string, std::string,
                           uint32_t, std::string, int64_t, uint32_t>>
        hostTaskData;
    hostTaskDBRunner.QueryData("select * from HostTask", hostTaskData);
    EXPECT_EQ(hostTaskData.size(), 1);

    GEInfoDB geInfoDB;
    std::string opDescDBPath = Utils::File::PathJoin({TEST_DB_FILE_PATH, geInfoDB.GetDBName()});
    DBRunner opDescDBRunner(opDescDBPath);
    CANNTraceDBDumper::TaskInfoData taskInfoData;
    opDescDBRunner.QueryData("select * from TaskInfo", taskInfoData);
    EXPECT_EQ(taskInfoData.size(), 1);
    EXPECT_EQ(std::get<INPUT_DATA_TYPE_POSITION>(taskInfoData[0]), NA);

    std::vector<std::tuple<uint32_t, int64_t, std::string, std::string, int64_t, std::string, uint32_t, uint32_t,
                           uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, std::string, double, std::string,
                           std::string, std::string, std::string, uint32_t, uint32_t, int64_t>>
        HCCLTaskData;
    hcclOpDBRunner.QueryData("select * from HCCLTask", HCCLTaskData);
    EXPECT_EQ(HCCLTaskData.size(), 1);
    EXPECT_EQ(std::get<GROUP_NAME_POSITION>(HCCLTaskData[0]), NA);
}

TEST_F(CannDBDumperUtest, TestCANNDumperShouldReturnFalseWhenInsertDataToDBFailed)
{
    MockGetHCCLTasks();
    MockGetComputeTasks();
    MockGetTasks();
    MockGetHcclBigOps();
    MOCKER_CPP(&DBRunner::CreateTable).stubs().will(returnValue(true));
    CANNTraceDBDumper cannTraceDbDumper(TEST_DB_FILE_PATH);
    auto treeNode = std::make_shared<TreeNode>(nullptr);
    TreeAnalyzer treeAnalyzer(treeNode, THREAD_ID);
    bool ret = cannTraceDbDumper.DumpData(treeAnalyzer);
    EXPECT_FALSE(ret);
}

TEST_F(CannDBDumperUtest, TestCANNDumperShouldRetrunTrueWhenDataIsEmpty)
{
    MOCKER_CPP(&TreeAnalyzer::GetHCCLTasks).stubs().will(returnValue(*std::make_shared<HostTasks>()));
    MOCKER_CPP(&TreeAnalyzer::GetComputeTasks).stubs().will(returnValue(*std::make_shared<HostTasks>()));
    MOCKER_CPP(&TreeAnalyzer::GetTasks).stubs().will(returnValue(*std::make_shared<HostTasks>()));
    MOCKER_CPP(&TreeAnalyzer::GetHcclBigOps).stubs().will(returnValue(*std::make_shared<HCCLBigOpDescs>()));
    CANNTraceDBDumper cannTraceDbDumper(TEST_DB_FILE_PATH);
    auto treeNode = std::make_shared<TreeNode>(nullptr);
    TreeAnalyzer treeAnalyzer(treeNode, THREAD_ID);
    bool ret = cannTraceDbDumper.DumpData(treeAnalyzer);
    EXPECT_TRUE(ret);
}

TEST_F(CannDBDumperUtest, TestCANNDumperShouldReturnFalseWhenCreateTableFailed)
{
    MockGetHCCLTasks();
    MockGetComputeTasks();
    MockGetTasks();
    MockGetHcclBigOps();
    MOCKER_CPP(&DBRunner::CreateTable).stubs().will(returnValue(false));
    CANNTraceDBDumper cannTraceDbDumper(TEST_DB_FILE_PATH);
    auto treeNode = std::make_shared<TreeNode>(nullptr);
    TreeAnalyzer treeAnalyzer(treeNode, THREAD_ID);
    bool ret = cannTraceDbDumper.DumpData(treeAnalyzer);
    EXPECT_FALSE(ret);
}

TEST_F(CannDBDumperUtest, TestAddTensorShapeInfoSuccess)
{
    CANNTraceDBDumper cannTraceDbDumper(".");
    std::shared_ptr<ParserConcatTensorInfo> tensorDescPtr = std::make_shared<ParserConcatTensorInfo>();
    tensorDescPtr->tensorNum = 2;  // 2ul
    ParserTensorData tensorInput = {0, 1, 1, {1, 2, 3, 0, 4}};
    ParserTensorData tensorOutput = {1, 1, 1, {5, 6, 7, 0, 4}};
    tensorDescPtr->tensorData = {tensorInput, tensorOutput};
    ParserNodeBasicInfo nodeBasicInfo;
    CANNTraceDBDumper::TaskInfoData data;
    std::shared_ptr<HostTask> hostTaskPtr = std::make_shared<HostTask>();
    auto kernelDesc = std::make_shared<OpDesc>();
    auto kernelOp = std::make_shared<Operator>(kernelDesc, 0, OpType::OPTYPE_COMPUTE);
    hostTaskPtr->op = kernelOp;
    cannTraceDbDumper.AddTensorShapeInfo(tensorDescPtr, &nodeBasicInfo, data, hostTaskPtr);
    EXPECT_EQ(std::get<13>(data[0]), 2);  // 13 2
    EXPECT_EQ(std::get<16>(data[0]), "\"1,2,3\"");
    EXPECT_EQ(std::get<19>(data[0]), "\"5,6,7\"");
}

TEST_F(CannDBDumperUtest, TestGetFormat_UINT32_MAX)
{
    uint32_t oriFormat = UINT32_MAX;
    CANNTraceDBDumper cannTraceDbDumper(TEST_DB_FILE_PATH);
    std::string result = cannTraceDbDumper.GetFormat(oriFormat);
    EXPECT_EQ(result, "UNDEFINED");
}

TEST_F(CannDBDumperUtest, TestGetFormat_SubFormat_Zero)
{
    uint32_t oriFormat = 0x00000000;
    CANNTraceDBDumper cannTraceDbDumper(TEST_DB_FILE_PATH);
    std::string result = cannTraceDbDumper.GetFormat(oriFormat);
    EXPECT_EQ(result, "NCHW");
}

TEST_F(CannDBDumperUtest, TestGetFormat_SubFormat_One)
{
    uint32_t oriFormat = 0x000100;
    CANNTraceDBDumper cannTraceDbDumper(TEST_DB_FILE_PATH);
    std::string result = cannTraceDbDumper.GetFormat(oriFormat);
    EXPECT_EQ(result, "NCHW:1");
}

TEST_F(CannDBDumperUtest, TestAddTaskInfoWhenTypeIsReservedAndProfLevel0)
{
    CANNTraceDBDumper cannTraceDbDumper(TEST_DB_FILE_PATH);
    auto hostTaskPtr = std::make_shared<HostTask>();
    auto kernelDesc = std::make_shared<OpDesc>();
    auto kernelOp = std::make_shared<Operator>(kernelDesc, 0, OpType::OPTYPE_RESERVED);
    hostTaskPtr->op = kernelOp;
    hostTaskPtr->kernelName = 0;
    CANNTraceDBDumper::TaskInfoData taskInfoData;
    bool isLevel0 = true;
    cannTraceDbDumper.AddTaskInfo(hostTaskPtr, taskInfoData, isLevel0);
    EXPECT_EQ(taskInfoData.size(), 0ul);
    hostTaskPtr->kernelName = 1;
    cannTraceDbDumper.AddTaskInfo(hostTaskPtr, taskInfoData, isLevel0);
    EXPECT_EQ(taskInfoData.size(), 1ul);
}

TEST_F(CannDBDumperUtest, TestAddTaskInfoWhenTypeIsReservedAndProfLevel0WithTensorInfo)
{
    RuntimeOpInfo info{0,  2,  0,      0,         0,         2,    1,         4,        NA, NA, "aclgraph_op",
                       NA, NA, "NCHW", "FLOAT16", "\"1,2\"", "ND", "FLOAT32", "\"3,4\""};
    MOCKER_CPP(&Analysis::Domain::Host::Cann::RTAddInfoCenter::Get).stubs().will(returnValue(info));
    CANNTraceDBDumper cannTraceDbDumper(TEST_DB_FILE_PATH);
    auto hostTaskPtr = std::make_shared<HostTask>();
    auto kernelDesc = std::make_shared<OpDesc>();
    hostTaskPtr->op = std::make_shared<Operator>(kernelDesc, 0, OpType::OPTYPE_RESERVED);
    hostTaskPtr->kernelName = 1;
    hostTaskPtr->streamId = 1;
    hostTaskPtr->taskId = 2;
    CANNTraceDBDumper::TaskInfoData taskInfoData;

    cannTraceDbDumper.AddTaskInfo(hostTaskPtr, taskInfoData, true);

    ASSERT_EQ(taskInfoData.size(), 1ul);
    EXPECT_EQ(std::get<TENSOR_NUM_POSITION>(taskInfoData[0]), 2);
    EXPECT_EQ(std::get<INPUT_SHAPE_POSITION>(taskInfoData[0]), "\"1,2\"");
    EXPECT_EQ(std::get<OUTPUT_SHAPE_POSITION>(taskInfoData[0]), "\"3,4\"");
}

TEST_F(CannDBDumperUtest, TestAddTaskInfoWhenTypeIsReservedAndProfLevel1)
{
    CANNTraceDBDumper cannTraceDbDumper(TEST_DB_FILE_PATH);
    auto hostTaskPtr = std::make_shared<HostTask>();
    auto kernelDesc = std::make_shared<OpDesc>();
    auto kernelOp = std::make_shared<Operator>(kernelDesc, 0, OpType::OPTYPE_RESERVED);
    hostTaskPtr->op = kernelOp;
    hostTaskPtr->kernelName = 0;
    CANNTraceDBDumper::TaskInfoData taskInfoData;
    bool isLevel0 = false;
    cannTraceDbDumper.AddTaskInfo(hostTaskPtr, taskInfoData, isLevel0);
    EXPECT_EQ(taskInfoData.size(), 0ul);
    hostTaskPtr->kernelName = 1;
    cannTraceDbDumper.AddTaskInfo(hostTaskPtr, taskInfoData, isLevel0);
    EXPECT_EQ(taskInfoData.size(), 1ul);
}

TEST_F(CannDBDumperUtest, TestDumpGeFusionOps)
{
    CANNTraceDBDumper cannTraceDbDumper(TEST_DB_FILE_PATH);
    auto profFusionOpInfoPtr = std::make_shared<ParserProfFusionOpInfo>(ParserProfFusionOpInfo{.opName = 12345,
                                                                                               .fusionOpNum = 2,
                                                                                               .inputMemsize = 1024,
                                                                                               .outputMemsize = 2048,
                                                                                               .weightMemSize = 4096,
                                                                                               .workspaceMemSize = 8192,
                                                                                               .totalMemSize = 16384,
                                                                                               .fusionOpId = {1, 2}});
    std::shared_ptr<GeFusionOpInfo> info = std::make_shared<GeFusionOpInfo>(0, profFusionOpInfoPtr);
    GeFusionOpInfos geFusionOpInfos = {info};
    cannTraceDbDumper.DumpGeFusionOps(geFusionOpInfos);
    EXPECT_TRUE(cannTraceDbDumper.result_);
    MOCKER_CPP(&DBRunner::CreateTable).stubs().will(returnValue(false));
    cannTraceDbDumper.result_ = true;
    cannTraceDbDumper.DumpGeFusionOps(geFusionOpInfos);
    EXPECT_FALSE(cannTraceDbDumper.result_);
    MOCKER_CPP(&DBRunner::CreateTable).reset();
    MOCKER_CPP(&DBRunner::InsertData<>).stubs().will(returnValue(false));
    cannTraceDbDumper.DumpGeFusionOps(geFusionOpInfos);
    EXPECT_FALSE(cannTraceDbDumper.result_);
    MOCKER_CPP(&DBRunner::InsertData<>).reset();
}

TEST_F(CannDBDumperUtest, TestCANNDumperShouldReturnTrueWhenTaskHasSimtRuntimeTrack)
{
    MOCKER_CPP(&Analysis::Domain::Environment::Context::IsLevel0).stubs().will(returnValue(false));
    // 每条任务会查两次：ResolveDumpedTaskType 取任务类型，ProcessRuntimeTrackInfo 判断 SIMT。
    MOCKER_CPP(&TypeData::Get)
        .stubs()
        .will(returnValue(std::string("KERNEL_SIMT")))
        .then(returnValue(std::string("KERNEL_SIMT")))
        .then(returnValue(std::string("KERNEL_AICORE")))
        .then(returnValue(std::string("KERNEL_AICORE")));
    MockGetComputeTasksWithMixedRuntimeTracks();
    CANNTraceDBDumper cannTraceDbDumper(".");
    auto treeNode = std::make_shared<TreeNode>(nullptr);
    TreeAnalyzer treeAnalyzer(treeNode, THREAD_ID);
    bool ret = cannTraceDbDumper.DumpData(treeAnalyzer);
    EXPECT_TRUE(ret);

    GEInfoDB geInfoDB;
    std::string opDescDBPath = Utils::File::PathJoin({TEST_DB_FILE_PATH, geInfoDB.GetDBName()});
    DBRunner opDescDBRunner(opDescDBPath);
    CANNTraceDBDumper::TaskInfoData taskInfoData;
    opDescDBRunner.QueryData("select * from TaskInfo", taskInfoData);
    EXPECT_EQ(taskInfoData.size(), 2);
    EXPECT_EQ(std::get<24>(taskInfoData[0]), "2,3,4");
    EXPECT_EQ(std::get<25>(taskInfoData[0]), "5,6,7");
    EXPECT_EQ(std::get<4>(taskInfoData[1]), 100u);
    EXPECT_EQ(std::get<5>(taskInfoData[1]), 300u);
    EXPECT_EQ(std::get<24>(taskInfoData[1]), "N/A");
    EXPECT_EQ(std::get<25>(taskInfoData[1]), "N/A");
}

static std::shared_ptr<HostTask> MakeNodeBasicComputeTask(uint32_t nodeTaskType, uint64_t rtsTaskType)
{
    auto hostTask = std::make_shared<HostTask>();
    auto desc = std::make_shared<OpDesc>();
    desc->nodeDesc = std::make_shared<ParserCompactInfo>();
    desc->nodeDesc->data.nodeBasicInfo.taskType = nodeTaskType;
    hostTask->op = std::make_shared<Operator>(desc, 0, OpType::OPTYPE_COMPUTE);
    hostTask->taskType = rtsTaskType;
    return hostTask;
}

static std::string DumpNodeBasicTaskType(CANNTraceDBDumper &dumper, uint32_t nodeTaskType, uint64_t rtsTaskType)
{
    CANNTraceDBDumper::TaskInfoData taskInfoData;
    dumper.AddTaskInfo(MakeNodeBasicComputeTask(nodeTaskType, rtsTaskType), taskInfoData, false);
    EXPECT_EQ(taskInfoData.size(), 1ul);
    return taskInfoData.empty() ? std::string() : std::get<7>(taskInfoData[0]);
}

// node basic / runtime 上报的 GE task type 原始取值（与 number_mapping.cpp 中 GE_TASK_TYPE 映射一致）
const std::map<std::string, uint32_t> GE_TASK_TYPE_ID = {
    {TASK_TYPE_AI_CORE, 0},        {TASK_TYPE_AI_CPU, 1},        {TASK_TYPE_AI_VECTOR_CORE, 2},
    {TASK_TYPE_WRITE_BACK, 3},     {TASK_TYPE_MIX_AIC, 4},       {TASK_TYPE_MIX_AIV, 5},
    {TASK_TYPE_FFTS_PLUS, 6},      {TASK_TYPE_DSA_SQE, 7},       {TASK_TYPE_DVPP, 8},
    {TASK_TYPE_COMMUNICATION, 9},  {TASK_TYPE_FUSION, 10},       {TASK_TYPE_INVALID, 11},
};

TEST_F(CannDBDumperUtest, TestAddTaskInfoShouldKeepTrustedNodeBasicTaskType)
{
    CANNTraceDBDumper cannTraceDbDumper(TEST_DB_FILE_PATH);
    const std::vector<std::string> trustedTypes = {TASK_TYPE_WRITE_BACK, TASK_TYPE_FFTS_PLUS,
                                                   TASK_TYPE_DSA_SQE, TASK_TYPE_DVPP,
                                                   TASK_TYPE_FUSION, TASK_TYPE_INVALID};
    for (const auto &taskType : trustedTypes)
    {
        EXPECT_EQ(DumpNodeBasicTaskType(cannTraceDbDumper, GE_TASK_TYPE_ID.at(taskType), 0), taskType);
    }
}

TEST_F(CannDBDumperUtest, TestAddTaskInfoShouldUseAiCpuWhenHcclTaskRunsOnAiCpu)
{
    CANNTraceDBDumper cannTraceDbDumper(TEST_DB_FILE_PATH);
    const uint32_t hcclNodeTaskType = GE_TASK_TYPE_ID.at(TASK_TYPE_COMMUNICATION);
    // HCCL 层上报的通信算子若实际由 AI_CPU 执行，taskType 记为 AI_CPU
    MOCKER_CPP(&TypeData::Get).stubs().will(returnValue(std::string("KERNEL_AICPU")));
    EXPECT_EQ(DumpNodeBasicTaskType(cannTraceDbDumper, hcclNodeTaskType, 1), TASK_TYPE_AI_CPU);
    GlobalMockObject::verify();

    // 其它执行单元（如 Reduce TBE 跑在 AI_CORE）仍记为 COMMUNICATION
    MOCKER_CPP(&TypeData::Get).stubs().will(returnValue(std::string("KERNEL_AICORE")));
    EXPECT_EQ(DumpNodeBasicTaskType(cannTraceDbDumper, hcclNodeTaskType, 0), TASK_TYPE_COMMUNICATION);
}

TEST_F(CannDBDumperUtest, TestAddTaskInfoShouldUseTaskTrackWhenNodeBasicTaskTypeIsUntrusted)
{
    CANNTraceDBDumper cannTraceDbDumper(TEST_DB_FILE_PATH);
    MOCKER_CPP(&TypeData::Get).stubs().will(returnValue(std::string("KERNEL_AICPU")));
    const std::vector<std::string> untrustedTypes = {TASK_TYPE_AI_CORE, TASK_TYPE_AI_CPU,
                                                     TASK_TYPE_AI_VECTOR_CORE, TASK_TYPE_MIX_AIC,
                                                     TASK_TYPE_MIX_AIV};
    for (const auto &taskType : untrustedTypes)
    {
        EXPECT_EQ(DumpNodeBasicTaskType(cannTraceDbDumper, GE_TASK_TYPE_ID.at(taskType), 1), TASK_TYPE_AI_CPU);
    }
    GlobalMockObject::verify();

    MOCKER_CPP(&TypeData::Get).stubs().will(returnValue(std::string("KERNEL_AIVEC")));
    EXPECT_EQ(DumpNodeBasicTaskType(cannTraceDbDumper, GE_TASK_TYPE_ID.at(TASK_TYPE_AI_CORE), 66),
              TASK_TYPE_AI_VECTOR_CORE);
    GlobalMockObject::verify();

    MOCKER_CPP(&TypeData::Get).stubs().will(returnValue(std::string("STARS_COMMON")));
    EXPECT_EQ(DumpNodeBasicTaskType(cannTraceDbDumper, GE_TASK_TYPE_ID.at(TASK_TYPE_AI_CORE), 50), "STARS_COMMON");
}

TEST_F(CannDBDumperUtest, TestAddTaskInfoForOnlyTaskTrackShouldIgnoreRuntimeOpInfoTaskType)
{
    // RuntimeOpInfo 自带的 GE taskType 不可信，TaskInfo 的 task_type 必须来自 taskTrack
    RuntimeOpInfo info;
    info.isValid = true;
    info.taskType = TASK_TYPE_AI_CPU;
    info.opName = "op";
    info.opType = "tbe";
    info.opFlag = 1;
    MOCKER_CPP(&Analysis::Domain::Host::Cann::RTAddInfoCenter::Get).stubs().will(returnValue(info));
    MOCKER_CPP(&TypeData::Get).stubs().will(returnValue(std::string("KERNEL_AIVEC")));

    auto hostTask = std::make_shared<HostTask>();
    hostTask->op = std::make_shared<Operator>(std::make_shared<OpDesc>(), 0, OpType::OPTYPE_RESERVED);
    hostTask->kernelName = 1;
    hostTask->taskType = 0;

    CANNTraceDBDumper cannTraceDbDumper(TEST_DB_FILE_PATH);
    CANNTraceDBDumper::TaskInfoData taskInfoData;
    cannTraceDbDumper.AddTaskInfo(hostTask, taskInfoData, false);

    ASSERT_EQ(taskInfoData.size(), 1ul);
    EXPECT_EQ(std::get<7>(taskInfoData[0]), TASK_TYPE_AI_VECTOR_CORE);
}

static void InjectReferToKernelNameHash()
{
    HashData::GetInstance().GetAll()[REFER_HASH] = REFER_TO_KERNEL_NAME;
    HashData::GetInstance().GetAll()[KERNEL_HASH] = KERNEL_NAME_STR;
}

static std::shared_ptr<HostTask> MakeComputeTaskWithoutNodeDesc()
{
    auto kernelTask = std::make_shared<HostTask>();
    auto kernelDesc = std::make_shared<OpDesc>();
    kernelTask->op = std::make_shared<Operator>(kernelDesc, REFER_HASH, OpType::OPTYPE_COMPUTE);
    kernelTask->kernelName = KERNEL_HASH;
    kernelTask->taskType = 0;
    kernelTask->streamId = 1;
    kernelTask->taskId = 2;
    kernelTask->threadId = 3;
    kernelTask->timeStamp = 100;
    kernelTask->deviceId = 0;
    kernelTask->modelId = 4;
    kernelTask->requestId = -1;
    kernelTask->contextId = 0xFFFFFFFF;
    return kernelTask;
}

TEST_F(CannDBDumperUtest, TestAddTaskInfoShouldUseKernelNameWhenL0ItemIdIsReferToKernelName)
{
    InjectReferToKernelNameHash();
    CANNTraceDBDumper cannTraceDbDumper(TEST_DB_FILE_PATH);
    auto hostTaskPtr = MakeComputeTaskWithoutNodeDesc();
    CANNTraceDBDumper::TaskInfoData taskInfoData;
    cannTraceDbDumper.AddTaskInfo(hostTaskPtr, taskInfoData, true);
    ASSERT_EQ(taskInfoData.size(), 1ul);
    EXPECT_EQ(std::get<1>(taskInfoData[0]), KERNEL_NAME_STR);
    EXPECT_EQ(std::get<6>(taskInfoData[0]), NA);
    EXPECT_EQ(std::get<7>(taskInfoData[0]), NA);
    EXPECT_EQ(std::get<8>(taskInfoData[0]), NA);
    EXPECT_EQ(std::get<22>(taskInfoData[0]), NA);
}

TEST_F(CannDBDumperUtest, TestAddTaskInfoShouldDumpWhenL1ReferToKernelNameWithoutNodeDesc)
{
    InjectReferToKernelNameHash();
    MOCKER_CPP(&TypeData::Get).stubs().will(returnValue(std::string("KERNEL_AICORE")));
    CANNTraceDBDumper cannTraceDbDumper(TEST_DB_FILE_PATH);
    auto hostTaskPtr = MakeComputeTaskWithoutNodeDesc();
    auto runtimeTrackDesc = std::make_shared<ParserCompactInfo>();
    runtimeTrackDesc->dataLen = MSPROF_COMPACT_INFO_DATA_LENGTH;
    runtimeTrackDesc->data.runtimeTrack.taskType = 0;
    runtimeTrackDesc->data.runtimeTrack.kernelInfo.numBlocks = 8;
    runtimeTrackDesc->data.runtimeTrack.kernelInfo.ratio = 2;
    hostTaskPtr->op->opDesc->runtimeTrackDesc = runtimeTrackDesc;
    CANNTraceDBDumper::TaskInfoData taskInfoData;
    cannTraceDbDumper.AddTaskInfo(hostTaskPtr, taskInfoData, false);
    ASSERT_EQ(taskInfoData.size(), 1ul);
    EXPECT_EQ(std::get<1>(taskInfoData[0]), KERNEL_NAME_STR);
    EXPECT_EQ(std::get<4>(taskInfoData[0]), 8u);
    EXPECT_EQ(std::get<5>(taskInfoData[0]), 16u);
    EXPECT_EQ(std::get<6>(taskInfoData[0]), NA);
    EXPECT_EQ(std::get<7>(taskInfoData[0]), "AI_CORE");
    EXPECT_EQ(std::get<8>(taskInfoData[0]), KERNEL_NAME_STR);
    EXPECT_EQ(std::get<22>(taskInfoData[0]), NA);
}

TEST_F(CannDBDumperUtest, TestAddTaskInfoShouldSkipWhenL1HasNoNodeDescAndItemIdIsNotRefer)
{
    CANNTraceDBDumper cannTraceDbDumper(TEST_DB_FILE_PATH);
    auto kernelTask = std::make_shared<HostTask>();
    auto kernelDesc = std::make_shared<OpDesc>();
    kernelTask->op = std::make_shared<Operator>(kernelDesc, 0, OpType::OPTYPE_COMPUTE);
    kernelTask->kernelName = KERNEL_HASH;
    CANNTraceDBDumper::TaskInfoData taskInfoData;
    cannTraceDbDumper.AddTaskInfo(kernelTask, taskInfoData, false);
    EXPECT_EQ(taskInfoData.size(), 0ul);
}

TEST_F(CannDBDumperUtest, TestAddTaskInfoShouldKeepNormalOpNameWhenL0ItemIdIsNotRefer)
{
    HashData::GetInstance().GetAll()[KERNEL_HASH] = KERNEL_NAME_STR;
    CANNTraceDBDumper cannTraceDbDumper(TEST_DB_FILE_PATH);
    auto kernelTask = std::make_shared<HostTask>();
    auto kernelDesc = std::make_shared<OpDesc>();
    kernelTask->op = std::make_shared<Operator>(kernelDesc, KERNEL_HASH, OpType::OPTYPE_COMPUTE);
    kernelTask->kernelName = 0;
    CANNTraceDBDumper::TaskInfoData taskInfoData;
    cannTraceDbDumper.AddTaskInfo(kernelTask, taskInfoData, true);
    ASSERT_EQ(taskInfoData.size(), 1ul);
    EXPECT_EQ(std::get<1>(taskInfoData[0]), KERNEL_NAME_STR);
    EXPECT_EQ(std::get<7>(taskInfoData[0]), NA);
    EXPECT_EQ(std::get<8>(taskInfoData[0]), NA);
}

TEST_F(CannDBDumperUtest, TestAddTaskInfoShouldDumpTensorWhenL1ReferWithoutNodeDesc)
{
    InjectReferToKernelNameHash();
    MOCKER_CPP(&TypeData::Get).stubs().will(returnValue(std::string("KERNEL_AICORE")));
    CANNTraceDBDumper cannTraceDbDumper(TEST_DB_FILE_PATH);
    auto hostTaskPtr = MakeComputeTaskWithoutNodeDesc();
    auto tensorDesc = std::make_shared<ParserConcatTensorInfo>();
    tensorDesc->tensorNum = 2;
    ParserTensorData tensorInput = {0, 1, 1, {1, 2, 3, 0}};
    ParserTensorData tensorOutput = {1, 1, 1, {4, 5, 6, 0}};
    tensorDesc->tensorData = {tensorInput, tensorOutput};
    hostTaskPtr->op->opDesc->tensorDesc = tensorDesc;
    CANNTraceDBDumper::TaskInfoData taskInfoData;
    cannTraceDbDumper.AddTaskInfo(hostTaskPtr, taskInfoData, false);
    ASSERT_EQ(taskInfoData.size(), 1ul);
    EXPECT_EQ(std::get<1>(taskInfoData[0]), KERNEL_NAME_STR);
    EXPECT_EQ(std::get<7>(taskInfoData[0]), "AI_CORE");
    EXPECT_EQ(std::get<8>(taskInfoData[0]), KERNEL_NAME_STR);
    EXPECT_EQ(std::get<6>(taskInfoData[0]), NA);
    EXPECT_EQ(std::get<22>(taskInfoData[0]), NA);
    EXPECT_EQ(std::get<TENSOR_NUM_POSITION>(taskInfoData[0]), 2u);
    EXPECT_EQ(std::get<INPUT_SHAPE_POSITION>(taskInfoData[0]), "\"1,2,3\"");
    EXPECT_EQ(std::get<OUTPUT_SHAPE_POSITION>(taskInfoData[0]), "\"4,5,6\"");
}

TEST_F(CannDBDumperUtest, TestAddTaskInfoShouldUseKernelNameWhenL0ReferHasTensorWithoutNodeDesc)
{
    InjectReferToKernelNameHash();
    CANNTraceDBDumper cannTraceDbDumper(TEST_DB_FILE_PATH);
    auto hostTaskPtr = MakeComputeTaskWithoutNodeDesc();
    auto tensorDesc = std::make_shared<ParserConcatTensorInfo>();
    tensorDesc->tensorNum = 2;
    ParserTensorData tensorInput = {0, 1, 1, {1, 2, 3, 0}};
    ParserTensorData tensorOutput = {1, 1, 1, {4, 5, 6, 0}};
    tensorDesc->tensorData = {tensorInput, tensorOutput};
    hostTaskPtr->op->opDesc->tensorDesc = tensorDesc;
    CANNTraceDBDumper::TaskInfoData taskInfoData;
    cannTraceDbDumper.AddTaskInfo(hostTaskPtr, taskInfoData, true);
    ASSERT_EQ(taskInfoData.size(), 1ul);
    EXPECT_EQ(std::get<1>(taskInfoData[0]), KERNEL_NAME_STR);
    EXPECT_EQ(std::get<7>(taskInfoData[0]), NA);
    EXPECT_EQ(std::get<8>(taskInfoData[0]), NA);
    EXPECT_EQ(std::get<TENSOR_NUM_POSITION>(taskInfoData[0]), 2u);
}
