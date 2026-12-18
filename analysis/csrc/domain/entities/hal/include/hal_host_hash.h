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

namespace Analysis
{
namespace Domain
{
// GeHashInfo 表（ge_hash.db GeHashInfo）交接结构体：由 host 侧落库方 HashDBDumper 在落库成功后
// 把「同一批行」发布到数据中心，供 export 侧 HashInitProcessor 免去「写完立即读回中间库」的 IO。
// 字段顺序与读方 SQL（hash_init_processor.cpp ProcessHashMap）列序严格一致：
//   SELECT hash_key, hash_value FROM GeHashInfo
// hash_key 在中间库是 TEXT 列，写方落库时由 uint64_t 转成十进制字符串，这里保持字符串直通，
// 保证与读库路径逐字节一致（读方用它做 GeHashMap 的键，不做数值还原）。
// C++11 下不加默认成员初始化，保持聚合类型，便于聚合初始化构造。
struct HostGeHashRow
{
    std::string hashKey;
    std::string hashValue;
};

// GeLogicStreamInfo 表（ge_logic_stream_info.db GeLogicStreamInfo）交接结构体：由 host 侧落库方
// GeLogicStreamDumper 在落库成功后把「同一批行」发布到数据中心，供 export 侧 HashInitProcessor
// 免去「写完立即读回中间库」的 IO。
// 字段顺序与读方 SQL（hash_init_processor.cpp ProcessLogicStream）列序严格一致：
//   SELECT physic_stream, logic_stream FROM GeLogicStreamInfo
// 两列在中间库都是 INTEGER，读方按 uint32_t 取用，这里保持与读方相同的读取宽度。
// C++11 下不加默认成员初始化，保持聚合类型，便于聚合初始化构造。
struct HostGeLogicStreamRow
{
    uint32_t physicStream;
    uint32_t logicStream;
};
}  // namespace Domain
}  // namespace Analysis

#endif  // MSPROF_ANALYSIS_HAL_HOST_HASH_H
