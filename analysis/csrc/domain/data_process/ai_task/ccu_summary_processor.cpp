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

#include "analysis/csrc/domain/data_process/ai_task/ccu_summary_processor.h"

#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/utils/common_constant.h"
#include "analysis/csrc/infrastructure/utils/time_utils.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Utils;
using namespace Analysis::Common;

CCUChannelSummaryProcessor::CCUChannelSummaryProcessor(const std::string &profPath) : CCUDataProcessor(profPath) {}

bool CCUChannelSummaryProcessor::Process()
{
    std::vector<CCUChannelSummaryData> channels;
    std::vector<CCUChannelV62SummaryData> channelsV62;
    for (const auto &devicePath : File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX))
    {
        if (!ProcessSingleDevice(devicePath, channels, channelsV62))
        {
            return false;
        }
    }
    if (!channels.empty() && !channelsV62.empty())
    {
        ERROR("Cannot export different CCU channel schemas in one CSV, profPath is %.", profPath_);
        return false;
    }
    return channels.empty() ? SaveToDataInventory(std::move(channelsV62), PROCESSOR_NAME_CCU_CHANNEL)
                            : SaveToDataInventory(std::move(channels), PROCESSOR_NAME_CCU_CHANNEL);
}

bool CCUChannelSummaryProcessor::ProcessSingleDevice(const std::string &devicePath,
                                                     std::vector<CCUChannelSummaryData> &channels,
                                                     std::vector<CCUChannelV62SummaryData> &channelsV62)
{
    CCUTimeContext context;
    if (!ResolveDeviceId(devicePath, context.deviceId))
    {
        return false;
    }
    DeviceRows<CcuChannelV62Row> v62(context.deviceId);
    if (v62.IsCached())
    {
        return ProcessV62Device(context, v62.Get(), channelsV62);
    }
    DeviceRows<CcuChannelRow> v61(context.deviceId);
    if (!v61.Load(devicePath, LoadChannel))
    {
        return false;
    }
    const auto &rows = v61.Get();
    if (rows.empty())
    {
        return v61.IsCached() ||
               (v62.Load(devicePath, LoadChannelV62Data) && ProcessV62Device(context, v62.Get(), channelsV62));
    }
    if (!LoadTimeContext(context) || context.params.freq <= 0 || !Reserve(channels, channels.size() + rows.size()))
    {
        return false;
    }
    const auto bandwidthMBps = [&context](uint64_t delay)
    {
        constexpr double PACKET_BYTES = 4096.0;
        return delay == 0 ? 0.0 : PACKET_BYTES / DurationUs(0, delay, context.params.freq);
    };
    for (const auto &row : rows)
    {
        auto timestamp = GetTimeFromSyscnt(row.timestamp, context.params);
        // OriginChannel 的 *_bw 列保存的是时延，最小时延对应最大带宽。
        channels.push_back({context.deviceId, row.channelId, GetLocalTime(timestamp, context.record).Uint64(),
                            bandwidthMBps(row.minBw), bandwidthMBps(row.maxBw), bandwidthMBps(row.avgBw)});
    }
    return true;
}

bool CCUChannelSummaryProcessor::ProcessV62Device(CCUTimeContext &context, const OriCCUChannelV62Data &channelData,
                                                  std::vector<CCUChannelV62SummaryData> &allData)
{
    if (channelData.empty())
    {
        return true;
    }
    if (!LoadTimeContext(context) || !Reserve(allData, allData.size() + channelData.size()))
    {
        return false;
    }
    for (const auto &sample : channelData)
    {
        CCUChannelV62SummaryData data;
        auto timestamp = GetTimeFromSyscnt(sample.syscnt, context.params);
        data.timestamp = GetLocalTime(timestamp, context.record).Uint64();
        data.avgDelay = sample.avgDelay;
        data.maxDelay = sample.maxDelay;
        data.deviceId = context.deviceId;
        data.channelId = sample.channelId;
        data.dieId = sample.dieId;
        allData.emplace_back(data);
    }
    return true;
}
}  // namespace Domain
}  // namespace Analysis
