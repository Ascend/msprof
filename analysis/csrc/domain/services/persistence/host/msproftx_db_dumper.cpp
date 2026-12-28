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

#include "analysis/csrc/domain/services/persistence/host/msproftx_db_dumper.h"

#include <memory>

#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "analysis/csrc/infrastructure/db/include/database.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/utils/common_constant.h"
#include "analysis/csrc/infrastructure/utils/file.h"

namespace Analysis
{
namespace Domain
{
namespace
{
using namespace Infra;
using OptionalId = NullableValue<int64_t>;
using ResourceRows = std::vector<std::tuple<uint32_t, uint32_t, uint32_t, uint32_t, std::string, std::string,
                                            std::string, uint64_t, OptionalId, OptionalId>>;

ResourceRows ResourceTable(const std::vector<MstxResourceRow> &resources)
{
    ResourceRows rows;
    rows.reserve(resources.size());
    for (const auto &resource : resources)
    {
        rows.emplace_back(resource.pid, resource.tid, resource.resourceType, resource.identifierKind,
                          resource.resourceId, resource.domainHash, resource.name, resource.timestamp,
                          resource.deviceId < 0 ? OptionalId{} : OptionalId(resource.deviceId),
                          resource.streamId < 0 ? OptionalId{} : OptionalId(resource.streamId));
    }
    return rows;
}

template <typename Rows>
bool SaveTable(const DBRunner &db, const std::string &table, const Rows &rows)
{
    if (rows.empty())
    {
        return true;
    }
    if (!db.CreateTable(table, MsprofTxDB().GetTableCols(table)) || !db.InsertData(table, rows))
    {
        ERROR("Failed to persist % rows to %.", rows.size(), table);
        return false;
    }
    return true;
}
}  // namespace

bool MsprofTxDBDumper::DumpData(MsprofTxHostRows &&rows) const
{
    if (rows.Empty())
    {
        return true;
    }
    const DBRunner db(Utils::File::PathJoin({hostPath_, Common::SQLITE, MsprofTxDB().GetDBName()}));
    if (!SaveTable(db, "MsprofTx", rows.marks) || !SaveTable(db, "MsprofTxEx", rows.extended) ||
        !SaveTable(db, "MstxResourceName", ResourceTable(rows.resources)))
    {
        return false;
    }
    // Publish only after all tables succeed. The processor can still load the database if injection fails.
    if (!DataInventory::GetInstance().Inject(std::make_shared<MsprofTxHostRows>(std::move(rows)), Common::HOST_ID))
    {
        ERROR("Inject msprof_tx samples failed, host data");
    }
    return true;
}
}  // namespace Domain
}  // namespace Analysis
