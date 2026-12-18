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

#include "analysis/csrc/domain/data_process/ai_task/model_name_processor.h"

#include "analysis/csrc/domain/services/environment/context.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Common;

ModelNameProcessor::ModelNameProcessor(const std::string &profPath) : DataProcessor(profPath) {}

bool ModelNameProcessor::Process()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    // host 侧整表只有一份（键 HOST_ID）：指针非空即表示数据中心有该类型数据（即便表为空），
    // 不再以「数据是否为空」判断来源，避免「数据中心命中但无数据」被误判为未命中而回退读库。
    const auto hostRows = dataInventory.GetHostPtr<std::vector<HostGeModelNameRow>>();
    if (hostRows != nullptr)
    {
        return ProcessFromInventory(*hostRows);
    }
    return ProcessFromSqlite();
}

bool ModelNameProcessor::ProcessFromInventory(const std::vector<HostGeModelNameRow> &rows)
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    return FormatAndSave(rows);
}

bool ModelNameProcessor::ProcessFromSqlite()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    // 数据中心没有该类型数据（未写成功、host 解析被跳过或复用中间库）时回退原读库路径。
    DBInfo modelNameDB("ge_model_info.db", "ModelName");
    std::string dbPath = Utils::File::PathJoin({profPath_, HOST, SQLITE, modelNameDB.dbName});
    if (!modelNameDB.ConstructDBRunner(dbPath))
    {
        return false;
    }

    auto status = CheckPathAndTable(dbPath, modelNameDB, false);
    if (status == CHECK_FAILED)
    {
        return false;
    }
    else if (status == NOT_EXIST)
    {
        return true;
    }
    auto rows = LoadData(modelNameDB, dbPath);
    if (rows.empty())
    {
        ERROR("model name original data is empty. DBPath is %", dbPath);
        return false;
    }
    return FormatAndSave(rows);
}

bool ModelNameProcessor::FormatAndSave(const std::vector<HostGeModelNameRow> &rows)
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    if (rows.empty())
    {
        WARN("No model name data to format.");
        return true;
    }
    auto processedData = FormatData(rows);
    if (processedData.empty())
    {
        ERROR("format model name data error");
        return false;
    }

    if (!SaveToDataInventory<ModelName>(std::move(processedData), PROCESSOR_NAME_MODEL_NAME))
    {
        ERROR("Save data failed, %.", PROCESSOR_NAME_MODEL_NAME);
        return false;
    }
    return true;
}

std::vector<HostGeModelNameRow> ModelNameProcessor::LoadData(const DBInfo &modelNameDB, const std::string &dbPath)
{
    OriModelNameDataFormat oriData;
    std::vector<HostGeModelNameRow> samples;
    if (modelNameDB.dbRunner == nullptr)
    {
        ERROR("Create % connection failed.", dbPath);
        return samples;
    }
    std::string sql = "SELECT model_id, model_name FROM " + modelNameDB.tableName;
    if (!modelNameDB.dbRunner->QueryData(sql, oriData))
    {
        ERROR("Query model name failed, db path is %.", dbPath);
        return samples;
    }
    if (!Reserve(samples, oriData.size()))
    {
        ERROR("Reserve for model name samples failed.");
        return samples;
    }
    for (const auto &row : oriData)
    {
        HostGeModelNameRow sample;
        std::tie(sample.modelId, sample.modelName) = row;
        samples.push_back(sample);
    }
    return samples;
}

std::vector<ModelName> ModelNameProcessor::FormatData(const std::vector<HostGeModelNameRow> &samples)
{
    std::vector<ModelName> formatData;
    if (!Reserve(formatData, samples.size()))
    {
        ERROR("Reserved for model name data failed.");
        return formatData;
    }
    ModelName data;
    for (const auto &sample : samples)
    {
        data.modelId = sample.modelId;
        data.modelName = sample.modelName;
        formatData.push_back(data);
    }
    return formatData;
}
}  // namespace Domain
}  // namespace Analysis
