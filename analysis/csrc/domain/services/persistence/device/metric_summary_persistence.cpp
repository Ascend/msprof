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

#include "analysis/csrc/domain/services/persistence/device/metric_summary_persistence.h"

#include <memory>
#include <unordered_map>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_metric.h"
#include "analysis/csrc/domain/services/association/include/pmu_association.h"
#include "analysis/csrc/domain/services/persistence/device/persistence_utils.h"
#include "analysis/csrc/domain/valueobject/include/task_id.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/resource/chip_id.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Common;
using namespace Analysis;
namespace
{
const int CHIP4_DEFAULT_COLUMN_NUM = 4;
const std::string AIC_PREFIX = "aic_";
const std::string AIV_PREFIX = "aiv_";
const std::string V6_BLOCK_PMU_TABLE = "V6BlockPmu";

template <typename T>
T GetFirstBoundValue(const std::unordered_map<PmuHeaderType, std::vector<T>>& values, PmuHeaderType type,
                     T defaultValue)
{
    auto it = values.find(type);
    if (it == values.end() || it->second.empty())
    {
        return defaultValue;
    }
    return it->second.front();
}

std::vector<double> GetBoundPmuResult(const std::unordered_map<PmuHeaderType, std::vector<double>>& values,
                                      PmuHeaderType type)
{
    auto it = values.find(type);
    if (it == values.end())
    {
        return {};
    }
    return it->second;
}

// 用与 BindAndExecuteInsert 完全相同的绑定来源构造交接行，保证数据中心与中间库逐行逐值相同：
// 行集合、动态profiling跳过规则、各列取值都不做二次过滤或抽样。
MetricSummaryRow BuildMetricSummarySample(uint16_t deviceId, const TaskId& taskId, const DeviceTask& task,
                                          const std::unordered_map<PmuHeaderType, std::vector<uint64_t>>& ids,
                                          const std::unordered_map<PmuHeaderType, std::vector<double>>& pmu)
{
    MetricSummaryRow sample;
    sample.deviceId = deviceId;
    sample.taskId = taskId.taskId;
    sample.streamId = taskId.streamId;
    sample.subtaskId = taskId.contextId;
    sample.batchId = taskId.batchId;
    sample.endTime = task.pmuInfo == nullptr ? 0 : task.pmuInfo->timestamp;
    sample.aicTotalTime = GetFirstBoundValue(pmu, AIC_TOTAL_TIME, 0.0);
    sample.aicTotalCycles = GetFirstBoundValue<uint64_t>(ids, AIC_TOTAL_CYCLE, 0);
    sample.aicPmuResult = GetBoundPmuResult(pmu, AIC_PMU_RESULT);
    sample.aivTotalTime = GetFirstBoundValue(pmu, AIV_TOTAL_TIME, 0.0);
    sample.aivTotalCycles = GetFirstBoundValue<uint64_t>(ids, AIV_TOTAL_CYCLE, 0);
    sample.aivPmuResult = GetBoundPmuResult(pmu, AIV_PMU_RESULT);
    return sample;
}
}  // namespace

MetricSummaryPersistence::~MetricSummaryPersistence()
{
    if (stmt_)
    {
        sqlite3_finalize(stmt_);
    }
    if (db_)
    {
        int rc = sqlite3_close(db_);
        if (rc != SQLITE_OK)
        {
            ERROR("First close failed, err: % !", sqlite3_errmsg(db_));
            sqlite3_close_v2(db_);
        }
        db_ = nullptr;
    }
}

bool MetricSummaryPersistence::BindAndExecuteInsert(std::unordered_map<PmuHeaderType, std::vector<uint64_t>>& ids,
                                                    std::unordered_map<PmuHeaderType, std::vector<double>>& pmu)
{
    // 按表头顺序绑定值：id(后续不展示，可不关注顺序)，AIC: time cyc pmu, AIV: time cyc pmu
    int index = 0;
    for (auto& value : ids[TASK_ID])
    {
        sqlite3_bind_int64(stmt_, ++index, value);
    }
    for (auto& value : pmu[AIC_TOTAL_TIME])
    {
        sqlite3_bind_double(stmt_, ++index, value);
    }
    for (auto& value : ids[AIC_TOTAL_CYCLE])
    {
        sqlite3_bind_int64(stmt_, ++index, value);
    }
    for (auto& value : pmu[AIC_PMU_RESULT])
    {
        sqlite3_bind_double(stmt_, ++index, value);
    }
    for (auto& value : pmu[AIV_TOTAL_TIME])
    {
        sqlite3_bind_double(stmt_, ++index, value);
    }
    for (auto& value : ids[AIV_TOTAL_CYCLE])
    {
        sqlite3_bind_int64(stmt_, ++index, value);
    }
    for (auto& value : pmu[AIV_PMU_RESULT])
    {
        sqlite3_bind_double(stmt_, ++index, value);
    }
    for (auto& value : ids[PMU_TIMESTAMP])
    {
        sqlite3_bind_int64(stmt_, ++index, value);
    }
    auto rc = sqlite3_step(stmt_);
    if (rc != SQLITE_DONE)
    {
        // 插入失败，回滚事务
        if (sqlite3_exec(db_, "ROLLBACK", nullptr, nullptr, nullptr))
        {
            ERROR("sqlite3_exec return %: rollback failed!", rc);
        }
        std::string errorMsg = "Failed to insert data: " + std::string(sqlite3_errmsg(db_));
        ERROR("sqlite3_exec return %, %", rc, errorMsg);
        return false;
    }
    return true;
}

bool MetricSummaryPersistence::ConstructData(std::unordered_map<PmuHeaderType, std::vector<uint64_t>>& ids,
                                             std::unordered_map<PmuHeaderType, std::vector<double>>& result,
                                             const DeviceTask& task, int aicLength, int aivLength)
{
    std::vector<double> aicPmuResult(aicLength, 0.0);
    std::vector<double> aivPmuResult(aivLength, 0.0);
    if (task.acceleratorType == MIX_AIV || task.acceleratorType == MIX_AIC)
    {
        auto pmu = dynamic_cast<PmuInfoMixAccelerator*>(task.pmuInfo.get());
        ids[AIC_TOTAL_CYCLE].push_back(pmu->aicTotalCycles);
        ids[AIV_TOTAL_CYCLE].push_back(pmu->aivTotalCycles);
        result[AIC_TOTAL_TIME].push_back(pmu->aiCoreTime);
        result[AIV_TOTAL_TIME].push_back(pmu->aivTime);
        if (pmu->aicPmuResult.empty())
        {
            result[AIC_PMU_RESULT] = aicPmuResult;
        }
        else
        {
            result[AIC_PMU_RESULT] = pmu->aicPmuResult;
        }
        if (pmu->aivPmuResult.empty())
        {
            result[AIV_PMU_RESULT] = aivPmuResult;
        }
        else
        {
            result[AIV_PMU_RESULT] = pmu->aivPmuResult;
        }
    }
    else if (task.acceleratorType == AIV)
    {
        auto pmu = dynamic_cast<PmuInfoSingleAccelerator*>(task.pmuInfo.get());
        ids[AIC_TOTAL_CYCLE].push_back(0);  // AIC置0
        ids[AIV_TOTAL_CYCLE].push_back(pmu->totalCycles);
        result[AIC_TOTAL_TIME].push_back(0.0);
        result[AIV_TOTAL_TIME].push_back(pmu->totalTime);
        result[AIC_PMU_RESULT] = aicPmuResult;
        result[AIV_PMU_RESULT] = pmu->pmuResult;
    }
    else if (task.acceleratorType == AIC)
    {
        auto pmu = dynamic_cast<PmuInfoSingleAccelerator*>(task.pmuInfo.get());
        ids[AIC_TOTAL_CYCLE].push_back(pmu->totalCycles);
        ids[AIV_TOTAL_CYCLE].push_back(0);  // AIV置0
        result[AIC_TOTAL_TIME].push_back(pmu->totalTime);
        result[AIV_TOTAL_TIME].push_back(0.0);
        result[AIC_PMU_RESULT] = pmu->pmuResult;
        result[AIV_PMU_RESULT] = aivPmuResult;
    }
    else
    {
        return false;
    }
    // end_time列绑定在表末尾，此处对齐追加，值为context PMU时间换算后的wall-clock ns
    ids[PMU_TIMESTAMP].push_back(task.pmuInfo->timestamp);
    return true;
}

MetricSummaryDB::MetricSummaryDB(TableColumns columns)
{
    dbName_ = "metric_summary.db";
    tableColNames_["MetricSummary"] = columns;
}

TableColumns MetricSummaryPersistence::GetTableColumn(const DeviceContext& context)
{
    TableColumns res;
    if (context.GetChipID() == CHIP_V4_1_0 || context.GetChipID() == CHIP_V6_1_0 ||
        context.GetChipID() == CHIP_V6_1_1 || context.GetChipID() == CHIP_V6_2_0)
    {
        auto aicHeader = aicCalculator_->GetPmuHeader();
        aicLength_ = static_cast<int>(aicHeader.size());
        auto aivHeader = aivCalculator_->GetPmuHeader();
        aivLength_ = static_cast<int>(aivHeader.size());
        res.emplace_back("task_id", SQL_INTEGER_TYPE);
        res.emplace_back("stream_id", SQL_INTEGER_TYPE);
        res.emplace_back("subtask_id", SQL_INTEGER_TYPE);
        res.emplace_back("batch_id", SQL_INTEGER_TYPE);
        res.emplace_back("aic_total_time", SQL_NUMERIC_TYPE);
        res.emplace_back("aic_total_cycles", SQL_NUMERIC_TYPE);
        for (auto& str : aicHeader)
        {
            res.emplace_back((AIC_PREFIX + str), SQL_NUMERIC_TYPE);
        }
        res.emplace_back("aiv_total_time", SQL_NUMERIC_TYPE);
        res.emplace_back("aiv_total_cycles", SQL_NUMERIC_TYPE);
        for (auto& str : aivHeader)
        {
            res.emplace_back((AIV_PREFIX + str), SQL_NUMERIC_TYPE);
        }
        // 附加列放到最后，避免影响原有字段顺序；列名统一为end_time，与python侧stars落库列名保持一致
        res.emplace_back("end_time", SQL_INTEGER_TYPE);
    }
    return res;
}

uint32_t MetricSummaryPersistence::GenerateAndSavePmuData(const std::map<TaskId, std::vector<DeviceTask>>& deviceTask,
                                                          std::string& dbPath, uint16_t deviceId,
                                                          std::vector<MetricSummaryRow>& samples)
{
    bool isNone = true;
    std::vector<uint64_t> ids;
    ids.reserve(CHIP4_DEFAULT_COLUMN_NUM);
    std::unordered_map<PmuHeaderType, std::vector<uint64_t>> idMap;
    std::unordered_map<PmuHeaderType, std::vector<double>> resultMap;
    uint64_t count;
    for (auto& it : deviceTask)
    {
        count = 0;
        ids.clear();
        ids.push_back(it.first.taskId);
        ids.push_back(it.first.streamId);
        ids.push_back(it.first.contextId);
        ids.push_back(it.first.batchId);
        for (auto& task : it.second)
        {
            if (dynamicFlag && count == 0 && it.second.size() > 1)
            {  // 动态profiling第一个算子的PMU不落盘
                count++;
                continue;
            }
            count++;
            idMap[TASK_ID] = ids;
            sqlite3_reset(stmt_);
            if (!ConstructData(idMap, resultMap, task, aicLength_, aivLength_))
            {
                continue;
            }
            if (BindAndExecuteInsert(idMap, resultMap))
            {
                isNone = false;
                // 数据中心交接行与刚插入的行同源：同一份 idMap/resultMap，未做任何过滤或抽样
                samples.push_back(BuildMetricSummarySample(deviceId, it.first, task, idMap, resultMap));
                idMap.clear();
                resultMap.clear();
            }
            else
            {
                ERROR("Transaction is error, rollback");
                return ANALYSIS_ERROR;
            }
        }
    }
    sqlite3_exec(db_, "COMMIT", nullptr, nullptr, nullptr);
    if (isNone && !File::DeleteFile(dbPath))
    {
        // 说明没有PMU数据，没有PMU数据就不应该生成DB，直接删除DB文件
        ERROR("delete % failed", dbPath);
        return ANALYSIS_ERROR;
    }
    return ANALYSIS_OK;
}

void MetricSummaryPersistence::CreateConnection(const std::string& dbPath)
{
    int rc = sqlite3_open(dbPath.c_str(), &db_);  // 连接数据库
    if (rc != SQLITE_OK)
    {
        std::string errorMsg = "Failed to open database: " + std::string(sqlite3_errmsg(db_));
        ERROR("sqlite3_exec return %, %", rc, errorMsg);
        sqlite3_close_v2(db_);
        db_ = nullptr;
    }
    else
    {
        sqlite3_exec(db_, "PRAGMA synchronous = OFF;", nullptr, nullptr, nullptr);
    }
}

uint32_t MetricSummaryPersistence::SaveDataToDb(const std::map<TaskId, std::vector<DeviceTask>>& deviceTask,
                                                std::string& dbPath, DBInfo& dbInfo, uint16_t deviceId,
                                                std::vector<MetricSummaryRow>& samples)
{
    CreateConnection(dbPath);
    if (db_ == nullptr)
    {
        ERROR("Get DB fail!");
        return ANALYSIS_ERROR;
    }
    int colNum = static_cast<int>(dbInfo.database->GetTableCols(dbInfo.tableName).size());
    // 开启事务
    sqlite3_exec(db_, "BEGIN", nullptr, nullptr, nullptr);
    std::string valueStr;
    for (int i = 0; i < colNum - 1; ++i)
    {
        valueStr += "?,";
    }
    valueStr = "(" + valueStr + "?)";
    std::string sql = "INSERT INTO " + dbInfo.tableName + " VALUES" + valueStr;
    sqlite3_busy_timeout(db_, TIMEOUT);
    int rc = sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt_, nullptr);
    if (rc != SQLITE_OK)
    {
        std::string errorMsg = std::string(sqlite3_errmsg(db_));
        ERROR("sqlite3_prepare_v2 run failed: %", errorMsg);
        return ANALYSIS_ERROR;
    }
    if (GenerateAndSavePmuData(deviceTask, dbPath, deviceId, samples) == ANALYSIS_OK)
    {
        return ANALYSIS_OK;
    }
    else
    {
        ERROR("Insert data to % failed", dbInfo.tableName);
        return ANALYSIS_ERROR;
    }
}

uint32_t MetricSummaryPersistence::SaveV6BlockPmuData(const DeviceContext& deviceContext, const std::string& dbPath)
{
    DataInventory& dataInventory = DataInventory::GetInstance();
    // 将Block PMU数据落盘到metric_summary.db的V6BlockPmu表
    auto pmuData = dataInventory.GetPtr<std::vector<HalPmuData>>(deviceContext.GetDeviceId());
    if (!pmuData)
    {
        ERROR("Hal pmu data is null.");
        return ANALYSIS_ERROR;
    }
    const auto params = deviceContext.GetSyscntConversionParams();
    if (IsDoubleEqual(params.freq, 0.0))
    {
        ERROR("Invalid hwts frequency %, skip saving V6BlockPmu.", params.freq);
        return ANALYSIS_ERROR;
    }
    std::vector<V6BlockPmuData> blockPmuData;
    // 与落库行同源同量的交接行，落库成功后发布到数据中心
    std::vector<V6BlockPmuRow> blockPmuSamples;
    for (const auto& pmu : *pmuData)
    {
        if (pmu.type != BLOCK_PMU)
        {
            continue;
        }
        if (pmu.pmu.timeList[1] < pmu.pmu.timeList[0])
        {
            ERROR("Invalid pmu time range: start=%, end=%, taskId is %", pmu.pmu.timeList[0], pmu.pmu.timeList[1],
                  pmu.hd.taskId.taskId);
            continue;
        }
        double startTime = Utils::GetTimeFromSyscnt(pmu.pmu.timeList[0], params).Double();
        double duration = static_cast<double>(pmu.pmu.timeList[1] - pmu.pmu.timeList[0]) / params.freq;
        blockPmuData.emplace_back(pmu.hd.taskId.streamId, pmu.hd.taskId.taskId, pmu.hd.taskId.contextId,
                                  pmu.hd.taskId.batchId, startTime, duration, pmu.pmu.coreType, pmu.pmu.coreId);
        V6BlockPmuRow sample;
        sample.deviceId = deviceContext.GetDeviceId();
        sample.streamId = pmu.hd.taskId.streamId;
        sample.taskId = pmu.hd.taskId.taskId;
        sample.subtaskId = pmu.hd.taskId.contextId;
        sample.batchId = pmu.hd.taskId.batchId;
        // start_time 落库时按 uint64_t 截断，交接行用同一口径转换，保证与读库取到的值相同
        sample.startTime = static_cast<uint64_t>(startTime);
        sample.duration = duration;
        sample.coreType = pmu.pmu.coreType;
        sample.coreId = pmu.pmu.coreId;
        // C++ 写方不落 fake_end_time 列（该列只在 python 侧建表时存在），读方按缺列补 0
        sample.fakeEndTime = 0;
        blockPmuSamples.push_back(sample);
    }
    if (blockPmuData.empty())
    {
        return ANALYSIS_OK;
    }
    DBInfo v6BlockPmuDB("metric_summary.db", V6_BLOCK_PMU_TABLE);
    MAKE_SHARED0_RETURN_VALUE(v6BlockPmuDB.database, Infra::MetricSummaryDB, ANALYSIS_ERROR);
    MAKE_SHARED_RETURN_VALUE(v6BlockPmuDB.dbRunner, DBRunner, ANALYSIS_ERROR, dbPath);
    if (!v6BlockPmuDB.dbRunner->CreateTable(v6BlockPmuDB.tableName,
                                            v6BlockPmuDB.database->GetTableCols(v6BlockPmuDB.tableName)))
    {
        ERROR("Create table % failed", v6BlockPmuDB.tableName);
        return ANALYSIS_ERROR;
    }
    if (!v6BlockPmuDB.dbRunner->InsertData(v6BlockPmuDB.tableName, blockPmuData))
    {
        ERROR("Insert data failed, tableName: %", v6BlockPmuDB.tableName);
        return ANALYSIS_ERROR;
    }
    // 落库成功后把同一份行发布到数据中心，读方（BlockDetailProcessor）优先取交接数据
    if (!dataInventory.Inject(std::make_shared<std::vector<V6BlockPmuRow>>(blockPmuSamples),
                              deviceContext.GetDeviceId()))
    {
        ERROR("Inject % data failed, deviceId: %.", v6BlockPmuDB.tableName, deviceContext.GetDeviceId());
    }
    return ANALYSIS_OK;
}

uint32_t MetricSummaryPersistence::ProcessEntry(const Context& context)
{
    DataInventory& dataInventory = DataInventory::GetInstance();

    const DeviceContext& deviceContext = static_cast<const DeviceContext&>(context);
    auto deviceTask = dataInventory.GetPtr<std::map<TaskId, std::vector<DeviceTask>>>(context.GetDeviceId());
    if (!deviceTask)
    {
        ERROR("device task data is null.");
        return ANALYSIS_ERROR;
    }
    SampleInfo sampleInfo;
    deviceContext.Getter(sampleInfo);
    dynamicFlag = sampleInfo.dynamic;
    auto chipId = static_cast<ChipId>(deviceContext.GetChipID());
    aicCalculator_ = MetricCalculatorFactory::GetAicCalculator(sampleInfo.aiCoreMetrics, chipId,
                                                               sampleInfo.aiCoreProfilingEventsStr);
    aivCalculator_ =
        MetricCalculatorFactory::GetAivCalculator(sampleInfo.aivMetrics, chipId, sampleInfo.aivProfilingEventsStr);
    if (aicCalculator_ == nullptr || aivCalculator_ == nullptr)
    {
        WARN("There is no PMU metric config don't need to persistence");
        return ANALYSIS_OK;
    }
    DBInfo metricSummary("metric_summary.db", "MetricSummary");
    auto columns = GetTableColumn(deviceContext);
    MAKE_SHARED_NO_OPERATION(metricSummary.database, MetricSummaryDB, columns);
    std::string dbPath = Utils::File::PathJoin({deviceContext.GetDeviceFilePath(), SQLITE, metricSummary.dbName});
    INFO("Start to process %.", dbPath);
    MAKE_SHARED_RETURN_VALUE(metricSummary.dbRunner, DBRunner, ANALYSIS_ERROR, dbPath);
    if (!metricSummary.dbRunner->CreateTable(metricSummary.tableName,
                                             metricSummary.database->GetTableCols(metricSummary.tableName)))
    {
        ERROR("Create table: % failed", metricSummary.tableName);
        return ANALYSIS_ERROR;
    }
    std::vector<MetricSummaryRow> metricSamples;
    if (SaveDataToDb(*deviceTask, dbPath, metricSummary, deviceContext.GetDeviceId(), metricSamples) == ANALYSIS_OK)
    {
        INFO("Process % done!", metricSummary.tableName);
        // 落库成功后把同一份行发布到数据中心，读方（MetricProcessor / UnifiedPmuProcessor）
        // 免去「写完立即读回中间库」的 IO；数据中心存全量行，时间过滤仍由读方按原 WHERE 口径完成。
        if (!metricSamples.empty() &&
            !dataInventory.Inject(std::make_shared<std::vector<MetricSummaryRow>>(metricSamples),
                                  deviceContext.GetDeviceId()))
        {
            ERROR("Inject % data failed, deviceId: %.", metricSummary.tableName, deviceContext.GetDeviceId());
        }
        // V6芯片需将Block PMU数据落盘到V6BlockPmu表
        if (chipId == CHIP_V6_1_0 || chipId == CHIP_V6_1_1 || chipId == CHIP_V6_2_0)
        {
            return SaveV6BlockPmuData(deviceContext, dbPath);
        }
        return ANALYSIS_OK;
    }
    ERROR("Save % data failed: %", metricSummary.tableName, dbPath);
    return ANALYSIS_ERROR;
}

}  // namespace Domain
}  // namespace Analysis
