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

#include "analysis/csrc/domain/data_process/ai_task/ccu_channel_v62_processor.h"

#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/utils/time_utils.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Utils;
using namespace Analysis::Common;

CCUChannelV62Processor::CCUChannelV62Processor(const std::string &profPath) : CCUDataProcessor(profPath) {}

bool CCUChannelV62Processor::Process()
{
    std::vector<CCUChannelV62SummaryData> allData;
    bool flag = true;
    for (const auto &devicePath : File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX))
    {
        flag = ProcessSingleDevice(devicePath, allData) && flag;
    }
    if (!SaveToDataInventory<CCUChannelV62SummaryData>(std::move(allData), PROCESSOR_NAME_CCU_CHANNEL))
    {
        ERROR("Save ccu channel v6.2 summary data to DataInventory failed, profPath is %.", profPath_);
        return false;
    }
    return flag;
}

bool CCUChannelV62Processor::ProcessSingleDevice(const std::string &devicePath,
                                                 std::vector<CCUChannelV62SummaryData> &allData)
{
    OriCCUChannelV62Data channelData;
    if (!LoadChannelV62Data(devicePath, channelData))
    {
        ERROR("Load v6.2 ccu channel data failed, device path is %.", devicePath);
        return false;
    }
    if (channelData.empty())
    {
        return true;
    }
    CCUTimeContext timeContext;
    if (!LoadTimeContext(devicePath, timeContext))
    {
        return false;
    }
    if (!Reserve(allData, allData.size() + channelData.size()))
    {
        return false;
    }
    for (const auto &sample : channelData)
    {
        CCUChannelV62SummaryData data;
        HPFloat start = GetTimeFromSyscnt(sample.syscnt, timeContext.params);
        data.timestamp = GetLocalTime(start, timeContext.record).Uint64();
        data.avgDelay = sample.avgDelay;
        data.maxDelay = sample.maxDelay;
        data.deviceId = timeContext.deviceId;
        data.channelId = sample.channelId;
        data.dieId = sample.dieId;
        allData.emplace_back(data);
    }
    return true;
}
}  // namespace Domain
}  // namespace Analysis
