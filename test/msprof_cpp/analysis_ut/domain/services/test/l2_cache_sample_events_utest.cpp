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

#include <string>
#include <vector>

#include "analysis/csrc/domain/services/l2_cache/l2_cache_sample_events.h"
#include "analysis/csrc/infrastructure/utils/utils.h"
#include "gtest/gtest.h"

namespace Analysis
{
namespace Domain
{
namespace
{
std::vector<std::string> Parse(const std::string &raw)
{
    SampleInfo sample;
    sample.l2CacheTaskProfilingEventsStr = raw;
    return ParseL2CacheEventsFromSample(sample);
}

std::vector<std::string> TakeWhitelistedEvents(size_t count)
{
    std::vector<std::string> events;
    for (const auto &event : L2CacheEventSet())
    {
        events.push_back(event);
        if (events.size() == count)
        {
            break;
        }
    }
    return events;
}
}  // namespace

TEST(L2CacheSampleEventsUTest, EmptyRawYieldsNoEvents) { EXPECT_TRUE(Parse("").empty()); }

TEST(L2CacheSampleEventsUTest, TrimsAndLowercasesEachEvent)
{
    EXPECT_EQ((std::vector<std::string>{"0x59", "0x5b"}), Parse(" 0x59 , 0x5B "));
}

TEST(L2CacheSampleEventsUTest, AcceptsExactlyMaxEvents)
{
    const auto events = TakeWhitelistedEvents(L2_CACHE_MAX_EVENTS);
    ASSERT_EQ(L2_CACHE_MAX_EVENTS, events.size());
    EXPECT_EQ(events, Parse(Utils::Join(events, ",")));
}

TEST(L2CacheSampleEventsUTest, RejectsMoreThanMaxEvents)
{
    const auto events = TakeWhitelistedEvents(L2_CACHE_MAX_EVENTS + 1);
    ASSERT_EQ(L2_CACHE_MAX_EVENTS + 1, events.size());
    EXPECT_TRUE(Parse(Utils::Join(events, ",")).empty());
}

TEST(L2CacheSampleEventsUTest, RejectsUnknownEvent) { EXPECT_TRUE(Parse("0x59,0xdead").empty()); }

TEST(L2CacheSampleEventsUTest, RejectsEmptyTokenAmongValidEvents)
{
    // 逗号分隔后出现空项，说明配置写错，整段配置作废而不是跳过空项
    EXPECT_TRUE(Parse("0x59,,").empty());
    EXPECT_TRUE(Parse("0x59,").empty());
}

TEST(L2CacheSampleEventsUTest, AcceptsEachWhitelistedEventIndividually)
{
    for (const auto &event : L2CacheEventSet())
    {
        EXPECT_EQ(std::vector<std::string>{event}, Parse(event)) << event;
    }
}
}  // namespace Domain
}  // namespace Analysis
