/*
 * -------------------------------------------------------------------------
 * This file is part of the MindStudio project.
 * Copyright (c) 2025 Huawei Technologies Co.,Ltd.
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
#include <memory>

#include <gtest/gtest.h>
#include "mockcpp/mockcpp.hpp"
#include "analysis/csrc/domain/services/persistence/device/device_hccl_persistence.h"
#include "analysis/csrc/domain/entities/hal/include/hal_ai_task.h"
#include "analysis/csrc/domain/services/association/calculator/hccl/include/hccl_calculator.h"
#include "analysis/csrc/domain/services/association/calculator/hccl/include/kfc_calculator.h"
#include "analysis/csrc/infrastructure/utils/utils.h"
#include "analysis/csrc/domain/entities/hal/include/top_down_task.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/domain/services/device_context/device_context.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"

using namespace Analysis::Utils;
using namespace Analysis::Infra;
using namespace Analysis::Common;

const std::string LOCAL_DIR = "./hccl_persistence";
const std::string DEVICE_DIR = File::PathJoin({LOCAL_DIR, "device_0"});
const std::string SQLITE_DIR = File::PathJoin({DEVICE_DIR, "sqlite"});
const std::string DB_PATH = File::PathJoin({SQLITE_DIR, "hccl_single_device.db"});

// 与 device_hccl_persistence.cpp 中 SaveHcclOpData 写入顺序一致：
// modelId, indexId, opName, taskType, opType, start, end, relay, retry, dataType, algType, count, groupName,
// connectionId, rankSize, iterId
using HcclOpDataFormat = std::vector<std::tuple<uint64_t, int32_t, std::string, std::string, std::string, uint64_t,
        uint64_t, int32_t, int32_t, std::string, std::string, int32_t, std::string, int64_t, int64_t, uint32_t>>;
const HcclOpDataFormat HCCL_OP_DATA = {
    {4294967295, 0, "hcom_allReduce_", "HCCL", "hcom_allReduce_", 1000, 2000, 0, 0, "FP16", "HD",
        6291456, "group_1", 8, 8, 1},
    {4294967295, 0, "hcom_allGather_", "HCCL", "hcom_allGather_", 3000, 4000, 0, 0, "FP16", "RING",
        6291456, "group_2", 19, 8, 1},
};

// 与 device_hccl_persistence.cpp 中 SaveHcclTaskData 写入顺序一致：
// modelId, indexId, hcclName, groupName, planeId, timestamp, duration,
// opId, isMaster, streamId, taskId, contextId, batchId, size, bandwidth,
// localRank, remoteRank, rankSize, transportType, dataType, linkType, rdmaType, notifyId, iterId
using HcclTaskDataFormat = std::vector<std::tuple<uint64_t, int32_t, std::string, std::string, int32_t, double,
        double, int64_t, uint16_t, uint32_t, uint32_t, uint32_t, uint32_t, double, double, int64_t, int64_t,
        int64_t, std::string, std::string, std::string, std::string, std::string, uint32_t>>;
const HcclTaskDataFormat HCCL_TASK_DATA = {
    {4294967295, -1, "RDMASend", "group_1", 0, 1000.0, 320.0, 8, 1, 4, 285, 1, 0, 1024.0, 0.0125,
        9, 1, 8, "RDMA", "FP16", "ROCE", "RDMA_SEND_NOTIFY", "4294967692", 1},
    {4294967295, -1, "Memcpy", "group_1", 0, 2000.0, 100.0, 8, 0, 4, 286, 1, 0, 2048.0, 0.01,
        9, 9, 8, "SDMA", "FP16", "ON_CHIP", "INVALID_TYPE", "38654705788", 1},
};

// 与 device_hccl_persistence.cpp 中 SaveHcclStatisticsData 写入顺序一致：
// opType, count, totalTime, min, avg, max
using HcclStatisticsFormat = std::vector<std::tuple<std::string, uint32_t, double, double, double, double>>;
const HcclStatisticsFormat HCCL_STATISTICS_DATA = {
    {"hcom_allReduce_", 1352, 5852671300, 211920, 4328898.890533, 133867780},
    {"hcom_batchSendRecv_", 96, 243562100, 542100, 2537105.208333, 105191720},
    {"hcom_broadcast_", 96, 70865740, 236820, 738184.791667, 3929660},
    {"hcom_allGather_", 50, 52400100, 530920, 1048002, 1810800},
};

// 与 device_hccl_persistence.cpp 中 SaveKfcTaskData 写入顺序一致：
// modelId, indexId, hcclName, groupName, planeId, timestamp, duration,
// opId, isMaster, streamId, taskId, contextId, batchId, size, bandwidth,
// localRank, remoteRank, rankSize, transportType, dataType, linkType, rdmaType, notifyId, iterId, source
using KfcTaskDataFormat = std::vector<std::tuple<uint64_t, int32_t, std::string, std::string, int32_t, double, double,
        int64_t, uint16_t, uint32_t, uint32_t, uint32_t, uint32_t, double, double, int64_t, int64_t, int64_t,
        std::string, std::string, std::string, std::string, std::string, uint32_t, int32_t>>;
const KfcTaskDataFormat KFC_TASK_DATA = {
    {4294967295, 0, "KfcAllReduce", "group_kfc", 2, 1500.0, 200.0, 42, 1, 8, 300, 2, 3, 4096.0, 0.02,
        1, 2, 8, "SDMA", "FP16", "ON_CHIP", "INVALID_TYPE", "100", 3, 1},
};

// 与 device_hccl_persistence.cpp 中 SaveKfcOpData 写入顺序一致：
// modelId, indexId, opName, start, end, groupName, connectionId, opType, relay, retry, dataType, algType, count,
// rankSize, iterId, source
using KfcOpDataFormat = std::vector<std::tuple<uint64_t, int32_t, std::string, double, double, std::string, int64_t,
        std::string, int32_t, int32_t, std::string, std::string, uint64_t, int64_t, uint32_t, int32_t>>;
const KfcOpDataFormat KFC_OP_DATA = {
    {4294967295, 0, "hcom_kfc_allreduce", 1500.0, 1700.0, "group_kfc", 1001, "hcom_kfc_allreduce", 0, 0, "FP16", "HD",
        6291456, 8, 3, 1},
};

// 与 device_hccl_persistence.cpp 中 SaveKfcOpReportData 写入顺序一致（KfcOpReport 表列序）：
// opType, count, totalTime, min, avg, max
const HcclStatisticsFormat KFC_OP_REPORT_DATA = {
    {"hcom_kfc_allreduce", 3, 600000, 100000, 200000, 300000},
};

class DeviceHcclPersistenceUTest : public testing::Test {
protected:
    Analysis::Infra::DataInventory& dataInventory_ = Analysis::Infra::DataInventory::GetInstance();
protected:
    static void SetUpTestCase()
    {
        EXPECT_TRUE(File::CreateDir(LOCAL_DIR));
        EXPECT_TRUE(File::CreateDir(DEVICE_DIR));
        EXPECT_TRUE(File::CreateDir(SQLITE_DIR));
    }

    static void TearDownTestCase()
    {
        EXPECT_TRUE(File::RemoveDir(LOCAL_DIR, 0));
    }

    void SetUp() override
    {
        Analysis::Infra::DataInventory::GetInstance().Reset();

        if (File::Exist(DB_PATH)) {
            EXPECT_TRUE(File::DeleteFile(DB_PATH));
        }
        auto hcclOp = GenerateHcclOpData();
        std::shared_ptr<std::vector<Analysis::Domain::DeviceHcclOp>> opData;
        MAKE_SHARED0_NO_OPERATION(opData, std::vector<Analysis::Domain::DeviceHcclOp>, std::move(hcclOp));
        dataInventory_.Inject(std::move(opData));

        auto hcclTask = GenerateHcclTaskData();
        std::shared_ptr<std::vector<Analysis::Domain::DeviceHcclTask>> hcclTaskData;
        MAKE_SHARED0_NO_OPERATION(hcclTaskData, std::vector<Analysis::Domain::DeviceHcclTask>, std::move(hcclTask));
        dataInventory_.Inject(std::move(hcclTaskData));

        auto hcclStatistics = GenerateHcclStatisticsData();
        std::shared_ptr<std::vector<Analysis::Domain::HcclStatistics>> hcclStatisticsData;
        MAKE_SHARED0_NO_OPERATION(hcclStatisticsData, std::vector<Analysis::Domain::HcclStatistics>,
                                  std::move(hcclStatistics));
        dataInventory_.Inject(std::move(hcclStatisticsData));
    }

    void TearDown() override
    {
        dataInventory_.RemoveRestData({});
        if (File::Exist(DB_PATH)) {
            EXPECT_TRUE(File::DeleteFile(DB_PATH));
        }
    }

    static std::vector<Analysis::Domain::DeviceHcclOp> GenerateHcclOpData()
    {
        std::vector<Analysis::Domain::DeviceHcclOp> opData;
        EXPECT_TRUE(Reserve(opData, HCCL_OP_DATA.size()));
        for (const auto& data : HCCL_OP_DATA) {
            Analysis::Domain::DeviceHcclOp op{};
            std::tie(op.modelId, op.indexId, op.opName, op.taskType, op.opType, op.start, op.end,
                     op.relay, op.retry, op.dataType, op.algType, op.count, op.groupName,
                     op.connectionId, op.rankSize, op.iterId) = data;
            opData.emplace_back(op);
        }
        return opData;
    }

    static std::vector<Analysis::Domain::DeviceHcclTask> GenerateHcclTaskData()
    {
        std::vector<Analysis::Domain::DeviceHcclTask> taskData;
        EXPECT_TRUE(Reserve(taskData, HCCL_TASK_DATA.size()));
        for (const auto& data : HCCL_TASK_DATA) {
            Analysis::Domain::DeviceHcclTask task{};
            std::tie(task.modelId, task.indexId, task.hcclName, task.groupName, task.planeId, task.timestamp,
                     task.duration, task.opId, task.isMaster, task.streamId, task.taskId, task.contextId,
                     task.batchId, task.size, task.bandwidth, task.localRank, task.remoteRank, task.rankSize,
                     task.transportType, task.dataType, task.linkType, task.rdmaType, task.notifyId,
                     task.iterId) = data;
            taskData.emplace_back(task);
        }
        return taskData;
    }

    static std::vector<Analysis::Domain::HcclStatistics> GenerateHcclStatisticsData()
    {
        std::vector<Analysis::Domain::HcclStatistics> taskData;
        EXPECT_TRUE(Reserve(taskData, HCCL_STATISTICS_DATA.size()));
        for (const auto& data : HCCL_STATISTICS_DATA) {
            Analysis::Domain::HcclStatistics task;
            std::tie(task.opType, task.count, task.totalTime, task.min, task.avg, task.max) = data;
            taskData.emplace_back(task);
        }
        return taskData;
    }

    static std::vector<Analysis::Domain::KfcTaskRecord> GenerateKfcTaskData()
    {
        std::vector<Analysis::Domain::KfcTaskRecord> taskData;
        EXPECT_TRUE(Reserve(taskData, KFC_TASK_DATA.size()));
        for (const auto& data : KFC_TASK_DATA) {
            Analysis::Domain::KfcTaskRecord task;
            int32_t source = 0;
            std::tie(task.modelId, task.indexId, task.hcclName, task.groupName, task.planeId, task.timestamp,
                     task.duration, task.opId, task.isMaster, task.streamId, task.taskId, task.contextId,
                     task.batchId, task.size, task.bandwidth, task.localRank, task.remoteRank, task.rankSize,
                     task.transportType, task.dataType, task.linkType, task.rdmaType, task.notifyId, task.iterId,
                     source) = data;
            task.source = static_cast<Analysis::Domain::HcclType>(source);
            taskData.emplace_back(task);
        }
        return taskData;
    }

    static std::vector<Analysis::Domain::KfcOpRecord> GenerateKfcOpData()
    {
        std::vector<Analysis::Domain::KfcOpRecord> opData;
        EXPECT_TRUE(Reserve(opData, KFC_OP_DATA.size()));
        for (const auto& data : KFC_OP_DATA) {
            Analysis::Domain::KfcOpRecord op;
            int32_t source = 0;
            std::tie(op.modelId, op.indexId, op.opName, op.start, op.end, op.groupName, op.connectionId, op.opType,
                     op.relay, op.retry, op.dataType, op.algType, op.count, op.rankSize, op.iterId, source) = data;
            op.source = static_cast<Analysis::Domain::HcclType>(source);
            opData.emplace_back(op);
        }
        return opData;
    }

    static std::vector<Analysis::Domain::KfcOpStatistics> GenerateKfcOpReportData()
    {
        std::vector<Analysis::Domain::KfcOpStatistics> reportData;
        EXPECT_TRUE(Reserve(reportData, KFC_OP_REPORT_DATA.size()));
        for (const auto& data : KFC_OP_REPORT_DATA) {
            Analysis::Domain::KfcOpStatistics report;
            std::tie(report.opType, report.count, report.totalTime, report.min, report.avg, report.max) = data;
            reportData.emplace_back(report);
        }
        return reportData;
    }
};

TEST_F(DeviceHcclPersistenceUTest, TestProcessEntryWhenHcclDataPresentWithoutAscendTaskThenReturnOK)
{
    ASSERT_EQ(nullptr, dataInventory_.GetPtr<std::vector<TopDownTask>>());
    Analysis::Domain::DeviceHcclPersistence per;
    Analysis::Domain::DeviceContext context;
    MOCKER_CPP(&Analysis::Domain::DeviceContext::GetDeviceFilePath).stubs().will(returnValue(DEVICE_DIR));
    ASSERT_EQ(Analysis::ANALYSIS_OK, per.Run(context));
    MOCKER_CPP(&Analysis::Domain::DeviceContext::GetDeviceFilePath).reset();

    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED_NO_OPERATION(dbRunner, DBRunner, DB_PATH);
    ASSERT_NE(dbRunner, nullptr);

    HcclOpDataFormat opData;
    EXPECT_TRUE(dbRunner->QueryData("SELECT * from HCCLOpSingleDevice", opData));
    EXPECT_EQ(HCCL_OP_DATA, opData);

    HcclTaskDataFormat taskData;
    EXPECT_TRUE(dbRunner->QueryData("SELECT * from HCCLTaskSingleDevice", taskData));
    EXPECT_EQ(HCCL_TASK_DATA, taskData);

    HcclStatisticsFormat statisticsData;
    EXPECT_TRUE(dbRunner->QueryData("SELECT * from HcclOpReport", statisticsData));
    EXPECT_EQ(HCCL_STATISTICS_DATA, statisticsData);
}

TEST_F(DeviceHcclPersistenceUTest, TestProcessEntryWhenCreateTableFailedThenReturnError)
{
    Analysis::Domain::DeviceHcclPersistence per;
    Analysis::Domain::DeviceContext context;
    context.deviceContextInfo.deviceFilePath = DEVICE_DIR;
    MOCKER_CPP(&DBRunner::CreateTable).stubs().will(returnValue(false));
    ASSERT_EQ(Analysis::ANALYSIS_ERROR, per.Run(context));
    MOCKER_CPP(&DBRunner::CreateTable).reset();
}

TEST_F(DeviceHcclPersistenceUTest, TestProcessEntryWhenDataPointerIsNullThenReturnError)
{
    Analysis::Domain::DeviceHcclPersistence per;
    Analysis::Domain::DeviceContext context;
    Analysis::Infra::DataInventory& tempDataInventory = Analysis::Infra::DataInventory::GetInstance();
    tempDataInventory.Reset();
    // Required HCCL result pointers must still be present when persistence is executed.
    ASSERT_EQ(Analysis::ANALYSIS_ERROR, per.Run(context));
}

TEST_F(DeviceHcclPersistenceUTest, TestProcessEntryWhenAscendTaskEmptyAndHcclDataPresentThenReturnOK)
{
    Analysis::Domain::DeviceHcclPersistence per;
    Analysis::Domain::DeviceContext context;
    context.deviceContextInfo.deviceFilePath = DEVICE_DIR;
    ASSERT_TRUE(dataInventory_.Inject(std::make_shared<std::vector<TopDownTask>>()));
    ASSERT_EQ(Analysis::ANALYSIS_OK, per.Run(context));
    DBRunner dbRunner(DB_PATH);
    HcclOpDataFormat opData;
    ASSERT_TRUE(dbRunner.QueryData("SELECT * from HCCLOpSingleDevice", opData));
    EXPECT_EQ(HCCL_OP_DATA, opData);
}

TEST_F(DeviceHcclPersistenceUTest, TestProcessEntryWhenDataEmptyThenReturnOK)
{
    Analysis::Domain::DeviceHcclPersistence per;
    Analysis::Domain::DeviceContext context;
    Analysis::Infra::DataInventory& tempDataInventory = Analysis::Infra::DataInventory::GetInstance();
    tempDataInventory.Reset();

    std::vector<Analysis::Domain::DeviceHcclOp> hcclOp;
    std::shared_ptr<std::vector<Analysis::Domain::DeviceHcclOp>> opData;
    MAKE_SHARED0_NO_OPERATION(opData, std::vector<Analysis::Domain::DeviceHcclOp>, std::move(hcclOp));
    tempDataInventory.Inject(std::move(opData));

    std::vector<Analysis::Domain::DeviceHcclTask> hcclTask;
    std::shared_ptr<std::vector<Analysis::Domain::DeviceHcclTask>> hcclTaskData;
    MAKE_SHARED0_NO_OPERATION(hcclTaskData, std::vector<Analysis::Domain::DeviceHcclTask>, std::move(hcclTask));
    tempDataInventory.Inject(std::move(hcclTaskData));

    std::vector<Analysis::Domain::HcclStatistics> hcclStatistics;
    std::shared_ptr<std::vector<Analysis::Domain::HcclStatistics>> hcclStatisticsData;
    MAKE_SHARED0_NO_OPERATION(hcclStatisticsData, std::vector<Analysis::Domain::HcclStatistics>,
                              std::move(hcclStatistics));
    tempDataInventory.Inject(std::move(hcclStatisticsData));

    ASSERT_EQ(Analysis::ANALYSIS_OK, per.Run(context));
}

TEST_F(DeviceHcclPersistenceUTest, TestProcessEntryWhenKfcDataPresentThenSaveKfcTables)
{
    ASSERT_EQ(nullptr, dataInventory_.GetPtr<std::vector<TopDownTask>>());
    auto kfcTask = GenerateKfcTaskData();
    std::shared_ptr<std::vector<Analysis::Domain::KfcTaskRecord>> kfcTaskData;
    MAKE_SHARED0_NO_OPERATION(kfcTaskData, std::vector<Analysis::Domain::KfcTaskRecord>, std::move(kfcTask));
    dataInventory_.Inject(std::move(kfcTaskData));

    auto kfcOp = GenerateKfcOpData();
    std::shared_ptr<std::vector<Analysis::Domain::KfcOpRecord>> kfcOpData;
    MAKE_SHARED0_NO_OPERATION(kfcOpData, std::vector<Analysis::Domain::KfcOpRecord>, std::move(kfcOp));
    dataInventory_.Inject(std::move(kfcOpData));

    auto kfcReport = GenerateKfcOpReportData();
    std::shared_ptr<std::vector<Analysis::Domain::KfcOpStatistics>> kfcReportData;
    MAKE_SHARED0_NO_OPERATION(kfcReportData, std::vector<Analysis::Domain::KfcOpStatistics>, std::move(kfcReport));
    dataInventory_.Inject(std::move(kfcReportData));

    Analysis::Domain::DeviceHcclPersistence per;
    Analysis::Domain::DeviceContext context;
    MOCKER_CPP(&Analysis::Domain::DeviceContext::GetDeviceFilePath).stubs().will(returnValue(DEVICE_DIR));
    ASSERT_EQ(Analysis::ANALYSIS_OK, per.Run(context));
    MOCKER_CPP(&Analysis::Domain::DeviceContext::GetDeviceFilePath).reset();

    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED_NO_OPERATION(dbRunner, DBRunner, DB_PATH);
    ASSERT_NE(dbRunner, nullptr);

    KfcTaskDataFormat taskData;
    EXPECT_TRUE(dbRunner->QueryData("SELECT * from KfcTask", taskData));
    EXPECT_EQ(KFC_TASK_DATA, taskData);

    KfcOpDataFormat opData;
    EXPECT_TRUE(dbRunner->QueryData("SELECT * from KfcOP", opData));
    EXPECT_EQ(KFC_OP_DATA, opData);

    HcclStatisticsFormat reportData;
    EXPECT_TRUE(dbRunner->QueryData("SELECT * from KfcOpReport", reportData));
    EXPECT_EQ(KFC_OP_REPORT_DATA, reportData);
}

// P1：SaveKfcTaskData / SaveKfcOpData 落库成功后，应把「同一批行」以 KfcTaskRow / KfcOpRow
// 发布到数据中心（供 export 侧 CommunicationInfoProcessor 免去中间库 IO），
// 且样本条数与落库行数严格相等、落库行为不变。
// 说明：两个 Save 函数只在 .cpp 内定义、未在 device_hccl_persistence.h 声明（无法在测试 TU 里
// 通过头文件直接调用），这里复用本文件既有调用方式——走 public 入口 ProcessEntry，
// 其内部依次调用 SaveKfcTaskData / SaveKfcOpData。
TEST_F(DeviceHcclPersistenceUTest, KfcPersistencePublishesSamples)
{
    ASSERT_EQ(nullptr, dataInventory_.GetPtr<std::vector<TopDownTask>>());
    auto kfcTask = GenerateKfcTaskData();
    std::shared_ptr<std::vector<Analysis::Domain::KfcTaskRecord>> kfcTaskData;
    MAKE_SHARED0_NO_OPERATION(kfcTaskData, std::vector<Analysis::Domain::KfcTaskRecord>, std::move(kfcTask));
    ASSERT_TRUE(dataInventory_.Inject(std::move(kfcTaskData)));

    auto kfcOp = GenerateKfcOpData();
    std::shared_ptr<std::vector<Analysis::Domain::KfcOpRecord>> kfcOpData;
    MAKE_SHARED0_NO_OPERATION(kfcOpData, std::vector<Analysis::Domain::KfcOpRecord>, std::move(kfcOp));
    ASSERT_TRUE(dataInventory_.Inject(std::move(kfcOpData)));

    auto kfcReport = GenerateKfcOpReportData();
    std::shared_ptr<std::vector<Analysis::Domain::KfcOpStatistics>> kfcReportData;
    MAKE_SHARED0_NO_OPERATION(kfcReportData, std::vector<Analysis::Domain::KfcOpStatistics>, std::move(kfcReport));
    ASSERT_TRUE(dataInventory_.Inject(std::move(kfcReportData)));

    Analysis::Domain::DeviceHcclPersistence per;
    Analysis::Domain::DeviceContext context;
    // 未 Init 的 context 使用缺省键（INVALID_DEVICE_ID），与 SetUp 中 Inject 的键一致
    const uint16_t deviceId = context.GetDeviceId();
    MOCKER_CPP(&Analysis::Domain::DeviceContext::GetDeviceFilePath).stubs().will(returnValue(DEVICE_DIR));
    ASSERT_EQ(Analysis::ANALYSIS_OK, per.Run(context));
    MOCKER_CPP(&Analysis::Domain::DeviceContext::GetDeviceFilePath).reset();

    // 落库行数不变：与输入记录数一致（样本发布不改变落库行为，也不额外增删行）
    std::shared_ptr<DBRunner> dbRunner;
    MAKE_SHARED_NO_OPERATION(dbRunner, DBRunner, DB_PATH);
    ASSERT_NE(dbRunner, nullptr);
    KfcTaskDataFormat taskRows;
    ASSERT_TRUE(dbRunner->QueryData("SELECT * from KfcTask", taskRows));
    EXPECT_EQ(KFC_TASK_DATA, taskRows);
    KfcOpDataFormat opRows;
    ASSERT_TRUE(dbRunner->QueryData("SELECT * from KfcOP", opRows));
    EXPECT_EQ(KFC_OP_DATA, opRows);

    // 样本已发布：非空且条数与落库行数相等
    auto taskSamples = dataInventory_.GetPtr<std::vector<Analysis::Domain::KfcTaskRow>>(deviceId);
    ASSERT_TRUE(taskSamples != nullptr);
    ASSERT_FALSE(taskSamples->empty());
    EXPECT_EQ(taskSamples->size(), taskRows.size());
    EXPECT_EQ(taskSamples->size(), KFC_TASK_DATA.size());
    // 抽查字段与宽度：样本字段序 = 读方 SELECT 列序（hal_ai_task.h），source 逐行来自数据
    EXPECT_EQ((*taskSamples)[0].modelId, 4294967295u);
    EXPECT_EQ((*taskSamples)[0].hcclName, "KfcAllReduce");
    EXPECT_EQ((*taskSamples)[0].groupName, "group_kfc");
    EXPECT_EQ((*taskSamples)[0].planeId, 2);
    EXPECT_EQ((*taskSamples)[0].streamId, 8u);
    EXPECT_EQ((*taskSamples)[0].taskId, 300u);
    EXPECT_EQ((*taskSamples)[0].localRank, 1);
    EXPECT_EQ((*taskSamples)[0].remoteRank, 2);
    EXPECT_EQ((*taskSamples)[0].size, static_cast<uint64_t>(4096));
    EXPECT_EQ((*taskSamples)[0].contextId, 2u);
    EXPECT_EQ((*taskSamples)[0].batchId, 3u);
    EXPECT_EQ((*taskSamples)[0].notifyId, "100");
    EXPECT_EQ((*taskSamples)[0].opId, 42);
    EXPECT_EQ((*taskSamples)[0].isMaster, 1);
    EXPECT_EQ((*taskSamples)[0].iterId, 3u);
    EXPECT_EQ((*taskSamples)[0].source, 1);  // MC2
    EXPECT_DOUBLE_EQ((*taskSamples)[0].timestamp, 1500.0);
    EXPECT_DOUBLE_EQ((*taskSamples)[0].duration, 200.0);
    EXPECT_DOUBLE_EQ((*taskSamples)[0].bandwidth, 0.02);

    auto opSamples = dataInventory_.GetPtr<std::vector<Analysis::Domain::KfcOpRow>>(deviceId);
    ASSERT_TRUE(opSamples != nullptr);
    ASSERT_FALSE(opSamples->empty());
    EXPECT_EQ(opSamples->size(), opRows.size());
    EXPECT_EQ(opSamples->size(), KFC_OP_DATA.size());
    EXPECT_EQ((*opSamples)[0].connectionId, 1001);
    EXPECT_EQ((*opSamples)[0].opName, "hcom_kfc_allreduce");
    EXPECT_EQ((*opSamples)[0].relay, 0);
    EXPECT_EQ((*opSamples)[0].retry, 0);
    EXPECT_EQ((*opSamples)[0].dataType, "FP16");
    EXPECT_EQ((*opSamples)[0].algType, "HD");
    EXPECT_EQ((*opSamples)[0].count, static_cast<uint64_t>(6291456));
    EXPECT_EQ((*opSamples)[0].groupName, "group_kfc");
    EXPECT_EQ((*opSamples)[0].opType, "hcom_kfc_allreduce");
    EXPECT_EQ((*opSamples)[0].modelId, 4294967295u);
    EXPECT_EQ((*opSamples)[0].rankSize, 8);
    EXPECT_EQ((*opSamples)[0].iterId, 3u);
    EXPECT_EQ((*opSamples)[0].source, 1);  // MC2
    EXPECT_DOUBLE_EQ((*opSamples)[0].start, 1500.0);
    EXPECT_DOUBLE_EQ((*opSamples)[0].end, 1700.0);
}
