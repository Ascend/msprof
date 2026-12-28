/* -------------------------------------------------------------------------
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
 * -------------------------------------------------------------------------*/

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <string>
#include <tuple>
#include <vector>

#include "gtest/gtest.h"

#include "analysis/csrc/domain/entities/hal/include/hal_host_runtime.h"
#include "analysis/csrc/domain/services/host_worker/kernel_parser_worker.h"
#include "analysis/csrc/domain/services/parser/host/cann/hash_data.h"
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "analysis/csrc/infrastructure/utils/prof_struct.h"

using namespace Analysis;
using namespace Analysis::Domain;
using namespace Analysis::Utils;
namespace
{
const std::string HOST_PATH = "./msproftx_parser_utest";
const std::string DATA_PATH = HOST_PATH + "/data";
const std::string TX_PATH = DATA_PATH + "/aging.additional.msproftx.slice_";
const std::string DB_PATH = HOST_PATH + "/sqlite/msproftx.db";
constexpr size_t TX_RECORD_SIZE = 256;
constexpr uint32_t TX_PAYLOAD_SIZE = 232;
using Record = std::array<uint8_t, TX_RECORD_SIZE>;

template <typename T>
void Put(Record &record, size_t offset, T value)
{
    for (size_t i = 0; i < sizeof(T); ++i)
    {
        record[offset + i] = static_cast<uint8_t>(value >> (i * 8));
    }
}

// Use wire offsets independent of the parser's C++ representation.
Record MakeRecord(uint16_t type, const std::string &message)
{
    Record record{};
    Put<uint16_t>(record, 0, 0x5a5a);
    Put<uint32_t>(record, 12, TX_PAYLOAD_SIZE);
    Put(record, 24, type);
    Put<uint32_t>(record, 36, 42);
    Put<uint32_t>(record, 40, 7);
    Put<uint32_t>(record, 44, 3);
    Put<uint32_t>(record, 48, 1);
    Put<uint64_t>(record, 64, 120);
    Put<uint64_t>(record, 72, 180);
    Put<uint64_t>(record, 80, 27);
    Put<uint64_t>(record, 88, 45);
    std::copy(message.begin(), message.end(), record.begin() + 100);
    return record;
}

bool WriteSlice(int index, const std::vector<Record> &records, const std::string &tail = "")
{
    std::ofstream file(TX_PATH + std::to_string(index), std::ios::binary);
    for (const auto &record : records)
    {
        file.write(reinterpret_cast<const char *>(record.data()), record.size());
    }
    file << tail;
    return file.good();
}
}  // namespace

TEST(MsprofTxParserLayout, RecordAndPayloadSizesMatchWireFormat)
{
    EXPECT_EQ(TX_RECORD_SIZE, sizeof(MsprofAdditionalInfo));
    EXPECT_EQ(TX_PAYLOAD_SIZE, sizeof(MsprofTxInfo));
    EXPECT_EQ(TX_PAYLOAD_SIZE, sizeof(MsprofAdditionalInfo::data));
}

class MsprofTxParserUTest : public testing::Test
{
   protected:
    void SetUp() override
    {
        Infra::DataInventory::GetInstance().Reset();
        Host::Cann::HashData::GetInstance().Clear();
        ASSERT_TRUE(File::CreateDir(HOST_PATH));
        ASSERT_TRUE(File::CreateDir(DATA_PATH));
    }

    void TearDown() override
    {
        Infra::DataInventory::GetInstance().Reset();
        Host::Cann::HashData::GetInstance().Clear();
        EXPECT_TRUE(File::RemoveDir(HOST_PATH, 0));
    }
};

TEST_F(MsprofTxParserUTest, OrdinaryMarkKeepsPayloadTimesAndFullLengthText)
{
    const std::string text(156, 'Z');
    auto mark = MakeRecord(0, text);
    Put<uint64_t>(mark, 56, 65538);
    ASSERT_TRUE(WriteSlice(0, {mark}));
    ASSERT_EQ(ANALYSIS_OK, KernelParserWorker(HOST_PATH).Run(false));
    Infra::DBRunner db(DB_PATH);
    using Row = std::tuple<int, int, std::string, int, int, int, std::string>;
    std::vector<Row> rows;
    ASSERT_TRUE(db.QueryData("SELECT pid,tid,event_type,payload_value,start_time,end_time,message FROM MsprofTx", rows));
    ASSERT_EQ(1u, rows.size());
    EXPECT_EQ(Row(42, 7, "push/pop", 65538, 120, 180, text), rows.front());
    EXPECT_FALSE(db.CheckTableExists("MsprofTxEx"));
    EXPECT_FALSE(db.CheckTableExists("MstxResourceName"));
}

TEST_F(MsprofTxParserUTest, ExtendedMarkJoinsOutOfOrderSlicesAndResolvesDomain)
{
    std::ofstream(DATA_PATH + "/unaging.additional.hash_dic.slice_0") << "45:training\n";
    auto last = MakeRecord(1, "step");
    Put<uint16_t>(last, 26, 1);
    Put<uint32_t>(last, 36, 43);  // Group by mark_id and take metadata from segment zero.
    ASSERT_TRUE(WriteSlice(0, {last}, "tail"));
    ASSERT_TRUE(WriteSlice(1, {MakeRecord(1, "first ")}));
    ASSERT_EQ(ANALYSIS_OK, KernelParserWorker(HOST_PATH).Run(false));
    const auto samples = Infra::DataInventory::GetInstance().GetHostPtr<MsprofTxHostRows>();
    ASSERT_NE(nullptr, samples);
    const OriMsprofTxExHostData expected = {{42, 7, "push/pop", 120, 180, 27, "training", "first step"}};
    EXPECT_EQ(expected, samples->extended);
    using Row = std::tuple<int, int, std::string, std::string>;
    std::vector<Row> rows;
    ASSERT_TRUE(Infra::DBRunner(DB_PATH).QueryData("SELECT pid,mark_id,domain,message FROM MsprofTxEx", rows));
    ASSERT_EQ(1u, rows.size());
    EXPECT_EQ(Row(42, 27, "training", "first step"), rows.front());
}

TEST_F(MsprofTxParserUTest, ResourceNamesDistinguishZeroStreamIdsFromAbsentIds)
{
    auto named = MakeRecord(2, "stream");
    Put<uint64_t>(named, 72, uint64_t{1} << 63);
    Put<uint64_t>(named, 80, UINT64_MAX);
    auto invalid = MakeRecord(2, "invalid");
    Put<uint32_t>(invalid, 44, 0);
    ASSERT_TRUE(WriteSlice(0, {invalid, named, MakeRecord(2, "cut\xe4\xb8")}));
    ASSERT_EQ(ANALYSIS_OK, KernelParserWorker(HOST_PATH).Run(false));
    using Row = std::tuple<std::string, std::string, int, int>;
    std::vector<Row> rows;
    ASSERT_TRUE(Infra::DBRunner(DB_PATH).QueryData(
        "SELECT resource_id,name,COALESCE(device_id,-1),COALESCE(stream_id,-1) FROM MstxResourceName ORDER BY rowid",
        rows));
    ASSERT_EQ(2u, rows.size());
    EXPECT_EQ(Row("18446744073709551615", "stream", 0, 0), rows[0]);
    EXPECT_EQ(Row("27", "cut\xef\xbf\xbd", -1, -1), rows[1]);
}

TEST_F(MsprofTxParserUTest, CompletedSliceIsSkippedAndMissingDomainUsesFallback)
{
    ASSERT_TRUE(WriteSlice(0, {MakeRecord(1, "already parsed")}));
    std::ofstream(TX_PATH + "0.complete").close();
    ASSERT_TRUE(WriteSlice(1, {MakeRecord(1, "new")}));
    ASSERT_EQ(ANALYSIS_OK, KernelParserWorker(HOST_PATH).Run(false));
    using Row = std::tuple<std::string, std::string>;
    std::vector<Row> rows;
    ASSERT_TRUE(Infra::DBRunner(DB_PATH).QueryData("SELECT domain,message FROM MsprofTxEx", rows));
    ASSERT_EQ(1u, rows.size());
    EXPECT_EQ(Row("invalid", "new"), rows.front());
}

TEST_F(MsprofTxParserUTest, EmptySliceDoesNotCreateDatabase)
{
    ASSERT_TRUE(WriteSlice(0, {}));
    EXPECT_EQ(ANALYSIS_OK, KernelParserWorker(HOST_PATH).Run(false));
    EXPECT_FALSE(File::Exist(DB_PATH));
    EXPECT_EQ(nullptr, Infra::DataInventory::GetInstance().GetHostPtr<MsprofTxHostRows>());
}
