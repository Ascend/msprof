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
 * -------------------------------------------------------------------------*/

#include "npu_op_mem_rec_summary_assembler.h"

#include <string>
#include <utility>
#include <vector>

#include "analysis/csrc/domain/data_process/system/npu_op_mem_rec_summary_processor.h"
#include "analysis/csrc/infrastructure/utils/file.h"

namespace Analysis
{
namespace Application
{
using namespace Analysis::Domain;
using namespace Analysis::Utils;
using namespace Analysis::Common;

NpuOpMemRecSummaryAssembler::NpuOpMemRecSummaryAssembler(const std::string &name, const std::string &profPath)
    : SummaryAssembler(name, profPath)
{
    // 与文档及 npu_module_mem 一致：首列输出 Device_id，末列输出 Device。
    headers_ = {"Device_id", "Component", "Timestamp(us)", "Total Allocated(KB)", "Total Reserved(KB)", "Device"};
}

uint8_t NpuOpMemRecSummaryAssembler::AssembleData()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    const auto data = dataInventory.GetPtr<std::vector<NpuOpMemRecSummaryData>>();
    if (data == nullptr || data->empty())
    {
        WARN("No data to export memory record summary");
        return DATA_NOT_EXIST;
    }
    const auto base = File::PathJoin({profPath_, Analysis::Common::OUTPUT_PATH, MEMORY_RECORD_NAME});
    auto &consumer = DeliverableConsumer::Instance();
    consumer.StartCsv(base, headers_, {}, "", 0);
    std::vector<std::vector<std::string>> batch;
    for (const auto &item : *data)
    {
        batch.emplace_back(std::vector<std::string>{
            std::to_string(item.deviceId), item.component, DivideByPowersOfTenWithPrecision(item.timestamp, true),
            DoubleToStr(static_cast<double>(item.totalAllocateMemory) / BYTE_SIZE),
            DoubleToStr(static_cast<double>(item.totalReserveMemory) / BYTE_SIZE), item.deviceType});
        if (batch.size() >= CSV_ROW_BATCH)
        {
            consumer.AppendCsv(base, batch);
            batch.clear();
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
