/* -------------------------------------------------------------------------
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This file is part of the MindStudio project.
 *
 * MindStudio is licensed under Mulan PSL v2.
 * You can use this software according to the terms and conditions of the Mulan PSL v2.
 * You may obtain a copy of Mulan PSL v2 at:
 *
 *    http://license.coscl.org.cn/MulanPSL2
 *
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
 * EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
 * MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
 * See the Mulan PSL v2 for more details.
 * -------------------------------------------------------------------------*/

#include "analysis/csrc/domain/data_process/ai_task/hash_init_processor.h"
#include "analysis/csrc/domain/data_process/ai_task/mstx_resource_name_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_host_runtime.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"

using namespace Analysis::Application;
using namespace Analysis::Domain;
using namespace Analysis::Infra;
using namespace Analysis::Utils;

namespace
{
const std::string PROF_PATH = "./PROF_mstx_resource_name_processor";
const std::string TABLE = "MstxResourceName";
const std::string MAX_ID = "18446744073709551615";
using Row = std::tuple<int64_t, int, int, int, std::string, std::string, std::string, uint64_t, int64_t, int64_t>;

class MstxResourceNameProcessorUTest : public testing::Test
{
   protected:
    DBRunner db{File::PathJoin({PROF_PATH, "host", "sqlite", "msproftx.db"})};
    MstxResourceNameProcessor processor{PROF_PATH};
    DataInventory& inventory = DataInventory::GetInstance();

    void SetUp() override
    {
        DataInventory::GetInstance().Reset();

        inventory.Reset();
        ASSERT_TRUE(File::CreateDir(PROF_PATH));
        ASSERT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH, "host"})));
        ASSERT_TRUE(File::CreateDir(File::PathJoin({PROF_PATH, "host", "sqlite"})));
        MOCKER_CPP(&Analysis::Domain::Environment::Context::GetPidFromInfoJson).stubs().will(returnValue(123U));
    }

    void TearDown() override
    {
        GlobalMockObject::verify();
        EXPECT_TRUE(File::RemoveDir(PROF_PATH, 0));
    }

    void StoreNames(const std::vector<Row> &rows)
    {
        ASSERT_TRUE(db.CreateTable(TABLE, {{"pid", "INTEGER"},
                                           {"tid", "INTEGER"},
                                           {"resource_type", "INTEGER"},
                                           {"identifier_kind", "INTEGER"},
                                           {"resource_id", "TEXT"},
                                           {"domain_hash", "TEXT"},
                                           {"name", "TEXT"},
                                           {"timestamp", "INTEGER"},
                                           {"device_id", "INTEGER"},
                                           {"stream_id", "INTEGER"}}));
        if (!rows.empty())
        {
            ASSERT_TRUE(db.InsertData(TABLE, rows));
        }
    }

    void LoadStreamMap(const std::vector<std::tuple<uint32_t, uint32_t>> &physicalToLogical)
    {
        DBRunner streams{File::PathJoin({PROF_PATH, "host", "sqlite", "ge_logic_stream_info.db"})};
        ASSERT_TRUE(
            streams.CreateTable("GeLogicStreamInfo", {{"physic_stream", "INTEGER"}, {"logic_stream", "INTEGER"}}));
        ASSERT_TRUE(streams.InsertData("GeLogicStreamInfo", physicalToLogical));
        // host 全局数据已由 HOST 阶段的 LoadHostGlobalData 单例节点统一注册；这里直接注入等价的 StreamMap。
        auto streamMap = std::make_shared<StreamMap>();
        for (const auto &item : physicalToLogical)
        {
            uint32_t physicStream = 0;
            uint32_t logicStream = 0;
            std::tie(physicStream, logicStream) = item;
            (*streamMap)[physicStream] = logicStream;
        }
        ASSERT_TRUE(inventory.Inject(std::move(streamMap), Analysis::Common::HOST_ID));
    }

    bool RunProcessor() { return processor.Run(PROCESSOR_NAME_MSTX_RESOURCE_NAME); }
};

TEST_F(MstxResourceNameProcessorUTest, HostRowsResolveLatestValidStreamNameWithoutDatabase)
{
    auto rows = std::make_shared<MsprofTxHostRows>();
    rows->resources = {
        {123, 99, 3, 1, "4567", "0", "latest", 11, 0, 40},
        {123, 99, 3, 1, "4567", "0", "earlier", 10, 0, 40},
        {123, 99, 3, 0, "4567", "0", "invalid kind", 12, 0, 40},
    };
    ASSERT_TRUE(inventory.Inject(std::move(rows), Analysis::Common::HOST_ID));
    ASSERT_TRUE(RunProcessor());
    const auto names = inventory.GetPtr<MstxResourceNameData>();
    ASSERT_NE(nullptr, names);
    const auto *name = names->FindStreamName(123, 0, 40);
    ASSERT_NE(nullptr, name);
    EXPECT_EQ("latest", *name);
}

TEST_F(MstxResourceNameProcessorUTest, MissingDatabaseTableOrRowsLeaveInventoryEmpty)
{
    ASSERT_TRUE(RunProcessor());
    EXPECT_EQ(inventory.GetPtr<MstxResourceNameData>(), nullptr);
    ASSERT_TRUE(db.CreateTable("MsprofTx", {{"pid", "INTEGER"}}));
    ASSERT_TRUE(RunProcessor());
    EXPECT_EQ(inventory.GetPtr<MstxResourceNameData>(), nullptr);
    ASSERT_NO_FATAL_FAILURE(StoreNames({}));
    ASSERT_TRUE(RunProcessor());
    EXPECT_EQ(inventory.GetPtr<MstxResourceNameData>(), nullptr);
}

TEST_F(MstxResourceNameProcessorUTest, InvalidSchemaIsTreatedAsMissingNames)
{
    ASSERT_TRUE(db.CreateTable(TABLE, {{"pid", "INTEGER"}}));
    // Naming data is optional, so an unreadable table must not fail the reports that only read the names.
    EXPECT_TRUE(RunProcessor());
    EXPECT_EQ(inventory.GetPtr<MstxResourceNameData>(), nullptr);
}

TEST_F(MstxResourceNameProcessorUTest, PhysicalStreamsUseTheLastNameOfTheirLogicalStream)
{
    ASSERT_NO_FATAL_FAILURE(StoreNames({
        {123, 99, 3, 1, "4567", "0", "initial", 10, 0, 40},
        {123, 99, 3, 1, "4567", "0", "copy stream", 11, 0, 40},
    }));
    ASSERT_NO_FATAL_FAILURE(LoadStreamMap({{11, 40}, {12, 40}}));

    ASSERT_TRUE(RunProcessor());
    const auto names = inventory.GetPtr<MstxResourceNameData>();
    ASSERT_NE(names, nullptr);
    for (uint32_t streamId : {40U, 11U, 12U})
    {
        const auto *name = names->FindStreamName(123, 0, streamId);
        ASSERT_NE(name, nullptr) << streamId;
        EXPECT_EQ(*name, "copy stream") << streamId;
    }
}

TEST_F(MstxResourceNameProcessorUTest, ConflictingPhysicalAndLogicalNamesLeaveBothUnresolved)
{
    ASSERT_NO_FATAL_FAILURE(StoreNames({
        {123, 99, 3, 1, "4567", "0", "logical", 10, 0, 40},
        {123, 99, 3, 1, "8901", "0", "physical", 11, 0, 11},
    }));
    ASSERT_NO_FATAL_FAILURE(LoadStreamMap({{11, 40}}));

    ASSERT_TRUE(RunProcessor());
    const auto names = inventory.GetPtr<MstxResourceNameData>();
    ASSERT_NE(names, nullptr);
    EXPECT_EQ(names->FindStreamName(123, 0, 40), nullptr);
    EXPECT_EQ(names->FindStreamName(123, 0, 11), nullptr);
}

TEST_F(MstxResourceNameProcessorUTest, PhysicalStreamLookupIsScopedByProcessAndDevice)
{
    ASSERT_NO_FATAL_FAILURE(StoreNames({
        {123, 99, 3, 1, "4567", "0", "device zero", 10, 0, 40},
        {123, 99, 3, 1, "8901", "0", "device one", 11, 1, 40},
        {124, 99, 3, 1, "4567", "0", "other process", 12, 0, 40},
    }));
    ASSERT_NO_FATAL_FAILURE(LoadStreamMap({{11, 40}}));

    ASSERT_TRUE(RunProcessor());
    const auto names = inventory.GetPtr<MstxResourceNameData>();
    ASSERT_NE(names, nullptr);
    ASSERT_NE(names->FindStreamName(123, 0, 11), nullptr);
    EXPECT_EQ(*names->FindStreamName(123, 0, 11), "device zero");
    ASSERT_NE(names->FindStreamName(123, 1, 11), nullptr);
    EXPECT_EQ(*names->FindStreamName(123, 1, 11), "device one");
    ASSERT_NE(names->FindStreamName(124, 0, 11), nullptr);
    EXPECT_EQ(*names->FindStreamName(124, 0, 11), "other process");
    EXPECT_EQ(names->FindStreamName(124, 1, 11), nullptr);
}

TEST_F(MstxResourceNameProcessorUTest, PhysicalStreamIdWithoutMapKeepsNoAlias)
{
    ASSERT_NO_FATAL_FAILURE(StoreNames({{123, 99, 3, 1, "4567", "0", "copy stream", 10, 0, 40}}));

    ASSERT_TRUE(RunProcessor());
    const auto names = inventory.GetPtr<MstxResourceNameData>();
    ASSERT_NE(names, nullptr);
    ASSERT_NE(names->FindStreamName(123, 0, 40), nullptr);
    EXPECT_EQ(*names->FindStreamName(123, 0, 40), "copy stream");
    EXPECT_EQ(names->FindStreamName(123, 0, 11), nullptr);
}

TEST_F(MstxResourceNameProcessorUTest, OrdersNamesByTimeThenRowIdAndPreservesCallingThread)
{
    const uint64_t timeNs = 1717575960208020758ULL;
    ASSERT_NO_FATAL_FAILURE(StoreNames({
        {123, 99, 1, 0, "12", "17", "worker", timeNs, -1, -1},
        {123, 99, 1, 0, "12", "17", "earlier", timeNs - 1, -1, -1},
        {123, 99, 1, 0, "12", "17", "renamed", timeNs, -1, -1},
        {124, 99, 1, 0, "12", "17", "other process", timeNs, -1, -1},
        {123, 99, 5, 0, "1", MAX_ID, "other domain", timeNs + 1, -1, -1},
        {123, 99, 5, 0, "1", "17", "default", timeNs, -1, -1},
        {124, 88, 7, 1, MAX_ID, "17", "context", timeNs + 1, -1, -1},
    }));
    ASSERT_TRUE(RunProcessor());
    const auto names = inventory.GetPtr<MstxResourceNameData>();
    ASSERT_NE(names, nullptr);
    ASSERT_NE(names->FindThreadName(123, 12), nullptr);
    EXPECT_EQ(*names->FindThreadName(123, 12), "renamed");
    EXPECT_EQ(names->FindThreadName(123, 99), nullptr);
    EXPECT_EQ(names->FindThreadName(124, 12), nullptr);
    EXPECT_FALSE(names->HasStreamNames());
    const auto &marks = names->Marks();
    ASSERT_EQ(marks.size(), 3U);
    EXPECT_EQ(marks[0].name, "default");
    EXPECT_EQ(marks[0].timestamp, timeNs);
    EXPECT_EQ(marks[1].domainHash, MAX_ID);
    EXPECT_EQ(marks[2].type, "Context");
    EXPECT_EQ(marks[2].pid, 124U);
    EXPECT_EQ(marks[2].tid, 88U);
    EXPECT_EQ(marks[2].identifier, MAX_ID);
}

TEST_F(MstxResourceNameProcessorUTest, NullStreamIdentityDoesNotAliasDeviceOrStreamZero)
{
    ASSERT_NO_FATAL_FAILURE(StoreNames({
        {123, 99, 3, 1, "42", "17", "valid", 10, 0, 0},
        {123, 99, 3, 1, "43", "17", "no device", 11, 0, 0},
        {123, 99, 3, 1, "44", "17", "no stream", 12, 0, 0},
        {123, 99, 3, 1, "45", "17", "large device", 13, 65536, 0},
        {123, 99, 3, 1, "46", "17", "large stream", 14, 0, 4294967296LL},
    }));
    ASSERT_TRUE(db.UpdateData("UPDATE MstxResourceName SET device_id = NULL WHERE resource_id = '43'"));
    ASSERT_TRUE(db.UpdateData("UPDATE MstxResourceName SET stream_id = NULL WHERE resource_id = '44'"));
    ASSERT_TRUE(RunProcessor());
    const auto names = inventory.GetPtr<MstxResourceNameData>();
    ASSERT_NE(names, nullptr);
    ASSERT_TRUE(names->HasStreamNames());
    ASSERT_NE(names->FindStreamName(123, 0, 0), nullptr);
    EXPECT_EQ(*names->FindStreamName(123, 0, 0), "valid");
}

TEST_F(MstxResourceNameProcessorUTest, RenamingCannotUndoAmbiguousHandlesOrChangeOtherOwners)
{
    ASSERT_NO_FATAL_FAILURE(StoreNames({
        {123, 99, 3, 1, "42", "17", "original", 10, 0, 46},
        {123, 99, 3, 1, "43", "17", "reused", 11, 0, 46},
        {123, 99, 3, 1, "42", "17", "old handle again", 12, 0, 46},
        {124, 99, 3, 1, "44", "17", "other process", 13, 0, 46},
        {123, 99, 3, 1, "45", "17", "other device", 14, 1, 46},
        {123, 99, 3, 1, "45", "17", "renamed", 15, 1, 46},
    }));
    ASSERT_TRUE(RunProcessor());
    const auto names = inventory.GetPtr<MstxResourceNameData>();
    ASSERT_NE(names, nullptr);
    EXPECT_EQ(names->FindStreamName(123, 0, 46), nullptr);
    ASSERT_NE(names->FindStreamName(124, 0, 46), nullptr);
    EXPECT_EQ(*names->FindStreamName(124, 0, 46), "other process");
    ASSERT_NE(names->FindStreamName(123, 1, 46), nullptr);
    EXPECT_EQ(*names->FindStreamName(123, 1, 46), "renamed");
}

TEST_F(MstxResourceNameProcessorUTest, RejectsInvalidNamesKindsAndUnsupportedTypes)
{
    ASSERT_NO_FATAL_FAILURE(StoreNames({
        {0, 99, 2, 0, "0", "17", "no pid", 10, -1, -1},
        {4294967296LL, 99, 2, 0, "0", "17", "large pid", 11, -1, -1},
        {123, 99, 2, 0, "0", "17", "", 12, -1, -1},
        {123, 99, 1, 0, "bad", "17", "bad thread", 13, -1, -1},
        {123, 99, 3, 0, "42", "17", "numeric stream", 14, 0, 46},
        {123, 99, 5, 1, "1", "17", "pointer category", 15, -1, -1},
        {123, 99, 6, 1, "42", "17", "generic pointer", 16, -1, -1},
    }));
    EXPECT_TRUE(RunProcessor());
    EXPECT_EQ(inventory.GetPtr<MstxResourceNameData>(), nullptr);
}
}  // namespace
