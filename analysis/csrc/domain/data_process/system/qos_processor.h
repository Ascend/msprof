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
#ifndef ANALYSIS_DOMAIN_QOS_PROCESSOR_H
#define ANALYSIS_DOMAIN_QOS_PROCESSOR_H

#include <memory>

#include "analysis/csrc/domain/data_process/data_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_qos.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/qos_data.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Utils;

// timestamp, die_id, bw1, ..., bw10：中间库行的列序，仅用于 DB 回退路径
using OriQosData = std::vector<std::tuple<double, int32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                                          uint32_t, uint32_t, uint32_t, uint32_t>>;
// 该类用于定义处理qos.db中QosBwData表
class QosProcessor : public DataProcessor
{
   public:
    QosProcessor() = default;
    explicit QosProcessor(const std::string &profPath);

   private:
    bool Process() override;
    // 数据中心路径：直接消费交接行（整表一次取出，逐设备格式化）。
    bool ProcessFromInventory(uint16_t deviceId, const std::vector<HalQosBwData> &samples,
                              std::vector<QosData> &allProcessedData);
    // 读库路径：独立实现，后续数据中心全覆盖后可直接删除本方法。
    bool ProcessFromSqlite(const std::string &devicePath, std::vector<QosData> &allProcessedData);
    std::vector<HalQosBwData> LoadData(const DBInfo &qosDB);
    std::vector<QosData> FormatData(const std::vector<HalQosBwData> &bwData, const LocaltimeContext &localtimeContext);
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_QOS_PROCESSOR_H
