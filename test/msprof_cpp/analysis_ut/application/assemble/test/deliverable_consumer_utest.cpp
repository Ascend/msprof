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
#include <chrono>
#include <condition_variable>
#include <fstream>
#include <iterator>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

#include "analysis/csrc/application/deliverable_consumer.h"
#include "analysis/csrc/application/json_event_sink.h"
#include "analysis/csrc/application/summary/summary_constant.h"
#include "analysis/csrc/domain/entities/json_trace/include/trace_event.h"
#include "analysis/csrc/infrastructure/db/include/connection.h"
#include "analysis/csrc/infrastructure/dump_tools/include/sync_utils.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "analysis/csrc/infrastructure/utils/thread_pool.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"
#include "nlohmann/json.hpp"

using namespace Analysis::Application;
using namespace Analysis::Domain;
using namespace Analysis::Infra;
using namespace Analysis::Utils;

namespace
{
const std::string BASE_PATH = "./deliverable_consumer_utest";

std::shared_ptr<TraceEvent> MakeEvent(uint32_t id)
{
    return std::make_shared<DurationEvent>(id, 1, 1.5, "1.0", "op");
}

void PrepareDir(const std::string &dir)
{
    if (File::Exist(dir))
    {
        ASSERT_TRUE(File::RemoveDir(dir, 0));
    }
    ASSERT_TRUE(File::CreateDir(dir));
}

nlohmann::json ReadJsonFile(const std::string &path)
{
    FileReader reader(path);
    std::vector<std::string> lines;
    EXPECT_EQ(reader.ReadText(lines), Analysis::ANALYSIS_OK);
    std::string text;
    for (size_t i = 0; i < lines.size(); ++i)
    {
        if (i != 0)
        {
            text.append("\n");
        }
        text.append(lines[i]);
    }
    return nlohmann::json::parse(text);
}

std::vector<std::string> FilesNamed(const std::string &dir, const std::string &prefix)
{
    auto files = File::GetOriginData(dir, {prefix}, {});
    std::sort(files.begin(), files.end());
    return files;
}

struct StartFailureBarrier
{
    std::mutex mutex;
    std::condition_variable cv;
    bool entered = false;
    bool release = false;
};

StartFailureBarrier *startFailureBarrier = nullptr;

bool WaitForStartFailure(ThreadPool *)
{
    auto &barrier = *startFailureBarrier;
    std::unique_lock<std::mutex> lock(barrier.mutex);
    barrier.entered = true;
    barrier.cv.notify_all();
    barrier.cv.wait(lock, [&barrier]() { return barrier.release; });
    return false;
}
}  // namespace

class DeliverableConsumerUTest : public testing::Test
{
   protected:
    static void SetUpTestCase() { PrepareDir(BASE_PATH); }
    static void TearDownTestCase()
    {
        DeliverableConsumer::Instance().FinishTimeline();
        DeliverableConsumer::Instance().CloseAllDb();
        DeliverableConsumer::Instance().ResetOk();
        if (File::Exist(BASE_PATH))
        {
            File::RemoveDir(BASE_PATH, 0);
        }
    }
    void SetUp() override
    {
        DeliverableConsumer::Instance().SetBeforeWriteForTest({});
        DeliverableConsumer::Instance().ResetOk();
    }
    void TearDown() override
    {
        DeliverableConsumer::Instance().SetBeforeWriteForTest({});
        DeliverableConsumer::Instance().FinishTimeline();
        DeliverableConsumer::Instance().CloseAllDb();
        DeliverableConsumer::Instance().ResetOk();
    }
};

TEST_F(DeliverableConsumerUTest, ShouldNotCreateJsonWhenNoEvents)
{
    const std::string prof = File::PathJoin({BASE_PATH, "empty_json"});
    const std::string output = File::PathJoin({prof, Analysis::Common::OUTPUT_PATH});
    PrepareDir(prof);
    PrepareDir(output);
    auto &consumer = DeliverableConsumer::Instance();
    consumer.BeginTimeline();
    consumer.AcceptJson({"msprof"}, prof, {});
    consumer.AcceptJson({"msprof"}, prof, {nullptr});
    consumer.AcceptJson({}, prof, {MakeEvent(1)});
    consumer.FinishTimeline();
    EXPECT_TRUE(FilesNamed(output, "msprof").empty());
    EXPECT_TRUE(consumer.Ok());
}

TEST_F(DeliverableConsumerUTest, ShouldWriteOneJsonArrayForSeveralBatchesAndPrefixes)
{
    const std::string prof = File::PathJoin({BASE_PATH, "json_ok"});
    const std::string output = File::PathJoin({prof, Analysis::Common::OUTPUT_PATH});
    PrepareDir(prof);
    PrepareDir(output);
    auto &consumer = DeliverableConsumer::Instance();
    consumer.BeginTimeline();
    std::vector<std::shared_ptr<TraceEvent>> first{MakeEvent(1)};
    std::vector<std::shared_ptr<TraceEvent>> second{MakeEvent(2), MakeEvent(3)};
    consumer.AcceptJson({"msprof", "step_trace"}, prof, first);
    consumer.AcceptJson({"msprof", "step_trace"}, prof, second);
    consumer.FinishTimeline();
    const auto msprofFiles = FilesNamed(output, "msprof_");
    const auto stepFiles = FilesNamed(output, "step_trace_");
    ASSERT_EQ(msprofFiles.size(), 1UL);
    ASSERT_EQ(stepFiles.size(), 1UL);
    const auto left = ReadJsonFile(msprofFiles.front());
    const auto right = ReadJsonFile(stepFiles.front());
    ASSERT_TRUE(left.is_array());
    ASSERT_EQ(left.size(), 3UL);
    EXPECT_EQ(left, right);
    EXPECT_TRUE(consumer.Ok());
}

TEST_F(DeliverableConsumerUTest, ShouldKeepJsonValidWhenAssemblersWriteTogether)
{
    const std::string prof = File::PathJoin({BASE_PATH, "json_parallel"});
    const std::string output = File::PathJoin({prof, Analysis::Common::OUTPUT_PATH});
    PrepareDir(prof);
    PrepareDir(output);
    auto &consumer = DeliverableConsumer::Instance();
    consumer.BeginTimeline();
    std::thread left([&]()
                     {
                         std::vector<std::shared_ptr<TraceEvent>> events;
                         for (uint32_t i = 0; i < 32; ++i)
                         {
                             events.emplace_back(MakeEvent(i));
                         }
                         consumer.AcceptJson({"msprof"}, prof, events);
                     });
    std::thread right([&]()
                      {
                          std::vector<std::shared_ptr<TraceEvent>> events;
                          for (uint32_t i = 100; i < 140; ++i)
                          {
                              events.emplace_back(MakeEvent(i));
                          }
                          consumer.AcceptJson({"msprof"}, prof, events);
                      });
    left.join();
    right.join();
    consumer.FinishTimeline();
    const auto files = FilesNamed(output, "msprof_");
    ASSERT_EQ(files.size(), 1UL);
    const auto content = ReadJsonFile(files.front());
    EXPECT_EQ(content.size(), 72UL);
    EXPECT_TRUE(consumer.Ok());
}

TEST_F(DeliverableConsumerUTest, ShouldFlushJsonSinkAtBatchAndDropDiscardedEvents)
{
    const std::string prof = File::PathJoin({BASE_PATH, "json_sink"});
    const std::string output = File::PathJoin({prof, Analysis::Common::OUTPUT_PATH});
    PrepareDir(prof);
    PrepareDir(output);
    JsonEventSink discarded;
    discarded.Open({{"msprof", FileCategory::MSPROF}}, prof);
    discarded.push_back(MakeEvent(1));
    EXPECT_FALSE(discarded.empty());
    discarded.Discard();
    EXPECT_TRUE(discarded.empty());
    DeliverableConsumer::Instance().FinishTimeline();
    EXPECT_TRUE(FilesNamed(output, "msprof").empty());

    JsonEventSink sink;
    sink.Open({{"msprof", FileCategory::MSPROF}}, prof);
    const size_t count = 4096 + 3;
    for (size_t i = 0; i < count; ++i)
    {
        sink.push_back(MakeEvent(static_cast<uint32_t>(i)));
    }
    EXPECT_FALSE(sink.empty());
    sink.Flush();
    DeliverableConsumer::Instance().FinishTimeline();
    const auto files = FilesNamed(output, "msprof_");
    ASSERT_EQ(files.size(), 1UL);
    EXPECT_EQ(ReadJsonFile(files.front()).size(), count);
    EXPECT_TRUE(FilesNamed(output, ".deliverable_spill_").empty());
}

TEST_F(DeliverableConsumerUTest, ShouldDropBatchedEventsWhenSinkIsDiscarded)
{
    const std::string prof = File::PathJoin({BASE_PATH, "json_discard_batch"});
    const std::string output = File::PathJoin({prof, Analysis::Common::OUTPUT_PATH});
    PrepareDir(prof);
    PrepareDir(output);
    JsonEventSink sink;
    sink.Open({{"msprof", FileCategory::MSPROF}}, prof);
    for (size_t i = 0; i < 4096 + 3; ++i)
    {
        sink.push_back(MakeEvent(static_cast<uint32_t>(i)));
    }
    EXPECT_FALSE(sink.empty());
    sink.Discard();
    EXPECT_TRUE(sink.empty());
    DeliverableConsumer::Instance().FinishTimeline();
    EXPECT_TRUE(FilesNamed(output, "msprof").empty());
    EXPECT_TRUE(FilesNamed(output, ".deliverable_spill_").empty());
}

// Assemblers share the msprof prefix. One sink already published; a later sink that
// spills a full batch and then Discard must not remove or replace that file.
TEST_F(DeliverableConsumerUTest, ShouldKeepFlushedEventsWhenAnotherSinkDiscardsTheSamePrefix)
{
    const std::string prof = File::PathJoin({BASE_PATH, "json_shared_prefix"});
    const std::string output = File::PathJoin({prof, Analysis::Common::OUTPUT_PATH});
    PrepareDir(prof);
    PrepareDir(output);
    JsonEventSink published;
    published.Open({{"msprof", FileCategory::MSPROF}}, prof);
    published.push_back(MakeEvent(7));
    published.Flush();

    JsonEventSink discarded;
    discarded.Open({{"msprof", FileCategory::MSPROF}}, prof);
    const size_t dropped = 4096 + 3;
    for (size_t i = 0; i < dropped; ++i)
    {
        discarded.push_back(MakeEvent(static_cast<uint32_t>(i + 100)));
    }
    EXPECT_FALSE(discarded.empty());
    discarded.Discard();
    EXPECT_TRUE(discarded.empty());
    DeliverableConsumer::Instance().FinishTimeline();
    const auto files = FilesNamed(output, "msprof_");
    ASSERT_EQ(files.size(), 1UL);
    const auto content = ReadJsonFile(files.front());
    ASSERT_TRUE(content.is_array());
    ASSERT_EQ(content.size(), 1UL);
    EXPECT_EQ(content[0]["pid"].get<unsigned>(), 7U);
    EXPECT_TRUE(FilesNamed(output, ".deliverable_spill_").empty());
    EXPECT_TRUE(DeliverableConsumer::Instance().Ok());
}

TEST_F(DeliverableConsumerUTest, ShouldReplaceJsonWhenTheSameProcessExportsAgain)
{
    const std::string prof = File::PathJoin({BASE_PATH, "json_replace"});
    const std::string output = File::PathJoin({prof, Analysis::Common::OUTPUT_PATH});
    PrepareDir(prof);
    PrepareDir(output);
    auto &consumer = DeliverableConsumer::Instance();
    consumer.BeginTimeline();
    consumer.AcceptJson({"msprof"}, prof, {MakeEvent(1)});
    consumer.FinishTimeline();
    consumer.BeginTimeline();
    consumer.AcceptJson({"msprof"}, prof, {MakeEvent(2), MakeEvent(3)});
    consumer.FinishTimeline();
    const auto files = FilesNamed(output, "msprof_");
    ASSERT_EQ(files.size(), 1UL);
    const auto content = ReadJsonFile(files.front());
    ASSERT_TRUE(content.is_array());
    EXPECT_EQ(content.size(), 2UL);
    EXPECT_TRUE(consumer.Ok());
}

TEST_F(DeliverableConsumerUTest, ShouldReplaceCsvWhenTheSamePathIsExportedAgain)
{
    const std::string dir = File::PathJoin({BASE_PATH, "csv_replace"});
    PrepareDir(dir);
    const std::string base = File::PathJoin({dir, "task_time"});
    auto &consumer = DeliverableConsumer::Instance();
    consumer.WriteCsv(base, {"h"}, {{"old"}}, {}, "fixed");
    consumer.WriteCsv(base, {"h"}, {{"new"}}, {}, "fixed");
    const auto files = FilesNamed(dir, "task_time");
    ASSERT_EQ(files.size(), 1UL);
    FileReader reader(files.front());
    std::vector<std::string> lines;
    ASSERT_EQ(reader.ReadText(lines), Analysis::ANALYSIS_OK);
    ASSERT_EQ(lines.size(), 2UL);
    EXPECT_EQ(lines[0], "h");
    EXPECT_EQ(lines[1], "new");
}

TEST_F(DeliverableConsumerUTest, ShouldReturnFromFinishWhenWriterThrowsWithOpsStillQueued)
{
    const std::string prof = File::PathJoin({BASE_PATH, "json_throw"});
    const std::string output = File::PathJoin({prof, Analysis::Common::OUTPUT_PATH});
    PrepareDir(prof);
    PrepareDir(output);
    std::mutex mu;
    std::condition_variable cv;
    bool entered = false;
    bool release = false;
    auto &consumer = DeliverableConsumer::Instance();
    consumer.SetBeforeWriteForTest([&]()
                                   {
                                       std::unique_lock<std::mutex> lock(mu);
                                       entered = true;
                                       cv.notify_all();
                                       cv.wait_for(lock, std::chrono::seconds(5), [&] { return release; });
                                       throw std::runtime_error("deliverable write failed");
                                   });
    consumer.BeginTimeline();
    std::thread writer([&]() { consumer.AcceptJson({"msprof"}, prof, {MakeEvent(1)}); });
    struct JoinWriter
    {
        std::thread &writer;
        std::mutex &mu;
        std::condition_variable &cv;
        bool &release;
        ~JoinWriter()
        {
            {
                std::lock_guard<std::mutex> lock(mu);
                release = true;
            }
            cv.notify_all();
            if (writer.joinable())
            {
                writer.join();
            }
        }
    } joinWriter{writer, mu, cv, release};
    {
        std::unique_lock<std::mutex> lock(mu);
        ASSERT_TRUE(cv.wait_for(lock, std::chrono::seconds(5), [&] { return entered; }));
    }
    consumer.AcceptJson({"msprof"}, prof, {MakeEvent(2)});
    {
        std::lock_guard<std::mutex> lock(mu);
        release = true;
    }
    cv.notify_all();
    writer.join();
    consumer.SetBeforeWriteForTest({});
    consumer.FinishTimeline();
    EXPECT_FALSE(consumer.Ok());
}

TEST_F(DeliverableConsumerUTest, ShouldMarkNotOkWhenJsonDirectoryIsMissing)
{
    const std::string prof = File::PathJoin({BASE_PATH, "json_missing"});
    PrepareDir(prof);
    auto &consumer = DeliverableConsumer::Instance();
    consumer.BeginTimeline();
    consumer.AcceptJson({"msprof"}, prof, {MakeEvent(1)});
    consumer.FinishTimeline();
    EXPECT_FALSE(consumer.Ok());
}

TEST_F(DeliverableConsumerUTest, ShouldNotCreateCsvWhenThereAreNoRows)
{
    const std::string dir = File::PathJoin({BASE_PATH, "csv_empty"});
    PrepareDir(dir);
    const std::string base = File::PathJoin({dir, "task_time"});
    DeliverableConsumer::Instance().WriteCsv(base, {"h0", "h1"}, {}, {}, "t0");
    EXPECT_TRUE(FilesNamed(dir, "task_time").empty());
    DeliverableConsumer::Instance().FinishCsv(base);
}

TEST_F(DeliverableConsumerUTest, ShouldWriteMaskedCsvWithoutSliceWhenRowCountIsKnown)
{
    const std::string dir = File::PathJoin({BASE_PATH, "csv_small"});
    PrepareDir(dir);
    const std::string base = File::PathJoin({dir, "op_summary"});
    std::vector<std::vector<std::string>> rows{{"a", "b", "c", "d"}, {"e", "f", "g", "h"}};
    DeliverableConsumer::Instance().WriteCsv(base, {"c0", "c1", "c2", "c3"}, rows, {0, 2}, "t1");
    const auto files = FilesNamed(dir, "op_summary");
    ASSERT_EQ(files.size(), 1UL);
    EXPECT_EQ(files.front().find("slice"), std::string::npos);
    FileReader reader(files.front());
    std::vector<std::string> lines;
    ASSERT_EQ(reader.ReadText(lines), Analysis::ANALYSIS_OK);
    ASSERT_EQ(lines.size(), 3UL);
    // Masked columns 0 and 2 must not leave separators behind for the dropped leading column.
    EXPECT_EQ(lines[0], "c1,c3");
    EXPECT_EQ(lines[1], "b,d");
    EXPECT_EQ(lines[2], "f,h");
}

TEST_F(DeliverableConsumerUTest, ShouldStartInSliceModeWhenTotalExceedsLimit)
{
    const std::string dir = File::PathJoin({BASE_PATH, "csv_hint"});
    PrepareDir(dir);
    const std::string base = File::PathJoin({dir, "hint"});
    auto &consumer = DeliverableConsumer::Instance();
    consumer.StartCsv(base, {"h"}, {}, "t2", static_cast<uint64_t>(CSV_LIMIT) + 1);
    consumer.AppendCsv(base, {{"only"}});
    consumer.FinishCsv(base);
    const auto files = FilesNamed(dir, "hint");
    ASSERT_EQ(files.size(), 1UL);
    EXPECT_NE(files.front().find("_slice_0_"), std::string::npos);
}

TEST_F(DeliverableConsumerUTest, ShouldRenameFirstFileWhenRowsExceedTheUnslidedLimit)
{
    const std::string dir = File::PathJoin({BASE_PATH, "csv_rename"});
    PrepareDir(dir);
    const std::string base = File::PathJoin({dir, "rename"});
    auto &consumer = DeliverableConsumer::Instance();
    consumer.StartCsv(base, {"h"}, {}, "t3", 0);
    std::vector<std::vector<std::string>> batch(8192, {"x"});
    size_t left = static_cast<size_t>(CSV_LIMIT) + 1;
    while (left > 0)
    {
        if (left < batch.size())
        {
            batch.resize(left);
        }
        consumer.AppendCsv(base, batch);
        left -= batch.size();
    }
    consumer.FinishCsv(base);
    const auto files = FilesNamed(dir, "rename");
    ASSERT_EQ(files.size(), 2UL);
    EXPECT_NE(files[0].find("_slice_0_"), std::string::npos);
    EXPECT_NE(files[1].find("_slice_1_"), std::string::npos);
    FileReader first(files[0]);
    FileReader second(files[1]);
    std::vector<std::string> firstLines;
    std::vector<std::string> secondLines;
    ASSERT_EQ(first.ReadText(firstLines), Analysis::ANALYSIS_OK);
    ASSERT_EQ(second.ReadText(secondLines), Analysis::ANALYSIS_OK);
    EXPECT_EQ(firstLines.size(), static_cast<size_t>(CSV_LIMIT) + 1);
    EXPECT_EQ(secondLines.size(), 2UL);
    EXPECT_EQ(firstLines.front(), "h");
    EXPECT_EQ(secondLines.front(), "h");
}

TEST_F(DeliverableConsumerUTest, ShouldWriteDifferentCsvFilesInParallel)
{
    const std::string dir = File::PathJoin({BASE_PATH, "csv_parallel"});
    PrepareDir(dir);
    std::vector<std::thread> threads;
    for (int i = 0; i < 4; ++i)
    {
        threads.emplace_back([dir, i]()
                             {
                                 const std::string base = File::PathJoin({dir, "part" + std::to_string(i)});
                                 DeliverableConsumer::Instance().WriteCsv(base, {"h"}, {{std::to_string(i)}}, {}, "tp");
                             });
    }
    for (auto &thread : threads)
    {
        thread.join();
    }
    EXPECT_EQ(FilesNamed(dir, "part").size(), 4UL);
    EXPECT_TRUE(DeliverableConsumer::Instance().Ok());
}

TEST_F(DeliverableConsumerUTest, ShouldNotCreateDbWhenIndexArgumentsAreEmpty)
{
    const std::string dir = File::PathJoin({BASE_PATH, "db_empty"});
    PrepareDir(dir);
    const std::string dbPath = File::PathJoin({dir, "msprof_empty.db"});
    // Empty-rows rejection lives in SaveData, not in InsertRows, so this test only covers the
    // argument validation that the consumer itself owns.
    EXPECT_FALSE(DeliverableConsumer::Instance().CreateIndex("", "task", "idx", {"id"}));
    EXPECT_FALSE(File::Exist(dbPath));
}

TEST_F(DeliverableConsumerUTest, ShouldInsertAndIndexThroughOneConnection)
{
    const std::string dir = File::PathJoin({BASE_PATH, "db_ok"});
    PrepareDir(dir);
    const std::string dbPath = File::PathJoin({dir, "msprof_ok.db"});
    auto &consumer = DeliverableConsumer::Instance();
    std::vector<TableColumn> cols{{"id", "INTEGER", true}, {"name", "TEXT", false}};
    std::vector<std::tuple<int64_t, std::string>> first{{1, "a"}, {2, "b"}};
    std::vector<std::tuple<int64_t, std::string>> second{{3, "c"}};
    ASSERT_TRUE(consumer.InsertRows(dbPath, "task", cols, first));
    ASSERT_TRUE(consumer.InsertRows(dbPath, "task", cols, second));
    ASSERT_TRUE(consumer.CreateIndex(dbPath, "task", "task_id_idx", {"id"}));
    EXPECT_FALSE(consumer.InsertRows(dbPath, "task", {}, first));
    EXPECT_FALSE(consumer.Ok());
    consumer.ResetOk();
    consumer.CloseAllDb();

    Connection check(dbPath);
    ASSERT_TRUE(check.IsDBOpened());
    std::vector<std::tuple<int64_t, std::string>> result;
    ASSERT_TRUE(check.ExecuteQuery("SELECT id, name FROM task ORDER BY id;", result));
    ASSERT_EQ(result.size(), 3UL);
    EXPECT_EQ(std::get<0>(result[0]), 1);
    EXPECT_EQ(std::get<1>(result[2]), "c");
    std::vector<std::tuple<std::string>> indexes;
    ASSERT_TRUE(check.ExecuteQuery("SELECT name FROM sqlite_master WHERE type='index' AND name='task_id_idx';", indexes));
    EXPECT_EQ(indexes.size(), 1UL);
}

TEST_F(DeliverableConsumerUTest, ShouldSplitLargeDbInsertIntoBatches)
{
    const std::string dir = File::PathJoin({BASE_PATH, "db_batch"});
    PrepareDir(dir);
    const std::string dbPath = File::PathJoin({dir, "msprof_batch.db"});
    std::vector<TableColumn> cols{{"id", "INTEGER", true}};
    std::vector<std::tuple<int64_t>> rows;
    rows.reserve(200001);
    for (int64_t i = 0; i < 200001; ++i)
    {
        rows.emplace_back(i);
    }
    ASSERT_TRUE(DeliverableConsumer::Instance().InsertRows(dbPath, "batch_task", cols, rows));
    DeliverableConsumer::Instance().CloseAllDb();
    Connection check(dbPath);
    std::vector<std::tuple<int64_t>> result;
    ASSERT_TRUE(check.ExecuteQuery("SELECT id FROM batch_task WHERE id=200000;", result));
    ASSERT_EQ(result.size(), 1UL);
    EXPECT_EQ(std::get<0>(result[0]), 200000);
}

TEST_F(DeliverableConsumerUTest, ShouldReportCsvWriteFailureAndResetForNextExport)
{
    const auto blocker = File::PathJoin({BASE_PATH, "write_blocker"});
    { FileWriter file(blocker); file.WriteText("file blocks directory creation"); }
    auto& consumer = DeliverableConsumer::Instance();
    consumer.WriteCsv(File::PathJoin({blocker, "report"}), {"value"}, {{"1"}}, {}, "fixed");
    EXPECT_FALSE(consumer.Ok());
    consumer.ResetOk();
    consumer.WriteCsv(File::PathJoin({BASE_PATH, "recovered_report"}), {"value"}, {{"1"}}, {}, "fixed");
    EXPECT_TRUE(consumer.Ok());
    EXPECT_TRUE(File::DeleteFile(blocker));
}

namespace
{
std::string ReadTextFile(const std::string &path)
{
    std::ifstream input(path);
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}
}  // namespace

TEST_F(DeliverableConsumerUTest, ShouldAppendLogLinesIntoOneFile)
{
    const std::string dir = File::PathJoin({BASE_PATH, "log_append"});
    PrepareDir(dir);
    const std::string logPath = File::PathJoin({dir, "msprof_analysis_1.log"});
    auto &consumer = DeliverableConsumer::Instance();
    consumer.AcceptLog(logPath, "first line\n");
    consumer.AcceptLog(logPath, "second line\n");
    consumer.SyncLog(logPath);

    EXPECT_EQ("first line\nsecond line\n", ReadTextFile(logPath));
    EXPECT_TRUE(consumer.Ok());
}

TEST_F(DeliverableConsumerUTest, ShouldKeepExistingLogContentWhenAppending)
{
    const std::string dir = File::PathJoin({BASE_PATH, "log_existing"});
    PrepareDir(dir);
    const std::string logPath = File::PathJoin({dir, "msprof_analysis_2.log"});
    { FileWriter file(logPath); file.WriteText("previous run\n"); }
    auto &consumer = DeliverableConsumer::Instance();
    consumer.AcceptLog(logPath, "current run\n");
    consumer.SyncLog(logPath);

    EXPECT_EQ("previous run\ncurrent run\n", ReadTextFile(logPath));
}

TEST_F(DeliverableConsumerUTest, ShouldBufferLogLinesUntilSyncOrBlockFull)
{
    const std::string dir = File::PathJoin({BASE_PATH, "log_buffer"});
    PrepareDir(dir);
    const std::string logPath = File::PathJoin({dir, "msprof_analysis_3.log"});
    auto &consumer = DeliverableConsumer::Instance();
    consumer.AcceptLog(logPath, "buffered line\n");
    EXPECT_TRUE(ReadTextFile(logPath).empty());
    consumer.SyncLog(logPath);

    EXPECT_EQ("buffered line\n", ReadTextFile(logPath));
}

TEST_F(DeliverableConsumerUTest, SyncLogShouldTolerateUnknownPath)
{
    auto &consumer = DeliverableConsumer::Instance();
    consumer.SyncLog(File::PathJoin({BASE_PATH, "log_missing", "absent.log"}));
    EXPECT_TRUE(consumer.Ok());
}

TEST_F(DeliverableConsumerUTest, LogWriteFailureShouldNotFailConsumer)
{
    // 日志是诊断输出：目录不存在导致写失败时只能丢弃，不能影响交付件结果。
    auto &consumer = DeliverableConsumer::Instance();
    const std::string logPath = File::PathJoin({BASE_PATH, "absent_dir", "msprof_analysis_9.log"});
    consumer.AcceptLog(logPath, "dropped line\n");
    consumer.SyncLog(logPath);

    EXPECT_TRUE(consumer.Ok());
    EXPECT_FALSE(File::Exist(logPath));
}

TEST_F(DeliverableConsumerUTest, LogHandleShouldReuseStreamWithoutPathLookup)
{
    const std::string dir = File::PathJoin({BASE_PATH, "log_handle"});
    PrepareDir(dir);
    const std::string logPath = File::PathJoin({dir, "msprof_analysis_4.log"});
    auto &consumer = DeliverableConsumer::Instance();
    void *handle = consumer.GetLogStreamHandle(logPath);
    ASSERT_NE(handle, nullptr);
    consumer.AcceptLogHandle(handle, "handle line one\n");
    consumer.AcceptLogHandle(handle, "handle line two\n");
    consumer.SyncLogHandle(handle);

    EXPECT_EQ("handle line one\nhandle line two\n", ReadTextFile(logPath));
    // 同一路径再次取句柄应指向同一条流。
    void *again = consumer.GetLogStreamHandle(logPath);
    EXPECT_EQ(handle, again);
    consumer.AcceptLogHandle(again, "after re-handle\n");
    consumer.SyncLogHandle(again);
    EXPECT_NE(ReadTextFile(logPath).find("after re-handle\n"), std::string::npos);
    EXPECT_TRUE(consumer.Ok());
}

TEST_F(DeliverableConsumerUTest, LogHandleShouldIgnoreNullAndEmpty)
{
    auto &consumer = DeliverableConsumer::Instance();
    consumer.AcceptLogHandle(nullptr, "should be ignored\n");
    consumer.SyncLogHandle(nullptr);
    EXPECT_TRUE(consumer.Ok());
}

TEST_F(DeliverableConsumerUTest, ShouldFallbackAndRecoverWhenWriterPoolStartFails)
{
    const std::string failProf = File::PathJoin({BASE_PATH, "pool_fail"});
    const std::string failOutput = File::PathJoin({failProf, Analysis::Common::OUTPUT_PATH});
    const std::string logDir = File::PathJoin({BASE_PATH, "pool_fail_log"});
    PrepareDir(failProf);
    PrepareDir(failOutput);
    PrepareDir(logDir);
    const std::string logPath = File::PathJoin({logDir, "msprof_analysis_pool_fail.log"});

    // 使用独立实例，避免单例中 writer pool 已经被其他用例初始化，从而无法覆盖首次启动失败。
    DeliverableConsumer consumer;
    StartFailureBarrier barrier;
    startFailureBarrier = &barrier;
    MOCKER_CPP(&ThreadPool::Start).stubs().will(invoke(WaitForStartFailure));

    std::thread first([&consumer]() { consumer.BeginTimeline(); });
    bool entered = false;
    {
        std::unique_lock<std::mutex> lock(barrier.mutex);
        entered = barrier.cv.wait_for(lock, std::chrono::seconds(5), [&barrier]() { return barrier.entered; });
    }
    if (!entered)
    {
        {
            std::lock_guard<std::mutex> lock(barrier.mutex);
            barrier.release = true;
        }
        barrier.cv.notify_all();
        first.join();
        MOCKER_CPP(&ThreadPool::Start).reset();
        startFailureBarrier = nullptr;
        FAIL() << "EnsurePool did not enter ThreadPool::Start";
    }

    std::mutex secondDoneMutex;
    std::condition_variable secondDoneCv;
    bool secondDone = false;
    std::thread second([&consumer, &secondDoneMutex, &secondDoneCv, &secondDone]()
                       {
                           consumer.BeginTimeline();
                           std::lock_guard<std::mutex> lock(secondDoneMutex);
                           secondDone = true;
                           secondDoneCv.notify_all();
                       });
    bool secondReturnedInTime = false;
    {
        std::unique_lock<std::mutex> lock(secondDoneMutex);
        secondReturnedInTime =
            secondDoneCv.wait_for(lock, std::chrono::seconds(5), [&secondDone]() { return secondDone; });
    }
    {
        std::lock_guard<std::mutex> lock(barrier.mutex);
        barrier.release = true;
    }
    barrier.cv.notify_all();
    first.join();
    second.join();
    EXPECT_TRUE(secondReturnedInTime);

    consumer.AcceptJson({"msprof"}, failProf, {MakeEvent(1)});
    consumer.AcceptLog(logPath, "fail path line\n");
    consumer.SyncLog(logPath);
    consumer.FinishTimeline();
    MOCKER_CPP(&ThreadPool::Start).reset();
    startFailureBarrier = nullptr;

    EXPECT_EQ("fail path line\n", ReadTextFile(logPath));
    EXPECT_EQ(1UL, FilesNamed(failOutput, "msprof").size());

    const std::string okProf = File::PathJoin({BASE_PATH, "pool_retry"});
    const std::string okOutput = File::PathJoin({okProf, Analysis::Common::OUTPUT_PATH});
    PrepareDir(okProf);
    PrepareDir(okOutput);

    consumer.BeginTimeline();
    consumer.AcceptJson({"msprof"}, okProf, {MakeEvent(2)});
    consumer.FinishTimeline();

    EXPECT_EQ(1UL, FilesNamed(okOutput, "msprof").size());
    EXPECT_TRUE(consumer.Ok());
}
