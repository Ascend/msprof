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

#include "analysis/csrc/domain/services/parser/l2_cache/include/soc_pmu_parser.h"

#include "analysis/csrc/domain/entities/hal/include/hal_soc_pmu.h"
#include "analysis/csrc/domain/services/device_context/device_context.h"
#include "securec.h"

namespace Analysis
{
namespace Domain
{
namespace
{
constexpr size_t SOC_PMU_RECORD_SIZE = 80;

bool DecodeSocPmuRecord(const uint8_t *raw, bool chip6, HalSocPmu &row)
{
    // V4: 8B4H8Q; V6: 6B3HI8Q. Event counters start at byte 16.
    uint16_t fields[4]{};
    if (memcpy_s(fields, sizeof(fields), raw + (chip6 ? 6 : 8), sizeof(fields)) != EOK)
    {
        return false;
    }
    row.taskType = fields[chip6 ? 1 : 0];
    row.streamId = fields[chip6 ? 2 : 1];
    row.dataType = fields[chip6 ? 0 : 3];
    if (chip6)
    {
        if (memcpy_s(&row.taskId, sizeof(row.taskId), raw + 12, sizeof(row.taskId)) != EOK)
        {
            return false;
        }
    }
    else
    {
        row.taskId = fields[2];
    }
    const auto eventBytes = sizeof(uint64_t) * row.events.size();
    return memcpy_s(row.events.data(), eventBytes, raw + 16, eventBytes) == EOK;
}
}  // namespace

uint32_t SocPmuParser::ParseData(const Infra::Context &context)
{
    Infra::DataInventory &inventory = Infra::DataInventory::GetInstance();
    if (binaryDataSize != 0 && binaryData == nullptr)
    {
        return ANALYSIS_ERROR;
    }
    const bool chip6 = static_cast<const DeviceContext &>(context).isChipV6();
    auto rows = std::make_shared<std::vector<HalSocPmu>>();
    if (binaryDataSize % SOC_PMU_RECORD_SIZE != 0)
    {
        WARN("soc pmu trailing incomplete record ignored.");
    }
    for (size_t offset = 0; offset + SOC_PMU_RECORD_SIZE <= binaryDataSize; offset += SOC_PMU_RECORD_SIZE)
    {
        HalSocPmu row;
        if (!DecodeSocPmuRecord(binaryData.get() + offset, chip6, row))
        {
            ERROR("Copy soc pmu record failed, offset: %.", offset);
            return ANALYSIS_ERROR;
        }
        if (row.dataType == SOC_PMU_DATA_HA || row.dataType == SOC_PMU_DATA_SMMU ||
            row.dataType == SOC_PMU_DATA_PAGE_FAULT)
        {
            rows->emplace_back(row);
        }
        else
        {
            WARN("Unsupported soc pmu data type: %.", row.dataType);
        }
    }
    return inventory.Inject(std::move(rows), DeviceId()) ? ANALYSIS_OK : ANALYSIS_ERROR;
}
}  // namespace Domain
}  // namespace Analysis
