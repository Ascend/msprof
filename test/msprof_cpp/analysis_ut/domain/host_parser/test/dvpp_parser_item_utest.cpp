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

#include <string>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_dvpp_data.h"
#include "analysis/csrc/domain/services/parser/parser_item/dvpp_parser_item.h"
#include "analysis/csrc/domain/services/parser/parser_item_factory.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "gtest/gtest.h"

using namespace Analysis;
using namespace Analysis::Domain;

namespace
{
int ParseLine(const std::string &line, bool hasDvppId, HalDvppData &data)
{
    std::vector<char> buffer(line.begin(), line.end());
    return DvppParseItem(reinterpret_cast<uint8_t *>(buffer.data()), static_cast<uint32_t>(buffer.size()),
                         reinterpret_cast<uint8_t *>(&data), hasDvppId ? 1 : 0);
}
}  // namespace

TEST(DvppParserItemUTest, ShouldParseLineWithoutDvppId)
{
    HalDvppData data;
    ASSERT_EQ(ParseLine("1719621074.663 0 1 100 10 12% 1 2 3% 4 5", false, data), ANALYSIS_OK);
    EXPECT_DOUBLE_EQ(data.timestamp, 1719621074.663);
    EXPECT_EQ(data.dvppId, "0");
    EXPECT_EQ(data.engineType, "0");
    EXPECT_EQ(data.engineId, "1");
    EXPECT_DOUBLE_EQ(data.allTime, 100.0);
    EXPECT_DOUBLE_EQ(data.allFrame, 10.0);
    EXPECT_EQ(data.allUtilization, "12%");
    EXPECT_DOUBLE_EQ(data.lastFrame, 5.0);
}

TEST(DvppParserItemUTest, ShouldParseLineWithDvppId)
{
    HalDvppData data;
    ASSERT_EQ(ParseLine("1719621074.663 3 2 7 100 10 12% 1 2 3% 4 5", true, data), ANALYSIS_OK);
    EXPECT_EQ(data.dvppId, "3");
    EXPECT_EQ(data.engineType, "2");
    EXPECT_EQ(data.engineId, "7");
}

TEST(DvppParserItemUTest, ShouldRejectInvalidLine)
{
    HalDvppData data;
    EXPECT_EQ(ParseLine("1719621074.663 abc 1 100 10 12% 1 2 3% 4 5", false, data), ANALYSIS_ERROR);
    EXPECT_EQ(ParseLine("1719621074.663 0 1 100 10 12%", false, data), ANALYSIS_ERROR);
    EXPECT_EQ(ParseLine("", false, data), ANALYSIS_ERROR);
    EXPECT_EQ(ParseLine("1719621074.663 0 1 xxx 10 12% 1 2 3% 4 5", false, data), ANALYSIS_ERROR);
}

TEST(DvppParserItemUTest, ShouldAcceptColonTimestamp)
{
    HalDvppData data;
    ASSERT_EQ(ParseLine("1719621074:663 0 1 100 10 12% 1 2 3% 4 5", false, data), ANALYSIS_OK);
    EXPECT_DOUBLE_EQ(data.timestamp, 1719621074.663);
}

TEST(DvppParserItemUTest, ShouldBeRegisteredInParserItemFactory)
{
    // The static registration in dvpp_parser_item.cpp must survive linking, otherwise the parser
    // cannot obtain its item at runtime.
    const auto item = ParserItemFactory::GetParseItem(DVPP_PARSER, DVPP_ITEM_TYPE);
    ASSERT_NE(item, nullptr);

    HalDvppData data;
    std::vector<char> buffer{'1', '0', '0', ' ', '0', ' ', '1', ' ', '5', ' ', '1', ' ', '1', '%', ' ',
                             '0', ' ', '0', ' ', '0', '%', ' ', '0', ' ', '0'};
    EXPECT_EQ(item(reinterpret_cast<uint8_t *>(buffer.data()), static_cast<uint32_t>(buffer.size()),
                   reinterpret_cast<uint8_t *>(&data), 0),
              ANALYSIS_OK);
    EXPECT_EQ(data.engineType, "0");
    EXPECT_DOUBLE_EQ(data.timestamp, 100.0);
}

TEST(DvppParserItemUTest, ShouldRejectNullInput)
{
    HalDvppData data;
    EXPECT_EQ(DvppParseItem(nullptr, 0, reinterpret_cast<uint8_t *>(&data), 0), ANALYSIS_ERROR);
    EXPECT_EQ(DvppParseItem(nullptr, 10, nullptr, 0), ANALYSIS_ERROR);
}
