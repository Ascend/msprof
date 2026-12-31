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

#ifndef ANALYSIS_APPLICATION_SUMMARY_SYS_IO_SUMMARY_ASSEMBLER_H
#define ANALYSIS_APPLICATION_SUMMARY_SYS_IO_SUMMARY_ASSEMBLER_H

#include <cstdint>
#include <string>
#include <vector>

#include "analysis/csrc/application/summary/summary_assembler.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/sys_io_data.h"
#include "analysis/csrc/infrastructure/utils/file.h"

namespace Analysis
{
namespace Application
{
template <typename T>
class SysIOSummaryAssembler : public SummaryAssembler
{
   public:
    SysIOSummaryAssembler(const std::string &name, const std::string &profPath, const std::string &fileName)
        : SummaryAssembler(name, profPath), fileName_(fileName)
    {
        headers_ = {"Device_id",  "Timestamp(us)",   "Bandwidth(MB/s)",   "Rx Bandwidth efficiency(%)",
                    "rxPacket/s", "rxError rate(%)", "rxDropped rate(%)", "Tx Bandwidth efficiency(%)",
                    "txPacket/s", "txError rate(%)", "txDropped rate(%)", "funcId"};
    }

   private:
    uint8_t AssembleData() override
    {
        DataInventory &dataInventory = DataInventory::GetInstance();
        const auto data = dataInventory.GetPtr<std::vector<T>>();
        if (data == nullptr || data->empty())
        {
            return DATA_NOT_EXIST;
        }
        const auto fileName = Utils::File::PathJoin({profPath_, Common::OUTPUT_PATH, fileName_});
        res_.clear();
        for (const auto &group : *data)
        {
            for (const auto &row : group.sysIOReportData)
            {
                res_.push_back({std::to_string(row.deviceId),
                                Utils::DivideByPowersOfTenWithPrecision(row.timestamp, true),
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

    std::string fileName_;
};

class NicSummaryAssembler : public SysIOSummaryAssembler<Domain::NicReportData>
{
   public:
    NicSummaryAssembler(const std::string &name, const std::string &profPath)
        : SysIOSummaryAssembler<Domain::NicReportData>(name, profPath, NIC_SUMMARY_NAME)
    {
    }
};

class RoCESummaryAssembler : public SysIOSummaryAssembler<Domain::RoceReportData>
{
   public:
    RoCESummaryAssembler(const std::string &name, const std::string &profPath)
        : SysIOSummaryAssembler<Domain::RoceReportData>(name, profPath, ROCE_SUMMARY_NAME)
    {
    }
};
}  // namespace Application
}  // namespace Analysis

#endif  // ANALYSIS_APPLICATION_SUMMARY_SYS_IO_SUMMARY_ASSEMBLER_H
