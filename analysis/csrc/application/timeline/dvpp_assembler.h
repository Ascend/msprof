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

#ifndef ANALYSIS_APPLICATION_DVPP_ASSEMBLER_H
#define ANALYSIS_APPLICATION_DVPP_ASSEMBLER_H

#include <cstdint>
#include <string>
#include <unordered_map>

#include "analysis/csrc/application/timeline/json_assembler.h"

namespace Analysis
{
namespace Application
{
// One process per (dvpp id, engine type) and one thread per engine id, the same layout as the
// Python timeline (process name "DVPP/<dvppid>/<engine type>").
class DvppAssembler : public JsonAssembler
{
   public:
    DvppAssembler();

   private:
    uint8_t AssembleData(DataInventory &dataInventory, const std::string &profPath) override;
    uint32_t GetDvppPid(uint32_t sortIndex, uint16_t deviceId, const std::string &processName);
    std::unordered_map<std::string, uint32_t> pidMap_;
    uint32_t sortIndex_ = 0;
    uint32_t pidCounter_ = 0;
};
}  // namespace Application
}  // namespace Analysis

#endif  // ANALYSIS_APPLICATION_DVPP_ASSEMBLER_H
