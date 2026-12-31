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
#include "analysis/csrc/domain/data_process/system/sys_io_processor.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"
#include "reserve_mock_utils.h"

#include <memory>

using namespace Analysis::Domain;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Common;
// device_id, replayid, timestamp, bandwidth, rxpacket, rxbyte, rxpackets, rxbytes, rxerrors, rxdropped,
// txpacket, txbyte, txpackets, txbytes, txerrors, txdropped, funcid
using SysIODataFormat =
    std::vector<std::tuple<uint16_t, uint16_t, double, uint32_t, double, double, uint32_t, uint32_t, uint32_t, uint32_t,
                           double, double, uint32_t, uint32_t, uint32_t, uint32_t, uint16_t>>;

using SysIOReportDataFormat =
    std::vector<std::tuple<uint16_t, double, double, double, double, double, double, double, double, double, double,
                           uint16_t>>;

using SysIOReceiveSendFormat =
    std::vector<std::tuple<uint16_t, double, double, double, double, double, double, double, double, double, uint16_t>>;

namespace
{
const std::string SYS_IO_DIR = "./sys_io";
const std::string PROF_DIR = File::PathJoin({SYS_IO_DIR, "PROF_0"});

const SysIODataFormat SYS_IO_DATA = {{0, 0, 236328380142660, 200000, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
                                     {0, 0, 236328388200700, 200000, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
                                     {0, 0, 236328400152980, 200000, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
                                     {0, 0, 236328408182900, 200000, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
                                     {0, 0, 236328420031060, 200000, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}};

const SysIOReportDataFormat SYS_IO_REPORT_DATA = {
    {2, 50839867980.0, 200000.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0}};

const SysIOReceiveSendFormat SYS_IO_RECEIVE_SEND = {{2, 71735332046900, 0, 0, 0, 0, 0, 0, 0, 0, 0},
                                                    {2, 71735344028140, 0, 0, 0, 0, 0, 0, 0, 0, 0},
                                                    {2, 71735352036920, 0, 0, 0, 0, 0, 0, 0, 0, 0},
                                                    {2, 71735364160360, 0, 0, 0, 0, 0, 0, 0, 0, 0},
                                                    {2, 71735372066700, 0, 0, 0, 0, 0, 0, 0, 0, 0}};
}  // namespace

class SysIOProcessorUTest : public testing::Test
{
   protected:
    static void SetUpTestCase()
    {
        GlobalMockObject::verify();
        EXPECT_TRUE(File::CreateDir(SYS_IO_DIR));
        EXPECT_TRUE(File::CreateDir(PROF_DIR));
        EXPECT_TRUE(File::CreateDir(File::PathJoin({PROF_DIR, DEVICE_PREFIX + "0"})));
        EXPECT_TRUE(CreateSysIODB(File::PathJoin({PROF_DIR, DEVICE_PREFIX + "0", SQLITE})));
        nlohmann::json record = {
            {"startCollectionTimeBegin", "1701069323851824"},
            {"endCollectionTimeEnd", "1701069338041681"},
            {"startClockMonotonicRaw", "36470610791630"},
            {"hostMonotonic", "36471130547330"},
            {"devMonotonic", "36471130547330"},
            {"CPU", {{{"Frequency", "100.000000"}}}},
        };
        MOCKER_CPP(&Context::GetInfoByDeviceId).stubs().will(returnValue(record));
    }

    static bool CreateSysIODB(const std::string &sqlitePath)
    {
        EXPECT_TRUE(File::CreateDir(sqlitePath));

        std::shared_ptr<NicDB> nicDb;
        MAKE_SHARED0_RETURN_VALUE(nicDb, NicDB, false);
        std::shared_ptr<DBRunner> nicDbRunner;
        MAKE_SHARED_RETURN_VALUE(nicDbRunner, DBRunner, false, File::PathJoin({sqlitePath, nicDb->GetDBName()}));
        EXPECT_TRUE(nicDbRunner->CreateTable("NicOriginalData", nicDb->GetTableCols("NicOriginalData")));
        EXPECT_TRUE(nicDbRunner->InsertData("NicOriginalData", SYS_IO_DATA));
        EXPECT_TRUE(nicDbRunner->CreateTable("NicReportData", nicDb->GetTableCols("NicReportData")));
        EXPECT_TRUE(nicDbRunner->InsertData("NicReportData", SYS_IO_REPORT_DATA));

        std::shared_ptr<NicReceiveSendDB> nicReceiveSendDb;
        MAKE_SHARED0_RETURN_VALUE(nicReceiveSendDb, NicReceiveSendDB, false);
        std::shared_ptr<DBRunner> nicReceiveSendDbRunner;
        MAKE_SHARED_RETURN_VALUE(nicReceiveSendDbRunner, DBRunner, false,
                                 File::PathJoin({sqlitePath, nicReceiveSendDb->GetDBName()}));
        EXPECT_TRUE(
            nicReceiveSendDbRunner->CreateTable("NicReceiveSend", nicReceiveSendDb->GetTableCols("NicReceiveSend")));
        EXPECT_TRUE(nicReceiveSendDbRunner->InsertData("NicReceiveSend", SYS_IO_RECEIVE_SEND));

        std::shared_ptr<RoceDB> roceDb;
        MAKE_SHARED0_RETURN_VALUE(roceDb, RoceDB, false);
        std::shared_ptr<DBRunner> roceDbRunner;
        MAKE_SHARED_RETURN_VALUE(roceDbRunner, DBRunner, false, File::PathJoin({sqlitePath, roceDb->GetDBName()}));
        EXPECT_TRUE(roceDbRunner->CreateTable("RoceOriginalData", roceDb->GetTableCols("RoceOriginalData")));
        EXPECT_TRUE(roceDbRunner->InsertData("RoceOriginalData", SYS_IO_DATA));
        EXPECT_TRUE(roceDbRunner->CreateTable("RoceReportData", roceDb->GetTableCols("RoceReportData")));
        EXPECT_TRUE(roceDbRunner->InsertData("RoceReportData", SYS_IO_REPORT_DATA));

        std::shared_ptr<RoceReceiveSendDB> roceReceiveSendDb;
        MAKE_SHARED0_RETURN_VALUE(roceReceiveSendDb, RoceReceiveSendDB, false);
        std::shared_ptr<DBRunner> roceReceiveSendDbRunner;
        MAKE_SHARED_RETURN_VALUE(roceReceiveSendDbRunner, DBRunner, false,
                                 File::PathJoin({sqlitePath, roceReceiveSendDb->GetDBName()}));
        EXPECT_TRUE(roceReceiveSendDbRunner->CreateTable("RoceReceiveSend",
                                                         roceReceiveSendDb->GetTableCols("RoceReceiveSend")));
        EXPECT_TRUE(roceReceiveSendDbRunner->InsertData("RoceReceiveSend", SYS_IO_RECEIVE_SEND));
        return true;
    }

    static void TearDownTestCase()
    {
        EXPECT_TRUE(File::RemoveDir(SYS_IO_DIR, 0));
        GlobalMockObject::verify();
    }
};

TEST_F(SysIOProcessorUTest, TestNicRunShouldConsumeInventoryRowsBeforeDb)
{
    DataInventory::GetInstance().Reset();
    auto handoff = std::make_shared<SysIoPersistenceData>();
    handoff->nicProcessed = true;
    SysIoOriginalRow original;
    original.timestamp = 236328380142660ULL;
    original.bandwidth = 200000;
    handoff->nicOriginal.push_back(original);
    SysIoReportRow report;
    report.duration = 1000.0;
    report.bandwidth = 200000.0;
    handoff->nicReport.push_back(report);
    ASSERT_TRUE(DataInventory::GetInstance().Inject(std::move(handoff), 0));

    auto processor = NicProcessor(PROF_DIR);
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_NIC));

    auto nicData = DataInventory::GetInstance().GetPtr<std::vector<NicOriginalData>>();
    ASSERT_NE(nicData, nullptr);
    ASSERT_FALSE(nicData->empty());
    ASSERT_FALSE(nicData->front().sysIOOriginalData.empty());
    EXPECT_EQ(200000ULL * 1000000ULL, nicData->front().sysIOOriginalData.front().bandwidth);
    EXPECT_EQ(nullptr, DataInventory::GetInstance().GetPtr<std::vector<NicReportData>>());
}

TEST_F(SysIOProcessorUTest, TestNicReportRunShouldConsumeInventoryRowsBeforeDb)
{
    DataInventory::GetInstance().Reset();
    auto handoff = std::make_shared<SysIoPersistenceData>();
    handoff->nicProcessed = true;
    SysIoReportRow report;
    report.duration = 1000.0;
    report.bandwidth = 200000.0;
    report.rxBandwidthEfficiency = 12.5;
    report.txBandwidthEfficiency = 25.5;
    report.rxPacketRate = 1000.0;
    report.funcId = 3;
    handoff->nicReport.push_back(report);
    ASSERT_TRUE(DataInventory::GetInstance().Inject(std::move(handoff), 0));

    auto processor = NicReportProcessor(PROF_DIR);
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_NIC_REPORT));

    auto reportData = DataInventory::GetInstance().GetPtr<std::vector<NicReportData>>();
    ASSERT_NE(reportData, nullptr);
    ASSERT_FALSE(reportData->empty());
    ASSERT_FALSE(reportData->front().sysIOReportData.empty());
    const auto &row = reportData->front().sysIOReportData.front();
    EXPECT_EQ(0, row.deviceId);
    EXPECT_EQ(3, row.funcId);
    EXPECT_DOUBLE_EQ(200000.0, row.bandwidth);
    EXPECT_DOUBLE_EQ(12.5, row.rxBandwidthEfficiency);
    EXPECT_DOUBLE_EQ(25.5, row.txBandwidthEfficiency);
    EXPECT_DOUBLE_EQ(1000.0, row.rxPacketRate);
    EXPECT_EQ(nullptr, DataInventory::GetInstance().GetPtr<std::vector<NicOriginalData>>());
}

TEST_F(SysIOProcessorUTest, TestNicReportRunShouldPreferZeroMetricInventoryRows)
{
    DataInventory::GetInstance().Reset();
    auto handoff = std::make_shared<SysIoPersistenceData>();
    handoff->nicProcessed = true;
    SysIoReportRow report;
    report.duration = 1000.0;
    report.bandwidth = 200000.0;
    report.funcId = 5;
    handoff->nicReport.push_back(report);
    ASSERT_TRUE(DataInventory::GetInstance().Inject(std::move(handoff), 0));

    auto processor = NicReportProcessor(PROF_DIR);
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_NIC_REPORT));

    auto reportData = DataInventory::GetInstance().GetPtr<std::vector<NicReportData>>();
    ASSERT_NE(reportData, nullptr);
    ASSERT_FALSE(reportData->empty());
    ASSERT_EQ(1U, reportData->front().sysIOReportData.size());
    const auto &row = reportData->front().sysIOReportData.front();
    EXPECT_EQ(5, row.funcId);
    EXPECT_DOUBLE_EQ(0.0, row.rxBandwidthEfficiency);
    EXPECT_DOUBLE_EQ(0.0, row.rxPacketRate);
    EXPECT_DOUBLE_EQ(0.0, row.rxErrorRate);
    EXPECT_DOUBLE_EQ(0.0, row.rxDroppedRate);
    EXPECT_DOUBLE_EQ(0.0, row.txBandwidthEfficiency);
    EXPECT_DOUBLE_EQ(0.0, row.txPacketRate);
    EXPECT_DOUBLE_EQ(0.0, row.txErrorRate);
    EXPECT_DOUBLE_EQ(0.0, row.txDroppedRate);
}

TEST_F(SysIOProcessorUTest, TestNicRunShouldNotFallbackToDbWhenProcessedOriginalIsEmpty)
{
    DataInventory::GetInstance().Reset();
    auto handoff = std::make_shared<SysIoPersistenceData>();
    handoff->nicProcessed = true;
    ASSERT_TRUE(DataInventory::GetInstance().Inject(std::move(handoff), 0));

    auto processor = NicProcessor(PROF_DIR);
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_NIC));

    EXPECT_EQ(nullptr, DataInventory::GetInstance().GetPtr<std::vector<NicOriginalData>>());
}

TEST_F(SysIOProcessorUTest, TestNicReportRunShouldNotFallbackToDbWhenProcessedReportIsEmpty)
{
    DataInventory::GetInstance().Reset();
    auto handoff = std::make_shared<SysIoPersistenceData>();
    handoff->nicProcessed = true;
    ASSERT_TRUE(DataInventory::GetInstance().Inject(std::move(handoff), 0));

    auto processor = NicReportProcessor(PROF_DIR);
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_NIC_REPORT));

    EXPECT_EQ(nullptr, DataInventory::GetInstance().GetPtr<std::vector<NicReportData>>());
}

TEST_F(SysIOProcessorUTest, TestNicTimelineRunShouldNotFallbackToDbWhenProcessedReceiveIsEmpty)
{
    DataInventory::GetInstance().Reset();
    auto handoff = std::make_shared<SysIoPersistenceData>();
    handoff->nicProcessed = true;
    ASSERT_TRUE(DataInventory::GetInstance().Inject(std::move(handoff), 0));

    auto processor = NicTimelineProcessor(PROF_DIR);
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_NIC_TIMELINE));

    EXPECT_EQ(nullptr, DataInventory::GetInstance().GetPtr<std::vector<NicReceiveSendData>>());
}

TEST_F(SysIOProcessorUTest, TestNicRunShouldReturnTrueWhenProcessorRunSuccess)
{
    DataInventory::GetInstance().Reset();
    auto processor = NicProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_NIC));
    // 通信类带宽按 1000 换算：原始 200000 MB/s -> 200000 * 10^6 = 2e11 B/s
    auto nicData = dataInventory.GetPtr<std::vector<NicOriginalData>>();
    ASSERT_NE(nicData, nullptr);
    ASSERT_FALSE(nicData->empty());
    ASSERT_FALSE(nicData->front().sysIOOriginalData.empty());
    EXPECT_EQ(200000ULL * 1000000ULL, nicData->front().sysIOOriginalData.front().bandwidth);
    EXPECT_EQ(nullptr, dataInventory.GetPtr<std::vector<NicReportData>>());
}

TEST_F(SysIOProcessorUTest, TestNicTimelineRunShouldConsumeInventoryRowsBeforeDb)
{
    DataInventory::GetInstance().Reset();
    auto handoff = std::make_shared<SysIoPersistenceData>();
    handoff->nicProcessed = true;
    SysIoReceiveSendRow row;
    row.timestamp = 236328380142660ULL;
    row.rxBandwidthEfficiency = 1.0;
    row.funcId = 0;
    handoff->nicReceive.push_back(row);
    ASSERT_TRUE(DataInventory::GetInstance().Inject(std::move(handoff), 0));

    auto processor = NicTimelineProcessor(PROF_DIR);
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_NIC_TIMELINE));

    auto data = DataInventory::GetInstance().GetPtr<std::vector<NicReceiveSendData>>();
    ASSERT_NE(data, nullptr);
    ASSERT_FALSE(data->empty());
    ASSERT_FALSE(data->front().sysIOReceiveSendData.empty());
    EXPECT_DOUBLE_EQ(1.0, data->front().sysIOReceiveSendData.front().rxBandwidthEfficiency);
}

TEST_F(SysIOProcessorUTest, TestRoceRunShouldReturnTrueWhenProcessorRunSuccess)
{
    DataInventory::GetInstance().Reset();
    auto processor = RoCEProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_ROCE));
    EXPECT_NE(nullptr, dataInventory.GetPtr<std::vector<RoceOriginalData>>());
    EXPECT_EQ(nullptr, dataInventory.GetPtr<std::vector<RoceReportData>>());
}

TEST_F(SysIOProcessorUTest, TestNicTimelineRunShouldReturnTrueWhenProcessorRunSuccess)
{
    DataInventory::GetInstance().Reset();
    auto processor = NicTimelineProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_NIC_TIMELINE));
}

TEST_F(SysIOProcessorUTest, TestRoceTimelineRunShouldReturnTrueWhenProcessorRunSuccess)
{
    DataInventory::GetInstance().Reset();
    auto processor = RoCETimelineProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_ROCE_TIMELINE));
}

TEST_F(SysIOProcessorUTest, TestRunShouldReturnFalseWhenSysIOProcessorFail)
{
    DataInventory::GetInstance().Reset();
    auto processor = NicProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    // 获取host侧的时间信息失败
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NIC));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();
    // 获取deviceID失败，返回HOST_ID（64）
    MOCKER_CPP(&GetDeviceIdByDevicePath).stubs().will(returnValue(static_cast<uint16_t>(HOST_ID)));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NIC));
    MOCKER_CPP(&GetDeviceIdByDevicePath).reset();
    // 创建dbRunner的shared_ptr失败
    MOCKER_CPP(&DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NIC));
    MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();
    // NicOriginalData表不存在
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).stubs().will(returnValue(CHECK_FAILED));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NIC));
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).reset();
    // NicReportData表不存在
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).stubs().will(returnValue(CHECK_FAILED));
    auto reportProcessor = NicReportProcessor(PROF_DIR);
    EXPECT_FALSE(reportProcessor.Run(PROCESSOR_NAME_NIC_REPORT));
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).reset();
}

TEST_F(SysIOProcessorUTest, TestProcessDataShouldReturnEmptyVectorWhenSysIOProcessorFail)
{
    DataInventory::GetInstance().Reset();
    auto processor = NicProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    // 时间相关信息不存在
    MOCKER_CPP(&Context::GetClockMonotonicRaw).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NIC));
    MOCKER_CPP(&Context::GetClockMonotonicRaw).reset();
    // LoadData failed
    MOCKER_CPP(&OriSysIOData::empty).stubs().will(returnValue(true));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NIC));
    MOCKER_CPP(&OriSysIOData::empty).reset();
    // Reserve failed
    Analysis::Test::StubReserveFailureForVector<std::vector<SysIOOriginalData>>();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NIC));
    Analysis::Test::ResetReserveFailureForVector<std::vector<SysIOOriginalData>>();
}

TEST_F(SysIOProcessorUTest, TestProcessSummaryDataShouldReturnEmptyVectorWhenQueryDataFailed)
{
    DataInventory::GetInstance().Reset();
    auto processor = NicReportProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    // 取到的数据为空
    MOCKER_CPP(&OriSysIOReportData::empty).stubs().will(returnValue(true));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NIC_REPORT));
    MOCKER_CPP(&OriSysIOReportData::empty).reset();
}

TEST_F(SysIOProcessorUTest, TestRunShouldReturnFalseWhenSysIOTimelineProcessorFail)
{
    DataInventory::GetInstance().Reset();
    auto processor = NicTimelineProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    // 获取host侧的时间信息失败
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NIC_TIMELINE));
    MOCKER_CPP(&Context::GetProfTimeRecordInfo).reset();
    // 获取Monotonic信息失败
    MOCKER_CPP(&Context::GetClockMonotonicRaw).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NIC_TIMELINE));
    MOCKER_CPP(&Context::GetClockMonotonicRaw).reset();
    // 获取deviceID失败，返回HOST_ID（64）
    MOCKER_CPP(&GetDeviceIdByDevicePath).stubs().will(returnValue(static_cast<uint16_t>(HOST_ID)));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NIC_TIMELINE));
    MOCKER_CPP(&GetDeviceIdByDevicePath).reset();
    // 创建dbRunner的shared_ptr失败
    MOCKER_CPP(&DBInfo::ConstructDBRunner).stubs().will(returnValue(false));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NIC_TIMELINE));
    MOCKER_CPP(&DBInfo::ConstructDBRunner).reset();
    // NicReceiveSend表不存在
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).stubs().will(returnValue(CHECK_FAILED));
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NIC_TIMELINE));
    MOCKER_CPP(&DataProcessor::CheckPathAndTable).reset();
}

TEST_F(SysIOProcessorUTest, TestRunShouldReturnFalseWhenFormatDataFail)
{
    DataInventory::GetInstance().Reset();
    auto processor = NicTimelineProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    Analysis::Test::StubReserveFailureForVector<std::vector<SysIOReceiveSendData>>();
    EXPECT_FALSE(processor.Run(PROCESSOR_NAME_NIC_TIMELINE));
    Analysis::Test::ResetReserveFailureForVector<std::vector<SysIOReceiveSendData>>();
}

namespace
{
// ===== 由 fixture 常量推导的时间期望值 =====
// fixture 的 info.json 记录：startCollectionTimeBegin=1701069323851824(us)、startClockMonotonicRaw=36470610791630(ns)、
// hostMonotonic=devMonotonic=36471130547330(ns)，采样时间戳因此没有额外修正。
const uint64_t SYS_IO_START_TIME_NS = 1701069323851824ULL * 1000ULL;  // 1701069323851824000
const uint64_t SYS_IO_BASE_TIME_NS = 36470610791630ULL;
// timeline 与 report 两条分支共用的本地时间偏移 = startTimeNs - baseTimeNs
const uint64_t SYS_IO_TIME_OFFSET_NS = SYS_IO_START_TIME_NS - SYS_IO_BASE_TIME_NS;  // 1701032853241032370
// 精度说明：时间值为 1e18 ns 量级，HPFloat 由 double 经 6 位小数转换后再按 10^3 移位，
// 换算误差可达数百 ns，因此时间断言统一使用 2048ns 容差，只断言绝对值或差值。
const double SYS_IO_TIME_TOLERANCE_NS = 2048.0;
// 短时长和长时长记录均应保留，覆盖 duration 到本地时间的换算。
// 取值按 NicReportData 表列顺序：device_id, duration, bandwidth, rxbandwidth, txbandwidth, rxpacket,
// rxerrorrate, rxdroppedrate, txpacket, txerrorrate, txdroppedrate, funcid
const double SYS_IO_REPORT_DURATION_NS = 36471129942580.0;
const SysIOReportDataFormat SYS_IO_REPORT_DATA_IN_WINDOW = {
    {2, 36471129942580.0, 8000.0, 12.5, 25.5, 1000.0, 0.25, 0.5, 2000.0, 1.5, 2.5, 3}};
}  // namespace

TEST_F(SysIOProcessorUTest, TestNicOriginalDataShouldMapTimestampAndScaleBandwidth)
{
    DataInventory::GetInstance().Reset();
    auto processor = NicProcessor(PROF_DIR);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    ASSERT_TRUE(processor.Run(PROCESSOR_NAME_NIC));
    auto nicData = dataInventory.GetPtr<std::vector<NicOriginalData>>();
    ASSERT_NE(nicData, nullptr);
    ASSERT_EQ(1U, nicData->size());
    const auto &rows = nicData->front().sysIOOriginalData;
    ASSERT_EQ(SYS_IO_DATA.size(), rows.size());
    // 非 report 分支：本地时间 = 原始 timestamp + (startTimeNs - baseTimeNs)，逐行换算
    const double firstTimestamp = std::get<2>(SYS_IO_DATA.front());
    EXPECT_NEAR(static_cast<double>(SYS_IO_TIME_OFFSET_NS) + firstTimestamp,
                static_cast<double>(rows.front().timestamp), SYS_IO_TIME_TOLERANCE_NS);
    for (size_t i = 0; i < rows.size(); ++i)
    {
        // 相邻行的换算差值应与原始 timestamp 差值一致
        const double expectedDelta = std::get<2>(SYS_IO_DATA[i]) - firstTimestamp;
        const double actualDelta = static_cast<double>(rows[i].timestamp - rows.front().timestamp);
        EXPECT_NEAR(expectedDelta, actualDelta, SYS_IO_TIME_TOLERANCE_NS);
        // 非 report 分支的带宽按通信类 1000 进制换算：200000 MB/s * COMM_BYTES_PER_MB(10^6) = 2e11 B/s
        EXPECT_EQ(200000ULL * COMM_BYTES_PER_MB, rows[i].bandwidth);
        // funcid 由第 15 列映射得到，fixture 中该列为 0
        EXPECT_EQ(0, rows[i].funcId);
    }
}

TEST_F(SysIOProcessorUTest, TestNicReportDataShouldConvertDurationToLocalTimestamp)
{
    DataInventory::GetInstance().Reset();
    // 独立 PROF 目录：需要一条落在采集窗口内的 report 记录，避免污染既有 fixture
    const std::string profDir = File::PathJoin({SYS_IO_DIR, "PROF_REPORT"});
    ASSERT_TRUE(File::CreateDir(profDir));
    const std::string devicePath = File::PathJoin({profDir, DEVICE_PREFIX + "0"});
    ASSERT_TRUE(File::CreateDir(devicePath));
    const std::string sqlitePath = File::PathJoin({devicePath, SQLITE});
    ASSERT_TRUE(CreateSysIODB(sqlitePath));
    NicDB nicDb;
    DBRunner dbRunner(File::PathJoin({sqlitePath, nicDb.GetDBName()}));
    ASSERT_TRUE(dbRunner.InsertData("NicReportData", SYS_IO_REPORT_DATA_IN_WINDOW));

    auto processor = NicReportProcessor(profDir);
    DataInventory& dataInventory = DataInventory::GetInstance();
    dataInventory.Reset();
    EXPECT_TRUE(processor.Run(PROCESSOR_NAME_NIC_REPORT));
    EXPECT_EQ(nullptr, dataInventory.GetPtr<std::vector<NicOriginalData>>());
    auto reportData = dataInventory.GetPtr<std::vector<NicReportData>>();
    ASSERT_NE(reportData, nullptr);
    ASSERT_EQ(1U, reportData->size());
    const auto &rows = reportData->front().sysIOReportData;
    ASSERT_EQ(2U, rows.size());
    EXPECT_NEAR(50839867980.0 + static_cast<double>(SYS_IO_TIME_OFFSET_NS),
                static_cast<double>(rows.front().timestamp), SYS_IO_TIME_TOLERANCE_NS);
    const auto &row = rows.back();
    // report 分支：timestamp = duration + (startTimeNs - baseTimeNs) = 1701069324370974950
    EXPECT_NEAR(SYS_IO_REPORT_DURATION_NS + static_cast<double>(SYS_IO_TIME_OFFSET_NS),
                static_cast<double>(row.timestamp), SYS_IO_TIME_TOLERANCE_NS);
    // report 分支的 bandwidth 保持 MB/s 原值，不做 10^6 换算（与非 report 分支的列映射差异）
    EXPECT_EQ(8000ULL, row.bandwidth);
    // report 表第 3/4 列是 rxbandwidth/txbandwidth，映射到利用率字段而不是速率字段
    EXPECT_DOUBLE_EQ(12.5, row.rxBandwidthEfficiency);
    EXPECT_DOUBLE_EQ(25.5, row.txBandwidthEfficiency);
    // 第 5/9 列 rxpacket/txpacket 映射到每秒包速率字段
    EXPECT_DOUBLE_EQ(1000.0, row.rxPacketRate);
    EXPECT_DOUBLE_EQ(2000.0, row.txPacketRate);
    EXPECT_DOUBLE_EQ(0.25, row.rxErrorRate);
    EXPECT_DOUBLE_EQ(0.5, row.rxDroppedRate);
    EXPECT_DOUBLE_EQ(1.5, row.txErrorRate);
    EXPECT_DOUBLE_EQ(2.5, row.txDroppedRate);
    // deviceId 来自设备目录名（device_0），不是 report 表里的列
    EXPECT_EQ(0, row.deviceId);
    EXPECT_EQ(3, row.funcId);
    EXPECT_TRUE(File::RemoveDir(profDir, 0));
}
