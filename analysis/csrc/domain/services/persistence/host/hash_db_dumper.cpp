/*
 * -------------------------------------------------------------------------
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
 * -------------------------------------------------------------------------
 */
#include "analysis/csrc/domain/services/persistence/host/hash_db_dumper.h"

#include <memory>
#include <utility>

#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "analysis/csrc/infrastructure/dfx/log.h"
#include "analysis/csrc/infrastructure/utils/common_constant.h"

namespace Analysis
{
namespace Domain
{
HashDBDumper::HashDBDumper(const std::string &hostFilePath, bool publishInventory)
    : BaseDumper<HashDBDumper>(hostFilePath, "GeHashInfo"), publishInventory_(publishInventory)
{
    MAKE_SHARED0_NO_OPERATION(database_, HashDB);
}

bool HashDBDumper::DumpData(const HashDataMap &hashData)
{
    pendingSamples_.clear();
    // 落库逻辑完全复用 BaseDumper::DumpData：建表/INSERT 语句与原有行为不变。
    if (!BaseDumper<HashDBDumper>::DumpData(hashData))
    {
        pendingSamples_.clear();
        return false;
    }
    if (publishInventory_ && !pendingSamples_.empty())
    {
        // 发布失败只影响优化效果（读方回退读库），不影响落库结果。
        if (!Infra::DataInventory::GetInstance().Inject(
                std::make_shared<std::vector<HostGeHashRow>>(std::move(pendingSamples_)), Common::HOST_ID))
        {
            ERROR("Inject GeHashInfo samples failed, host data");
        }
    }
    pendingSamples_.clear();
    return true;
}

std::vector<std::tuple<std::string, std::string>> HashDBDumper::GenerateData(const HashDataMap &hashData)
{
    std::vector<std::tuple<std::string, std::string>> data;
    if (!Utils::Reserve(data, hashData.size()))
    {
        ERROR("Can't reserve vector");
        return data;
    }
    for (auto &pair : hashData)
    {
        data.emplace_back(std::to_string(pair.first), pair.second);
    }
    // 与落库行同源同量、零过滤：按读方 SQL 列序（hash_key, hash_value）生成数据中心样本。
    pendingSamples_.reserve(data.size());
    for (const auto &row : data)
    {
        pendingSamples_.push_back(HostGeHashRow{std::get<0>(row), std::get<1>(row)});
    }
    return data;
}
}  // namespace Domain
}  // namespace Analysis
