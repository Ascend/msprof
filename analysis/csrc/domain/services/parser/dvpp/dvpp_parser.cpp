/* -------------------------------------------------------------------------
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This file is part of the MindStudio project.
 *
 * MindStudio is licensed under Mulan PSL v2.
 * You can use this software according to the terms and conditions of the Mulan PSL v2.
 * You may obtain a copy of Mulan PSL v2 at:
 *
 *    http://license.coscl.org.cn/MulanPSL2
 *
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
 * EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
 * MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
 * See the Mulan PSL v2 for more details.
 * -------------------------------------------------------------------------*/

#include "analysis/csrc/domain/services/parser/dvpp/include/dvpp_parser.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_dvpp_data.h"
#include "analysis/csrc/domain/services/device_context/device_context.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/domain/services/parser/parser_item_factory.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/resource/chip_id.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
namespace
{
using namespace Analysis::Utils;

const std::string DVPP_FILE_PREFIX = "dvpp.data.";
const std::string DVPP_HEADER_TAG = "engine_type";

uint64_t GetSliceNumber(const std::string &path)
{
    const std::string baseName = File::BaseName(path);
    std::string::size_type end = baseName.size();
    while (end > 0 && std::isdigit(static_cast<unsigned char>(baseName[end - 1])) == 0)
    {
        --end;
    }
    std::string::size_type begin = end;
    while (begin > 0 && std::isdigit(static_cast<unsigned char>(baseName[begin - 1])) != 0)
    {
        --begin;
    }
    if (begin == end)
    {
        return 0;
    }
    uint64_t sliceNum = 0;
    if (StrToU64(sliceNum, baseName.substr(begin, end - begin)) != ANALYSIS_OK)
    {
        return 0;
    }
    return sliceNum;
}
}  // namespace

uint32_t DvppParser::ProcessEntry(const Infra::Context &context)
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    const auto &deviceContext = static_cast<const DeviceContext &>(context);
    const auto chipId = deviceContext.GetChipID();
    const bool hasDvppId = chipId == static_cast<uint32_t>(CHIP_V2_1_0) ||
                           Environment::Context::IsStarsChip(static_cast<uint16_t>(chipId));

    const std::string dataPath = File::PathJoin({deviceContext.GetDeviceFilePath(), "data"});
    auto files = File::GetOriginData(dataPath, {DVPP_FILE_PREFIX}, {"done", "complete"});
    std::stable_sort(files.begin(), files.end(), [](const std::string &left, const std::string &right)
                     { return GetSliceNumber(left) < GetSliceNumber(right); });

    const auto parseItem = ParserItemFactory::GetParseItem(DVPP_PARSER, DVPP_ITEM_TYPE);
    if (parseItem == nullptr)
    {
        ERROR("DVPP parser item is not registered.");
        return ANALYSIS_ERROR;
    }

    std::vector<HalDvppData> parsedData;
    for (const auto &file : files)
    {
        FileReader reader(file);
        std::vector<std::string> lines;
        if (reader.ReadText(lines) != ANALYSIS_OK)
        {
            ERROR("Read DVPP data file failed: %.", file);
            return ANALYSIS_ERROR;
        }
        for (size_t index = 0; index < lines.size(); ++index)
        {
            if (index == 0 && lines[index].find(DVPP_HEADER_TAG) != std::string::npos)
            {
                continue;
            }
            HalDvppData data;
            if (parseItem(reinterpret_cast<uint8_t *>(const_cast<char *>(lines[index].data())),
                          static_cast<uint32_t>(lines[index].size()), reinterpret_cast<uint8_t *>(&data),
                          hasDvppId ? 1 : 0) != ANALYSIS_OK)
            {
                WARN("Skip invalid DVPP record in %, line %.", file, index + 1);
                continue;
            }
            parsedData.emplace_back(std::move(data));
        }
    }
    if (parsedData.empty())
    {
        INFO("No DVPP data found.");
        return ANALYSIS_SKIP;
    }
    // 设备归属由解析节点写入：下游消费方（db/timeline assembler）按 deviceId 区分样本。
    const auto deviceId = context.GetDeviceId();
    for (auto &item : parsedData)
    {
        item.deviceId = deviceId;
    }
    std::shared_ptr<std::vector<HalDvppData>> data;
    MAKE_SHARED_RETURN_VALUE(data, std::vector<HalDvppData>, ANALYSIS_ERROR, std::move(parsedData));
    return dataInventory.Inject(std::move(data), context.GetDeviceId()) ? ANALYSIS_OK : ANALYSIS_ERROR;
}
}  // namespace Domain
}  // namespace Analysis
