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

#include "analysis/csrc/domain/data_process/ai_task/api_processor.h"

#include <algorithm>

#include "analysis/csrc/domain/services/environment/context.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Common;

bool isContainedInRange(const std::vector<ApiData> &modelLoadDatas, const ApiData &data)
{
    for (const auto &modelLoadData : modelLoadDatas)
    {
        if (data.threadId == modelLoadData.threadId && data.timestamp >= modelLoadData.timestamp &&
            data.end <= modelLoadData.end)
        {
            return true;
        }
    }
    return false;
}

ApiProcessor::ApiProcessor(const std::string &profPath) : DataProcessor(profPath) {}

bool ApiProcessor::Process()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    // host 侧整表只有一份（键 HOST_ID）：指针非空即表示数据中心有该类型数据（即便表为空），
    // 不再以「数据是否为空」判断是否走数据中心，避免「数据中心命中但无数据」被误判为未命中而回退读库。
    const auto inventoryRows = dataInventory.GetHostPtr<std::vector<HostApiEventRow>>();
    if (inventoryRows != nullptr)
    {
        return ProcessFromInventory(*inventoryRows);
    }
    return ProcessFromSqlite();
}

bool ApiProcessor::ProcessFromInventory(const std::vector<HostApiEventRow> &rows)
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    return FormatAndSave(rows);
}

bool ApiProcessor::ProcessFromSqlite()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    DBInfo apiDB("api_event.db", "ApiData");
    std::string dbPath = Utils::File::PathJoin({profPath_, HOST, SQLITE, apiDB.dbName});
    if (!apiDB.ConstructDBRunner(dbPath))
    {
        return false;
    }
    // 并不是所有场景都有api数据
    auto status = CheckPathAndTable(dbPath, apiDB);
    if (status == CHECK_FAILED)
    {
        return false;
    }
    else if (status == NOT_EXIST)
    {
        return true;
    }
    auto rows = LoadData(apiDB, dbPath);
    if (rows.empty())
    {
        ERROR("Api original data is empty. DBPath is %", dbPath);
        return false;
    }
    return FormatAndSave(rows);
}

bool ApiProcessor::FormatAndSave(const std::vector<HostApiEventRow> &apiData)
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    if (apiData.empty())
    {
        WARN("No api data to format.");
        return true;
    }
    ProfTimeRecord record;
    if (!Context::GetInstance().GetProfTimeRecordInfo(record, profPath_))
    {
        ERROR("GetProfTimeRecordInfo failed, profPath is %.", profPath_);
        return false;
    }
    SyscntConversionParams params;
    if (!Context::GetInstance().GetSyscntConversionParams(params, HOST_ID, profPath_))
    {
        ERROR("GetSyscntConversionParams failed, profPath is %.", profPath_);
        return false;
    }
    auto processedData = FormatData(apiData, record, params);
    if (processedData.empty())
    {
        ERROR("format api data error");
        return false;
    }
    std::vector<ApiData> modelLoadDatas;
    for (const auto &data : processedData)
    {
        if (data.apiName == "ModelLoad")
        {
            modelLoadDatas.push_back(data);
        }
    }
    FilterDataByStartTime<ApiData>(processedData, record.startTimeNs, PROCESSOR_NAME_API,
                                   [modelLoadDatas](const ApiData &data, uint64_t startTimeNs)
                                   {
                                       bool inRange = isContainedInRange(modelLoadDatas, data);
                                       bool isFiltered = data.end >= startTimeNs;
                                       return !(inRange || isFiltered);
                                   });
    if (!SaveToDataInventory<ApiData>(std::move(processedData), PROCESSOR_NAME_API, Analysis::Common::HOST_ID))
    {
        ERROR("Save data failed, %.", PROCESSOR_NAME_API);
        return false;
    }
    return true;
}

std::vector<HostApiEventRow> ApiProcessor::LoadData(const DBInfo &apiDB, const std::string &dbPath)
{
    OriApiDataFormat oriData;
    std::vector<HostApiEventRow> samples;
    if (apiDB.dbRunner == nullptr)
    {
        ERROR("Create % connection failed.", dbPath);
        return samples;
    }
    auto tableColumns = apiDB.dbRunner->GetTableColumns(apiDB.tableName);
    bool hasKey = std::any_of(tableColumns.begin(), tableColumns.end(),
                              [](const Infra::TableColumn &column) { return column.name == "key"; });
    std::string keyColumn = hasKey ? "key" : "0 AS key";
    std::string sql = "SELECT struct_type, id, level, thread_id, item_id, start, end, connection_id, " + keyColumn +
                      " "
                      "FROM " +
                      apiDB.tableName;
    if (!apiDB.dbRunner->QueryData(sql, oriData))
    {
        ERROR("Query api data failed, db path is %.", dbPath);
        return samples;
    }
    if (!Reserve(samples, oriData.size()))
    {
        ERROR("Reserve for api samples failed.");
        return samples;
    }
    for (const auto &row : oriData)
    {
        // 读库 SQL 列序与交接结构体字段序一致，逐列平移
        HostApiEventRow sample;
        std::tie(sample.structType, sample.id, sample.level, sample.threadId, sample.itemId, sample.timestamp,
                 sample.end, sample.connectionId, sample.eventId) = row;
        samples.push_back(sample);
    }
    return samples;
}

std::vector<ApiData> ApiProcessor::FormatData(const std::vector<HostApiEventRow> &samples, const ProfTimeRecord &record,
                                              const SyscntConversionParams &params)
{
    std::vector<ApiData> formatData;
    if (!Reserve(formatData, samples.size()))
    {
        ERROR("Reserved for api data failed.");
        return formatData;
    }
    ApiData data;
    for (const auto &sample : samples)
    {
        data.structType = sample.structType;
        data.id = sample.id;
        const std::string &level = sample.level;
        data.threadId = sample.threadId;
        data.itemId = sample.itemId;
        data.timestamp = sample.timestamp;
        data.end = sample.end;
        data.connectionId = sample.connectionId;
        data.event_id = sample.eventId;
        HPFloat startTimestamp = Utils::GetTimeFromHostCnt(data.timestamp, params);
        HPFloat endTimestamp = Utils::GetTimeFromHostCnt(data.end, params);
        data.level = GetEnumTypeValue(level, NAME_STR(API_LEVEL_TABLE), API_LEVEL_TABLE);
        data.apiName = data.structType;
        if (data.level == MSPROF_REPORT_ACL_LEVEL)
        {
            data.apiName = data.id;
        }
        else if (data.level == MSPROF_REPORT_HCCL_NODE_LEVEL)
        {
            data.apiName = data.itemId;
        }
        data.timestamp = GetLocalTime(startTimestamp, record).Uint64();
        data.end = GetLocalTime(endTimestamp, record).Uint64();
        formatData.push_back(data);
    }
    return formatData;
}
}  // namespace Domain
}  // namespace Analysis
