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

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/data_process/ai_task/dpu_processor.h"
#include "analysis/csrc/domain/data_process/data_processor.h"
#include "analysis/csrc/application/timeline/connection_id_pool.h"
#include "analysis/csrc/domain/services/association/calculator/hccl/include/kfc_calculator.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"
#include "reserve_mock_utils.h"

using namespace Analysis::Domain;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Application;
using namespace Analysis::Test;
using namespace Analysis::Common;

// hccl_calculator.h 带入了 Analysis::Infra::Context，与测试使用的环境 Context 重名，这里显式起别名区分
using EnvContext = Analysis::Domain::Environment::Context;

const std::string DPU_DIR = "./dpu_data";
const std::string PROF0 = File::PathJoin({DPU_DIR, "PROF_0"});
const std::string PROF1 = File::PathJoin({DPU_DIR, "PROF_1"});
const std::string PROF2 = File::PathJoin({DPU_DIR, "PROF_2"});
const std::string PROF3 = File::PathJoin({DPU_DIR, "PROF_3"});
const std::string TRACK_TABLE_NAME = "DPUTaskTrack";
const std::string HCCL_TRACK_TABLE_NAME = "DPUHcclTrack";
const std::set<std::string> PROF_PATHS = {PROF0, PROF1, PROF2, PROF3};

// dpu_device_id, thread_id, start_time, end_time, task_type, stream_id, task_id, kernel_name(op_name)
using Track =
    std::vector<std::tuple<uint16_t, uint32_t, uint64_t, uint64_t, std::string, uint16_t, uint32_t, std::string>>;
// npu_device_id, dpu_device_id, thread_id, start_time, end_time, op_name, group_name, group_name_id
// local_rank, remote_rank, rank_size, src_addr, dst_addr, data_size
// stream_id, task_id, aicpu_task_id, plane_id, op_type, data_type, link_type, transport_type
// rdma_type, role, ccl_tag, notify_id, work_flow_mode, stage
using HcclTrack =
    std::vector<std::tuple<uint16_t, uint16_t, uint32_t, uint64_t, uint64_t, std::string, std::string, std::string,
                           uint16_t, uint16_t, uint32_t, std::string, std::string, uint64_t, uint16_t, uint32_t,
                           uint32_t, uint16_t, std::string, std::string, std::string, std::string, std::string,
                           std::string, std::string, std::string, std::string, std::string>>;

const Track TRACK_DATA = {
    {0, 116, 65177262396323, 65177262397323, "KERNEL_AICORE", 1, 100, "Conv2D"},
    {0, 117, 65177262398000, 65177262399500, "KERNEL_AICORE", 2, 101, "MatMul"},
    {1, 118, 65177262400000, 65177262401200, "KERNEL_AICORE", 3, 102, "Relu"},
};

const HcclTrack HCCL_TRACK_DATA = {
    {0,
     0,
     116,
     65177264896891,
     65177264928192,
     "Dpu_Inline_Write",
     "hccl_group",
     "123456789",
     0,
     2,
     4,
     "1111",
     "2222",
     1024,
     1,
     200,
     300,
     0,
     "MAX",
     "FP32",
     "ROCE",
     "UB",
     "RESERVED",
     "DST",
     "123456",
     "0",
     "1",
     "0"},
    {0,
     1,
     117,
     65177264940493,
     65177264975485,
     "Dpu_Notify_Wait",
     "hccl_group",
     "123456789",
     0,
     2,
     4,
     "1111",
     "2222",
     2048,
     1,
     201,
     300,
     0,
     "MAX",
     "FP32",
     "ON_CHIP",
     "UB",
     "RESERVED",
     "DST",
     "123456",
     "0",
     "1",
     "0"},
};

class DPUProcessorUTest : public testing::Test
{
   protected:
    static void SetUpTestCase()
    {
        GlobalMockObject::verify();
        if (File::Check(DPU_DIR))
        {
            File::RemoveDir(DPU_DIR, 0);
        }
        EXPECT_TRUE(File::CreateDir(DPU_DIR));

        for (const auto& profPath : PROF_PATHS)
        {
            EXPECT_TRUE(File::CreateDir(profPath));
            EXPECT_TRUE(File::CreateDir(File::PathJoin({profPath, HOST})));
            if (profPath == PROF3)
            {
                EXPECT_TRUE(File::CreateDir(File::PathJoin({profPath, HOST, SQLITE})));
            }
            else
            {
                EXPECT_TRUE(CreateDPUDb(File::PathJoin({profPath, HOST, SQLITE})));
            }
        }
    }

    static bool CreateDPUDb(const std::string& sqlitePath)
    {
        EXPECT_TRUE(File::CreateDir(sqlitePath));
        std::shared_ptr<DPUDB> database;
        MAKE_SHARED0_RETURN_VALUE(database, DPUDB, false);
        std::shared_ptr<DBRunner> dbRunner;
        MAKE_SHARED_RETURN_VALUE(dbRunner, DBRunner, false, File::PathJoin({sqlitePath, database->GetDBName()}));
        EXPECT_TRUE(dbRunner->CreateTable(TRACK_TABLE_NAME, database->GetTableCols(TRACK_TABLE_NAME)));
        EXPECT_TRUE(dbRunner->InsertData(TRACK_TABLE_NAME, TRACK_DATA));

        EXPECT_TRUE(dbRunner->CreateTable(HCCL_TRACK_TABLE_NAME, database->GetTableCols(HCCL_TRACK_TABLE_NAME)));
        EXPECT_TRUE(dbRunner->InsertData(HCCL_TRACK_TABLE_NAME, HCCL_TRACK_DATA));
        return true;
    }

    static void TearDownTestCase()
    {
        EnvContext::GetInstance().Clear();
        EXPECT_TRUE(File::RemoveDir(DPU_DIR, 0));
        GlobalMockObject::verify();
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
            {"hostMonotonic", "651599377155020"},
        };
        MOCKER_CPP(&EnvContext::GetInfoByDeviceId).stubs().will(returnValue(record));
    }

    virtual void TearDown() { GlobalMockObject::verify(); }
};

void CheckDPUDataValid(const std::vector<DPUData>& checkData)
{
    size_t trackIndex = 0;
    size_t hcclIndex = 0;

    for (const auto& data : checkData)
    {
        if (!data.isHccl)
        {
            EXPECT_EQ(data.dpuDeviceId, std::get<0>(TRACK_DATA[trackIndex]));
            EXPECT_EQ(data.threadId, std::get<1>(TRACK_DATA[trackIndex]));
            EXPECT_EQ(data.taskType, std::get<4>(TRACK_DATA[trackIndex]));
            EXPECT_EQ(data.streamId, std::get<5>(TRACK_DATA[trackIndex]));
            EXPECT_EQ(data.taskId, std::get<6>(TRACK_DATA[trackIndex]));
            EXPECT_EQ(data.opName, std::get<7>(TRACK_DATA[trackIndex]));
            ++trackIndex;
        }
        else
        {
            EXPECT_EQ(data.npuDeviceId, std::get<0>(HCCL_TRACK_DATA[hcclIndex]));
            EXPECT_EQ(data.dpuDeviceId, std::get<1>(HCCL_TRACK_DATA[hcclIndex]));
            EXPECT_EQ(data.threadId, std::get<2>(HCCL_TRACK_DATA[hcclIndex]));
            EXPECT_EQ(data.opName, std::get<5>(HCCL_TRACK_DATA[hcclIndex]));
            EXPECT_EQ(data.groupName, std::get<6>(HCCL_TRACK_DATA[hcclIndex]));
            EXPECT_EQ(data.groupNameId, std::get<7>(HCCL_TRACK_DATA[hcclIndex]));
            EXPECT_EQ(data.localRank, std::get<8>(HCCL_TRACK_DATA[hcclIndex]));
            EXPECT_EQ(data.remoteRank, std::get<9>(HCCL_TRACK_DATA[hcclIndex]));
            EXPECT_EQ(data.rankSize, std::get<10>(HCCL_TRACK_DATA[hcclIndex]));
            EXPECT_EQ(data.dataSize, std::get<13>(HCCL_TRACK_DATA[hcclIndex]));
            EXPECT_EQ(data.streamId, std::get<14>(HCCL_TRACK_DATA[hcclIndex]));
            EXPECT_EQ(data.taskId, std::get<15>(HCCL_TRACK_DATA[hcclIndex]));
            EXPECT_EQ(data.aicpuTaskId, std::get<16>(HCCL_TRACK_DATA[hcclIndex]));
            EXPECT_EQ(data.planeId, std::get<17>(HCCL_TRACK_DATA[hcclIndex]));
            EXPECT_EQ(data.opType, std::get<18>(HCCL_TRACK_DATA[hcclIndex]));
            EXPECT_EQ(data.dataType, std::get<19>(HCCL_TRACK_DATA[hcclIndex]));
            EXPECT_EQ(data.linkType, std::get<20>(HCCL_TRACK_DATA[hcclIndex]));
            EXPECT_EQ(data.transportType, std::get<21>(HCCL_TRACK_DATA[hcclIndex]));
            EXPECT_EQ(data.rdmaType, std::get<22>(HCCL_TRACK_DATA[hcclIndex]));
            EXPECT_EQ(data.notifyId, std::get<25>(HCCL_TRACK_DATA[hcclIndex]));
            ++hcclIndex;
        }
    }

    EXPECT_EQ(trackIndex, TRACK_DATA.size());
    EXPECT_EQ(hcclIndex, HCCL_TRACK_DATA.size());
}

TEST_F(DPUProcessorUTest, TestRunShouldReturnTrueWhenProcessorRunSuccess)
{
    size_t index = 0;
    for (const auto& profPath : PROF_PATHS)
    {
        DataInventory& node = DataInventory::GetInstance();
        node.Reset();
        auto processor = DPUProcessor(profPath);
        EXPECT_TRUE(processor.Run(PROCESSOR_NAME_DPU));
        // 最后一份PROF3未生成db数据
        if (index + 1 < PROF_PATHS.size())
        {
            auto checkData = node.GetPtr<std::vector<DPUData>>();
            ASSERT_NE(checkData, nullptr);
            EXPECT_EQ(TRACK_DATA.size() + HCCL_TRACK_DATA.size(), checkData->size());
            CheckDPUDataValid(*checkData);
        }
        node.RemoveRestData({});
        ++index;
    }
}

TEST_F(DPUProcessorUTest, TestRunShouldReturnFalseWhenProcessorFail)
{
    auto processor = DPUProcessor(PROF0);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();

    MOCKER_CPP(&EnvContext::GetSyscntConversionParams).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_DPU));
    MOCKER_CPP(&EnvContext::GetSyscntConversionParams).reset();

    MOCKER_CPP(&EnvContext::GetSyscntConversionParams).stubs().will(returnValue(true));
    MOCKER_CPP(&EnvContext::GetProfTimeRecordInfo).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_DPU));
    MOCKER_CPP(&EnvContext::GetSyscntConversionParams).reset();
    MOCKER_CPP(&EnvContext::GetProfTimeRecordInfo).reset();

    MOCKER_CPP(&DataProcessor::SaveToDataInventory<DPUData>).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_DPU));
    MOCKER_CPP(&DataProcessor::SaveToDataInventory<DPUData>).reset();
}

TEST_F(DPUProcessorUTest, TestRunShouldReturnFalseWhenReserveFail)
{
    auto processor = DPUProcessor(PROF0);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    StubReserveFailureForVector<std::vector<DPUData>>();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_DPU));
    ResetReserveFailureForVector<std::vector<DPUData>>();
}

TEST_F(DPUProcessorUTest, TestLoadTrackDataShouldReturnEmptyWhenDBNotExist)
{
    auto processor = DPUProcessor(PROF3);
    DPUProcessor::TrackFormat trackData = processor.LoadTrackData();
    EXPECT_EQ(trackData.size(), 0);
}

TEST_F(DPUProcessorUTest, TestLoadHcclTrackDataShouldReturnEmptyWhenDBNotExist)
{
    auto processor = DPUProcessor(PROF3);
    DPUProcessor::HcclTrackFormat hcclTrackData = processor.LoadHcclTrackData();
    EXPECT_EQ(hcclTrackData.size(), 0);
}

TEST_F(DPUProcessorUTest, TestLoadTrackDataShouldGetTaskSize)
{
    auto processor = DPUProcessor(PROF0);
    DPUProcessor::TrackFormat trackData = processor.LoadTrackData();
    EXPECT_EQ(trackData.size(), TRACK_DATA.size());
}

TEST_F(DPUProcessorUTest, TestLoadHcclTrackDataShouldGetHcclSize)
{
    auto processor = DPUProcessor(PROF0);
    DPUProcessor::HcclTrackFormat hcclTrackData = processor.LoadHcclTrackData();
    EXPECT_EQ(hcclTrackData.size(), HCCL_TRACK_DATA.size());
}

TEST_F(DPUProcessorUTest, TestProcessWithEmptyData)
{
    auto processor = DPUProcessor(PROF3);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();

    MOCKER_CPP(&DPUProcessor::LoadTrackData).stubs().will(returnValue(DPUProcessor::TrackFormat{}));
    MOCKER_CPP(&DPUProcessor::LoadHcclTrackData).stubs().will(returnValue(DPUProcessor::HcclTrackFormat{}));

    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_DPU));

    MOCKER_CPP(&DPUProcessor::LoadTrackData).reset();
    MOCKER_CPP(&DPUProcessor::LoadHcclTrackData).reset();
}

namespace
{
// 中间库行 -> 数据中心交接结构体（列序与读方 SQL 一致），两类型都与落库行一一对应
std::vector<DpuTaskTrackRow> ToDpuTaskSamples()
{
    std::vector<DpuTaskTrackRow> samples;
    samples.reserve(TRACK_DATA.size());
    for (const auto& row : TRACK_DATA)
    {
        DpuTaskTrackRow sample;
        sample.dpuDeviceId = std::get<0>(row);
        sample.threadId = std::get<1>(row);
        sample.startTime = std::get<2>(row);
        sample.endTime = std::get<3>(row);
        sample.taskType = std::get<4>(row);
        sample.streamId = std::get<5>(row);
        sample.taskId = std::get<6>(row);
        sample.kernelName = std::get<7>(row);
        samples.emplace_back(std::move(sample));
    }
    return samples;
}

std::vector<DpuHcclTrackRow> ToDpuHcclTrackSamples()
{
    std::vector<DpuHcclTrackRow> samples;
    samples.reserve(HCCL_TRACK_DATA.size());
    for (const auto& row : HCCL_TRACK_DATA)
    {
        DpuHcclTrackRow sample;
        sample.npuDeviceId = std::get<0>(row);
        sample.dpuDeviceId = std::get<1>(row);
        sample.threadId = std::get<2>(row);
        sample.startTime = std::get<3>(row);
        sample.endTime = std::get<4>(row);
        sample.opName = std::get<5>(row);
        sample.groupName = std::get<6>(row);
        sample.groupNameId = std::get<7>(row);
        sample.localRank = std::get<8>(row);
        sample.remoteRank = std::get<9>(row);
        sample.rankSize = std::get<10>(row);
        sample.srcAddr = std::get<11>(row);
        sample.dstAddr = std::get<12>(row);
        sample.dataSize = std::get<13>(row);
        sample.streamId = std::get<14>(row);
        sample.taskId = std::get<15>(row);
        sample.aicpuTaskId = std::get<16>(row);
        sample.planeId = std::get<17>(row);
        sample.opType = std::get<18>(row);
        sample.dataType = std::get<19>(row);
        sample.linkType = std::get<20>(row);
        sample.transportType = std::get<21>(row);
        sample.rdmaType = std::get<22>(row);
        // 落库列序中 role、ccl_tag 之后才是 notify_id，读方按列名取第 25 个元素
        sample.notifyId = std::get<25>(row);
        samples.emplace_back(std::move(sample));
    }
    return samples;
}

// 造 DPU 连线索引依赖的数据中心内存：主流水任务 + is_master 的通信任务（HCCL）。
// aicpu 任务 -> op_id 的关系由两类数据 join 得到（与 Python HostToDevice.load_aicpu_op_index 同源）。
void InjectAicpuOpIdData(uint16_t deviceId, uint32_t aicpuTaskId, int64_t opId)
{
    DataInventory& inventory = DataInventory::GetInstance();
    std::vector<MasterStreamTaskData> masterTasks(1);
    masterTasks[0].streamId = 11;
    masterTasks[0].taskId = 22;
    masterTasks[0].batchId = 0;
    masterTasks[0].aicpuStreamId = 1;
    masterTasks[0].aicpuTaskId = aicpuTaskId;
    masterTasks[0].aicpuBatchId = 0;
    masterTasks[0].taskType = 0;
    auto masterData = std::make_shared<std::vector<MasterStreamTaskData>>(std::move(masterTasks));
    ASSERT_TRUE(inventory.Inject(std::move(masterData), deviceId));

    std::vector<DeviceHcclTask> hcclTasks(1);
    hcclTasks[0].opId = opId;
    hcclTasks[0].isMaster = 1;
    hcclTasks[0].streamId = 11;
    hcclTasks[0].taskId = 22;
    hcclTasks[0].batchId = 0;
    auto hcclData = std::make_shared<std::vector<DeviceHcclTask>>(std::move(hcclTasks));
    ASSERT_TRUE(inventory.Inject(std::move(hcclData), deviceId));
}

void AddMasterStreamTask(std::vector<MasterStreamTaskData>& masterTasks, uint32_t streamId, uint32_t taskId,
                         uint32_t aicpuTaskId)
{
    MasterStreamTaskData task;
    task.streamId = streamId;
    task.taskId = taskId;
    task.aicpuStreamId = 1;
    task.aicpuTaskId = aicpuTaskId;
    task.taskType = 0;
    masterTasks.push_back(task);
}

void AddHcclMasterTask(std::vector<DeviceHcclTask>& hcclTasks, uint32_t streamId, uint32_t taskId, int64_t opId)
{
    DeviceHcclTask task;
    task.streamId = streamId;
    task.taskId = taskId;
    task.opId = opId;
    task.isMaster = 1;
    hcclTasks.push_back(task);
}

void AddKfcMasterTask(std::vector<KfcTaskRecord>& kfcTasks, uint32_t streamId, uint32_t taskId, int64_t opId)
{
    KfcTaskRecord task;
    task.streamId = streamId;
    task.taskId = taskId;
    task.opId = opId;
    task.isMaster = 1;
    kfcTasks.push_back(task);
}

void CheckDpuDataEqual(const std::vector<DPUData>& expect, const std::vector<DPUData>& actual)
{
    ASSERT_EQ(expect.size(), actual.size());
    for (std::size_t i = 0; i < expect.size(); ++i)
    {
        SCOPED_TRACE(testing::Message() << "dpu index: " << i);
        EXPECT_EQ(expect[i].isHccl, actual[i].isHccl);
        EXPECT_EQ(expect[i].timestamp, actual[i].timestamp);
        EXPECT_EQ(expect[i].endTime, actual[i].endTime);
        EXPECT_EQ(expect[i].npuDeviceId, actual[i].npuDeviceId);
        EXPECT_EQ(expect[i].dpuDeviceId, actual[i].dpuDeviceId);
        EXPECT_EQ(expect[i].threadId, actual[i].threadId);
        EXPECT_EQ(expect[i].localRank, actual[i].localRank);
        EXPECT_EQ(expect[i].remoteRank, actual[i].remoteRank);
        EXPECT_EQ(expect[i].rankSize, actual[i].rankSize);
        EXPECT_EQ(expect[i].planeId, actual[i].planeId);
        EXPECT_EQ(expect[i].streamId, actual[i].streamId);
        EXPECT_EQ(expect[i].taskId, actual[i].taskId);
        EXPECT_EQ(expect[i].aicpuTaskId, actual[i].aicpuTaskId);
        EXPECT_EQ(expect[i].dataSize, actual[i].dataSize);
        EXPECT_EQ(expect[i].taskType, actual[i].taskType);
        EXPECT_EQ(expect[i].opName, actual[i].opName);
        EXPECT_EQ(expect[i].opType, actual[i].opType);
        EXPECT_EQ(expect[i].dataType, actual[i].dataType);
        EXPECT_EQ(expect[i].linkType, actual[i].linkType);
        EXPECT_EQ(expect[i].transportType, actual[i].transportType);
        EXPECT_EQ(expect[i].rdmaType, actual[i].rdmaType);
        EXPECT_EQ(expect[i].groupName, actual[i].groupName);
        EXPECT_EQ(expect[i].groupNameId, actual[i].groupNameId);
        EXPECT_EQ(expect[i].srcAddr, actual[i].srcAddr);
        EXPECT_EQ(expect[i].dstAddr, actual[i].dstAddr);
        EXPECT_EQ(expect[i].notifyId, actual[i].notifyId);
    }
}
}  // namespace

// P0：数据中心命中（GetAll 命中 HOST_ID，TaskTrack/HcclTrack 两类型）与中间库回退两条路径输出须逐字段一致
TEST_F(DPUProcessorUTest, InventoryHitMatchesDbPath)
{
    const std::string profPath = File::PathJoin({DPU_DIR, "PROF_inventory_hit"});
    const std::string hostPath = File::PathJoin({profPath, HOST});
    const std::string sqlitePath = File::PathJoin({hostPath, SQLITE});
    ASSERT_TRUE(File::CreateDir(profPath));
    ASSERT_TRUE(File::CreateDir(hostPath));
    // 内部会创建 sqlite 目录并写入 DPUTaskTrack / DPUHcclTrack 两张表
    ASSERT_TRUE(CreateDPUDb(sqlitePath));

    // 1) 中间库回退路径基线
    auto dbProcessor = DPUProcessor(profPath);
    DataInventory& dbInventory = DataInventory::GetInstance();
    dbInventory.Reset();
    ASSERT_TRUE(dbProcessor.Run(PROCESSOR_NAME_DPU));
    const auto dbData = dbInventory.GetPtr<std::vector<DPUData>>();
    ASSERT_NE(nullptr, dbData);
    // 先硬断言基线条数，避免「两条路径都为空」时比较失去意义
    ASSERT_EQ(TRACK_DATA.size() + HCCL_TRACK_DATA.size(), dbData->size());

    // 2) 数据中心命中路径：删掉中间库目录后注入与中间库完全同内容的样本（两类型都注入）
    ASSERT_TRUE(File::RemoveDir(sqlitePath, 0));
    ASSERT_FALSE(File::Exist(File::PathJoin({sqlitePath, "dpu.db"})));
    auto trackSamples = std::make_shared<std::vector<DpuTaskTrackRow>>(ToDpuTaskSamples());
    auto hcclTrackSamples = std::make_shared<std::vector<DpuHcclTrackRow>>(ToDpuHcclTrackSamples());
    DataInventory& dcInventory = DataInventory::GetInstance();
    dcInventory.Reset();
    ASSERT_TRUE(dcInventory.Inject(std::move(trackSamples), HOST_ID));
    ASSERT_TRUE(dcInventory.Inject(std::move(hcclTrackSamples), HOST_ID));
    auto dcProcessor = DPUProcessor(profPath);
    ASSERT_TRUE(dcProcessor.Run(PROCESSOR_NAME_DPU));
    const auto dcData = dcInventory.GetPtr<std::vector<DPUData>>();
    ASSERT_NE(nullptr, dcData);

    CheckDpuDataEqual(*dbData, *dcData);
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}

// P1：注入命中后即使中间库文件不存在，Run 仍应成功且输出非空（证明没有依赖 DB）
TEST_F(DPUProcessorUTest, InventoryHitOmitsDbRead)
{
    const std::string profPath = File::PathJoin({DPU_DIR, "PROF_inventory_hit_no_db"});
    ASSERT_TRUE(File::CreateDir(profPath));
    // 故意不建 host/sqlite/dpu.db
    const std::string dbPath = File::PathJoin({profPath, HOST, SQLITE, "dpu.db"});
    ASSERT_FALSE(File::Exist(dbPath));

    auto trackSamples = std::make_shared<std::vector<DpuTaskTrackRow>>(ToDpuTaskSamples());
    auto hcclTrackSamples = std::make_shared<std::vector<DpuHcclTrackRow>>(ToDpuHcclTrackSamples());
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(inventory.Inject(std::move(trackSamples), HOST_ID));
    ASSERT_TRUE(inventory.Inject(std::move(hcclTrackSamples), HOST_ID));

    auto processor = DPUProcessor(profPath);
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_DPU));
    const auto res = inventory.GetPtr<std::vector<DPUData>>();
    ASSERT_NE(nullptr, res);
    EXPECT_EQ(TRACK_DATA.size() + HCCL_TRACK_DATA.size(), res->size());
    EXPECT_TRUE(File::RemoveDir(profPath, 0));
}

// DPU 与通信小算子连线：host 侧用 (aicpu 任务, notify id) 出现次数作为 countId，
// 与 device 侧的 iter_id 对齐；同一 aicpu 任务多次执行时计数依次递增。
TEST_F(DPUProcessorUTest, TestRunShouldFillFlowIdByExecutionCount)
{
    auto processor = DPUProcessor(PROF0);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();

    // 数据中心路径注入 DPU HCCL 行；notify_id 需落在约定区间 (0xFFFF, 0xFFFFFFFF] 内才会连线
    auto hcclTrackSamples = std::make_shared<std::vector<DpuHcclTrackRow>>(ToDpuHcclTrackSamples());
    for (auto& sample : *hcclTrackSamples)
    {
        sample.notifyId = "123456";
    }
    ASSERT_TRUE(dataInventory.Inject(std::move(hcclTrackSamples), HOST_ID));

    // 数据中心注入 aicpu 任务 -> op_id 关系：aicpu 任务 300 属于算子 5000
    InjectAicpuOpIdData(0, 300, 5000);

    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_DPU));
    auto dpuData = dataInventory.GetPtr<std::vector<DPUData>>();
    ASSERT_NE(dpuData, nullptr);
    std::map<std::string, uint32_t> countId;
    for (const auto& data : *dpuData)
    {
        if (!data.isHccl)
        {
            EXPECT_TRUE(data.flowId.empty());
            continue;
        }
        if (!ConnectionIdPool::IsDpuNotifyIdInRange(data.notifyId) || data.aicpuTaskId != 300)
        {
            // 不在区间内或关系表里没有该 aicpu 任务，不设置连线
            EXPECT_TRUE(data.flowId.empty());
            continue;
        }
        // 同一 (aicpu 任务, notify id) 的出现次数即连线序号
        const uint32_t current = ++countId[std::to_string(data.aicpuTaskId) + "-" + data.notifyId];
        EXPECT_EQ(ConnectionIdPool::GetConnectionId(ConnectionCategory::DPU_HCCL, 5000, current, data.notifyId), data.flowId);
    }
    EXPECT_EQ(2U, countId["300-123456"]);
    dataInventory.RemoveRestData({});
}

TEST_F(DPUProcessorUTest, TestRunShouldNotFillFlowIdWithoutAicpuData)
{
    auto processor = DPUProcessor(PROF0);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();

    auto hcclTrackSamples = std::make_shared<std::vector<DpuHcclTrackRow>>(ToDpuHcclTrackSamples());
    for (auto& sample : *hcclTrackSamples)
    {
        sample.notifyId = "123456";
    }
    ASSERT_TRUE(dataInventory.Inject(std::move(hcclTrackSamples), HOST_ID));

    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_DPU));
    auto dpuData = dataInventory.GetPtr<std::vector<DPUData>>();
    ASSERT_NE(dpuData, nullptr);
    // 缺少 aicpu 任务与 op_id 的关系时，不设置连线
    for (const auto& data : *dpuData)
    {
        EXPECT_TRUE(data.flowId.empty());
    }
    dataInventory.RemoveRestData({});
}

// 多设备场景：aicpu 任务 -> op_id 关系按设备分别存放，DPU 连线要取该行 npuDeviceId 对应设备的关系，
// 且执行次数按 (device, aicpu 任务, notifyId) 分别从 1 计数。
TEST_F(DPUProcessorUTest, TestRunShouldFillFlowIdPerDevice)
{
    auto processor = DPUProcessor(PROF0);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();

    auto hcclTrackSamples = std::make_shared<std::vector<DpuHcclTrackRow>>(ToDpuHcclTrackSamples());
    for (auto& sample : *hcclTrackSamples)
    {
        sample.notifyId = "123456";
    }
    // 复制一组 npuDeviceId=1 的 DPU HCCL 行（aicpuTaskId 与 device 0 相同，验证不串设备）
    std::vector<DpuHcclTrackRow> extraRows;
    for (const auto& sample : *hcclTrackSamples)
    {
        DpuHcclTrackRow row = sample;
        row.npuDeviceId = 1;
        row.startTime += 1000;
        extraRows.push_back(row);
    }
    hcclTrackSamples->insert(hcclTrackSamples->end(), extraRows.begin(), extraRows.end());
    ASSERT_TRUE(dataInventory.Inject(std::move(hcclTrackSamples), HOST_ID));

    InjectAicpuOpIdData(0, 300, 5000);
    InjectAicpuOpIdData(1, 300, 6000);

    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_DPU));
    auto dpuData = dataInventory.GetPtr<std::vector<DPUData>>();
    ASSERT_NE(dpuData, nullptr);
    std::map<std::string, uint32_t> countId;
    for (const auto& data : *dpuData)
    {
        if (!data.isHccl || !ConnectionIdPool::IsDpuNotifyIdInRange(data.notifyId) || data.aicpuTaskId != 300)
        {
            EXPECT_TRUE(data.flowId.empty());
            continue;
        }
        const int64_t opId = data.npuDeviceId == 1 ? 6000 : 5000;
        const std::string key =
            std::to_string(data.npuDeviceId) + "-" + std::to_string(data.aicpuTaskId) + "-" + data.notifyId;
        const uint32_t current = ++countId[key];
        EXPECT_EQ(ConnectionIdPool::GetConnectionId(ConnectionCategory::DPU_HCCL, opId, current, data.notifyId), data.flowId);
    }
    EXPECT_EQ(2U, countId["0-300-123456"]);
    EXPECT_EQ(2U, countId["1-300-123456"]);
    dataInventory.RemoveRestData({});
}

// is_master 行来自 KFC 侧（KfcTask）时，同样要能建立 aicpu 任务 -> op_id 关系
TEST_F(DPUProcessorUTest, TestRunShouldFillFlowIdFromKfcTask)
{
    auto processor = DPUProcessor(PROF0);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();

    auto hcclTrackSamples = std::make_shared<std::vector<DpuHcclTrackRow>>(ToDpuHcclTrackSamples());
    for (auto& sample : *hcclTrackSamples)
    {
        sample.notifyId = "123456";
    }
    ASSERT_TRUE(dataInventory.Inject(std::move(hcclTrackSamples), HOST_ID));

    std::vector<MasterStreamTaskData> masterTasks;
    AddMasterStreamTask(masterTasks, 11, 22, 300);
    ASSERT_TRUE(dataInventory.Inject(std::make_shared<std::vector<MasterStreamTaskData>>(masterTasks), 0));
    std::vector<KfcTaskRecord> kfcTasks;
    AddKfcMasterTask(kfcTasks, 11, 22, 6000);
    ASSERT_TRUE(dataInventory.Inject(std::make_shared<std::vector<KfcTaskRecord>>(kfcTasks), 0));

    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_DPU));
    auto dpuData = dataInventory.GetPtr<std::vector<DPUData>>();
    ASSERT_NE(dpuData, nullptr);
    std::map<std::string, uint32_t> countId;
    for (const auto& data : *dpuData)
    {
        if (!data.isHccl || !ConnectionIdPool::IsDpuNotifyIdInRange(data.notifyId) || data.aicpuTaskId != 300)
        {
            EXPECT_TRUE(data.flowId.empty());
            continue;
        }
        const uint32_t current = ++countId[data.notifyId];
        EXPECT_EQ(ConnectionIdPool::GetConnectionId(ConnectionCategory::DPU_HCCL, 6000, current, data.notifyId), data.flowId);
    }
    EXPECT_EQ(2U, countId["123456"]);
    dataInventory.RemoveRestData({});
}

// 同一 aicpu 任务关联多个 op 时取最小的 op_id（对齐 Python 侧 sorted(op_ids)[0]）
TEST_F(DPUProcessorUTest, TestRunShouldUseSmallestOpIdWhenAicpuTaskHasMultipleOps)
{
    auto processor = DPUProcessor(PROF0);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();

    auto hcclTrackSamples = std::make_shared<std::vector<DpuHcclTrackRow>>(ToDpuHcclTrackSamples());
    for (auto& sample : *hcclTrackSamples)
    {
        sample.notifyId = "123456";
    }
    ASSERT_TRUE(dataInventory.Inject(std::move(hcclTrackSamples), HOST_ID));

    std::vector<MasterStreamTaskData> masterTasks;
    AddMasterStreamTask(masterTasks, 11, 22, 300);
    AddMasterStreamTask(masterTasks, 12, 23, 300);
    ASSERT_TRUE(dataInventory.Inject(std::make_shared<std::vector<MasterStreamTaskData>>(masterTasks), 0));
    std::vector<DeviceHcclTask> hcclTasks;
    AddHcclMasterTask(hcclTasks, 11, 22, 5000);
    AddHcclMasterTask(hcclTasks, 12, 23, 4999);
    ASSERT_TRUE(dataInventory.Inject(std::make_shared<std::vector<DeviceHcclTask>>(hcclTasks), 0));

    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_DPU));
    auto dpuData = dataInventory.GetPtr<std::vector<DPUData>>();
    ASSERT_NE(dpuData, nullptr);
    std::vector<std::string> flowIds;
    for (const auto& data : *dpuData)
    {
        if (!data.flowId.empty())
        {
            flowIds.push_back(data.flowId);
        }
    }
    std::sort(flowIds.begin(), flowIds.end());
    EXPECT_EQ((std::vector<std::string>{"4999-1-123456", "4999-2-123456"}), flowIds);
    dataInventory.RemoveRestData({});
}
