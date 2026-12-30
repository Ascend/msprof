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

#include "analysis/csrc/domain/services/parser/sys_io/include/sys_io_parser.h"

#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_sys_io.h"
#include "analysis/csrc/domain/services/device_context/device_context.h"
#include "analysis/csrc/domain/services/parser/host/text_base_parser.h"
#include "analysis/csrc/domain/services/parser/parser_item/sys_io_parser_item.h"
#include "analysis/csrc/domain/services/parser/parser_item_factory.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
namespace
{
const std::string NIC_PREFIX = "nic.data.";
const std::string ROCE_PREFIX = "roce.data.";

using SysIoItem = decltype(ParserItemFactory::GetParseItem(SYS_IO_PARSER, SYS_IO_ITEM_TYPE));

class SysIoTextParser final : public LineTextParser<std::vector<HalSysIoData>>
{
   public:
    SysIoTextParser(std::vector<std::string> files, const SysIoItem &parseItem)
        : LineTextParser("SysIoParser", std::move(files)), parseItem_(parseItem)
    {
    }

   private:
    void BeginFile(const std::string &path) override
    {
        path_ = path;
        rowStatus_ = ParserStatus::NOT_EXIST;
    }

    ParserStatus ParseLine(const std::string &line, size_t lineNo, std::vector<HalSysIoData> &rows) override
    {
        if (line.find("rxPacket/s") != std::string::npos || line.find_first_not_of(" \t\r") == std::string::npos)
        {
            return ParserStatus::SUCCESS;
        }
        if (line.size() > std::numeric_limits<uint32_t>::max())
        {
            ERROR("SysIO row in % at line % exceeds the parser item size limit.", path_, lineNo);
            return ParserStatus::ERROR;
        }

        // Parser items take a mutable buffer. Reuse it across rows.
        itemInput_ = line;
        HalSysIoData row;
        if (parseItem_(Utils::ReinterpretConvert<uint8_t *>(&itemInput_[0]), static_cast<uint32_t>(itemInput_.size()),
                       Utils::ReinterpretConvert<uint8_t *>(&row), 0) == ANALYSIS_OK)
        {
            rows.emplace_back(row);
            rowStatus_ = ParserStatus::SUCCESS;
        }
        else
        {
            if (rowStatus_ == ParserStatus::NOT_EXIST)
            {
                rowStatus_ = ParserStatus::ERROR;
            }
            WARN("Invalid SysIO row in % at line %.", path_, lineNo);
        }
        return ParserStatus::SUCCESS;
    }

    ParserStatus EndFile(const std::string &path, size_t, std::vector<HalSysIoData> &) override
    {
        if (rowStatus_ == ParserStatus::ERROR)
        {
            ERROR("No valid SysIO data parsed from file: %.", path);
            return ParserStatus::ERROR;
        }
        return ParserStatus::SUCCESS;
    }

    SysIoItem parseItem_;
    std::string path_;
    std::string itemInput_;
    ParserStatus rowStatus_ = ParserStatus::NOT_EXIST;
};
}  // namespace

uint32_t SysIoParser::ProcessEntry(const Infra::Context &context)
{
    const auto *deviceContext = dynamic_cast<const DeviceContext *>(&context);
    if (deviceContext == nullptr)
    {
        ERROR("SysIO parser requires DeviceContext.");
        return ANALYSIS_ERROR;
    }
    const auto parseItem = ParserItemFactory::GetParseItem(SYS_IO_PARSER, SYS_IO_ITEM_TYPE);
    if (parseItem == nullptr)
    {
        ERROR("There is no SysIO parser item.");
        return ANALYSIS_ERROR;
    }
    const auto dataDir = Utils::File::PathJoin({deviceContext->GetDeviceFilePath(), "data"});
    auto nicFiles = Utils::File::GetOriginDataBySliceNum(dataDir, {NIC_PREFIX}, {"done", "complete"});
    auto roceFiles = Utils::File::GetOriginDataBySliceNum(dataDir, {ROCE_PREFIX}, {"done", "complete"});
    SysIoTextParser nicParser(std::move(nicFiles), parseItem);
    SysIoTextParser roceParser(std::move(roceFiles), parseItem);
    std::shared_ptr<HalNicData> nicData;
    std::shared_ptr<HalRoceData> roceData;
    MAKE_SHARED0_RETURN_VALUE(nicData, HalNicData, ANALYSIS_ERROR);
    MAKE_SHARED0_RETURN_VALUE(roceData, HalRoceData, ANALYSIS_ERROR);
    const auto nicStatus = nicParser.Run(nicData->rows);
    if (nicStatus == ParserStatus::ERROR)
    {
        return ANALYSIS_ERROR;
    }
    const auto roceStatus = roceParser.Run(roceData->rows);
    if (roceStatus == ParserStatus::ERROR)
    {
        return ANALYSIS_ERROR;
    }

    auto &inventory = Infra::DataInventory::GetInstance();
    const auto deviceId = context.GetDeviceId();
    if ((nicStatus == ParserStatus::SUCCESS && !inventory.Inject(std::move(nicData), deviceId)) ||
        (roceStatus == ParserStatus::SUCCESS && !inventory.Inject(std::move(roceData), deviceId)))
    {
        ERROR("Inject SysIO data failed.");
        return ANALYSIS_ERROR;
    }
    return ANALYSIS_OK;
}
}  // namespace Domain
}  // namespace Analysis
