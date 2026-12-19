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

#ifndef ANALYSIS_DOMAIN_SERVICES_PARSER_CCU_CCU_PARSER_H
#define ANALYSIS_DOMAIN_SERVICES_PARSER_CCU_CCU_PARSER_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "analysis/csrc/infrastructure/process/include/process.h"

namespace Analysis
{
namespace Domain
{

namespace CCUV61
{

struct MissionRecord
{
    uint32_t streamId;
    uint32_t taskId;
    uint16_t lpInstrId;
    uint64_t lpStartTime;
    uint64_t lpEndTime;
    uint16_t setckeBitInstrId;
    uint64_t setckeBitStartTime;
    uint32_t relId;
    uint64_t relEndTime;
};

struct ChannelRecord
{
    uint32_t channelId;
    uint64_t timestamp;
    uint32_t maxBw;
    uint32_t minBw;
    uint32_t avgBw;
};

struct MissionDataSet
{
    std::vector<MissionRecord> records;
    std::vector<std::string> completedFiles;
    bool hasCompletedFiles = false;
};

struct ChannelDataSet
{
    std::vector<ChannelRecord> records;
    std::vector<std::string> completedFiles;
    bool hasCompletedFiles = false;
};

}  // namespace CCUV61

namespace CCUV62
{

struct ChannelRecord
{
    uint16_t channelId;
    uint64_t syscnt;
    uint32_t maxDelay;
    uint32_t avgDelay;
    uint32_t dieId;
};

struct ChannelDataSet
{
    std::vector<ChannelRecord> records;
    std::vector<std::string> completedFiles;
    bool hasCompletedFiles = false;
};

}  // namespace CCUV62

class CCUMissionParser final : public Infra::Process
{
   private:
    uint32_t ProcessEntry(const Infra::Context& context) override;
    static bool DecodeV6_1(const uint8_t* data, size_t size, std::vector<CCUV61::MissionRecord>& records);
};

class CCUChannelParser final : public Infra::Process
{
   private:
    uint32_t ProcessEntry(const Infra::Context& context) override;
    static bool DecodeV6_1(const uint8_t* data, size_t size, std::vector<CCUV61::ChannelRecord>& records);
    static bool DecodeV6_2(const uint8_t* data, size_t size, uint32_t dieId,
                           std::vector<CCUV62::ChannelRecord>& records);
};

}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_SERVICES_PARSER_CCU_CCU_PARSER_H
