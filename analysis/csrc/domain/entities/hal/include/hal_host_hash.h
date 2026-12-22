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

#ifndef MSPROF_ANALYSIS_HAL_HOST_HASH_H
#define MSPROF_ANALYSIS_HAL_HOST_HASH_H

#include <cstdint>
#include <string>
#include <unordered_map>

namespace Analysis
{
namespace Domain
{
// GeHashInfo 表（ge_hash.db GeHashInfo）→ hash_key => hash_value。
// 由 host 侧 HashDBDumper 落库后直接发布到数据中心（同一 key 后出现者覆盖先出现者，与读库路径一致）。
using GeHashMap = std::unordered_map<std::string, std::string>;
// GeLogicStreamInfo 表（ge_logic_stream_info.db）→ physic_stream => logic_stream。
// 由 host 侧 GeLogicStreamDumper 落库后直接发布到数据中心（同一 physic_stream 先出现者生效）。
using StreamMap = std::unordered_map<uint32_t, uint32_t>;
}  // namespace Domain
}  // namespace Analysis

#endif  // MSPROF_ANALYSIS_HAL_HOST_HASH_H
