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

#ifndef ANALYSIS_VIEWER_DATABASE_DRAFTS_HASH_DB_DUMPER_H
#define ANALYSIS_VIEWER_DATABASE_DRAFTS_HASH_DUMPER_H

#include <string>
#include <thread>
#include <tuple>
#include <unordered_map>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_host_hash.h"
#include "analysis/csrc/domain/services/persistence/host/base_dumper.h"
#include "analysis/csrc/infrastructure/db/include/database.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"

namespace Analysis
{
namespace Domain
{
using HashDataMap = std::unordered_map<uint64_t, std::string>;

class HashDBDumper final : public BaseDumper<HashDBDumper>
{
   public:
    // ge_hash.db GeHashInfo 是 host 全局数据，发布键固定为 Common::HOST_ID。
    explicit HashDBDumper(const std::string& hostFilePath);

    bool DumpData(const HashDataMap& hashData);
    // 生成落库行；samples != nullptr 时同时组装 GeHashMap（hash_key => hash_value，后者覆盖前者）。
    std::vector<std::tuple<std::string, std::string>> GenerateData(const HashDataMap& hashData,
                                                                   GeHashMap* samples = nullptr);
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_VIEWER_DATABASE_DRAFTS_HASH_DB_DUMPER_H
