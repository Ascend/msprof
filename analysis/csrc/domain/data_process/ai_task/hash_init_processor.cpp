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

#include "analysis/csrc/domain/data_process/ai_task/hash_init_processor.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Common;

HashInitProcessor::HashInitProcessor(const std::string &profPath) : DataProcessor(profPath) {}

bool HashInitProcessor::Process()
{
    // host 全局数据（GeHashMap / StreamMap）已由 HOST 阶段的 LoadHostGlobalData 单例节点统一加载并注册。
    // 本节点保留为下游依赖锚点（下游 processor 仍依赖 HASH_INIT），仅做存在性校验。
    DataInventory &dataInventory = DataInventory::GetInstance();
    if (dataInventory.GetPtr<GeHashMap>(HOST_ID) == nullptr || dataInventory.GetPtr<StreamMap>(HOST_ID) == nullptr)
    {
        ERROR("Host global data (GeHashMap/StreamMap) is not registered before HASH_INIT.");
        return false;
    }
    return true;
}
}  // namespace Domain
}  // namespace Analysis
