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

#include "analysis/csrc/domain/data_process/ai_task/fusion_op_processor.h"

#include "analysis/csrc/domain/services/environment/context.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Common;

FusionOpProcessor::FusionOpProcessor(const std::string &profPath) : DataProcessor(profPath) {}

bool FusionOpProcessor::Process()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    // host 侧整表只有一份（键 HOST_ID）：指针非空即表示数据中心有该类型数据（即便表为空），
    // 不再以「数据是否为空」判断来源，避免「数据中心命中但无数据」被误判为未命中而回退读库。
    const auto hostRows = dataInventory.GetHostPtr<std::vector<HostGeFusionOpRow>>();
    if (hostRows != nullptr)
    {
        return ProcessFromInventory(*hostRows);
    }
    return ProcessFromSqlite();
}

bool FusionOpProcessor::ProcessFromInventory(const std::vector<HostGeFusionOpRow> &rows)
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    return FormatAndSave(rows);
}

bool FusionOpProcessor::ProcessFromSqlite()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    // 数据中心没有该类型数据（未写成功、host 解析被跳过或复用中间库）时回退原读库路径。
    DBInfo fusionOpDB("ge_model_info.db", "GeFusionOpInfo");
    std::string dbPath = Utils::File::PathJoin({profPath_, HOST, SQLITE, fusionOpDB.dbName});
    if (!fusionOpDB.ConstructDBRunner(dbPath))
    {
        return false;
    }

    auto status = CheckPathAndTable(dbPath, fusionOpDB, false);
    if (status == CHECK_FAILED)
    {
        return false;
    }
    else if (status == NOT_EXIST)
    {
        return true;
    }
    auto rows = LoadData(fusionOpDB, dbPath);
    if (rows.empty())
    {
        ERROR("fusion op original data is empty. DBPath is %", dbPath);
        return false;
    }
    return FormatAndSave(rows);
}

bool FusionOpProcessor::FormatAndSave(const std::vector<HostGeFusionOpRow> &rows)
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    if (rows.empty())
    {
        WARN("No fusion op data to format.");
        return true;
    }
    auto processedData = FormatData(rows);
    if (processedData.empty())
    {
        ERROR("format fusion op data error");
        return false;
    }

    if (!SaveToDataInventory<FusionOpInfo>(std::move(processedData), PROCESSOR_NAME_FUSION_OP))
    {
        ERROR("Save data failed, %.", PROCESSOR_NAME_FUSION_OP);
        return false;
    }
    return true;
}

std::vector<HostGeFusionOpRow> FusionOpProcessor::LoadData(const DBInfo &fusionOpDB, const std::string &dbPath)
{
    OriFusionOpDataFormat oriData;
    std::vector<HostGeFusionOpRow> samples;
    if (fusionOpDB.dbRunner == nullptr)
    {
        ERROR("Create % connection failed.", dbPath);
        return samples;
    }
    std::string sql =
        "SELECT model_id, fusion_name, fusion_op_nums, op_names, memory_input/1024.0,"
        "memory_output/1024.0, memory_weight/1024.0, memory_workspace/1024.0,"
        "memory_total/1024.0 FROM " +
        fusionOpDB.tableName;
    if (!fusionOpDB.dbRunner->QueryData(sql, oriData))
    {
        ERROR("Query fusion op failed, db path is %.", dbPath);
        return samples;
    }
    if (!Reserve(samples, oriData.size()))
    {
        ERROR("Reserve for fusion op samples failed.");
        return samples;
    }
    for (const auto &row : oriData)
    {
        // 读库 SQL 列序与交接结构体字段序一致（内存列是中间库文本 /1024.0 后经 SQLite 转出的文本）
        HostGeFusionOpRow sample;
        std::tie(sample.modelId, sample.fusionName, sample.fusionOpNums, sample.opNames, sample.memoryInput,
                 sample.memoryOutput, sample.memoryWeight, sample.memoryWorkspace, sample.memoryTotal) = row;
        samples.push_back(sample);
    }
    return samples;
}

std::vector<FusionOpInfo> FusionOpProcessor::FormatData(const std::vector<HostGeFusionOpRow> &samples)
{
    std::vector<FusionOpInfo> formatData;
    if (!Reserve(formatData, samples.size()))
    {
        ERROR("Reserved for fusion op data failed.");
        return formatData;
    }
    FusionOpInfo data;
    for (const auto &sample : samples)
    {
        data.modelId = sample.modelId;
        data.fusionName = sample.fusionName;
        data.fusionOpNums = sample.fusionOpNums;
        data.opNames = sample.opNames;
        data.memoryInput = sample.memoryInput;
        data.memoryOutput = sample.memoryOutput;
        data.memoryWeight = sample.memoryWeight;
        data.memoryWorkspace = sample.memoryWorkspace;
        data.memoryTotal = sample.memoryTotal;
        formatData.push_back(data);
    }
    return formatData;
}
}  // namespace Domain
}  // namespace Analysis
