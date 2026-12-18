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

#include "analysis/csrc/domain/data_process/ai_task/hash_init_processor.h"

#include "analysis/csrc/domain/entities/hal/include/hal_host_hash.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Application;
using namespace Analysis::Common;
using GeHashFormat = std::vector<std::tuple<std::string, std::string>>;
using LogicStream = std::vector<std::tuple<uint32_t, uint32_t>>;
HashInitProcessor::HashInitProcessor(const std::string &profPath) : DataProcessor(profPath) {}

bool HashInitProcessor::ProcessLogicStream()
{
    DataInventory &dataInventory = DataInventory::GetInstance();
    // 写方（HostC 落库节点）已把落库行发布到数据中心：直接用它聚合，免去「写完立即读回中间库」。
    const auto logicStreamSamples = dataInventory.GetPtr<std::vector<HostGeLogicStreamRow>>(HOST_ID);
    if (logicStreamSamples != nullptr)
    {
        StreamMap streamMap;
        // 与读库路径语义完全一致：按落库行序聚合，同一 physic_stream 先出现者生效，重复时告警。
        for (const auto &sample : *logicStreamSamples)
        {
            if (streamMap.find(sample.physicStream) == streamMap.end())
            {
                streamMap[sample.physicStream] = sample.logicStream;
            }
            else
            {
                WARN("logic_stream is reporting duplicate data, please check the accuracy of the information.");
            }
        }
        std::shared_ptr<StreamMap> sampleRes;
        MAKE_SHARED_RETURN_VALUE(sampleRes, StreamMap, false, std::move(streamMap));
        dataInventory.InjectIfAbsent(std::move(sampleRes), HOST_ID);
        return true;
    }
    // 数据中心已有全局 StreamMap 时不再重复读中间库；缺失时按原路径读取并注册。
    if (dataInventory.GetPtr<StreamMap>(HOST_ID) != nullptr)
    {
        return true;
    }
    DBInfo logicInfo("ge_logic_stream_info.db", "GeLogicStreamInfo");
    LogicStream logicStream;
    std::string dbPath = Utils::File::PathJoin({profPath_, HOST, SQLITE, logicInfo.dbName});
    if (!logicInfo.ConstructDBRunner(dbPath))
    {
        return false;
    }
    StreamMap streamMap;
    auto flag = CheckPathAndTable(dbPath, logicInfo);
    if (flag != CHECK_SUCCESS)
    {
        return flag != CHECK_FAILED;
    }
    std::string sql = "SELECT physic_stream, logic_stream FROM " + logicInfo.tableName;
    if (!logicInfo.dbRunner->QueryData(sql, logicStream))
    {
        ERROR("Query logic stream data failed, db path is %", dbPath);
        return false;
    }
    for (auto &item : logicStream)
    {
        if (streamMap.find(std::get<0>(item)) == streamMap.end())
        {
            streamMap[std::get<0>(item)] = std::get<1>(item);
        }
        else
        {
            WARN("logic_stream is reporting duplicate data, please check the accuracy of the information.");
        }
    }
    std::shared_ptr<StreamMap> res;
    MAKE_SHARED_RETURN_VALUE(res, StreamMap, false, std::move(streamMap));
    dataInventory.InjectIfAbsent(std::move(res), HOST_ID);
    return true;
}

bool HashInitProcessor::ProcessHashMap()
{
    DataInventory &dataInventory = DataInventory::GetInstance();
    // 写方（HostC 落库节点）已把落库行发布到数据中心：直接用它聚合，免去「写完立即读回中间库」。
    const auto hashSamples = dataInventory.GetPtr<std::vector<HostGeHashRow>>(HOST_ID);
    if (hashSamples != nullptr)
    {
        GeHashMap hashMap;
        // 与读库路径语义完全一致：按落库行序逐行赋值，同一 key 后出现者覆盖先出现者。
        for (const auto &sample : *hashSamples)
        {
            hashMap[sample.hashKey] = sample.hashValue;
        }
        std::shared_ptr<GeHashMap> sampleRes;
        MAKE_SHARED_RETURN_VALUE(sampleRes, GeHashMap, false, std::move(hashMap));
        dataInventory.InjectIfAbsent(std::move(sampleRes), HOST_ID);
        return true;
    }
    // HostData.Load 已在设备流程前注册全局 GeHashMap，此时不再重复读 ge_hash.db。
    if (dataInventory.GetPtr<GeHashMap>(HOST_ID) != nullptr)
    {
        return true;
    }
    INFO("Init Hash data, dir is %", profPath_);
    DBInfo hashDB("ge_hash.db", "GeHashInfo");
    GeHashFormat hashData;
    std::string dbPath = Utils::File::PathJoin({profPath_, HOST, SQLITE, hashDB.dbName});
    if (!hashDB.ConstructDBRunner(dbPath))
    {
        return false;
    }
    GeHashMap hashMap;
    std::shared_ptr<GeHashMap> res;
    // 并不是所有场景都有ge hash数据
    auto flag = CheckPathAndTable(dbPath, hashDB, false);
    if (flag != CHECK_SUCCESS)
    {
        MAKE_SHARED_RETURN_VALUE(res, GeHashMap, false, std::move(hashMap));
        dataInventory.InjectIfAbsent(std::move(res), HOST_ID);
        return flag != CHECK_FAILED;
    }
    std::string sql = "SELECT hash_key, hash_value FROM " + hashDB.tableName;
    if (!hashDB.dbRunner->QueryData(sql, hashData))
    {
        ERROR("Query hash data failed, db path is %.", dbPath);
        return false;
    }
    for (auto &item : hashData)
    {
        hashMap[std::get<0>(item)] = std::get<1>(item);
    }
    MAKE_SHARED_RETURN_VALUE(res, GeHashMap, false, std::move(hashMap));
    dataInventory.InjectIfAbsent(std::move(res), HOST_ID);
    return true;
}

bool HashInitProcessor::Process()
{
    bool res = true;
    res = ProcessLogicStream() && res;
    return ProcessHashMap() && res;
}
}  // namespace Domain
}  // namespace Analysis
