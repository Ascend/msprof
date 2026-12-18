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
 * -------------------------------------------------------------------------
 */

#include "analysis/csrc/domain/services/persistence/device/chip_trans_persistence.h"

#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_log.h"
#include "analysis/csrc/domain/services/parser/log/include/stars_soc_profile_parser.h"
#include "analysis/csrc/domain/services/persistence/device/persistence_utils.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/process/include/process.h"
#include "analysis/csrc/infrastructure/resource/chip_id.h"

namespace Analysis
{
namespace Domain
{
using namespace Infra;
using namespace Utils;
using namespace Analysis::Common;

namespace
{
constexpr uint64_t INVALID_BW = 0xFFFFFFFFFFFFFFFFULL;

// PcieInfoV6: die_id, sys_time(REAL), pcie_write_bandwidth, pcie_read_bandwidth
using V6Row = std::tuple<int32_t, double, uint64_t, uint64_t>;
// PaLinkInfo: pa_link_id, pa_link_traffic_monit_rx(TEXT), pa_link_traffic_monit_tx(TEXT), sys_time(REAL)
using PaRow = std::tuple<int32_t, std::string, std::string, double>;
// PcieInfo: pcie_id, pcie_write_bandwidth, pcie_read_bandwidth, sys_time(REAL)
using PcieRow = std::tuple<int32_t, uint64_t, uint64_t, double>;

using V6Data = std::vector<V6Row>;
using PaData = std::vector<PaRow>;
using PcieData = std::vector<PcieRow>;

bool GenerateChipTransData(const std::vector<HalLogData>& source, const DeviceContext& context, V6Data& v6Data,
                           PaData& paData, PcieData& pcieData, uint64_t& invalidBandwidthCount,
                           uint64_t& invalidTransTypeCount)
{
    if (!Reserve(v6Data, source.size()) || !Reserve(paData, source.size()) || !Reserve(pcieData, source.size()))
    {
        ERROR("Reserve for ChipTrans persistence data failed");
        return false;
    }
    const auto params = context.GetSyscntConversionParams();
    for (const auto& item : source)
    {
        if (item.type != SOC_PROFILE_CHIP_TRANS)
        {
            continue;
        }
        const auto& chipTrans = item.chipTrans;
        const double sysTime = GetTimeFromSyscnt(chipTrans.sysCnt, params).Double();
        switch (chipTrans.transType)
        {
            case CHIP_TRANS_V6:
                // 目前发现 Pcie 结构可能上报 0xFFFFFFFFFFFFFFFF 的异常值，故进行过滤
                if (chipTrans.value1 == INVALID_BW || chipTrans.value2 == INVALID_BW)
                {
                    ++invalidBandwidthCount;
                    continue;
                }
                v6Data.emplace_back(chipTrans.id, sysTime, chipTrans.value1, chipTrans.value2);
                break;
            case CHIP_TRANS_PA:
                paData.emplace_back(chipTrans.id, std::to_string(chipTrans.value1), std::to_string(chipTrans.value2),
                                    sysTime);
                break;
            case CHIP_TRANS_PCIE:
                pcieData.emplace_back(chipTrans.id, chipTrans.value1, chipTrans.value2, sysTime);
                break;
            default:
                ++invalidTransTypeCount;
                break;
        }
    }
    return true;
}

template <typename RowType>
bool SaveChipTransTable(const std::vector<RowType>& data, DBInfo& dbInfo, std::string& dbPath,
                        const std::string& tableName)
{
    if (data.empty())
    {
        return true;
    }
    dbInfo.tableName = tableName;
    return SaveData(data, dbInfo, dbPath);
}

}  // namespace

uint32_t ChipTransPersistence::ProcessEntry(const Context& context)
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    const auto& deviceContext = static_cast<const DeviceContext&>(context);
    auto socProfileData = dataInventory.GetPtr<HalSocProfileData>(context.GetDeviceId());
    if (socProfileData == nullptr)
    {
        ERROR("There is no ChipTrans data to persist");
        return ANALYSIS_ERROR;
    }
    V6Data v6Data;
    PaData paData;
    PcieData pcieData;
    uint64_t invalidBandwidthCount = 0;
    uint64_t invalidTransTypeCount = 0;
    if (!GenerateChipTransData(socProfileData->items, deviceContext, v6Data, paData, pcieData, invalidBandwidthCount,
                               invalidTransTypeCount))
    {
        return ANALYSIS_ERROR;
    }

    if (invalidBandwidthCount != 0 || invalidTransTypeCount != 0)
    {
        WARN("Discarded ChipTrans records: invalid bandwidth: %, invalid transType: %, total: %", invalidBandwidthCount,
             invalidTransTypeCount, invalidBandwidthCount + invalidTransTypeCount);
    }

    if (deviceContext.isChipV6() ? v6Data.empty() : (paData.empty() && pcieData.empty()))
    {
        INFO("No ChipTrans data to persist");
        return ANALYSIS_OK;
    }

    DBInfo chipTransDB("chip_trans.db", "");
    MAKE_SHARED0_RETURN_VALUE(chipTransDB.database, ChipTransDB, ANALYSIS_ERROR);
    std::string dbPath = File::PathJoin({deviceContext.GetDeviceFilePath(), SQLITE, chipTransDB.dbName});
    MAKE_SHARED_RETURN_VALUE(chipTransDB.dbRunner, DBRunner, ANALYSIS_ERROR, dbPath);

    // 非 V6 保存 PA/PCIe 数据，V6 保存 PCIe V6 数据，仅为非空数据建表。
    if (deviceContext.isChipV6())
    {
        if (!SaveChipTransTable(v6Data, chipTransDB, dbPath, "PcieInfoV6"))
        {
            return ANALYSIS_ERROR;
        }
        // 落库行为不变；额外发布到数据中心，供 export 侧 processor 免去中间库 IO。
        std::vector<ChipTransPcieV6Row> published;
        published.reserve(v6Data.size());
        for (const auto& row : v6Data)
        {
            published.push_back({std::get<0>(row), std::get<1>(row), std::get<2>(row), std::get<3>(row)});
        }
        if (!dataInventory.Inject(std::make_shared<std::vector<ChipTransPcieV6Row>>(std::move(published)),
                                  context.GetDeviceId()))
        {
            ERROR("Inject ChipTrans PcieV6 data failed, deviceId: %.", context.GetDeviceId());
        }
    }
    else if (!SaveChipTransTable(paData, chipTransDB, dbPath, "PaLinkInfo") ||
             !SaveChipTransTable(pcieData, chipTransDB, dbPath, "PcieInfo"))
    {
        return ANALYSIS_ERROR;
    }
    else
    {
        // 落库行为不变；额外发布到数据中心，供 export 侧 processor 免去中间库 IO。
        std::vector<ChipTransPaLinkRow> publishedPa;
        publishedPa.reserve(paData.size());
        for (const auto& row : paData)
        {
            publishedPa.push_back({std::get<0>(row), std::get<1>(row), std::get<2>(row), std::get<3>(row)});
        }
        std::vector<ChipTransPcieRow> publishedPcie;
        publishedPcie.reserve(pcieData.size());
        for (const auto& row : pcieData)
        {
            publishedPcie.push_back({std::get<0>(row), std::get<1>(row), std::get<2>(row), std::get<3>(row)});
        }
        if (!dataInventory.Inject(std::make_shared<std::vector<ChipTransPaLinkRow>>(std::move(publishedPa)),
                                  context.GetDeviceId()) ||
            !dataInventory.Inject(std::make_shared<std::vector<ChipTransPcieRow>>(std::move(publishedPcie)),
                                  context.GetDeviceId()))
        {
            ERROR("Inject ChipTrans PaLink/Pcie data failed, deviceId: %.", context.GetDeviceId());
        }
    }
    return ANALYSIS_OK;
}

}  // namespace Domain
}  // namespace Analysis
