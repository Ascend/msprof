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

#ifndef ANALYSIS_APPLICATION_SUMMARY_ASSEMBLER_H
#define ANALYSIS_APPLICATION_SUMMARY_ASSEMBLER_H

#include <cstdint>
#include <map>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/application/deliverable_consumer.h"
#include "analysis/csrc/application/summary/summary_constant.h"
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Application
{
using namespace Analysis::Infra;
class SummaryAssembler
{
   public:
    SummaryAssembler() = default;
    SummaryAssembler(const std::string &name, const std::string &profPath) : processorName_(name), profPath_(profPath)
    {
    }
    bool Run(DataInventory &dataInventory)
    {
        INFO("Begin to Assemble % data", processorName_);
        // The consumer status is process wide. Only a failure that appears while this assembler runs
        // belongs to this deliverable; an earlier one was already reported by its own assembler.
        const bool okBeforeWrite = DeliverableConsumer::Instance().Ok();
        auto res = AssembleData(dataInventory);
        if (res == ASSEMBLE_SUCCESS)
        {
            if (!DeliverableConsumer::Instance().Ok())
            {
                if (okBeforeWrite)
                {
                    ERROR("Export % data failed", processorName_);
                }
                else
                {
                    WARN("Export % data skipped, the consumer failed on an earlier deliverable", processorName_);
                }
                return false;
            }
            INFO("Assemble and export % data success", processorName_);
            return true;
        }
        else if (res == DATA_NOT_EXIST)
        {
            WARN("No need to Export % data", processorName_);
            return true;
        }
        else
        {
            ERROR("Export % data failed", processorName_);
            return false;
        }
    }

   protected:
    static std::string FormatFloatForCsv(double value)
    {
        auto text = Utils::DoubleToStr(value, 3);
        // Keep the decimal suffix on integral values for Python CSV compatibility.
        return text.find('.') == std::string::npos ? text + ".0" : text;
    }

    std::string processorName_;
    std::string profPath_;
    std::vector<std::vector<std::string>> res_;
    std::vector<std::string> headers_;
    // Hand the assembled rows to the consumer. It decides when and how much to write.
    virtual void WriteToFile(const std::string &filePath, const std::set<int> &maskCols)
    {
        DeliverableConsumer::Instance().WriteCsv(filePath, headers_, res_, maskCols, "");
    }

   private:
    virtual uint8_t AssembleData(DataInventory &dataInventory) = 0;
};
}  // namespace Application
}  // namespace Analysis
#endif  // ANALYSIS_APPLICATION_SUMMARY_ASSEMBLER_H
