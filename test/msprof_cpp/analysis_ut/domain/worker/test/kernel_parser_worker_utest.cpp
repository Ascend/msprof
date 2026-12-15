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
#include <tuple>

#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"

#include "analysis/csrc/domain/services/host_worker/kernel_parser_worker.h"
#include "analysis/csrc/domain/services/persistence/host/capture_stream_info_dumper.h"
#include "analysis/csrc/domain/services/persistence/host/hash_db_dumper.h"
#include "analysis/csrc/domain/services/persistence/host/mc2_comm_info_dumper.h"
#include "analysis/csrc/domain/services/persistence/host/type_info_db_dumper.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/domain/services/parser/host/cann/hash_data.h"
#include "analysis/csrc/domain/services/parser/host/cann/type_data.h"
#include "analysis/csrc/domain/services/host_worker/host_trace_worker.h"
#include "analysis/csrc/domain/services/parser/host/cann/rt_add_info_center.h"
#include "test/msprof_cpp/analysis_ut/domain/data_process/test/reserve_mock_utils.h"
#include "test/msprof_cpp/analysis_ut/domain/services/test/fake_generator.h"

using namespace Analysis::Domain;

// 这里必须是真实的子目录，不能是 "."：SetUp/TearDown 会用 File::RemoveDir 递归清空该路径，
// 而 UT 的工作目录是仓库根（test/cmake/depend.cmake 的 run_llt_test 指定 WORKING_DIRECTORY
// 为 TOP_DIR），写成 "." 会在每个用例前后把整个工作区删掉。
const std::string TEST_HOST_FILE_PATH = "./kernel_parser_host";
using HashData = Analysis::Domain::Host::Cann::HashData;
using TypeData = Analysis::Domain::Host::Cann::TypeData;
using TypeInfoData = std::unordered_map<uint16_t, std::unordered_map<uint64_t, std::string>>;
using DBRunner = Analysis::Infra::DBRunner;
using namespace Analysis::Utils;
using namespace Analysis;

class KernelParserWorkerUtest : public testing::Test {
protected:
    TypeInfoData typeInfoData_{{1, {{1, "123"}}}};
    std::unordered_map<uint64_t, std::string> hashData_{{0, "a"}, {1, "b"}};

    virtual void SetUp()
    {
        if (File::Exist(TEST_HOST_FILE_PATH)) {
            File::RemoveDir(TEST_HOST_FILE_PATH, 0);
        }
        File::CreateDir(TEST_HOST_FILE_PATH);
        File::CreateDir(File::PathJoin({TEST_HOST_FILE_PATH, "data"}));
        MOCKER_CPP(&HashData::GetAll).stubs().will(returnValue(hashData_));
        MOCKER_CPP(&TypeData::GetAll).stubs().will(returnValue(typeInfoData_));
        MOCKER_CPP(&HostTraceWorker::Run).stubs().will(returnValue(true));
    }

    virtual void TearDown()
    {
        GlobalMockObject::verify();
        if (File::Exist(TEST_HOST_FILE_PATH)) {
            File::RemoveDir(TEST_HOST_FILE_PATH, 0);
        }
    }

    void StubContextLoadSuccess()
    {
        MOCKER_CPP(&Analysis::Domain::Environment::Context::Load).stubs().will(returnValue(true));
    }

    void StubPlatformVersion(Analysis::Domain::Environment::Chip chip)
    {
        StubContextLoadSuccess();
        MOCKER_CPP(&Analysis::Domain::Environment::Context::GetPlatformVersion)
            .stubs()
            .will(returnValue(static_cast<uint16_t>(chip)));
    }

    void UseRealHostTraceWorker()
    {
        MOCKER_CPP(&HostTraceWorker::Run).reset();
    }
};

TEST_F(KernelParserWorkerUtest, TestKernelParserWorkerShouldReturnSuccessWhenAllFunctionWell)
{
    StubContextLoadSuccess();
    KernelParserWorker kernelParserWorker(TEST_HOST_FILE_PATH);
    auto res = kernelParserWorker.Run();
    EXPECT_EQ(res, 0);
}
TEST_F(KernelParserWorkerUtest, TestKernelParserWorkerShouldReturnFailedWhenHostTraceWorkerReturnFailed)
{
    StubContextLoadSuccess();
    KernelParserWorker kernelParserWorker(TEST_HOST_FILE_PATH);
    MOCKER_CPP(&HostTraceWorker::Run).reset();
    MOCKER_CPP(&HostTraceWorker::Run).stubs().will(returnValue(false));
    auto res = kernelParserWorker.Run();
    EXPECT_EQ(res, 1);
}

TEST_F(KernelParserWorkerUtest, TestKernelParserWorkerShouldReturnFailedWhenDumpHashFailed)
{
    StubContextLoadSuccess();
    KernelParserWorker kernelParserWorker(TEST_HOST_FILE_PATH);
    MOCKER_CPP(&DBRunner::CreateTable).stubs().will(returnValue(false));
    auto res = kernelParserWorker.Run();
    EXPECT_EQ(res, 1);
}

TEST_F(KernelParserWorkerUtest, HostShouldFailWhenExistingHashInputCannotBeLoaded)
{
    const auto input = File::PathJoin({TEST_HOST_FILE_PATH, "data", "unaging.additional.hash_dic.slice_0"});
    { FileWriter writer(input); writer.WriteText("1:value\n"); }
    MOCKER_CPP(&HashData::Load).stubs().will(returnValue(false));
    KernelParserWorker worker(TEST_HOST_FILE_PATH);
    EXPECT_EQ(ANALYSIS_ERROR, worker.Run(false));
}

TEST_F(KernelParserWorkerUtest, HostShouldFailWhenExistingTypeInfoInputCannotBeLoaded)
{
    const auto input = File::PathJoin({TEST_HOST_FILE_PATH, "data", "unaging.additional.type_info_dic.slice_0"});
    { FileWriter writer(input); writer.WriteText("1_2:value\n"); }
    MOCKER_CPP(&TypeData::Load).stubs().will(returnValue(false));
    KernelParserWorker worker(TEST_HOST_FILE_PATH);
    EXPECT_EQ(ANALYSIS_ERROR, worker.Run(false));
}

TEST_F(KernelParserWorkerUtest, TestKernelParserWorkerShouldReturnFailedWhenTypeInfoDumpFailed)
{
    StubContextLoadSuccess();
    KernelParserWorker kernelParserWorker(TEST_HOST_FILE_PATH);
    MOCKER_CPP(&DBRunner::CreateTable).stubs().will(returnValue(false));
    auto res = kernelParserWorker.Run();
    EXPECT_EQ(res, 1);
}

TEST_F(KernelParserWorkerUtest, TestKernelParserWorkerShouldReturnErrorWhenContextLoadFailed)
{
    KernelParserWorker kernelParserWorker(TEST_HOST_FILE_PATH);
    MOCKER_CPP(&Analysis::Domain::Environment::Context::Load).stubs().will(returnValue(false));
    auto res = kernelParserWorker.Run();
    EXPECT_EQ(res, 1);
}

TEST_F(KernelParserWorkerUtest, ShouldNotCreateCaptureDbWhenRecordIsTruncated)
{
    UseRealHostTraceWorker();
    std::vector<uint8_t> truncatedInput{0};
    ASSERT_TRUE(WriteBin(truncatedInput, File::PathJoin({TEST_HOST_FILE_PATH, "data"}),
                         "unaging.compact.capture_stream_info.slice_0"));
    StubPlatformVersion(Analysis::Domain::Environment::Chip::CHIP_V3_1_0);

    KernelParserWorker worker(TEST_HOST_FILE_PATH);
    EXPECT_EQ(ANALYSIS_OK, worker.Run());
    EXPECT_TRUE(File::Exist(File::PathJoin({TEST_HOST_FILE_PATH, "sqlite", "ge_hash.db"})));
    EXPECT_FALSE(File::Exist(File::PathJoin({TEST_HOST_FILE_PATH, "sqlite", "stream_info.db"})));
}

TEST_F(KernelParserWorkerUtest, ShouldNotCreateMc2DbWhenRecordIsTruncated)
{
    UseRealHostTraceWorker();
    std::vector<uint8_t> truncatedInput{0};
    ASSERT_TRUE(WriteBin(truncatedInput, File::PathJoin({TEST_HOST_FILE_PATH, "data"}),
                         "unaging.additional.mc2_comm_info.slice_0"));
    StubPlatformVersion(Analysis::Domain::Environment::Chip::CHIP_V3_3_0);

    KernelParserWorker worker(TEST_HOST_FILE_PATH);
    EXPECT_EQ(ANALYSIS_OK, worker.Run());
    EXPECT_TRUE(File::Exist(File::PathJoin({TEST_HOST_FILE_PATH, "sqlite", "ge_hash.db"})));
    EXPECT_FALSE(File::Exist(File::PathJoin({TEST_HOST_FILE_PATH, "sqlite", "mc2_comm_info.db"})));
}

TEST_F(KernelParserWorkerUtest, ShouldDumpCaptureStreamInfoWhenCaptureSliceExists)
{
    UseRealHostTraceWorker();
    MsprofCompactInfo capture{};
    capture.timeStamp = 123;
    capture.data.captureStreamInfo.deviceId = 0;
    capture.data.captureStreamInfo.modelId = 7;
    capture.data.captureStreamInfo.originalStreamId = 52;
    capture.data.captureStreamInfo.modelStreamId = 70;
    capture.data.captureStreamInfo.captureStatus = 0;
    std::vector<MsprofCompactInfo> captureInput{capture};
    ASSERT_TRUE(WriteBin(captureInput, File::PathJoin({TEST_HOST_FILE_PATH, "data"}),
                         "unaging.compact.capture_stream_info.slice_0"));
    StubPlatformVersion(Analysis::Domain::Environment::Chip::CHIP_V3_1_0);

    KernelParserWorker worker(TEST_HOST_FILE_PATH);
    EXPECT_EQ(ANALYSIS_OK, worker.Run());
    EXPECT_TRUE(File::Exist(File::PathJoin({TEST_HOST_FILE_PATH, "sqlite", "ge_hash.db"})));
    EXPECT_TRUE(File::Exist(File::PathJoin({TEST_HOST_FILE_PATH, "sqlite", "stream_info.db"})));
}

TEST_F(KernelParserWorkerUtest, ShouldDumpMc2CommInfoWhenMc2SliceExists)
{
    UseRealHostTraceWorker();
    MsprofAdditionalInfo mc2{};
    mc2.mc2CommInfo.groupName = 99;
    mc2.mc2CommInfo.rankSize = 2;
    mc2.mc2CommInfo.aicpuKfcStreamId = 52;
    mc2.mc2CommInfo.commStreamSize = 1;
    mc2.mc2CommInfo.commStreamIds[0] = 100;
    std::vector<MsprofAdditionalInfo> mc2Input{mc2};
    ASSERT_TRUE(WriteBin(mc2Input, File::PathJoin({TEST_HOST_FILE_PATH, "data"}),
                         "unaging.additional.mc2_comm_info.slice_0"));
    StubPlatformVersion(Analysis::Domain::Environment::Chip::CHIP_V3_3_0);

    KernelParserWorker worker(TEST_HOST_FILE_PATH);
    EXPECT_EQ(ANALYSIS_OK, worker.Run());
    EXPECT_TRUE(File::Exist(File::PathJoin({TEST_HOST_FILE_PATH, "sqlite", "ge_hash.db"})));
    EXPECT_TRUE(File::Exist(File::PathJoin({TEST_HOST_FILE_PATH, "sqlite", "mc2_comm_info.db"})));
}

TEST_F(KernelParserWorkerUtest, ShouldReportFailureWhenCaptureFormattingReserveFails)
{
    UseRealHostTraceWorker();
    MsprofCompactInfo capture{};
    capture.timeStamp = 123;
    capture.data.captureStreamInfo.modelId = 7;
    capture.data.captureStreamInfo.originalStreamId = 52;
    capture.data.captureStreamInfo.modelStreamId = 70;
    std::vector<MsprofCompactInfo> captureInput{capture};
    ASSERT_TRUE(WriteBin(captureInput, File::PathJoin({TEST_HOST_FILE_PATH, "data"}),
                         "unaging.compact.capture_stream_info.slice_0"));
    StubPlatformVersion(Analysis::Domain::Environment::Chip::CHIP_V3_1_0);
    Analysis::Test::StubReserveFailureForVector<CaptureStreamInfoData>();

    KernelParserWorker worker(TEST_HOST_FILE_PATH);
    auto result = worker.Run();
    Analysis::Test::ResetReserveFailureForVector<CaptureStreamInfoData>();
    EXPECT_EQ(ANALYSIS_ERROR, result);
    EXPECT_TRUE(File::Exist(File::PathJoin({TEST_HOST_FILE_PATH, "sqlite", "ge_hash.db"})));
}

TEST_F(KernelParserWorkerUtest, ShouldReportFailureWhenMc2FormattingReserveFails)
{
    UseRealHostTraceWorker();
    MsprofAdditionalInfo mc2{};
    mc2.mc2CommInfo.groupName = 99;
    mc2.mc2CommInfo.rankSize = 2;
    mc2.mc2CommInfo.aicpuKfcStreamId = 52;
    mc2.mc2CommInfo.commStreamSize = 1;
    mc2.mc2CommInfo.commStreamIds[0] = 100;
    std::vector<MsprofAdditionalInfo> mc2Input{mc2};
    ASSERT_TRUE(WriteBin(mc2Input, File::PathJoin({TEST_HOST_FILE_PATH, "data"}),
                         "unaging.additional.mc2_comm_info.slice_0"));
    StubPlatformVersion(Analysis::Domain::Environment::Chip::CHIP_V3_3_0);
    Analysis::Test::StubReserveFailureForVector<Mc2CommInfoData>();

    KernelParserWorker worker(TEST_HOST_FILE_PATH);
    auto result = worker.Run();
    Analysis::Test::ResetReserveFailureForVector<Mc2CommInfoData>();
    EXPECT_EQ(ANALYSIS_ERROR, result);
    EXPECT_TRUE(File::Exist(File::PathJoin({TEST_HOST_FILE_PATH, "sqlite", "ge_hash.db"})));
}

TEST_F(KernelParserWorkerUtest, ShouldDumpCaptureAndMc2DatabasesWhenBothSlicesExist)
{
    UseRealHostTraceWorker();
    MsprofCompactInfo capture{};
    capture.timeStamp = 123;
    capture.data.captureStreamInfoV2.deviceId = 0;
    capture.data.captureStreamInfoV2.modelId = 7;
    capture.data.captureStreamInfoV2.originalStreamId = 70002;
    capture.data.captureStreamInfoV2.streamId = 70003;
    capture.data.captureStreamInfoV2.captureStatus = 0;
    std::vector<MsprofCompactInfo> captureInput{capture};
    ASSERT_TRUE(WriteBin(captureInput, File::PathJoin({TEST_HOST_FILE_PATH, "data"}),
                         "unaging.compact.capture_stream_info_v2.slice_0"));

    MsprofAdditionalInfo mc2{};
    mc2.mc2CommInfo.groupName = 99;
    mc2.mc2CommInfo.rankSize = 2;
    mc2.mc2CommInfo.rankId = 0;
    mc2.mc2CommInfo.usrRankId = 0;
    mc2.mc2CommInfo.aicpuKfcStreamId = 70002;
    mc2.mc2CommInfo.commStreamSize = 2;
    mc2.mc2CommInfo.commStreamIds[0] = 70004;
    mc2.mc2CommInfo.commStreamIds[1] = 70005;
    std::vector<MsprofAdditionalInfo> mc2Input{mc2};
    ASSERT_TRUE(WriteBin(mc2Input, File::PathJoin({TEST_HOST_FILE_PATH, "data"}),
                         "unaging.additional.mc2_comm_info.slice_0"));
    StubPlatformVersion(Analysis::Domain::Environment::Chip::CHIP_V3_3_0);

    KernelParserWorker worker(TEST_HOST_FILE_PATH);
    ASSERT_EQ(ANALYSIS_OK, worker.Run());

    EXPECT_TRUE(File::Exist(File::PathJoin({TEST_HOST_FILE_PATH, "sqlite", "stream_info.db"})));
    EXPECT_TRUE(File::Exist(File::PathJoin({TEST_HOST_FILE_PATH, "sqlite", "mc2_comm_info.db"})));
}

TEST_F(KernelParserWorkerUtest, ShouldDumpCaptureAndMc2OnAnyPlatform)
{
    UseRealHostTraceWorker();
    MsprofCompactInfo capture{};
    capture.data.captureStreamInfo.modelStreamId = 70;
    std::vector<MsprofCompactInfo> captureInput{capture};
    ASSERT_TRUE(WriteBin(captureInput, File::PathJoin({TEST_HOST_FILE_PATH, "data"}),
                         "unaging.compact.capture_stream_info.slice_0"));

    MsprofAdditionalInfo mc2{};
    mc2.mc2CommInfo.aicpuKfcStreamId = 52;
    std::vector<MsprofAdditionalInfo> mc2Input{mc2};
    ASSERT_TRUE(WriteBin(mc2Input, File::PathJoin({TEST_HOST_FILE_PATH, "data"}),
                         "unaging.additional.mc2_comm_info.slice_0"));
    StubPlatformVersion(Analysis::Domain::Environment::Chip::CHIP_V4_1_0);

    KernelParserWorker worker(TEST_HOST_FILE_PATH);
    ASSERT_EQ(ANALYSIS_OK, worker.Run());
    EXPECT_TRUE(File::Exist(File::PathJoin({TEST_HOST_FILE_PATH, "sqlite", "stream_info.db"})));
    EXPECT_TRUE(File::Exist(File::PathJoin({TEST_HOST_FILE_PATH, "sqlite", "mc2_comm_info.db"})));
}

TEST_F(KernelParserWorkerUtest, TestDumpPmuCounterDataKeepsBundlesWhenFirstFileIsEmpty)
{
    StubContextLoadSuccess();
    const std::string hostPath = File::PathJoin({TEST_HOST_FILE_PATH, "host"});
    const std::string dataPath = File::PathJoin({hostPath, "data"});
    const std::string pmuPath = File::PathJoin({dataPath, "pmu"});
    ASSERT_TRUE(File::CreateDir(hostPath));
    ASSERT_TRUE(File::CreateDir(dataPath));
    ASSERT_TRUE(File::CreateDir(pmuPath));
    // The first file by name is empty: the parser reports NOT_EXIST from it, but the second file still parses.
    { FileWriter writer(File::PathJoin({pmuPath, "host_pmu_0.data"})); }
    FileWriter validWriter(File::PathJoin({pmuPath, "host_pmu_2.data"}));
    validWriter.WriteText("#msprof_pmu_v1\n"
                          "#pid=123 cpu=0 intervalNs=100000000 anchorMonoNs=1000 anchorEpochNs=2000\n"
                          "timestamp,cycles/sysfs\n"
                          "1500,100\n");

    KernelParserWorker worker(hostPath);
    ASSERT_EQ(ANALYSIS_OK, worker.Run());
    const std::string dbPath = File::PathJoin({hostPath, "sqlite", "pmu_counter.db"});
    EXPECT_TRUE(File::Exist(dbPath));
    DBRunner runner(dbPath);
    std::vector<std::tuple<std::string>> indexes;
    ASSERT_TRUE(runner.QueryData(
        "SELECT name FROM sqlite_master WHERE type='index' AND name='PmuCounterSampleTsIndex'", indexes));
    EXPECT_EQ(1U, indexes.size());
}
