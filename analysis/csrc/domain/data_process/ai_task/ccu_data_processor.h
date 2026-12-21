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

#ifndef ANALYSIS_DOMAIN_CCU_DATA_PROCESSOR_H
#define ANALYSIS_DOMAIN_CCU_DATA_PROCESSOR_H

#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

#include "analysis/csrc/domain/data_process/data_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_ccu.h"
#include "analysis/csrc/infrastructure/dfx/log.h"
#include "analysis/csrc/infrastructure/utils/time_utils.h"

namespace Analysis
{
namespace Domain
{
using OriCCUMissionData =
    std::vector<std::tuple<uint32_t, uint32_t, uint16_t, uint16_t, uint64_t, uint64_t, std::string>>;
using OriCCUChannelData = std::vector<std::tuple<uint16_t, uint64_t, uint64_t, uint64_t, uint64_t>>;
using OriCCUWaitSignalData =
    std::vector<std::tuple<uint32_t, uint32_t, uint16_t, uint16_t, uint32_t, uint16_t, uint32_t>>;
using OriCCUGroupData =
    std::vector<std::tuple<uint32_t, uint32_t, uint16_t, uint16_t, std::string, std::string, std::string, uint64_t>>;
using OriCCULoopGroupV62Data = std::vector<std::tuple<uint32_t, uint16_t, uint64_t, uint64_t, uint16_t>>;
using OriCCUSetCKBV62Row = std::tuple<uint32_t, uint16_t, uint16_t, uint16_t, int64_t, uint64_t, std::string, uint16_t,
                                      uint16_t, uint16_t, uint16_t>;
using OriCCUSetCKBV62Data = std::vector<OriCCUSetCKBV62Row>;

// A stored v6.2 channel sample: the syscnt is already restored, the delays are raw hardware counters.
using CCUChannelV62Sample = CcuChannelV62Row;
using OriCCUChannelV62Data = std::vector<CCUChannelV62Sample>;

// Per-device conversion data shared by the CCU mission timeline and channel summary.
struct CCUTimeContext
{
    uint16_t deviceId = UINT16_MAX;
    Utils::SyscntConversionParams params;
    Utils::ProfTimeRecord record;
};

class CCUDataProcessor : public DataProcessor
{
   protected:
    using DataProcessor::DataProcessor;
    // ccu_add_info.db 的 host 侧附加信息：优先取数据中心（键为 Common::HOST_ID），
    // 数据中心缺失的表才回退读中间库。
    bool LoadHostAddInfo(std::vector<CcuWaitSignalRow> &waitSignalData, std::vector<CcuGroupInfoRow> &groupData);
    bool LoadTimeContext(const std::string &devicePath, CCUTimeContext &timeContext);
    // v6.2 channel 样本：优先取数据中心（键为 deviceId），缺失时回退读 OriginChannelV62。
    bool LoadChannelV62Data(const std::string &devicePath, OriCCUChannelV62Data &channelData);

    template <typename Rows>
    bool QueryCcuTable(const std::string &dbPath, DBInfo &dbInfo, const std::string &sql, Rows &rows,
                       const std::string &dataName)
    {
        const auto status = CheckPathAndTable(dbPath, dbInfo, false);
        if (status != CHECK_SUCCESS)
        {
            return status != CHECK_FAILED;
        }
        if (!dbInfo.dbRunner->QueryData(sql, rows))
        {
            ERROR("Query % data failed, db path is %.", dataName, dbPath);
            return false;
        }
        return true;
    }
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_CCU_DATA_PROCESSOR_H
