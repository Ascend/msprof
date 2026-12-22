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

#ifndef MSPROF_ANALYSIS_LOAD_STREAM_EXPAND_SPEC_DATA_H
#define MSPROF_ANALYSIS_LOAD_STREAM_EXPAND_SPEC_DATA_H

#include <string>

#include "analysis/csrc/infrastructure/process/include/process.h"

namespace Analysis
{
namespace Domain
{
// host 全局表 StreamExpandSpec 的加载节点：以 HOST_PROCESSING 阶段的单例节点运行
// （整 profile 只有一个实例，只执行一次），写入统一用 DataInventory::Inject。
class LoadStreamExpandSpec : public Infra::Process
{
   public:
    explicit LoadStreamExpandSpec(const std::string &profPath) : profPath_(profPath) {}

   private:
    uint32_t ProcessEntry(const Infra::Context &context) override;

    std::string profPath_;
};
}  // namespace Domain
}  // namespace Analysis
#endif  // MSPROF_ANALYSIS_LOAD_STREAM_EXPAND_SPEC_DATA_H
