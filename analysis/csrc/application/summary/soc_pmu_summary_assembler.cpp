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

#include "analysis/csrc/application/summary/soc_pmu_summary_assembler.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "analysis/csrc/domain/data_process/system/soc_pmu_processor.h"
#include "analysis/csrc/infrastructure/utils/file.h"

using namespace Analysis::Common;

namespace Analysis
{
namespace Application
{
SocPmuSummaryAssembler::SocPmuSummaryAssembler(const std::string &name, const std::string &path)
    : SummaryAssembler(name, path)
{
    headers_ = {"Device_id", "Stream Id", "Task Id", "TLB Hit Rate", "TLB Miss Rate"};
}

uint8_t SocPmuSummaryAssembler::AssembleData()
{
    DataInventory &inventory = DataInventory::GetInstance();

    const auto data = inventory.GetPtr<std::vector<Domain::SocPmuSummaryData>>();
    if (!data || data->empty())
    {
        return DATA_NOT_EXIST;
    }
    const bool hasNames =
        std::any_of(data->begin(), data->end(), [](const Domain::SocPmuSummaryData &item) { return item.hasOpName; });
    auto headers = headers_;
    if (hasNames)
    {
        headers.emplace_back("Op Name");
    }
    const auto base = Utils::File::PathJoin({profPath_, Analysis::Common::OUTPUT_PATH, "soc_pmu"});
    auto &consumer = DeliverableConsumer::Instance();
    consumer.StartCsv(base, headers, {}, "", 0);
    std::vector<std::vector<std::string>> batch;
    for (const auto &device : *data)
    {
        for (auto values : device.rows)
        {
            values.insert(values.begin(), std::to_string(device.deviceId));
            if (hasNames && !device.hasOpName)
            {
                values.emplace_back(NA);
            }
            batch.emplace_back(std::move(values));
            if (batch.size() >= CSV_ROW_BATCH)
            {
                consumer.AppendCsv(base, batch);
                batch.clear();
            }
        }
    }
    if (!batch.empty())
    {
        consumer.AppendCsv(base, batch);
    }
    consumer.FinishCsv(base);
    return ASSEMBLE_SUCCESS;
}
}  // namespace Application
}  // namespace Analysis
