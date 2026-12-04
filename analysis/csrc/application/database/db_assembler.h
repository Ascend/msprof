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

#ifndef ANALYSIS_APPLICATION_DB_ASSEMBLER_H
#define ANALYSIS_APPLICATION_DB_ASSEMBLER_H

#include <functional>
#include <string>
#include <vector>

#include "analysis/csrc/application/database/msprof_db.h"
#include "analysis/csrc/application/deliverable_consumer.h"
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "analysis/csrc/infrastructure/db/include/db_info.h"
#include "analysis/csrc/infrastructure/process/include/topo_graph.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Application
{
using namespace Analysis::Infra;

using DBSaveDataFunc = std::function<bool(DataInventory &dataInventory, DBInfo &msprofDB, const std::string &profPath)>;

// Kept across the DB saver and the final STRING_IDS node by the topology.
struct FtraceTablesSaved
{
};

class DBAssembler
{
   public:
    // The DB path is generated once during planning because the file name carries a timestamp.
    static std::string MakeDBPath(const std::string &outputDir);
    static void GetTopologyRoots(const std::vector<std::string> &jsonKeys, std::vector<TopoNodeId> &roots);
    static std::vector<TopoNodeId> ResolveSelectedDBSavers(const TopoBuildContext &context,
                                                           const std::vector<TopoNodeId> &roots);
    static TopoNodeCreatorFactory CreateSaver(const std::string &name);
    static TopoNodeCreatorFactory CreateStringIdsSaver();
};

template <typename... Args>
bool SaveData(const std::vector<std::tuple<Args...>> &data, const std::string &tableName, DBInfo &msprofDB)
{
    INFO("DBAssembler Save % Data.", tableName);
    if (data.empty())
    {
        ERROR("% is empty.", tableName);
        return false;
    }
    if (msprofDB.database == nullptr)
    {
        ERROR("Msprof db database is nullptr.");
        return false;
    }
    if (msprofDB.dbRunner == nullptr)
    {
        ERROR("Msprof db runner is nullptr.");
        return false;
    }
    if (!DeliverableConsumer::Instance().InsertRows(msprofDB.dbRunner->GetPath(), tableName,
                                                    msprofDB.database->GetTableCols(tableName), data))
    {
        ERROR("Insert data into % failed", tableName);
        return false;
    }
    return true;
}

}  // namespace Application
}  // namespace Analysis

#endif  // ANALYSIS_APPLICATION_DB_ASSEMBLER_H
