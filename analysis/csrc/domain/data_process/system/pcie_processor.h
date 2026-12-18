/* -------------------------------------------------------------------------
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
 * -------------------------------------------------------------------------*/

#ifndef ANALYSIS_DOMAIN_PCIE_PROCESSOR_H
#define ANALYSIS_DOMAIN_PCIE_PROCESSOR_H

#include <memory>

#include "analysis/csrc/domain/data_process/data_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_llc_pcie.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/pcie_data.h"

namespace Analysis
{
namespace Domain
{
// device_id, timestamp, tx_p_bandwidth_min, tx_p_bandwidth_max, tx_p_bandwidth_avg, tx_np_bandwidth_min,
// tx_np_bandwidth_max, tx_np_bandwidth_avg, tx_cpl_bandwidth_min, tx_cpl_bandwidth_max, tx_cpl_bandwidth_avg,
// tx_np_latency_min, tx_np_latency_max, tx_np_latency_avg, rx_p_bandwidth_min, rx_p_bandwidth_max,
// rx_p_bandwidth_avg, rx_np_bandwidth_min, rx_np_bandwidth_max, rx_np_bandwidth_avg, rx_cpl_bandwidth_min,
// rx_cpl_bandwidth_max, rx_cpl_bandwidth_avg
using PCIeDataFormat =
    std::vector<std::tuple<uint16_t, uint64_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                           uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                           uint32_t, uint32_t, uint32_t, uint32_t, uint32_t>>;

// 该类用于处理pcie数据
class PCIeProcessor : public DataProcessor
{
   public:
    PCIeProcessor() = default;
    explicit PCIeProcessor(const std::string& profPaths);

   private:
    bool Process() override;
    bool LoadData(const std::string& dbPath, const DBInfo& pcieDB, std::vector<HalPcieData>& data);
    bool FormatData(const Utils::LocaltimeContext& localtimeContext, const std::vector<HalPcieData>& pcieData,
                    std::vector<PCIeData>& processedData);
    // 数据中心路径：直接消费交接行（整表一次取出，逐设备格式化）。
    bool ProcessFromInventory(uint16_t deviceId, const std::vector<HalPcieData>& samples, std::vector<PCIeData>& res);
    // 读库路径：独立实现，后续数据中心全覆盖后可直接删除本方法。
    bool ProcessFromSqlite(const std::string& devicePath, std::vector<PCIeData>& res);
    // 两条路径共用的时间对齐与格式化。
    bool FormatDeviceData(uint16_t deviceId, const std::vector<HalPcieData>& pcieData,
                          std::vector<PCIeData>& processedData);
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_PCIE_PROCESSOR_H
