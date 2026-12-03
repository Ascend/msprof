/* -------------------------------------------------------------------------
 * This file is part of the MindStudio project.
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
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

#include "analysis/csrc/application/summary/pcie_summary_assembler.h"

#include <algorithm>

#include "analysis/csrc/application/summary/summary_constant.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/pcie_data.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Application
{
using namespace Analysis::Domain;
namespace
{
std::string FormatMetric(double value)
{
    auto text = Utils::DoubleToStr(value, 3);
    // Python CSV serializes integral bandwidth and latency values as floats.
    return text.find('.') == std::string::npos ? text + ".0" : text;
}
}  // namespace

PcieSummaryAssembler::PcieSummaryAssembler(const std::string& name, const std::string& profPath)
    : SummaryAssembler(name, profPath)
{
    headers_ = {"Device_id", "Mode", "Min", "Max", "Avg"};
}

uint8_t PcieSummaryAssembler::AssembleData(Infra::DataInventory& dataInventory)
{
    const auto data = dataInventory.GetPtr<std::vector<PCIeSummaryData>>();
    if (data == nullptr || data->empty())
    {
        return DATA_NOT_EXIST;
    }
    const std::string fileName = Utils::File::PathJoin({profPath_, Analysis::Common::OUTPUT_PATH, PCIE_SUMMARY_NAME});
    auto& consumer = DeliverableConsumer::Instance();
    consumer.StartCsv(fileName, headers_, {}, "", data->size() * 7);
    std::vector<std::vector<std::string>> batch;
    batch.reserve(std::min(CSV_ROW_BATCH, data->size() * 7));
    for (const auto& item : *data)
    {
        const auto append = [&batch, &consumer, &fileName, &item](const std::string& mode,
                                                                  const PCIeSummaryMetric& metric, double divisor)
        {
            batch.push_back({std::to_string(item.deviceId), mode, FormatMetric(metric.min / divisor),
                             FormatMetric(metric.max / divisor), FormatMetric(metric.avg / divisor)});
            if (batch.size() >= CSV_ROW_BATCH)
            {
                consumer.AppendCsv(fileName, batch);
                batch.clear();
            }
        };
        // B/us and decimal MB/s have the same numeric value; latency is stored in ns.
        append("Tx_p_avg(MB/s)", item.txPost, 1);
        append("Tx_np_avg(MB/s)", item.txNonpost, 1);
        append("Tx_cpl_avg(MB/s)", item.txCpl, 1);
        append("Tx_latency_avg(us)", item.txNonpostLatency, Common::MILLI_SECOND);
        append("Rx_p_avg(MB/s)", item.rxPost, 1);
        append("Rx_np_avg(MB/s)", item.rxNonpost, 1);
        append("Rx_cpl_avg(MB/s)", item.rxCpl, 1);
    }
    if (!batch.empty())
    {
        consumer.AppendCsv(fileName, batch);
    }
    consumer.FinishCsv(fileName);
    return ASSEMBLE_SUCCESS;
}
}  // namespace Application
}  // namespace Analysis
