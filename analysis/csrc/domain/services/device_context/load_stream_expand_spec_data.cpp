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

#include "analysis/csrc/domain/services/device_context/load_stream_expand_spec_data.h"

#include <string>

#include "analysis/csrc/domain/entities/hal/include/stream_expand_spec.h"
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "analysis/csrc/infrastructure/db/include/database.h"
#include "analysis/csrc/infrastructure/db/include/db_runner.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/utils/common_constant.h"
#include "analysis/csrc/infrastructure/utils/file.h"

using namespace Analysis;
using namespace Analysis::Infra;
using namespace Analysis::Utils;
using namespace Analysis::Common;

namespace Analysis
{
namespace Domain
{

using StreamExpandSpecFormat = std::vector<std::tuple<uint16_t>>;
const std::string STREAM_EXPAND_INFO_TABLE = "StreamExpandSpec";

namespace
{
bool CheckPathAndTableExists(const std::string& path, DBRunner& dbRunner, const std::string& tableName)
{
    if (!File::Exist(path))
    {
        WARN("There is no %", path);
        return false;
    }
    if (!dbRunner.CheckTableExists(tableName))
    {
        WARN("There is no %", tableName);
        return false;
    }
    return true;
}

uint32_t ReadHostStreamExpandInfo(const std::string& profPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    // 已注册则直接沿用（单设备入口多设备图并发会重复调度 HOST 节点，见 LoadHostGlobalData 的说明）。
    if (dataInventory.GetPtr<StreamExpandSpec>(Common::HOST_ID) != nullptr)
    {
        return ANALYSIS_OK;
    }

    StreamExpandSpecDB streamExpandSpecDB;
    // 该表取自 host/sqlite，整个 profile 只有一份。
    std::string streamExpandInfoDbDirectory = File::PathJoin({profPath, HOST, SQLITE, streamExpandSpecDB.GetDBName()});
    DBRunner streamExpandInfoDBRunner(streamExpandInfoDbDirectory);
    if (!CheckPathAndTableExists(streamExpandInfoDbDirectory, streamExpandInfoDBRunner, STREAM_EXPAND_INFO_TABLE))
    {
        return ANALYSIS_OK;
    }
    std::string sql{"SELECT expand_status from StreamExpandSpec LIMIT 1"};
    StreamExpandSpecFormat result;
    bool rc = streamExpandInfoDBRunner.QueryData(sql, result);
    uint16_t expandStatus = 0;
    if (!rc)
    {
        ERROR("Failed to obtain data from the % table.", streamExpandSpecDB.GetDBName());
        return ANALYSIS_ERROR;
    }
    else if (result.empty())
    {
        WARN("No data found in StreamExpandSpec table, using default value 0.");
    }
    else
    {
        auto& firstStreamExpandSpecInfo = *result.begin();
        expandStatus = std::get<0>(firstStreamExpandSpecInfo);
    }
    StreamExpandSpec streamExpandSpec{expandStatus};
    std::shared_ptr<StreamExpandSpec> data;
    MAKE_SHARED_RETURN_VALUE(data, StreamExpandSpec, ANALYSIS_ERROR,
                             std::move(StreamExpandSpec{std::move(streamExpandSpec)}));
    // 并发下别的图已抢先注册成功也视为成功（同 LoadHostGlobalData 的 ensure-once）。
    if (!dataInventory.Inject(std::move(data), Common::HOST_ID))
    {
        if (dataInventory.GetPtr<StreamExpandSpec>(Common::HOST_ID) != nullptr)
        {
            return ANALYSIS_OK;
        }
        ERROR("Inject StreamExpandSpec failed, host data");
        return ANALYSIS_ERROR;
    }
    return ANALYSIS_OK;
}
}  // namespace

uint32_t LoadStreamExpandSpec::ProcessEntry(const Infra::Context& context)
{
    (void)context;
    return ReadHostStreamExpandInfo(profPath_);
}

}  // namespace Domain
}  // namespace Analysis
