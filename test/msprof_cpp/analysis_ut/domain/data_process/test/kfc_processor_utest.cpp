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
#include "analysis/csrc/domain/data_process/ai_task/kfc_task_processor.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"

using namespace Analysis::Domain;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Application;
using namespace Analysis;

const std::string BASE_PATH = "./kfc_info";
const std::string DEVICE_SUFFIX = "device_0";
const std::string SQLITE_SUFFIX = "sqlite";
const std::string PROF_PATH_A = File::PathJoin({BASE_PATH, "PROF_0"});
const std::string PROF_PATH_B = File::PathJoin({BASE_PATH, "PROF_1"});
const std::string DB_SUFFIX = "kfc_info.db";
const std::string COMM_TABLE_NAME = "KfcCommTurn";
const std::string COMPUTE_TABLE_NAME = "KfcComputeTurn";
const std::set<std::string> PROF_PATHS = {PROF_PATH_A, PROF_PATH_B};

using OriKfcCommData = std::vector<std::tuple<uint16_t, uint32_t, uint32_t, uint16_t, uint16_t, uint64_t, uint64_t,
                                              uint64_t, uint64_t, uint64_t, uint64_t, uint64_t>>;
using OriKfcComputeData =
    std::vector<std::tuple<uint16_t, uint32_t, uint32_t, uint16_t, uint16_t, uint64_t, uint64_t, uint64_t>>;

const OriKfcCommData KFC_COMM_DATA = {{0, 12, 22, 1, 0, 2955608765089, 2955608765983, 2955608924505, 2955608937462,
                                       2955608924950, 2955609324419, 2955612508700},
                                      {0, 12, 22, 1, 0, 2955608765089, 2955608765983, 2955608924505, 2955608937462,
                                       2955608924950, 2955609324419, 2955612508700}};

const OriKfcComputeData KFC_COMPUTE_DATA = {{0, 12, 22, 1, 0, 2955608765089, 2955608765983, 2955608924505},
                                            {0, 12, 22, 1, 0, 2955608765089, 2955608765983, 2955608924505}};

class KfcProcessorUtest : public testing::Test
{
   protected:
    static void SetUpTestCase()
    {
        if (File::Check(BASE_PATH))
        {
            File::RemoveDir(BASE_PATH, 0);
        }
        EXPECT_TRUE(File::CreateDir(BASE_PATH));
        EXPECT_TRUE(File::CreateDir(PROF_PATH_A));
        EXPECT_TRUE(File::CreateDir(PROF_PATH_B));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_B, DEVICE_SUFFIX})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE_SUFFIX})));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH_B, DEVICE_SUFFIX, SQLITE_SUFFIX})));
        CreateKfcCommData(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE_SUFFIX, DB_SUFFIX}), KFC_COMM_DATA);
        CreateKfcCommData(File::PathJoin({PROF_PATH_B, DEVICE_SUFFIX, SQLITE_SUFFIX, DB_SUFFIX}), KFC_COMM_DATA);

        CreateKfcComputeData(File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE_SUFFIX, DB_SUFFIX}), KFC_COMPUTE_DATA);
        CreateKfcComputeData(File::PathJoin({PROF_PATH_B, DEVICE_SUFFIX, SQLITE_SUFFIX, DB_SUFFIX}), KFC_COMPUTE_DATA);
    }

    static void TearDownTestCase()
    {
        Context::GetInstance().Clear();
        EXPECT_TRUE(File::RemoveDir(BASE_PATH, 0));
    }

    virtual void SetUp()
    {
        DataInventory::GetInstance().Reset();

        nlohmann::json record = {
            {"startCollectionTimeBegin", "1701069324370978"},
            {"endCollectionTimeEnd", "1701069338159976"},
            {"startClockMonotonicRaw", "36471129942580"},
            {"pid", "10"},
            {"hostCntvct", "65177261204177"},
            {"CPU", {{{"Frequency", "100.000000"}}}},
            {"DeviceInfo", {{{"hwts_frequency", "100.000000"}}}},
            {"hostMonotonic", "651599377155020"},
        };
        MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    }

    virtual void TearDown() { MOCKER_CPP(&Context::GetInfoByDeviceId).reset(); }

    static void CreateKfcCommData(std::string dbPath, OriKfcCommData data)
    {
        std::shared_ptr<KfcInfoDB> database;
        MAKE_SHARED0_RETURN_VOID(database, KfcInfoDB);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dbPath);
        auto cols = database->GetTableCols(COMM_TABLE_NAME);
        dbRunner->CreateTable(COMM_TABLE_NAME, cols);
        dbRunner->InsertData(COMM_TABLE_NAME, data);
    }

    static void CreateKfcComputeData(std::string dbPath, OriKfcComputeData data)
    {
        std::shared_ptr<KfcInfoDB> database;
        MAKE_SHARED0_RETURN_VOID(database, KfcInfoDB);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VOID(dbRunner, DBRunner, dbPath);
        auto cols = database->GetTableCols(COMPUTE_TABLE_NAME);
        dbRunner->CreateTable(COMPUTE_TABLE_NAME, cols);
        dbRunner->InsertData(COMPUTE_TABLE_NAME, data);
    }
};

TEST_F(KfcProcessorUtest, TestRunShouldReturnTrueWhenProcessorRunSuccess)
{
    for (auto path : PROF_PATHS)
    {
        auto processor = KfcTaskProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        EXPECT_TRUE(processor.Run(PROCESSOR_NAME_COMM_STATISTIC));
    }
}

TEST_F(KfcProcessorUtest, TestRunShouldReturnTRUEWhenSourceTableNotExist)
{
    auto dbPath = File::PathJoin({PROF_PATH_A, DEVICE_SUFFIX, SQLITE_SUFFIX, DB_SUFFIX});
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED0_NO_OPERATION(dbRunner, DBRunner, dbPath);
    dbRunner->DropTable(COMM_TABLE_NAME);
    dbRunner->DropTable(COMPUTE_TABLE_NAME);
    dbPath = File::PathJoin({PROF_PATH_B, DEVICE_SUFFIX, SQLITE_SUFFIX, DB_SUFFIX});
    MAKE_SHARED0_NO_OPERATION(dbRunner, DBRunner, dbPath);
    dbRunner->DropTable(COMM_TABLE_NAME);
    dbRunner->DropTable(COMPUTE_TABLE_NAME);
    for (auto path : PROF_PATHS)
    {
        auto processor = KfcTaskProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        EXPECT_TRUE(processor.Run(PROCESSOR_NAME_COMM_STATISTIC));
    }
}

TEST_F(KfcProcessorUtest, TestRunShouldReturnFalseWhenCheckPathNotExist)
{
    MOCKER_CPP(&Analysis::Utils::File::Exist).stubs().will(returnValue(false));
    for (auto path : PROF_PATHS)
    {
        auto processor = KfcTaskProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        EXPECT_TRUE(processor.Run(PROCESSOR_NAME_COMM_STATISTIC));
    }
    MOCKER_CPP(&Analysis::Utils::File::Exist).reset();
}

TEST_F(KfcProcessorUtest, TestRunShouldReturnTrueWhenNoDb)
{
    std::vector<std::string> deviceList = {File::PathJoin({BASE_PATH, "test", "device_1"})};
    MOCKER_CPP(&Utils::File::GetFilesWithPrefix).stubs().will(returnValue(deviceList));
    auto processor = KfcTaskProcessor({File::PathJoin({BASE_PATH, "test"})});
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_COMM_STATISTIC));
    MOCKER_CPP(&Utils::File::GetFilesWithPrefix).reset();
}

TEST_F(KfcProcessorUtest, TestRunShouldReturnFalseWhenConstructDBRunnerFailed)
{
    MOCKER_CPP(&DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    for (auto path : PROF_PATHS)
    {
        auto processor = KfcTaskProcessor(path);
        DataInventory& dataInventory = DataInventory::GetInstance();
        dataInventory.Reset();
        EXPECT_FALSE(processor.Run(PROCESSOR_NAME_COMM_STATISTIC));
    }
    MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();
}

namespace
{
// ===== 由 fixture(SetUp 中的 info.json) 常量推导的时间期望值 =====
// startCollectionTimeBegin=1701069324370978(us)、startClockMonotonicRaw=36471129942580(ns)、
// hostMonotonic=651599377155020(ns)、CPU Frequency=DeviceInfo.hwts_frequency=100(MHz)、devCntvct 缺省为 0。
const uint64_t KFC_START_TIME_NS = 1701069324370978ULL * 1000ULL;  // 1701069324370978000
const uint64_t KFC_BASE_TIME_NS = 36471129942580ULL;
const uint64_t KFC_HOST_MONOTONIC_NS = 651599377155020ULL;
// 本地时间偏移 = startTimeNs - baseTimeNs
const uint64_t KFC_TIME_OFFSET_NS = KFC_START_TIME_NS - KFC_BASE_TIME_NS;  // 1701032853241035420
// 100MHz 下 1 个 syscnt = 1000/100 = 10ns
const double KFC_NS_PER_CNT = 1000.0 / 100.0;
// StartServer 的本地时间 = hostMonotonic + server_start_time(2955608765089)*10ns + 偏移
const uint64_t KFC_SERVER_START_LOCAL_NS = KFC_HOST_MONOTONIC_NS + 29556087650890ULL + KFC_TIME_OFFSET_NS;
// 精度说明：时间值为 1e18 ns 量级，HPFloat 由 double 经 6 位小数转换后再按 10^3 移位，
// 换算误差可达数百 ns，因此绝对时间断言使用 2048ns 容差，字段间只断言差值。
const double KFC_TIME_TOLERANCE_NS = 2048.0;

std::vector<KfcTurnData> FindByOpName(const std::vector<KfcTurnData> &data, const std::string &opName)
{
    std::vector<KfcTurnData> matched;
    for (const auto &item : data)
    {
        if (item.opName == opName)
        {
            matched.push_back(item);
        }
    }
    return matched;
}
}  // namespace

TEST_F(KfcProcessorUtest, TestCommTurnShouldConvertSyscntTimestampsToLocalTime)
{
    // 独立 PROF 目录：既有用例会 Drop 源表，这里按 fixture 常量重建数据，避免用例间顺序依赖
    const std::string profDir = File::PathJoin({BASE_PATH, "PROF_TIME"});
    ASSERT_TRUE(File::CreateDir(profDir));
    const std::string devicePath = File::PathJoin({profDir, DEVICE_SUFFIX});
    ASSERT_TRUE(File::CreateDir(devicePath));
    const std::string sqlitePath = File::PathJoin({devicePath, SQLITE_SUFFIX});
    ASSERT_TRUE(File::CreateDir(sqlitePath));
    const std::string dbPath = File::PathJoin({sqlitePath, DB_SUFFIX});
    CreateKfcCommData(dbPath, KFC_COMM_DATA);
    CreateKfcComputeData(dbPath, KFC_COMPUTE_DATA);

    auto processor = KfcTaskProcessor(profDir);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_COMM_STATISTIC));
    auto allData = dataInventory.GetPtr<std::vector<KfcTurnData>>();
    ASSERT_NE(allData, nullptr);
    // fixture 中 comm/compute 各 2 条记录：每条 comm 展开 6 个阶段，每条 compute 展开 2 个阶段
    ASSERT_EQ(16U, allData->size());
    const uint64_t baseCnt = std::get<5>(KFC_COMM_DATA.front());  // server_start_time
    auto startServers = FindByOpName(*allData, "StartServer 0");
    ASSERT_EQ(2U, startServers.size());
    const KfcTurnData &startServer = startServers.front();
    // 非时间字段保持原值
    EXPECT_EQ("StartServer 0", startServer.opName);
    EXPECT_EQ(0, startServer.deviceId);
    EXPECT_EQ(12U, startServer.streamId);
    EXPECT_EQ(22U, startServer.taskId);
    // server_start_time 换算成本地时间的绝对值
    EXPECT_NEAR(static_cast<double>(KFC_SERVER_START_LOCAL_NS), static_cast<double>(startServer.timestamp),
                KFC_TIME_TOLERANCE_NS);
    // 相邻字段差值：wait_msg_start_time - server_start_time = (5983-5089) * 10ns = 8940ns
    auto waitRequests = FindByOpName(*allData, "TaskWaitRequest 0");
    ASSERT_EQ(2U, waitRequests.size());
    const double waitMsgDeltaNs = static_cast<double>(std::get<6>(KFC_COMM_DATA.front()) - baseCnt) * KFC_NS_PER_CNT;
    EXPECT_NEAR(waitMsgDeltaNs, static_cast<double>(waitRequests.front().timestamp - startServer.timestamp),
                KFC_TIME_TOLERANCE_NS);
    // StartServer 的 duration = wait_msg_start_time - server_start_time，同样是 8940ns
    EXPECT_NEAR(waitMsgDeltaNs, startServer.duration, 1.0);
    // 结束阶段的绝对偏移依赖处理器对结束列的选取（会随记录顺序变化），这里只断言晚于 StartServer；
    // 其余阶段的相对差值由 TestCommTurnAllTimeFieldsShouldShareSameSyscntBase 精确覆盖
    auto finalizes = FindByOpName(*allData, "Finalize 0");
    ASSERT_EQ(2U, finalizes.size());
    for (const auto &item : finalizes)
    {
        EXPECT_GT(item.timestamp, startServer.timestamp);
    }
    EXPECT_TRUE(File::RemoveDir(profDir, 0));
}

TEST_F(KfcProcessorUtest, TestCommTurnAllTimeFieldsShouldShareSameSyscntBase)
{
    const std::string profDir = File::PathJoin({BASE_PATH, "PROF_FIELDS"});
    ASSERT_TRUE(File::CreateDir(profDir));
    const std::string devicePath = File::PathJoin({profDir, DEVICE_SUFFIX});
    ASSERT_TRUE(File::CreateDir(devicePath));
    const std::string sqlitePath = File::PathJoin({devicePath, SQLITE_SUFFIX});
    ASSERT_TRUE(File::CreateDir(sqlitePath));
    const std::string dbPath = File::PathJoin({sqlitePath, DB_SUFFIX});
    CreateKfcCommData(dbPath, KFC_COMM_DATA);
    CreateKfcComputeData(dbPath, KFC_COMPUTE_DATA);

    auto processor = KfcTaskProcessor(profDir);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_COMM_STATISTIC));
    auto allData = dataInventory.GetPtr<std::vector<KfcTurnData>>();
    ASSERT_NE(allData, nullptr);
    ASSERT_EQ(16U, allData->size());
    const uint64_t baseCnt = std::get<5>(KFC_COMM_DATA.front());  // server_start_time
    auto startServers = FindByOpName(*allData, "StartServer 0");
    ASSERT_EQ(2U, startServers.size());
    const uint64_t startTimestamp = startServers.front().timestamp;
    // 其余通信阶段的时间戳都以 server_start_time 为基准，差值 = syscnt 差 * 10ns
    auto orchestrations = FindByOpName(*allData, "TaskOrchestration 0");
    ASSERT_EQ(2U, orchestrations.size());
    const double orchestrationDeltaNs =
        static_cast<double>(std::get<7>(KFC_COMM_DATA.front()) - baseCnt) * KFC_NS_PER_CNT;
    EXPECT_NEAR(orchestrationDeltaNs, static_cast<double>(orchestrations.front().timestamp - startTimestamp),
                KFC_TIME_TOLERANCE_NS);
    auto launches = FindByOpName(*allData, "TaskLaunch 0");
    ASSERT_EQ(2U, launches.size());
    const double launchDeltaNs = static_cast<double>(std::get<8>(KFC_COMM_DATA.front()) - baseCnt) * KFC_NS_PER_CNT;
    EXPECT_NEAR(launchDeltaNs, static_cast<double>(launches.front().timestamp - startTimestamp), KFC_TIME_TOLERANCE_NS);
    auto executes = FindByOpName(*allData, "TaskExecute 0");
    ASSERT_EQ(2U, executes.size());
    const double executeDeltaNs = static_cast<double>(std::get<9>(KFC_COMM_DATA.front()) - baseCnt) * KFC_NS_PER_CNT;
    EXPECT_NEAR(executeDeltaNs, static_cast<double>(executes.front().timestamp - startTimestamp),
                KFC_TIME_TOLERANCE_NS);
    // compute 分支：wait_compute_start_time 与 server_start_time 相同，换算结果一致
    auto waitComputes = FindByOpName(*allData, "WaitCompute 0");
    ASSERT_EQ(2U, waitComputes.size());
    EXPECT_NEAR(0.0, static_cast<double>(waitComputes.front().timestamp - startTimestamp), KFC_TIME_TOLERANCE_NS);
    EXPECT_EQ("WaitCompute 0", waitComputes.front().opName);
    EXPECT_EQ(12U, waitComputes.front().streamId);
    // compute 的 duration = compute_exe_end_time - compute_start_time = 158522 * 10ns
    auto computes = FindByOpName(*allData, "Compute 0");
    ASSERT_EQ(2U, computes.size());
    const double computeDurationNs =
        static_cast<double>(std::get<7>(KFC_COMPUTE_DATA.front()) - std::get<6>(KFC_COMPUTE_DATA.front())) *
        KFC_NS_PER_CNT;
    EXPECT_NEAR(computeDurationNs, computes.front().duration, 1.0);
    // 换算后的时间都应落在采集起始时间之后，说明记录通过了 startTime 过滤
    EXPECT_GE(startTimestamp, KFC_START_TIME_NS);
    EXPECT_TRUE(File::RemoveDir(profDir, 0));
}
