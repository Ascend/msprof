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
#include "analysis/csrc/domain/data_process/ai_task/metric_processor.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_metric.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/ascend_task_data.h"
#include "analysis/csrc/domain/entities/viewer_data/ai_task/include/metric_summary.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
using namespace Environment;
using namespace Analysis::Common;
namespace
{
const std::unordered_set<std::string> INVALID_COLUMN_NAMES = {
    "job_id",    "host_id",    "device_id",         "task_id",   "stream_id", "index_id",
    "model_id",  "overflow",   "overflowed_cycles", "device_id", "batch_id",  "task_type",
    "core_type", "subtask_id", "start_time",        "end_time",  "ffts_type"};
const std::unordered_set<std::string> UNSUPPORTED_HEADER = {"aic_vec_ratio",
                                                            "aic_vec_time",
                                                            "aiv_mac_ratio",
                                                            "aiv_mac_time",
                                                            "aiv_mte1_ratio",
                                                            "aic_ub_read_bw",
                                                            "aiv_mte1_time",
                                                            "aic_ub_write_bw",
                                                            "aiv_l1_read_bw",
                                                            "aiv_l1_write_bw",
                                                            "aic_l0c_read_bw",
                                                            "aic_l0c_write_bw",
                                                            "aiv_l0a_read_bw",
                                                            "aiv_l0a_write_bw",
                                                            "aiv_l0b_read_bw",
                                                            "aiv_l0b_write_bw",
                                                            "aiv_l0c_read_bw_cube",
                                                            "aiv_l0c_write_bw_cube",
                                                            "aic_ub_read_bw_mte",
                                                            "aic_ub_write_bw_mte",
                                                            "aic_ub_read_bw_vector",
                                                            "aic_ub_write_bw_vector",
                                                            "aiv_mac_fp16_ratio",
                                                            "aiv_mac_int8_ratio",
                                                            "aic_vec_fp32_ratio",
                                                            "aic_vec_fp16_ratio",
                                                            "aic_vec_int32_ratio",
                                                            "aic_vec_misc_ratio",
                                                            "aic_vec_fp16_128lane_ratio",
                                                            "aic_vec_fp16_64lane_ratio",
                                                            "aic_vec_bankgroup_cflt_ratio",
                                                            "aic_vec_bank_cflt_ratio",
                                                            "aic_vec_resc_cflt_ratio",
                                                            "aic_vector_fops",
                                                            "aiv_cube_fops",
                                                            "aiv_fixpipe_ratio",
                                                            "aiv_fixpipe_time"};
const std::unordered_set<std::string> NOT_SUPPORT_PMU_FOR_CHIP_V1 = {
    "vec_ratio",           "vec_time",           "ub_read_bw",         "ub_read_bw(GB/s)", "ub_write_bw",
    "ub_write_bw(GB/s)",   "l0c_write_bw",       "l0c_write_bw(GB/s)", "l2_write_bw",      "l2_write_bw(GB/s)",
    "vec_fp32_ratio",      "vec_fp16_ratio",     "vec_int32_ratio",    "vec_misc_ratio",   "vec_bankgroup_cflt_ratio",
    "vec_bank_cflt_ratio", "vec_resc_cflt_ratio"};
const std::string TASK_BASED = "task-based";
// metric_summary 每算子一行的时间列，写侧(chipV4落库/python侧stars落库)换算成 host 开机 monotonic ns，
// 与 startClockMonotonicRaw 同轴，可直接比较
const std::string END_TIME_COLUMN_NAME = "end_time";
// AIC/AIV 的 PMU 列基准列：PMU 列在表列序中的位置由它们确定
const std::string AIC_TOTAL_CYCLES_COLUMN_NAME = "aic_total_cycles";
const std::string AIV_TOTAL_CYCLES_COLUMN_NAME = "aiv_total_cycles";
// 列优先原始数据末尾追加的 task 标识列个数：subtask_id, stream_id, task_id, batch_id
const size_t KEY_COLUMN_COUNT = 4;

std::vector<std::string> GetColumnNames(const TableColumns &tableColumns)
{
    std::vector<std::string> columnNames;
    columnNames.reserve(tableColumns.size());
    for (const auto &tableColumn : tableColumns)
    {
        columnNames.push_back(tableColumn.name);
    }
    return columnNames;
}

bool HasColumn(const std::vector<std::string> &columnNames, const std::string &columnName)
{
    return std::find(columnNames.begin(), columnNames.end(), columnName) != columnNames.end();
}

// 交接行能否提供该列的值：chipV1 不支持的表头按 N/A 处理；cycle 列是整型列；其余按 PMU 列名映射。
bool IsColumnResolvable(const MetricSummaryRow &sample, const std::vector<std::string> &columnNames,
                        const std::string &header, bool isChipV1)
{
    if (isChipV1 && NOT_SUPPORT_PMU_FOR_CHIP_V1.find(header) != NOT_SUPPORT_PMU_FOR_CHIP_V1.end())
    {
        return true;
    }
    if (header.find("cycle") != std::string::npos)
    {
        return header == AIC_TOTAL_CYCLES_COLUMN_NAME || header == AIV_TOTAL_CYCLES_COLUMN_NAME;
    }
    double value = 0.0;
    return sample.GetColumnValue(columnNames, header, value);
}

// 列值的文本化：3 位小数并去掉多余的 0；整数值补 ".0"（与中间库 REAL 文本一致）。
std::string FormatMetricValue(double value)
{
    std::string text = Analysis::Utils::DoubleToStr(value);
    if (text.find('.') == std::string::npos)
    {
        text += ".0";
    }
    return text;
}

std::string FormatColumnText(const MetricSummaryRow &sample, const std::vector<std::string> &columnNames,
                             const std::string &header, bool isChipV1)
{
    if (isChipV1 && NOT_SUPPORT_PMU_FOR_CHIP_V1.find(header) != NOT_SUPPORT_PMU_FOR_CHIP_V1.end())
    {
        return Analysis::Common::NA;
    }
    // cycle 列原 SQL 未做 ROUND，读库取到的就是整型文本
    if (header == AIC_TOTAL_CYCLES_COLUMN_NAME)
    {
        return std::to_string(sample.aicTotalCycles);
    }
    if (header == AIV_TOTAL_CYCLES_COLUMN_NAME)
    {
        return std::to_string(sample.aivTotalCycles);
    }
    double value = 0.0;
    if (!sample.GetColumnValue(columnNames, header, value))
    {
        return Analysis::Common::NA;
    }
    return FormatMetricValue(value);
}

// 老生产者(create_metric_table，如 V1/V5 的 python 侧 aic pmu)建出的 MetricSummary 没有 end_time 列，
// 此时不能下推时间过滤，否则每一列查询都会失败并把整张表当失败处理
bool HasEndTimeColumn(DBInfo &metricDB)
{
    for (const auto &column : metricDB.dbRunner->GetTableColumns(metricDB.tableName))
    {
        if (column.name == END_TIME_COLUMN_NAME)
        {
            return true;
        }
    }
    return false;
}
}  // namespace

MetricProcessor::MetricProcessor(const std::string &profPath) : DataProcessor(profPath) {}

bool MetricProcessor::Process()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    std::string metricMode;
    if (!Context::GetInstance().GetMetricMode(metricMode, profPath_))
    {
        ERROR("Get Metric Mode device info failed.");
        return false;
    }

    if (metricMode == TASK_BASED)
    {
        // 数据中心已有的 MetricSummary 交接行在这里一次性取出，设备循环内不再按 deviceId 逐个取。
        const auto inventory = dataInventory.GetAll<std::vector<MetricSummaryRow>>();
        return TaskBasedProcess(inventory);
    }

    WARN("Metric mode is not task_based, the metric summary will not processed.");
    return true;
}

bool MetricProcessor::TaskBasedProcess(const std::shared_ptr<const MetricSummaryInventory> &inventory)
{
    INFO("TaskBasedProcess, dir is %", profPath_);
    bool flag = true;
    // get file list of which prefix is device_
    auto deviceList = Utils::File::GetFilesWithPrefix(profPath_, DEVICE_PREFIX);
    // dbPath and deviceID
    std::unordered_map<std::string, uint16_t> dbPathAndDeviceID;
    DBInfo metricDB("metric_summary.db", "MetricSummary");
    // check DB
    for (const auto &devicePath : deviceList)
    {
        auto deviceId = Utils::GetDeviceIdByDevicePath(devicePath);
        if (deviceId == INVALID_DEVICE_ID)
        {
            ERROR("the invalid deviceId cannot to be identified.");
            return false;
        }
        std::string dbPath = Utils::File::PathJoin({devicePath, SQLITE, metricDB.dbName});
        if (!metricDB.ConstructDBRunner(dbPath))
        {
            ERROR("construct DB Runner failed.");
            flag = false;
            continue;
        }
        auto status = CheckPathAndTable(dbPath, metricDB);
        if (status == CHECK_SUCCESS)
        {
            dbPathAndDeviceID.insert({dbPath, deviceId});
        }
        else if (status == CHECK_FAILED)
        {
            return false;
        }
    }
    if (dbPathAndDeviceID.empty())
    {
        INFO("There is no db to export, prof path is %.", profPath_);
        return true;
    }
    TableColumns tableColumns;
    auto headers = GetAndCheckTableColumns(dbPathAndDeviceID, metricDB, tableColumns);
    if (headers.empty())
    {
        ERROR("GetAndCheckTableColumns failed, please check tableColumns are consistent.");
        return false;
    }

    if (!ProcessData(dbPathAndDeviceID, metricDB, tableColumns, headers, inventory))
    {
        ERROR("Process data failed.");
        return false;
    }

    return flag;
}

std::vector<std::string> MetricProcessor::GetAndCheckTableColumns(
    const std::unordered_map<std::string, uint16_t> &dbPathAndDeviceID, Analysis::Infra::DBInfo &metricDB,
    TableColumns &tableColumns)
{
    INFO("GetAndCheckTableColumns.");
    std::vector<std::string> headers;
    for (const auto &pair : dbPathAndDeviceID)
    {
        MAKE_SHARED_RETURN_VALUE(metricDB.dbRunner, DBRunner, headers, pair.first);
        if (metricDB.dbRunner == nullptr)
        {
            ERROR("Create % connection failed.", pair.first);
            continue;
        }
        if (tableColumns.empty())
        {
            tableColumns = metricDB.dbRunner->GetTableColumns(metricDB.tableName);
        }
        else if (tableColumns != metricDB.dbRunner->GetTableColumns(metricDB.tableName))
        {
            ERROR("%'s tableColumns are different from others.", pair.first);
            // 若发现在各db中表字段不同,则返回空表头
            headers.clear();
            tableColumns.clear();
            return headers;
        }
    }
    // 交接行按完整表列序保存，过滤只作用于表头列表，不能改动完整列序
    TableColumns usedTableColumns = tableColumns;
    auto res = RemoveNeedlessColumns(usedTableColumns);
    for (const auto &tableColumn : res)
    {
        headers.emplace_back(tableColumn.name);
    }
    return headers;
}

std::vector<TableColumn> MetricProcessor::RemoveNeedlessColumns(std::vector<TableColumn> &tableColumns)
{
    std::vector<TableColumn> usedColumns;
    for (auto &tableColumn : tableColumns)
    {
        if (INVALID_COLUMN_NAMES.find(tableColumn.name) == INVALID_COLUMN_NAMES.end() &&
            UNSUPPORTED_HEADER.find(tableColumn.name) == UNSUPPORTED_HEADER.end())
        {
            usedColumns.emplace_back(tableColumn);
        }
    }
    if (usedColumns.empty())
    {
        ERROR("No used columns find.");
        return {};
    }
    return usedColumns;
}

bool MetricProcessor::ProcessData(const std::unordered_map<std::string, uint16_t> &dbPathAndDeviceID,
                                  Analysis::Infra::DBInfo &metricDB, const TableColumns &tableColumns,
                                  std::vector<std::string> &headers,
                                  const std::shared_ptr<const MetricSummaryInventory> &inventory)
{
    DataInventory &dataInventory = DataInventory::GetInstance();
    bool flag = true;
    std::map<TaskId, std::vector<std::vector<std::string>>> processedData;
    // 数据中心已有该表行的设备优先用交接数据，其余设备回退读中间库；同一设备只消费一份数据。
    std::set<uint16_t> servedIds;
    if (inventory != nullptr)
    {
        for (const auto &item : *inventory)
        {
            if (item.second == nullptr || item.second->empty())
            {
                continue;
            }
            const uint16_t deviceId = item.first;
            Utils::ProfTimeRecord record;
            if (!Context::GetInstance().GetProfTimeRecordInfo(record, profPath_, deviceId))
            {
                ERROR("GetProfTimeRecordInfo failed, profPath is %, deviceId is %.", profPath_, deviceId);
                flag = false;
                continue;
            }
            std::vector<std::vector<std::string>> oriData;
            if (!ToOriData(*item.second, tableColumns, headers, record.baseTimeNs, oriData))
            {
                // 交接行的列布局与中间库表列不一致时不标记该设备，交给下面回退读中间库
                WARN("Data center metric summary of deviceId % is not usable, fallback to read DB.", deviceId);
                continue;
            }
            // 查询成功但一行不剩：行都被 end_time 条件丢掉了(warmup)，与读库路径一样按"无数据"处理
            if (oriData.empty() || oriData.front().empty())
            {
                INFO("No metric row remains, deviceId is %.", deviceId);
                servedIds.insert(deviceId);
                continue;
            }
            if (!FormatTaskBasedData(oriData, processedData, deviceId))
            {
                ERROR("FormatData failed, deviceID is %.", deviceId);
                flag = false;
                // 该设备的数据已消费，标记后不再回退，避免同一份数据被消费两次
                servedIds.insert(deviceId);
                continue;
            }
            servedIds.insert(deviceId);
        }
    }
    for (const auto &pair : dbPathAndDeviceID)
    {
        if (servedIds.count(pair.second) > 0)
        {
            continue;
        }
        if (!TaskBasedProcessByDevice(pair, headers, metricDB, processedData))
        {
            ERROR("TaskBasedProcess: process data failed, dbPath is %.", pair.first);
            flag = false;
        }
    }
    auto metricSummaryHeaders = ModifySummaryHeaders(headers);
    // add memory data 当前看A2并不支持memoryBound数据处理 实际为无效代码
    if (AddMemoryBound(processedData, metricSummaryHeaders))
    {
        metricSummaryHeaders.emplace_back("memory_bound");
    }
    // cube_utilization需要task_duration字段, 当前处理dur以外的部分
    if (AddCubeUsageWithoutDur(processedData, metricSummaryHeaders))
    {
        metricSummaryHeaders.emplace_back("cube_utilization(%)");
    }

    if (metricSummaryHeaders.empty())
    {
        ERROR("Processing data: get modified metric Summary failed, no metric data will be reserved.");
        return false;
    }

    MetricSummary processedMetric = MetricSummary(metricSummaryHeaders, processedData);
    std::shared_ptr<MetricSummary> data;
    MAKE_SHARED_RETURN_VALUE(data, MetricSummary, ANALYSIS_ERROR, processedMetric);
    if (!dataInventory.Inject(std::move(data)))
    {
        ERROR("Inject metric data to data inventory failed.");
        return false;
    }
    return flag;
}

bool MetricProcessor::TaskBasedProcessByDevice(const std::pair<const std::string, uint16_t> &dbPathAndDeviceID,
                                               const std::vector<std::string> &headers,
                                               Analysis::Infra::DBInfo &metricDB,
                                               std::map<TaskId, std::vector<std::vector<std::string>>> &processedData)
{
    Utils::ProfTimeRecord record;
    if (!Context::GetInstance().GetProfTimeRecordInfo(record, profPath_, dbPathAndDeviceID.second))
    {
        ERROR("GetProfTimeRecordInfo failed, profPath is %, deviceId is %.", profPath_, dbPathAndDeviceID.second);
        return false;
    }
    std::vector<std::vector<std::string>> oriData;
    size_t rowCount = 0;
    if (!GetTaskBasedData(dbPathAndDeviceID.first, headers, metricDB, record.baseTimeNs, oriData, rowCount))
    {
        ERROR("Get task-based data failed, dbPath is %.", dbPathAndDeviceID.first);
        return false;
    }
    // 查询成功但一行不剩：要么行都被 end_time 条件丢掉了(warmup)，要么表本身为空，都按"无数据"处理，不算失败。
    if (rowCount == 0)
    {
        INFO("No metric row remains, dbPath is %.", dbPathAndDeviceID.first);
        return true;
    }

    if (!FormatTaskBasedData(oriData, processedData, dbPathAndDeviceID.second))
    {
        ERROR("FormatData failed, dbPath is %, deviceID is %.", dbPathAndDeviceID.first, dbPathAndDeviceID.second);
        return false;
    }

    return true;
}

bool MetricProcessor::GetTaskBasedData(const std::string &dbPath, const std::vector<std::string> &headers,
                                       DBInfo &metricDB, uint64_t baseTimeNs,
                                       std::vector<std::vector<std::string>> &oriData, size_t &rowCount)
{
    rowCount = 0;
    std::vector<std::tuple<std::string>> lineData;
    auto version = Context::GetInstance().GetPlatformVersion(DEFAULT_DEVICE_ID, profPath_);
    const bool IS_CHIP_V1 = Context::GetInstance().IsChipV1(version);

    MAKE_SHARED_RETURN_VALUE(metricDB.dbRunner, DBRunner, false, dbPath);
    if (metricDB.dbRunner == nullptr)
    {
        ERROR("Create % connection failed.", dbPath);
        return false;
    }
    // end_time 是开机 monotonic ns，与 baseTimeNs(startClockMonotonicRaw) 同轴；结束不晚于采集开始的行属于
    // warmup，直接下推丢掉(end_time == baseTimeNs 也按 warmup 处理，与 HCCL/Python 侧口径一致)。
    // 表里没有 end_time 列时不下推，否则每一列查询都会失败。
    // 每一列都带同一条 WHERE，否则按列拼表时行会错位。
    std::string endTimeFilter;
    if (HasEndTimeColumn(metricDB))
    {
        endTimeFilter = " WHERE " + END_TIME_COLUMN_NAME + " > " + std::to_string(baseTimeNs);
    }
    else
    {
        WARN("% has no % column, the warmup rows can not be filtered.", dbPath, END_TIME_COLUMN_NAME);
    }
    // 遍历tableColumns, 按列请求每个tableColumnKey的数据,再直接把vector<string> data列按表头顺序拼起来, 形成metric表
    for (auto &header : headers)
    {
        std::string sql;
        if (header.find("cycle") != std::string::npos)
        {
            sql = "SELECT " + header + " FROM " + metricDB.tableName + endTimeFilter;
        }
        else
        {
            sql = "SELECT ROUND(" + header + ", 3) FROM " + metricDB.tableName + endTimeFilter;
        }
        if (!metricDB.dbRunner->QueryData(sql, lineData))
        {
            ERROR("Query % data failed, db path is %.", header, dbPath);
            continue;
        }
        // 如果chip类型为chipV1, 对于chipV1不支持的表头, 直接把该表头对应的列数据置为 "N/A"
        if (IS_CHIP_V1)
        {
            if (NOT_SUPPORT_PMU_FOR_CHIP_V1.find(header) != NOT_SUPPORT_PMU_FOR_CHIP_V1.end())
            {
                INFO("For V1 chips, % data is not support, filling with N/A.", header);
                std::vector<std::string> tempVectorData(lineData.size(), Analysis::Common::NA);
                oriData.emplace_back(tempVectorData);
                continue;
            }
        }
        InsertLineDataToOriData(oriData, lineData);
    }

    std::vector<std::string> taskIdColumns = {"stream_id", "task_id", "batch_id"};
    std::string subtask_id_format = "subtask_id";
    if (!Context::GetInstance().IsChipV4(version))
    {
        subtask_id_format = "'" + Analysis::Common::NA + "' AS subtask_id";
    }
    taskIdColumns.insert(taskIdColumns.begin(), subtask_id_format);
    // 获得taskIdColumns的数据, 插入oriData表
    for (auto &taskIdColumn : taskIdColumns)
    {
        std::string sql = "SELECT " + taskIdColumn + " FROM " + metricDB.tableName + endTimeFilter;
        if (!metricDB.dbRunner->QueryData(sql, lineData))
        {
            ERROR("Query taskId data failed, db path is %.", dbPath);
            continue;
        }
        InsertLineDataToOriData(oriData, lineData);
    }
    // 一列都没取到说明查询本身不可用(连接或表结构问题), 交由调用方按失败处理
    if (oriData.empty())
    {
        ERROR("No column data can be fetched, db path is %.", dbPath);
        return false;
    }
    // 同一张表按列拼装, 各列行数一致；行数为 0 表示查询成功但被时间条件全部过滤
    rowCount = oriData.front().size();
    return true;
}

bool MetricProcessor::ToOriData(const std::vector<MetricSummaryRow> &samples, const TableColumns &tableColumns,
                                const std::vector<std::string> &headers, uint64_t baseTimeNs,
                                std::vector<std::vector<std::string>> &oriData)
{
    if (samples.empty() || headers.empty())
    {
        return false;
    }
    const std::vector<std::string> columnNames = GetColumnNames(tableColumns);
    // 与 GetTaskBasedData 的口径保持一致：chipV1 不支持的表头整列填 N/A；subtask_id 仅 chipV4 上有值
    const auto version = Context::GetInstance().GetPlatformVersion(DEFAULT_DEVICE_ID, profPath_);
    const bool IS_CHIP_V1 = Context::GetInstance().IsChipV1(version);
    const bool isChipV4 = Context::GetInstance().IsChipV4(version);
    // 与原 SQL 一致：表里没有 end_time 列时不做 warmup 过滤
    const bool filterByEndTime = HasColumn(columnNames, END_TIME_COLUMN_NAME);
    // 先确认交接行能提供表格的全部列，避免拼出半张表后再回退读库
    for (const auto &header : headers)
    {
        if (!IsColumnResolvable(samples.front(), columnNames, header, IS_CHIP_V1))
        {
            ERROR("Data center metric summary can not provide column %, fallback to read DB.", header);
            return false;
        }
    }
    oriData.resize(headers.size() + KEY_COLUMN_COUNT);
    for (const auto &sample : samples)
    {
        // 等价于原 SQL 的 WHERE end_time > baseTimeNs：采集开始前的 warmup 行在读侧丢弃
        if (filterByEndTime && sample.endTime <= baseTimeNs)
        {
            continue;
        }
        for (size_t column = 0; column < headers.size(); ++column)
        {
            oriData[column].push_back(FormatColumnText(sample, columnNames, headers[column], IS_CHIP_V1));
        }
        // task 标识列追加顺序与 GetTaskBasedData 一致：subtask_id, stream_id, task_id, batch_id
        const size_t offset = headers.size();
        oriData[offset].push_back(isChipV4 ? std::to_string(sample.subtaskId) : Analysis::Common::NA);
        oriData[offset + 1].push_back(std::to_string(sample.streamId));
        oriData[offset + 2].push_back(std::to_string(sample.taskId));
        oriData[offset + 3].push_back(std::to_string(sample.batchId));
    }
    return true;
}

void MetricProcessor::InsertLineDataToOriData(std::vector<std::vector<std::string>> &oriData,
                                              std::vector<std::tuple<std::string>> &lineData)
{
    std::vector<std::string> tempVectorData;
    tempVectorData.reserve(lineData.size());
    for (auto &data : lineData)
    {
        tempVectorData.emplace_back(std::get<0>(data));
    }
    oriData.emplace_back(tempVectorData);
    lineData.clear();
}

bool MetricProcessor::FormatTaskBasedData(const std::vector<std::vector<std::string>> &oriData,
                                          std::map<TaskId, std::vector<std::vector<std::string>>> &processedData,
                                          const uint16_t &deviceId)
{
    INFO("FormatTaskBasedData.");
    if (oriData.empty() || oriData[0].empty())
    {
        ERROR("Task-based original data is empty.");
        return false;
    }
    const int DATA_OFFSET = 4;
    const int KEY_OFFSET = 3;
    // oriDatum.at(-3) = stream_id -2-task_id -1-batch_id -4-subtask_id==context_id
    // subtask_id = N/A时不作为匹配依据, 以stream_id, task_id, batch_id 作为key进行group, 此时一个key可能对应多行数据
    const auto colSize = oriData.size();
    if (colSize < DATA_OFFSET)
    {
        ERROR("Processed metric data is not complete, please check fetching data process.");
        return false;
    }
    for (size_t row = 0; row < oriData[0].size(); ++row)
    {
        std::vector<std::string> processedDatum;
        for (size_t col = 0; col < colSize - DATA_OFFSET; ++col)
        {
            processedDatum.emplace_back(oriData[col][row]);
        }
        std::vector<uint32_t> tmpId;
        for (size_t col = colSize - KEY_OFFSET; col < colSize; ++col)
        {
            uint32_t temp;
            if (Utils::StrToU32(temp, oriData[col][row]))
            {
                break;
            }
            tmpId.emplace_back(temp);
        }
        if (tmpId.size() < 3)
        {
            ERROR("Convert taskId info failed, row is %.", row);
            continue;
        }

        uint32_t tempContextId = UINT32_MAX;
        if (oriData[colSize - DATA_OFFSET][row] != Analysis::Common::NA)
        {
            if (Utils::StrToU32(tempContextId, oriData[colSize - DATA_OFFSET][row]) == ANALYSIS_ERROR)
            {
                WARN("Convert context id failed, the row data will be discarded.");
                continue;
            }
        }
        TaskId tempTaskId = {static_cast<uint16_t>(tmpId[0]), static_cast<uint16_t>(tmpId[2]), tmpId[1], tempContextId,
                             deviceId};

        if (processedData.find(tempTaskId) != processedData.end())
        {
            processedData[tempTaskId].emplace_back(processedDatum);
        }
        else
        {
            processedData[tempTaskId] = std::vector<std::vector<std::string>>({processedDatum});
        }
    }

    if (processedData.empty())
    {
        ERROR("FormatTaskBasedData data processing error.");
    }
    return !processedData.empty();
}

bool MetricProcessor::AddMemoryBound(std::map<TaskId, std::vector<std::vector<std::string>>> &processedData,
                                     std::vector<std::string> &headers)
{
    INFO("Calculating memory bound...");
    std::vector<uint32_t> needDataIndex;
    if (!CheckAndGetMemoryBoundRelatedDataIndex(headers, needDataIndex))
    {
        INFO("can't find memory bound needed column, no memory bound data added.");
        return false;
    }
    // 若字段存在, 则进行下一步计算, 遍历processedData, lineData用string存储,
    // needDataIndex[0] mac_ratio_index, [1] vec_ratio_index, [2] mte2_ratio_index
    const int macRatioIndex = 0;
    const int vecRatioIndex = 1;
    const int mte2RatioIndex = 2;
    for (auto &processedDatum : processedData)
    {
        for (auto &lineData : processedDatum.second)
        {
            double macRatioDouble, vecRatioDouble, mte2RatioDouble;
            if (Utils::StrToDouble(macRatioDouble, lineData[needDataIndex[macRatioIndex]]) ||
                Utils::StrToDouble(vecRatioDouble, lineData[needDataIndex[vecRatioIndex]]) ||
                Utils::StrToDouble(mte2RatioDouble, lineData[needDataIndex[mte2RatioIndex]]))
            {
                WARN("failed to convert memory bound data to double, set memory bound data N/A");
                lineData.emplace_back(Analysis::Common::NA);
                continue;
            }
            if (Utils::IsDoubleEqual(macRatioDouble, 0.0) || Utils::IsDoubleEqual(vecRatioDouble, 0.0))
            {
                lineData.emplace_back(Analysis::Common::NA);
                continue;
            }
            lineData.emplace_back(std::to_string(mte2RatioDouble / std::max(macRatioDouble, vecRatioDouble)));
        }
    }
    return true;
}
bool MetricProcessor::CheckAndGetMemoryBoundRelatedDataIndex(const std::vector<std::string> &headers,
                                                             std::vector<uint32_t> &neededDataIndex)
{
    // 先检查计算memory_bound所需的字段在不在....
    std::string macRatio = "mac_ratio";
    std::string vecRatio = "vec_ratio";
    std::string mte2Ratio = "mte2_ratio";
    std::string macExeRatio = "mac_exe_ratio";
    std::string vecExeRatio = "vec_exe_ratio";
    std::string mte2ExeRatio = "mte2_exe_ratio";
    // 计算memory_bound需要的data包括以上六种, 需要前三种或者后三种, 同名_exe_字段仅headers名不同, 计算时字段意义一致
    std::vector<std::string> neededData = {macRatio, vecRatio, mte2Ratio, macExeRatio, vecExeRatio, mte2ExeRatio};
    uint16_t count = 0;
    neededDataIndex = {0, 0, 0};
    const uint16_t neededDataSize = 3;
    for (unsigned index = 0; index < neededData.size(); ++index)
    {
        for (unsigned headersIndex = 0; headersIndex < headers.size(); ++headersIndex)
        {
            if (neededData[index] == headers[headersIndex])
            {
                neededDataIndex[index % neededDataSize] = headersIndex;
                count++;
            }
        }
    }
    if (count == neededDataSize)
    {
        return true;
    }
    return false;
}

bool MetricProcessor::CheckAndGetCubeUsageRelatedDataIndex(const std::vector<std::string> &headers,
                                                           std::vector<uint32_t> &neededDataIndex)
{
    // 先检查计算cube_utilization所需的字段在不在....
    std::string macRatio = "mac_ratio";
    std::string totalCycles = "total_cycles";
    std::string aicMacRatio = "aic_mac_ratio";
    std::string aicTotalCycles = "aic_total_cycles";

    // 计算cube_utilization需要的data包括以上四种中的两种
    std::vector<std::string> neededData = {macRatio, totalCycles, aicMacRatio, aicTotalCycles};
    uint16_t count = 0;
    neededDataIndex = {0, 0};
    const uint16_t neededDataSize = neededDataIndex.size();
    for (size_t index = 0; index < neededData.size(); ++index)
    {
        for (size_t headersIndex = 0; headersIndex < headers.size(); ++headersIndex)
        {
            if (neededData[index] == headers[headersIndex])
            {
                neededDataIndex[index % neededDataSize] = headersIndex;
                count++;
            }
        }
    }
    return (count == neededDataSize);
}

std::tuple<double, uint16_t> MetricProcessor::GetCubeUsageByDeviceId(uint16_t deviceId)
{
    {
        if (cubeUsageInfo_.find(deviceId) != cubeUsageInfo_.end())
        {
            return cubeUsageInfo_[deviceId];
        }

        double freq = 0.0;
        uint16_t coreNum = Context::GetInstance().GetAiCoreNum(deviceId, profPath_);
        if (!Context::GetInstance().GetPmuFreq(freq, deviceId, profPath_))
        {
            ERROR("Get aicore freq failed.");
        }
        INFO("Get freq (%) and coreNum (%), path is %, deviceId is %.", freq, coreNum, profPath_, deviceId);
        cubeUsageInfo_[deviceId] = std::make_tuple(freq, coreNum);
        return cubeUsageInfo_[deviceId];
    }
}

bool MetricProcessor::AddCubeUsageWithoutDur(std::map<TaskId, std::vector<std::vector<std::string>>> &processedData,
                                             const std::vector<std::string> &headers)
{
    INFO("Add cube usage");
    std::vector<uint32_t> needDataIndex;
    if (!CheckAndGetCubeUsageRelatedDataIndex(headers, needDataIndex))
    {
        INFO("No need to calculate cube usage.");
        return false;
    }
    // 若字段存在, 则进行下一步计算, 遍历processedData, lineData用string存储,
    // needDataIndex[0] mac_ratio_index, [1] total_cycle
    for (auto &processedDatum : processedData)
    {
        const auto cubeUsageInfo = GetCubeUsageByDeviceId(processedDatum.first.deviceId);
        double freq;
        uint16_t coreNum;
        std::tie(freq, coreNum) = cubeUsageInfo;

        for (auto &lineData : processedDatum.second)
        {
            if (lineData[needDataIndex[0]] == Analysis::Common::NA || Utils::IsDoubleEqual(freq, 0.0) || coreNum == 0)
            {
                lineData.emplace_back(Analysis::Common::NA);
                continue;
            }
            double macRatioDouble;
            uint64_t totalCycle;
            if ((Utils::StrToDouble(macRatioDouble, lineData[needDataIndex[0]]) != ANALYSIS_OK) ||
                (Utils::StrToU64(totalCycle, lineData[needDataIndex[1]]) != ANALYSIS_OK))
            {
                WARN("failed to convert cube usage data to double, set usage data N/A");
                lineData.emplace_back(Analysis::Common::NA);
                continue;
            }

            lineData.push_back(std::to_string(static_cast<double>(totalCycle) / (freq * coreNum) * PERCENTAGE));
        }
    }
    return true;
}

std::vector<std::string> MetricProcessor::ModifySummaryHeaders(const std::vector<std::string> &oriHeaders)
{
    std::vector<std::string> metricSummaryHeaders;
    metricSummaryHeaders.reserve(oriHeaders.size());
    for (const auto &oriHeader : oriHeaders)
    {
        if (oriHeader.find("_extra") != std::string::npos)
        {
            const int SUFFIX_SIZE = 6;
            metricSummaryHeaders.emplace_back(oriHeader.substr(0, oriHeader.size() - SUFFIX_SIZE));
            continue;
        }
        if (oriHeader == "total_time" || oriHeader == "aic_total_time")
        {
            metricSummaryHeaders.emplace_back("aicore_time(us)");
            continue;
        }
        if (oriHeader == "aiv_total_time")
        {
            metricSummaryHeaders.emplace_back("aiv_time(us)");
            continue;
        }
        if (oriHeader.find("time") != std::string::npos)
        {
            metricSummaryHeaders.emplace_back(oriHeader + "(us)");
            continue;
        }
        if (oriHeader.find("bw") != std::string::npos && oriHeader.find("(GB/s)") == std::string::npos)
        {
            metricSummaryHeaders.emplace_back(oriHeader + "(GB/s)");
            continue;
        }
        if (oriHeader.find("datas") != std::string::npos && oriHeader.find("(KB)") == std::string::npos)
        {
            metricSummaryHeaders.emplace_back(oriHeader + "(KB)");
            continue;
        }
        metricSummaryHeaders.emplace_back(oriHeader);
    }
    return metricSummaryHeaders;
}

}  // namespace Domain
}  // namespace Analysis
