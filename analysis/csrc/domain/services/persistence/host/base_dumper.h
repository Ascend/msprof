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
#ifndef ANALYSIS_VIEWER_DATABASE_DRAFTS_BASE_DUMPER_H
#define ANALYSIS_VIEWER_DATABASE_DRAFTS_BASE_DUMPER_H

#include <vector>

#include "analysis/csrc/infrastructure/db/include/database.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
using namespace Infra;
template <typename DumperType>
class BaseDumper
{
   public:
    // 不发布交接层样本的 dumper：沿用 GenerateData(input)。
    template <typename DataType>
    bool DumpData(const DataType &input)
    {
        return DumpDataImpl(
            input, [this](const DataType &data) { return static_cast<DumperType *>(this)->GenerateData(data); });
    }

    // 发布交接层样本的 dumper：GenerateData(input, samples) 同时把样本写到 samples（可为 nullptr）。
    template <typename DataType, typename Samples>
    bool DumpData(const DataType &input, Samples *samples)
    {
        return DumpDataImpl(input, [this, samples](const DataType &data)
                            { return static_cast<DumperType *>(this)->GenerateData(data, samples); });
    }

   private:
    template <typename DataType, typename Generate>
    bool DumpDataImpl(const DataType &input, Generate &&generate)
    {
        if (!database_)
        {
            ERROR("Empty pointer: database_");
            return false;
        }
        if (input.empty())
        {
            WARN("Input data is empty, pass dump");
            return true;
        }
        MAKE_SHARED_RETURN_VALUE(dbRunner_, DBRunner, false, Utils::File::PathJoin({dbPath_, database_->GetDBName()}));
        if (!dbRunner_->CreateTable(tableName_, database_->GetTableCols(tableName_)))
        {
            ERROR("Create table: % failed", tableName_);
            return false;
        }
        auto data = generate(input);
        if (data.empty())
        {
            ERROR("Generate data for table % failed: non-empty input produced empty output.", tableName_);
            return false;
        }
        if (dbRunner_->template InsertData(tableName_, data))
        {
            INFO("Dump % data success", tableName_);
            return true;
        }
        ERROR("Dump table: % failed", tableName_);
        return false;
    }

   public:
    BaseDumper(const std::string &hostPath, std::string tableName) : tableName_(std::move(tableName))
    {
        dbPath_ = Utils::File::PathJoin({hostPath, Analysis::Common::SQLITE});
    };

   protected:
    std::shared_ptr<Database> database_;
    std::string dbPath_;
    std::shared_ptr<DBRunner> dbRunner_;
    std::string tableName_;
};
}  // namespace Domain
}  // namespace Analysis
#endif  // ANALYSIS_VIEWER_DATABASE_DRAFTS_BASE_DUMPER_H
