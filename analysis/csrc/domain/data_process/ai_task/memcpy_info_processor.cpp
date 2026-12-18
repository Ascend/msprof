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

#include "analysis/csrc/domain/data_process/ai_task/memcpy_info_processor.h"

#include "analysis/csrc/domain/services/environment/context.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Common;

MemcpyInfoProcessor::MemcpyInfoProcessor(const std::string &profPath) : DataProcessor(profPath) {}

bool MemcpyInfoProcessor::Process()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    // 数据中心优先：写方（MemcpyInfoDumper）在落库成功后发布了与落库行同源同量的全量样本，
    // host 侧整表只有一份，键为 HOST_ID；命中时不再读中间库，缺失则回退原 DB 路径。
    std::vector<MemcpyInfoRow> oriData;
    bool servedByInventory = false;
    // host 整表只有一份（键为 HOST_ID）：指针非空即表示数据中心有该类型数据，不再自己检索/判空。
    const auto hostRows = dataInventory.GetHostPtr<std::vector<MemcpyInfoRow>>();
    if (hostRows != nullptr)
    {
        oriData = *hostRows;
        servedByInventory = true;
    }
    if (!servedByInventory)
    {
        DBInfo runtimeDB("runtime.db", "MemcpyInfo");
        std::string dbPath = Utils::File::PathJoin({profPath_, HOST, SQLITE, runtimeDB.dbName});
        if (!runtimeDB.ConstructDBRunner(dbPath))
        {
            return false;
        }
        // 并不是所有场景都有memcpyInfo数据
        auto status = CheckPathAndTable(dbPath, runtimeDB, false);
        if (status == CHECK_FAILED)
        {
            return false;
        }
        else if (status == NOT_EXIST)
        {
            return true;
        }
        oriData = ToSamples(LoadData(runtimeDB, dbPath));
        if (oriData.empty())
        {
            ERROR("MemcpyInfo original data is empty. DBPath is %", dbPath);
            return false;
        }
    }
    auto processedData = FormatData(oriData);
    if (processedData.empty())
    {
        ERROR("format memcpyInfo data error");
        return false;
    }
    if (!SaveToDataInventory<MemcpyInfoData>(std::move(processedData), PROCESSOR_NAME_MEMCPY_INFO))
    {
        ERROR("Save data failed, %.", PROCESSOR_NAME_MEMCPY_INFO);
        return false;
    }
    return true;
}

MemcpyInfoFormat MemcpyInfoProcessor::LoadData(const DBInfo &runtimeDB, const std::string &dbPath)
{
    MemcpyInfoFormat oriData;
    if (runtimeDB.dbRunner == nullptr)
    {
        ERROR("Create % connection failed.", dbPath);
        return oriData;
    }
    std::string sql = "SELECT stream_id, batch_id, task_id, context_id, device_id, data_size, memcpy_direction FROM " +
                      runtimeDB.tableName;
    if (!runtimeDB.dbRunner->QueryData(sql, oriData))
    {
        ERROR("Query memcpyInfo data failed, db path is %.", dbPath);
        return oriData;
    }
    return oriData;
}

std::vector<MemcpyInfoRow> MemcpyInfoProcessor::ToSamples(const MemcpyInfoFormat &oriData)
{
    std::vector<MemcpyInfoRow> samples;
    samples.reserve(oriData.size());
    for (const auto &row : oriData)
    {
        // 与 SQL 读取的列序保持一致：
        // stream_id, batch_id, task_id, context_id, device_id, data_size, memcpy_direction
        MemcpyInfoRow sample;
        std::tie(sample.streamId, sample.batchId, sample.taskId, sample.contextId, sample.deviceId, sample.dataSize,
                 sample.memcpyDirection) = row;
        samples.push_back(sample);
    }
    return samples;
}

std::vector<MemcpyInfoData> MemcpyInfoProcessor::FormatData(const std::vector<MemcpyInfoRow> &oriData)
{
    std::vector<MemcpyInfoData> formatData;
    if (!Reserve(formatData, oriData.size()))
    {
        ERROR("Reserved for api data failed.");
        return formatData;
    }
    MemcpyInfoData data;
    for (const auto &sample : oriData)
    {
        data.taskId.streamId = sample.streamId;
        data.taskId.batchId = sample.batchId;
        data.taskId.taskId = sample.taskId;
        data.taskId.contextId = sample.contextId;
        data.taskId.deviceId = sample.deviceId;
        data.dataSize = sample.dataSize;
        data.memcpyOperation = sample.memcpyDirection;
        formatData.push_back(data);
    }
    return formatData;
}
}  // namespace Domain
}  // namespace Analysis
