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

#include "analysis/csrc/domain/data_process/ai_task/mc2_comm_info_processor.h"

#include "analysis/csrc/domain/services/environment/context.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Domain::Environment;
using namespace Analysis::Utils;
using namespace Analysis::Common;

Mc2CommInfoProcessor::Mc2CommInfoProcessor(const std::string &profPath) : DataProcessor(profPath) {}

bool Mc2CommInfoProcessor::Process()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    // 数据中心优先：写方（Mc2CommInfoDumper）在落库成功后发布了与落库行同源同量的全量样本，
    // host 侧整表只有一份，键为 HOST_ID；命中时不再读中间库，缺失则回退原 DB 路径。
    std::vector<Mc2CommInfoRow> samples;
    bool servedByInventory = false;
    // host 整表只有一份（键为 HOST_ID）：指针非空即表示数据中心有该类型数据，不再自己检索/判空。
    const auto hostRows = dataInventory.GetHostPtr<std::vector<Mc2CommInfoRow>>();
    if (hostRows != nullptr)
    {
        samples = *hostRows;
        servedByInventory = true;
    }
    if (!servedByInventory)
    {
        DBInfo mc2DB("mc2_comm_info.db", "Mc2CommInfo");
        std::string dbPath = Utils::File::PathJoin({profPath_, HOST, SQLITE, mc2DB.dbName});
        if (!mc2DB.ConstructDBRunner(dbPath))
        {
            return false;
        }
        // 并不是所有场景都有Mc2对应的streamId数据
        auto status = CheckPathAndTable(dbPath, mc2DB);
        if (status == CHECK_FAILED)
        {
            return false;
        }
        else if (status == NOT_EXIST)
        {
            return true;
        }
        samples = ToSamples(LoadOriData(mc2DB, dbPath));
    }
    if (samples.empty())
    {
        ERROR("LoadOriData failed, %.", PROCESSOR_MC2_COMM_INFO);
        return false;
    }
    auto mc2Data = FormatData(samples);
    if (mc2Data.empty())
    {
        ERROR("FormatData failed, %.", PROCESSOR_MC2_COMM_INFO);
        return false;
    }
    if (!SaveToDataInventory<MC2CommInfoData>(std::move(mc2Data), PROCESSOR_MC2_COMM_INFO))
    {
        ERROR("Save data failed, %.", PROCESSOR_MC2_COMM_INFO);
        return false;
    }
    return true;
}

OriMc2InfoData Mc2CommInfoProcessor::LoadOriData(const DBInfo &mc2DB, const std::string &dbPath)
{
    OriMc2InfoData oriData;
    if (mc2DB.dbRunner == nullptr)
    {
        ERROR("Create % connection failed.", dbPath);
        return oriData;
    }
    std::string sql = "SELECT aicpu_kfc_stream_id, comm_stream_ids FROM " + mc2DB.tableName;
    if (!mc2DB.dbRunner->QueryData(sql, oriData))
    {
        ERROR("Query mc2 comm info data failed , db path is %", dbPath);
    }
    return oriData;
}

std::vector<Mc2CommInfoRow> Mc2CommInfoProcessor::ToSamples(const OriMc2InfoData &oriData)
{
    std::vector<Mc2CommInfoRow> samples;
    samples.reserve(oriData.size());
    for (const auto &row : oriData)
    {
        // 与 SQL 读取的列序保持一致：aicpu_kfc_stream_id, comm_stream_ids
        samples.push_back(Mc2CommInfoRow{std::get<0>(row), std::get<1>(row)});
    }
    return samples;
}

std::vector<MC2CommInfoData> Mc2CommInfoProcessor::FormatData(const std::vector<Mc2CommInfoRow> &oriData)
{
    std::vector<MC2CommInfoData> res;
    if (!Reserve(res, oriData.size()))
    {
        ERROR("Reserved for mc2 comm info data failed");
        return res;
    }
    MC2CommInfoData data;
    for (const auto &sample : oriData)
    {
        data.aiCpuKfcStreamId = sample.aicpuKfcStreamId;
        data.commStreamIds = sample.commStreamIds;
        res.push_back(data);
    }
    return res;
}
}  // namespace Domain
}  // namespace Analysis
