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

#include "analysis/csrc/application/summary/roce_summary_assembler.h"

#include <string>
#include <vector>

#include "analysis/csrc/domain/entities/viewer_data/system/include/sys_io_data.h"
#include "analysis/csrc/infrastructure/utils/file.h"

namespace Analysis
{
namespace Application
{
RoCESummaryAssembler::RoCESummaryAssembler(const std::string &name, const std::string &profPath)
    : SummaryAssembler(name, profPath)
{
    headers_ = {"Device_id",  "Timestamp(us)",   "Bandwidth(MB/s)",   "Rx Bandwidth efficiency(%)",
                "rxPacket/s", "rxError rate(%)", "rxDropped rate(%)", "Tx Bandwidth efficiency(%)",
                "txPacket/s", "txError rate(%)", "txDropped rate(%)", "funcId"};
}

uint8_t RoCESummaryAssembler::AssembleData()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    const auto data = dataInventory.GetPtr<std::vector<Domain::RoceReportData>>();
    if (data == nullptr || data->empty())
    {
        return DATA_NOT_EXIST;
    }
    const auto fileName = Utils::File::PathJoin({profPath_, Common::OUTPUT_PATH, ROCE_SUMMARY_NAME});
    res_.clear();
    for (const auto &group : *data)
    {
        for (const auto &row : group.sysIOReportData)
        {
            res_.push_back({std::to_string(row.deviceId), Utils::DivideByPowersOfTenWithPrecision(row.timestamp, true),
                            FormatFloatForCsv(row.bandwidth), FormatFloatForCsv(row.rxBandwidthEfficiency),
                            FormatFloatForCsv(row.rxPacketRate), FormatFloatForCsv(row.rxErrorRate),
                            FormatFloatForCsv(row.rxDroppedRate), FormatFloatForCsv(row.txBandwidthEfficiency),
                            FormatFloatForCsv(row.txPacketRate), FormatFloatForCsv(row.txErrorRate),
                            FormatFloatForCsv(row.txDroppedRate), std::to_string(row.funcId)});
        }
    }
    if (res_.empty())
    {
        return DATA_NOT_EXIST;
    }
    WriteToFile(fileName, {});
    return ASSEMBLE_SUCCESS;
}
}  // namespace Application
}  // namespace Analysis
