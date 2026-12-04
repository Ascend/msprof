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

#ifndef ANALYSIS_INFRASTRUCTURE_PROCESS_TOPO_CALLBACK_PROCESS_H
#define ANALYSIS_INFRASTRUCTURE_PROCESS_TOPO_CALLBACK_PROCESS_H

#include <functional>
#include <utility>

#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/process/include/process.h"
#include "analysis/csrc/infrastructure/process/include/topo_graph.h"

namespace Analysis
{
namespace Application
{
using TopoProcessCallback = std::function<bool(Infra::DataInventory&)>;

class TopoCallbackProcess final : public Infra::Process
{
   public:
    explicit TopoCallbackProcess(TopoProcessCallback callback) : callback_(std::move(callback)) {}

   private:
    uint32_t ProcessEntry(Infra::DataInventory& dataInventory, const Infra::Context&) override
    {
        return callback_ != nullptr && callback_(dataInventory) ? ANALYSIS_OK : ANALYSIS_ERROR;
    }

    TopoProcessCallback callback_;
};
}  // namespace Application
}  // namespace Analysis

#endif  // ANALYSIS_INFRASTRUCTURE_PROCESS_TOPO_CALLBACK_PROCESS_H
