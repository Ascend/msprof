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

#ifndef ANALYSIS_DOMAIN_SERVICES_PERSISTENCE_CCU_DB_WRITER_H
#define ANALYSIS_DOMAIN_SERVICES_PERSISTENCE_CCU_DB_WRITER_H

#include "analysis/csrc/infrastructure/db/include/db_runner.h"

namespace Analysis
{
namespace Domain
{
// One CCU producer writes several tables. A failed import must not leave a partial set for the next export.
class CcuDbWriter
{
   public:
    explicit CcuDbWriter(const std::string& path) : runner_(path) {}

    template <typename... Args>
    bool Save(const std::string& table, const std::vector<Infra::TableColumn>& columns,
              const std::vector<std::tuple<Args...>>& rows)
    {
        if (CreateNewTable(table, columns))
        {
            created_.push_back(table);
            if (rows.empty() || (runner_.InsertData(table, rows) && CheckRowCount(table, rows.size())))
            {
                return true;
            }
        }
        ERROR("Save CCU table % failed", table);
        for (const auto& name : created_)
        {
            if (!runner_.DropTable(name))
            {
                ERROR("Failed to remove incomplete CCU table %", name);
            }
        }
        created_.clear();
        return false;
    }

   private:
    bool CreateNewTable(const std::string& table, const std::vector<Infra::TableColumn>& columns)
    {
        // DBRunner::CreateTable uses IF NOT EXISTS. Only a strict CREATE proves we own the table on failure.
        std::vector<std::string> definitions;
        for (const auto& column : columns)
        {
            definitions.push_back(column.ToString());
        }
        return runner_.UpdateData("CREATE TABLE " + table + " (" + Utils::Join(definitions, ", ") + ")");
    }

    bool CheckRowCount(const std::string& table, std::size_t expected) const
    {
        // Each DBRunner call opens a new connection. Verify rows are visible after the insert commits.
        std::vector<std::tuple<uint64_t>> count;
        return runner_.QueryData("SELECT COUNT(*) FROM " + table, count) && count.size() == 1 &&
               std::get<0>(count.front()) == expected;
    }

    Infra::DBRunner runner_;
    std::vector<std::string> created_;
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_SERVICES_PERSISTENCE_CCU_DB_WRITER_H
