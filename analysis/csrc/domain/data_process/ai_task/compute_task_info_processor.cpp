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

#include "analysis/csrc/domain/data_process/ai_task/compute_task_info_processor.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Application;
using namespace Analysis::Common;
ComputeTaskInfoProcessor::ComputeTaskInfoProcessor(const std::string &profPath) : DataProcessor(profPath) {}

bool ComputeTaskInfoProcessor::Process()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    // host 侧整表只有一份（键 HOST_ID）：指针非空即表示数据中心有该类型数据（即便表为空），
    // 不再以「数据是否为空」判断来源，避免「数据中心命中但无数据」被误判为未命中而回退读库。
    const auto hostRows = dataInventory.GetHostPtr<std::vector<HostGeTaskInfoRow>>();
    if (hostRows != nullptr)
    {
        return ProcessFromInventory(*hostRows);
    }
    return ProcessFromSqlite();
}

bool ComputeTaskInfoProcessor::ProcessFromInventory(const std::vector<HostGeTaskInfoRow> &rows)
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    return FormatAndSave(rows);
}

bool ComputeTaskInfoProcessor::ProcessFromSqlite()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    // 数据中心没有该类型数据（未写成功、host 解析被跳过或复用中间库）时回退原读库路径。
    DBInfo geInfoDB("ge_info.db", "TaskInfo");
    std::string dbPath = Utils::File::PathJoin({profPath_, HOST, SQLITE, geInfoDB.dbName});
    if (!geInfoDB.ConstructDBRunner(dbPath))
    {
        return false;
    }
    // 并不是所有场景都有ge info数据
    auto status = CheckPathAndTable(dbPath, geInfoDB);
    if (status == CHECK_FAILED)
    {
        return false;
    }
    else if (status == NOT_EXIST)
    {
        return true;
    }
    auto rows = LoadData(geInfoDB, dbPath);
    if (rows.empty())
    {
        ERROR("TaskInfo original data is empty. DBPath is %", dbPath);
        return false;
    }
    return FormatAndSave(rows);
}

bool ComputeTaskInfoProcessor::FormatAndSave(const std::vector<HostGeTaskInfoRow> &samples)
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    if (samples.empty())
    {
        WARN("No task info data to format.");
        return true;
    }
    auto hashMap = dataInventory.GetPtr<std::unordered_map<std::string, std::string>>(Common::HOST_ID);
    if (hashMap == nullptr)
    {
        ERROR("Can't get hash data.");
        return false;
    }
    auto formatData = FormatData(samples, *hashMap);
    if (formatData.empty())
    {
        ERROR("TaskInfo format data is empty. profPath is %", profPath_);
        return false;
    }
    if (!SaveToDataInventory<TaskInfoData>(std::move(formatData), PROCESSOR_NAME_COMPUTE_TASK_INFO))
    {
        ERROR("Save data failed, %.", PROCESSOR_NAME_COMPUTE_TASK_INFO);
        return false;
    }
    return true;
}

std::vector<HostGeTaskInfoRow> ComputeTaskInfoProcessor::LoadData(const DBInfo &taskInfoDB, const std::string &dbPath)
{
    std::vector<TaskInfoFormat> oriData;
    std::vector<HostGeTaskInfoRow> res;
    if (taskInfoDB.dbRunner == nullptr)
    {
        ERROR("Create % connection failed.", dbPath);
        return res;
    }
    std::string sql{
        "SELECT hashid, model_id, op_name, stream_id, task_id, block_num, mix_block_num, task_type, "
        "op_type, op_flag, batch_id, IFNULL(input_formats, 'NULL'), IFNULL(input_data_types, 'NULL'), "
        "IFNULL(input_shapes, 'NULL'), IFNULL(output_formats, 'NULL'), IFNULL(output_data_types, 'NULL'), "
        "IFNULL(output_shapes, 'NULL'), device_id, context_id, (case when op_state is 'N/A' then 'N/A' "
        "when op_state is '1' then 'dynamic' when op_state is '0' then 'static' end), "
        "IFNULL(grid_dim, 'N/A'), IFNULL(block_dim, 'N/A') FROM " +
        taskInfoDB.tableName};
    if (!taskInfoDB.dbRunner->QueryData(sql, oriData))
    {
        ERROR("Failed to obtain data from the % table.", taskInfoDB.tableName);
    }
    if (oriData.empty())
    {
        ERROR("TaskInfo original data is empty, DBPath is %", dbPath);
        return res;
    }
    if (!Utils::Reserve(res, oriData.size()))
    {
        ERROR("Reserve for TaskInfo data failed");
        return res;
    }
    for (const auto &row : oriData)
    {
        // 读库 SQL 列序与交接结构体字段序一致，逐列平移
        HostGeTaskInfoRow sample;
        std::tie(sample.hashId, sample.modelId, sample.opName, sample.streamId, sample.taskId, sample.blockNum,
                 sample.mixBlockNum, sample.taskType, sample.opType, sample.opFlag, sample.batchId, sample.inputFormats,
                 sample.inputDataTypes, sample.inputShapes, sample.outputFormats, sample.outputDataTypes,
                 sample.outputShapes, sample.deviceId, sample.contextId, sample.opState, sample.gridDim,
                 sample.blockDim) = row;
        res.push_back(sample);
    }
    return res;
}

std::vector<TaskInfoData> ComputeTaskInfoProcessor::FormatData(
    const std::vector<HostGeTaskInfoRow> &samples, const std::unordered_map<std::string, std::string> &hashMap)
{
    std::vector<TaskInfoData> res;
    if (!Utils::Reserve(res, samples.size()))
    {
        ERROR("Reserve for TaskInfo data failed");
        return res;
    }
    TaskInfoData data;
    ShapeInfo info;
    for (const auto &sample : samples)
    {
        // 与原实现一致：TaskInfoData 跨行复用，hashId 只在命中哈希表时更新，
        // 未命中时沿用上一行的值（保持与读库路径逐字节相同的输出）。
        if (hashMap.find(sample.hashId) != hashMap.end())
        {
            data.hashId = hashMap.at(sample.hashId);
        }
        data.modelId = sample.modelId;
        data.opName = sample.opName;
        data.streamId = sample.streamId;
        data.taskId = sample.taskId;
        data.blockNum = sample.blockNum;
        data.mixBlockNum = sample.mixBlockNum;
        data.taskType = sample.taskType;
        data.opType = sample.opType;
        data.opFlag = sample.opFlag;
        data.batchId = sample.batchId;
        info.inputFormats = sample.inputFormats;
        info.inputDataTypes = sample.inputDataTypes;
        info.inputShapes = sample.inputShapes;
        info.outputFormats = sample.outputFormats;
        info.outputDataTypes = sample.outputDataTypes;
        info.outputShapes = sample.outputShapes;
        // 复用 TaskInfoData::operator=(const ShapeInfo &)：shape 字段需要做 " -> """ 转义，
        // 与原实现（先取 hashId 再整体赋值 ShapeInfo）保持一致。
        data = info;
        data.deviceId = sample.deviceId;
        data.contextId = sample.contextId;
        data.opState = sample.opState;
        data.gridDim = sample.gridDim;
        data.blockDim = sample.blockDim;
        res.push_back(data);
    }
    return res;
}
}  // namespace Domain
}  // namespace Analysis
