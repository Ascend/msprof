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

#include "analysis/csrc/application/summary/ddr_summary_assembler.h"

#include <string>
#include <vector>

#include "analysis/csrc/domain/entities/viewer_data/system/include/ddr_data.h"
#include "analysis/csrc/infrastructure/utils/file.h"

namespace Analysis
{
namespace Application
{
DdrSummaryAssembler::DdrSummaryAssembler(const std::string &name, const std::string &profPath)
    : SummaryAssembler(name, profPath)
{
    headers_ = {"Device_id", "Metric", "Read(MB/s)", "Write(MB/s)"};
}

uint8_t DdrSummaryAssembler::AssembleData()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    const auto data = dataInventory.GetPtr<std::vector<Domain::DDRData>>();
    if (data == nullptr || data->empty())
    {
        return DATA_NOT_EXIST;
    }
    const auto fileName = Utils::File::PathJoin({profPath_, Common::OUTPUT_PATH, DDR_SUMMARY_NAME});
    res_.clear();
    constexpr double bytesPerMb = Common::BYTE_SIZE * Common::BYTE_SIZE;
    // Each device directory contributes one contiguous group of samples.
    auto first = data->cbegin();
    while (first != data->cend())
    {
        const auto deviceId = first->deviceId;
        double readSum = 0;
        double writeSum = 0;
        size_t count = 0;
        do
        {
            readSum += first->fluxRead;
            writeSum += first->fluxWrite;
            ++count;
            ++first;
        } while (first != data->cend() && first->deviceId == deviceId);
        const double divisor = count * bytesPerMb;
        res_.push_back({std::to_string(deviceId), "Average", FormatFloatForCsv(readSum / divisor),
                        FormatFloatForCsv(writeSum / divisor)});
    }
    WriteToFile(fileName, {});
    return ASSEMBLE_SUCCESS;
}
}  // namespace Application
}  // namespace Analysis
