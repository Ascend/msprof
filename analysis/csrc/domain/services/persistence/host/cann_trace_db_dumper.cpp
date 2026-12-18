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

#include "analysis/csrc/domain/services/persistence/host/cann_trace_db_dumper.h"

#include <cstdlib>
#include <set>
#include <unordered_map>

#include "analysis/csrc/application/database/db_constant.h"
#include "analysis/csrc/domain/entities/hal/include/hal_host_ge.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/domain/services/parser/host/cann/hash_data.h"
#include "analysis/csrc/domain/services/parser/host/cann/rt_add_info_center.h"
#include "analysis/csrc/domain/services/parser/host/cann/tensor_desc_formatter.h"
#include "analysis/csrc/domain/services/persistence/host/number_mapping.h"
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "analysis/csrc/infrastructure/utils/thread_pool.h"
#include "analysis/csrc/infrastructure/utils/time_logger.h"

namespace Analysis
{
namespace Domain
{
using Context = Analysis::Domain::Environment::Context;
using ThreadPool = Analysis::Utils::ThreadPool;
using RTAddInfoCenter = Analysis::Domain::Host::Cann::RTAddInfoCenter;
using HashData = Analysis::Domain::Host::Cann::HashData;
using TensorDescFormatter = Analysis::Domain::Host::Cann::TensorDescFormatter;
using TypeData = Analysis::Domain::Host::Cann::TypeData;
using MappingType = NumberMapping::MappingType;
using namespace Infra;
using namespace Analysis::Common;
using namespace Analysis::Application;

using HCCLOpsDumpData =
    std::vector<std::tuple<uint32_t, uint64_t, int32_t, uint32_t, std::string, std::string, std::string, int64_t,
                           std::string, int32_t, int32_t, std::string, std::string, uint64_t, std::string>>;

using HostTasksDumpData = std::vector<std::tuple<uint32_t, int64_t, uint32_t, uint32_t, std::string, uint32_t,
                                                 std::string, std::string, uint32_t, std::string, int64_t, uint32_t>>;

using HcclTasksDumpData =
    std::vector<std::tuple<uint32_t, int64_t, std::string, std::string, int64_t, std::string, uint32_t, uint32_t,
                           uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, std::string, double, std::string,
                           std::string, std::string, std::string, uint32_t, uint32_t, int64_t>>;

using GeFusionOpsDumpData = std::vector<std::tuple<uint64_t, std::string, uint32_t, std::string, std::string,
                                                   std::string, std::string, std::string, std::string>>;

namespace
{
const double KILO_BYTE = 1024.0;
// SQLite 3.43.0 起 REAL 转 TEXT 改为「17 位有效数字的最短往返表示」（sqlite3FpDecode），
// 更早版本用 %!.15g。读方对 GeFusionOpInfo 的内存列做 memory_xxx/1024.0 后按 std::string
// 取 sqlite3_column_text，为与中间库路径逐字节一致，这里调用同一个 SQLite 库的格式化例程，
// 并按运行期 SQLite 版本选择等价格式（版本信息来自被链接的同一个库）。
const int SQLITE_SHORTEST_FLOAT_VERSION = 3043000;

// 复现读方 SQL 的 memory_xxx/1024.0 再转文本：入参是落库的字节数文本，出参是读方可见的 KB 文本。
std::string FormatKiloByteText(const std::string &byteText)
{
    char buffer[64] = {0};
    const double kiloBytes = std::strtod(byteText.c_str(), nullptr) / KILO_BYTE;
    const char *format = sqlite3_libversion_number() >= SQLITE_SHORTEST_FLOAT_VERSION ? "%!.17g" : "%!.15g";
    sqlite3_snprintf(static_cast<int>(sizeof(buffer)), buffer, format, kiloBytes);
    return std::string(buffer);
}

// 复现读方 TaskInfo SQL 里的 CASE 表达式：
//   case when op_state is 'N/A' then 'N/A' when op_state is '1' then 'dynamic'
//        when op_state is '0' then 'static' end
// 读库路径由 SQL 完成该转换，写侧发布样本时必须产出同样的语义，否则两条路径的数据中心内容不一致。
// 其余取值在 SQL 里落到 ELSE 分支即 NULL，原读库路径对 NULL 字符串列没有定义行为，这里取空串。
std::string FormatOpStateText(const std::string &opState)
{
    if (opState == "N/A")
    {
        return "N/A";
    }
    if (opState == "1")
    {
        return "dynamic";
    }
    if (opState == "0")
    {
        return "static";
    }
    return "";
}

// publishInventory 为 true 且没有写侧汇聚缓冲时（单实例/单测），直接以 Common::HOST_ID 注入数据中心；
// 发布失败只影响优化效果（读方回退读库），不影响落库结果。
template <typename SampleType>
void InjectHostSamples(std::vector<SampleType> &samples, const char *tableName)
{
    if (samples.empty())
    {
        return;
    }
    if (!Infra::DataInventory::GetInstance().Inject(std::make_shared<std::vector<SampleType>>(std::move(samples)),
                                                    Common::HOST_ID))
    {
        ERROR("Inject % samples failed, host data", tableName);
    }
}

std::shared_ptr<std::mutex> GetDatabaseMutex(const std::string &path)
{
    static std::mutex registryMutex;
    static std::unordered_map<std::string, std::weak_ptr<std::mutex>> mutexes;
    std::lock_guard<std::mutex> guard(registryMutex);
    for (auto it = mutexes.begin(); it != mutexes.end();)
    {
        if (it->second.expired())
        {
            it = mutexes.erase(it);
        }
        else
        {
            ++it;
        }
    }
    auto &entry = mutexes[path];
    auto mutex = entry.lock();
    if (!mutex)
    {
        mutex = std::make_shared<std::mutex>();
        entry = mutex;
    }
    return mutex;
}

template <typename... Args>
bool DumpRows(const DBRunner &runner, const std::string &table, const std::vector<TableColumn> &columns,
              const std::vector<std::tuple<Args...>> &rows)
{
    // Serialize only writes to the same SQLite file, including writes to different tables.
    // Keep data preparation outside the lock so independent dumpers and databases can progress together.
    const auto mutex = GetDatabaseMutex(runner.GetPath());
    std::lock_guard<std::mutex> guard(*mutex);
    return runner.CreateTable(table, columns) && runner.InsertData(table, rows);
}

// taskTrack(runtime) 的任务类型到 TaskInfo 中 GE 任务类型名的映射
const std::unordered_map<std::string, std::string> RtsToGeTaskTypeMap = {
    {KERNEL_AICORE_TASK_TYPE, TASK_TYPE_AI_CORE},
    {KERNEL_AICPU_TASK_TYPE, TASK_TYPE_AI_CPU},
    {KERNEL_AIVEC_TASK_TYPE, TASK_TYPE_AI_VECTOR_CORE},
    {KERNEL_MIX_AIC_TASK_TYPE, TASK_TYPE_MIX_AIC},
    {KERNEL_MIX_AIV_TASK_TYPE, TASK_TYPE_MIX_AIV},
    {KERNEL_SIMT_TASK_TYPE, TASK_TYPE_AI_VECTOR_CORE},  // KERNEL_SIMT 类型算子是 aiv 类型的
};

std::string TransTaskTypeFromRtsToGe(uint64_t rtsTaskType)
{
    auto taskType = TypeData::GetInstance().Get(MSPROF_REPORT_RUNTIME_LEVEL, rtsTaskType);
    auto it = RtsToGeTaskTypeMap.find(taskType);
    return (it != RtsToGeTaskTypeMap.end()) ? it->second : taskType;
}

// node basic 的 taskType 只有以下取值可信：3/WRITE_BACK、6/FFTS_PLUS、7/DSA_SQE、8/DVPP、10/FUSION、11/INVALID。
// 0/AI_CORE、1/AI_CPU、2/AI_VECTOR_CORE、4/MIX_AIC、5/MIX_AIV 在部分场景与真实 kernel 类型不一致，统一以
// taskTrack 的 taskType 为准；9/COMMUNICATION 需按实际执行单元二次判断，见 ResolveDumpedTaskType；
// 未来新增的枚举值同样兜底到 taskTrack。
const std::set<std::string> TRUSTED_NODE_BASIC_TASK_TYPES = {
    TASK_TYPE_WRITE_BACK, TASK_TYPE_FFTS_PLUS, TASK_TYPE_DSA_SQE, TASK_TYPE_DVPP, TASK_TYPE_FUSION, TASK_TYPE_INVALID};

std::string ResolveDumpedTaskType(uint32_t nodeTaskType, uint64_t rtsTaskType)
{
    auto nodeTaskTypeName = NumberMapping::Get(MappingType::GE_TASK_TYPE, nodeTaskType);
    if (nodeTaskTypeName == TASK_TYPE_COMMUNICATION)
    {
        // HCCL 层上报的通信算子若实际由 AI_CPU 执行（taskTrack 为 KERNEL_AICPU），taskType 记为 AI_CPU，
        // 以便 AI CPU 数据链路识别；其它执行单元（如 Reduce TBE 跑在 AI_CORE）仍记为 COMMUNICATION。
        auto taskTrackTaskType = TransTaskTypeFromRtsToGe(rtsTaskType);
        return taskTrackTaskType == TASK_TYPE_AI_CPU ? TASK_TYPE_AI_CPU : TASK_TYPE_COMMUNICATION;
    }
    if (TRUSTED_NODE_BASIC_TASK_TYPES.count(nodeTaskTypeName) != 0)
    {
        return nodeTaskTypeName;
    }
    return TransTaskTypeFromRtsToGe(rtsTaskType);
}

bool IsReferToKernelName(uint64_t hash) { return HashData::GetInstance().Get(hash) == REFER_TO_KERNEL_NAME; }

// 算子名为Refer_to_kernelName时，无nodeBasicInfo可查，算子名以实际的kernelName为准
std::string ResolveKernelName(const std::shared_ptr<HostTask> &task)
{
    if (task->kernelName == 0)
    {
        WARN("itemId is Refer_to_kernelName but kernelName is empty, streamId is %, taskId is %, timestamp is %.",
             task->streamId, task->taskId, task->timeStamp);
        return NA;
    }
    return HashData::GetInstance().Get(task->kernelName);
}

std::string ResolveTaskOpName(const std::shared_ptr<HostTask> &task, const std::string &opName)
{
    if (!task || !task->op)
    {
        return opName;
    }
    if (!IsReferToKernelName(task->op->name))
    {
        return opName;
    }
    return ResolveKernelName(task);
}

void AddHcclOpDumpData(HCCLOpsDumpData &data, const std::shared_ptr<Analysis::Domain::Operator> &op)
{
    auto bigOpDesc = op->hcclBigOpDesc;
    // several attributes can not get currently, use default value
    uint64_t modelId = bigOpDesc->modelId;
    int32_t indexId = bigOpDesc->indexId;
    int64_t connectionId = bigOpDesc->connectionId;
    std::string kfcConnectionIds = bigOpDesc->kfcConnectionIds;
    uint32_t threadId = bigOpDesc->threadId;
    std::string taskType = "COMMUNICATION";
    std::string opType = NA;
    auto nodeDesc = bigOpDesc->nodeDesc;
    if (nodeDesc != nullptr)
    {
        opType = HashData::GetInstance().Get(nodeDesc->data.nodeBasicInfo.opType);
    }
    int32_t relay = -1;
    int32_t retry = -1;
    std::string dataType = NA;
    std::string algType = NA;
    uint64_t count = UINT64_MAX;
    std::string groupName = NA;
    auto opInfoDesc = bigOpDesc->opInfoDesc;
    if (opInfoDesc != nullptr)
    {
        relay = opInfoDesc->data.hcclopInfo.relay;
        retry = opInfoDesc->data.hcclopInfo.retry;
        dataType = NumberMapping::Get(MappingType::HCCL_DATA_TYPE, opInfoDesc->data.hcclopInfo.dataType);
        algType = HashData::GetInstance().Get(opInfoDesc->data.hcclopInfo.algType);
        count = opInfoDesc->data.hcclopInfo.count;
        groupName = std::to_string(opInfoDesc->data.hcclopInfo.groupName);
    }
    data.emplace_back(bigOpDesc->deviceId, modelId, indexId, threadId, HashData::GetInstance().Get(op->name), taskType,
                      opType, connectionId, kfcConnectionIds, relay, retry, dataType, algType, count, groupName);
}
}  // namespace
CANNTraceDBDumper::CANNTraceDBDumper(std::string hostFilePath, bool publishInventory,
                                     HostCannTracePublishBufferPtr publishBuffer)
    : hostFilePath_(std::move(hostFilePath)),
      result_(true),
      publishInventory_(publishInventory),
      publishBuffer_(std::move(publishBuffer))
{
}

bool CANNTraceDBDumper::DumpData(TreeAnalyzer analyzer)
{
    Utils::TimeLogger t{"Dump CANN data"};
    ThreadPool pool(poolSize_);
    if (!pool.Start())
    {
        return false;
    }
    const auto addTask = [this, &pool](const std::function<void()> &task)
    {
        pool.AddTask(
            [this, task]()
            {
                try
                {
                    task();
                }
                catch (...)
                {
                    result_ = false;
                }
            });
    };
    addTask(
        [this, &analyzer]()
        {
            HCCLBigOpDescs hcclBigOps = analyzer.GetHcclBigOps();
            HostTasks hcclTasks = analyzer.GetHCCLTasks();
            DumpHcclOps(hcclBigOps);
            DumpHcclTasks(hcclTasks);
        });
    addTask(
        [this, &analyzer]()
        {
            HostTasks hostTasks = analyzer.GetTasks();
            DumpHostTasks(hostTasks);
        });
    addTask(
        [this, &analyzer]()
        {
            HostTasks computeTasks = analyzer.GetComputeTasks();
            DumpOpDesc(computeTasks);
        });
    addTask(
        [this, &analyzer]()
        {
            GeFusionOpInfos geFusionOps = analyzer.GetGeFusionOpInfos();
            DumpGeFusionOps(geFusionOps);
        });
    pool.WaitAllTasks();
    pool.Stop();
    if (!result_)
    {
        ERROR("Dump CANN data failed!");
        return false;
    }
    return true;
}

void CANNTraceDBDumper::DumpHcclOps(const HCCLBigOpDescs &hcclOps)
{
    if (hcclOps.empty())
    {
        INFO("Empty hccl OPs");
        return;
    }
    Utils::TimeLogger t{"Dump hccl OPs"};
    HCCLDB hcclDB;
    std::string hcclTaskDBPath = Utils::File::PathJoin({hostFilePath_, "sqlite", hcclDB.GetDBName()});
    DBRunner hcclOpDBRunner(hcclTaskDBPath);
    HCCLOpsDumpData data;
    if (!Utils::Reserve(data, hcclOps.size()))
    {
        result_ = false;
        return;
    }
    for (const auto &op : hcclOps)
    {
        if (op == nullptr || op->hcclBigOpDesc == nullptr)
        {
            ERROR("DumpHcclOps: Empty op or desc");
            continue;
        }
        AddHcclOpDumpData(data, op);
    }
    if (!DumpRows(hcclOpDBRunner, "HCCLOP", hcclDB.GetTableCols("HCCLOP"), data))
    {
        ERROR("DumpHcclOps: persist HCCLOP failed");
        result_ = false;
    }
}

void CANNTraceDBDumper::DumpHostTasks(const HostTasks &hostTasks)
{
    if (hostTasks.empty())
    {
        INFO("Empty host tasks");
        return;
    }
    Utils::TimeLogger t{"Dump host tasks"};
    RuntimeDB runtimeDB;
    std::string hostTaskDBPath = Utils::File::PathJoin({hostFilePath_, "sqlite", runtimeDB.GetDBName()});
    DBRunner hostTaskDBRunner(hostTaskDBPath);
    HostTasksDumpData data;
    if (!Utils::Reserve(data, hostTasks.size()))
    {
        result_ = false;
        return;
    }

    for (const auto &task : hostTasks)
    {
        auto taskType = TypeData::GetInstance().Get(MSPROF_REPORT_RUNTIME_LEVEL, task->taskType);
        auto kernelName = task->kernelName == 0 ? NA : HashData::GetInstance().Get(task->kernelName);
        data.emplace_back(task->modelId, task->requestId, task->streamId, task->taskId, std::to_string(task->contextId),
                          task->batchId, taskType, kernelName, task->deviceId, std::to_string(task->timeStamp),
                          task->connectionId, task->threadId);
    }
    if (!DumpRows(hostTaskDBRunner, "HostTask", runtimeDB.GetTableCols("HostTask"), data))
    {
        result_ = false;
        ERROR("DumpHostTasks: persist HostTask failed");
        return;
    }
    // 落库成功后把同一批行写数据中心（零过滤）：读方 HostTaskProcessor 走
    // LoadHostData::ReadHostRuntimeFromDB，读库列序为 stream_id, request_id, batch_id, task_id,
    // context_ids, model_id, task_type, kernel_name, connection_id, device_id，这里按该列序平移。
    if (publishInventory_ || publishBuffer_ != nullptr)
    {
        std::vector<HostRuntimeTaskRow> samples;
        if (!Utils::Reserve(samples, data.size()))
        {
            ERROR("DumpHostTasks: reserve for HostTask samples failed");
            return;
        }
        for (const auto &row : data)
        {
            samples.push_back({std::get<2>(row), static_cast<int32_t>(std::get<1>(row)), std::get<5>(row),
                               std::get<3>(row), std::get<4>(row), static_cast<uint64_t>(std::get<0>(row)),
                               std::get<6>(row), std::get<7>(row), std::get<10>(row),
                               static_cast<uint16_t>(std::get<8>(row))});
        }
        if (publishBuffer_ != nullptr)
        {
            publishBuffer_->AppendRuntimeTask(samples);
        }
        else
        {
            InjectHostSamples(samples, "HostTask");
        }
    }
}

void CANNTraceDBDumper::DumpOpDesc(const HostTasks &computeTasks)
{
    if (computeTasks.empty())
    {
        INFO("Empty kernel tasks");
        return;
    }
    Utils::TimeLogger t{"DumpOpDesc Start"};
    GEInfoDB geInfoDb;
    std::string opDescDBPath = Utils::File::PathJoin({hostFilePath_, "sqlite", geInfoDb.GetDBName()});
    DBRunner opDescDBRunner(opDescDBPath);
    TaskInfoData data;
    if (!Utils::Reserve(data, computeTasks.size()))
    {
        result_ = false;
        return;
    }
    bool isLevel0 = Context::GetInstance().IsLevel0(Utils::File::PathJoin({hostFilePath_, ".."}));
    for (const auto &task : computeTasks)
    {
        if (task)
        {
            AddTaskInfo(task, data, isLevel0);
        }
    }
    if (data.empty())
    {
        INFO("No valid TaskInfo data, skip creating TaskInfo table.");
        return;
    }
    if (!DumpRows(opDescDBRunner, "TaskInfo", geInfoDb.GetTableCols("TaskInfo"), data))
    {
        result_ = false;
        ERROR("DumpOpDesc: persist TaskInfo failed");
        return;
    }
    // 落库成功后把同一批行写数据中心（零过滤）：按读方 SQL 的列序组织，
    // 并把 op_state 的 CASE 表达式结果直接落到样本里（写方与中间库两侧语义一致）。
    if (publishInventory_ || publishBuffer_ != nullptr)
    {
        std::vector<HostGeTaskInfoRow> samples;
        if (!Utils::Reserve(samples, data.size()))
        {
            ERROR("DumpOpDesc: reserve for TaskInfo samples failed");
            return;
        }
        for (const auto &row : data)
        {
            samples.push_back({std::get<23>(row),                         // hashid
                               std::get<0>(row),                          // model_id
                               std::get<1>(row),                          // op_name
                               std::get<2>(row),                          // stream_id
                               std::get<3>(row),                          // task_id
                               std::get<4>(row),                          // block_num
                               std::get<5>(row),                          // mix_block_num
                               std::get<7>(row),                          // task_type
                               std::get<8>(row),                          // op_type
                               std::get<22>(row),                         // op_flag
                               std::get<12>(row),                         // batch_id
                               std::get<14>(row),                         // input_formats
                               std::get<15>(row),                         // input_data_types
                               std::get<16>(row),                         // input_shapes
                               std::get<17>(row),                         // output_formats
                               std::get<18>(row),                         // output_data_types
                               std::get<19>(row),                         // output_shapes
                               static_cast<uint16_t>(std::get<20>(row)),  // device_id
                               std::get<21>(row),                         // context_id
                               FormatOpStateText(std::get<6>(row)),       // op_state(CASE)
                               std::get<24>(row),                         // grid_dim
                               std::get<25>(row)});                       // block_dim
        }
        if (publishBuffer_ != nullptr)
        {
            publishBuffer_->AppendTaskInfo(samples);
        }
        else
        {
            InjectHostSamples(samples, "TaskInfo");
        }
    }
}

void CANNTraceDBDumper::AddTensorShapeInfo(const std::shared_ptr<ParserConcatTensorInfo> &tensorDesc,
                                           const ParserNodeBasicInfo *nodeBasicInfo, TaskInfoData &data,
                                           const std::shared_ptr<HostTask> &task)
{
    auto tensorNum = tensorDesc->tensorNum;
    auto tensorFields = TensorDescFormatter::Format(tensorDesc->tensorData, tensorNum);
    auto desc = task->op->opDesc;
    auto attr = desc->nodeAttr;
    const bool hasNodeBasicInfo = nodeBasicInfo != nullptr;
    auto opName =
        ResolveTaskOpName(task, HashData::GetInstance().Get(hasNodeBasicInfo ? nodeBasicInfo->opName : task->op->name));
    auto hashId = hasNodeBasicInfo && attr ? std::to_string(attr->data.nodeAttrInfo.hashId) : NA;
    uint32_t blockNum = hasNodeBasicInfo ? nodeBasicInfo->blockNum & 0xffff : 0;
    auto mixBlockNum = hasNodeBasicInfo ? blockNum * (nodeBasicInfo->blockNum >> 16) : 0;
    auto opFlag = hasNodeBasicInfo ? (nodeBasicInfo->opFlag ? "YES" : "NO") : NA;
    auto opState = hasNodeBasicInfo ? std::to_string(nodeBasicInfo->opState) : NA;
    auto taskType = hasNodeBasicInfo ? ResolveDumpedTaskType(nodeBasicInfo->taskType, task->taskType) : NA;
    auto opType = hasNodeBasicInfo ? HashData::GetInstance().Get(nodeBasicInfo->opType) : NA;
    auto runtimeTrackDesc = desc->runtimeTrackDesc;
    std::string gridDim = NA;
    std::string blockDim = NA;
    ProcessRuntimeTrackInfo(runtimeTrackDesc, blockNum, mixBlockNum, gridDim, blockDim);
    auto inputFormatStr = tensorFields.inputFormats;
    auto inputDataTypeStr = tensorFields.inputDataTypes;
    auto inputShapeStr = tensorFields.inputShapes;
    auto outputFormatStr = tensorFields.outputFormats;
    auto outputDataTypeStr = tensorFields.outputDataTypes;
    auto outputShapeStr = tensorFields.outputShapes;
    data.emplace_back(task->modelId, opName, task->streamId, task->taskId, blockNum, mixBlockNum, opState, taskType,
                      opType, task->requestId, task->threadId, task->timeStamp, task->batchId, tensorNum,
                      inputFormatStr, inputDataTypeStr, inputShapeStr, outputFormatStr, outputDataTypeStr,
                      outputShapeStr, task->deviceId, task->contextId, opFlag, hashId, gridDim, blockDim);
}

std::string CANNTraceDBDumper::GetFormat(uint32_t oriFormat) { return TensorDescFormatter::GetFormat(oriFormat); }

void CANNTraceDBDumper::AddTaskInfoForOnlyTaskTrack(const std::shared_ptr<HostTask> &task, TaskInfoData &data,
                                                    bool isLevel0)
{
    // treeAnalyze中通过白名单控制,此时无kernelName算子为非预期算子
    auto info = RTAddInfoCenter::GetInstance().Get(task->deviceId, task->streamId, task->taskId);
    if (task->kernelName == 0 && !info.isValid)
    {
        WARN("Can't get task's kernel name, streamId is %, taskId is %, batch id is %, timestamp is %.", task->streamId,
             task->taskId, task->batchId, task->timeStamp);
        return;
    }

    // taskType 统一走 taskTrack 转换。RuntimeOpInfo 里的 taskType 是 payload 自己的 GE 类型，不再写入 TaskInfo。
    std::string taskType = isLevel0 ? NA : TransTaskTypeFromRtsToGe(task->taskType);
    std::string opType;
    std::string opName;
    // opFlag在level0 或者无补充信息时填NA
    auto opFlag = (isLevel0 || !info.isValid) ? NA : (info.opFlag ? "YES" : "NO");
    if (info.isValid)
    {
        opType = isLevel0 ? NA : info.opType;
        opName = info.opName;
    }
    else
    {
        std::string kernelName = HashData::GetInstance().Get(task->kernelName);
        opType = isLevel0 ? NA : kernelName;
        opName = kernelName;
    }
    std::string gridDim = NA;
    std::string blockDim = NA;
    auto runtimeTrackDesc = task->op->opDesc->runtimeTrackDesc;
    if (isLevel0)
    {
        bool hasTensorInfo = info.isValid && info.tensorNum > 0;
        uint32_t blockNum = 0;
        uint32_t mixBlockNum = 0;
        ProcessRuntimeTrackInfo(runtimeTrackDesc, blockNum, mixBlockNum, gridDim, blockDim);
        data.emplace_back(info.modelId, opName, task->streamId, task->taskId, blockNum, mixBlockNum, NA, taskType,
                          opType, task->requestId, task->threadId, task->timeStamp, task->batchId,
                          hasTensorInfo ? info.tensorNum : 0, hasTensorInfo ? info.inputFormats : NA,
                          hasTensorInfo ? info.inputDataTypes : NA, hasTensorInfo ? info.inputShapes : NA,
                          hasTensorInfo ? info.outputFormats : NA, hasTensorInfo ? info.outputDataTypes : NA,
                          hasTensorInfo ? info.outputShapes : NA, task->deviceId, task->contextId, opFlag, info.hashId,
                          NA, NA);
    }
    else
    {
        uint32_t blockNum = info.blockNum;
        uint32_t mixBlockNum = info.mixBlockNum;
        ProcessRuntimeTrackInfo(runtimeTrackDesc, blockNum, mixBlockNum, gridDim, blockDim);
        data.emplace_back(info.modelId, opName, task->streamId, task->taskId, blockNum, mixBlockNum, info.isDynamic,
                          taskType, opType, task->requestId, task->threadId, task->timeStamp, task->batchId,
                          info.tensorNum, info.inputFormats, info.inputDataTypes, info.inputShapes, info.outputFormats,
                          info.outputDataTypes, info.outputShapes, task->deviceId, task->contextId, opFlag, info.hashId,
                          gridDim, blockDim);
    }
}

void CANNTraceDBDumper::AddTaskInfoForReferToKernelName(const std::shared_ptr<HostTask> &task, TaskInfoData &data)
{
    // 调用方已判定算子名为Refer_to_kernelName，此处直接取kernelName
    std::string opName = ResolveKernelName(task);
    std::string opType = opName;
    std::string taskType = TransTaskTypeFromRtsToGe(task->taskType);
    uint32_t blockNum = 0;
    uint32_t mixBlockNum = 0;
    std::string gridDim = NA;
    std::string blockDim = NA;
    auto desc = task->op->opDesc;
    ProcessRuntimeTrackInfo(desc->runtimeTrackDesc, blockNum, mixBlockNum, gridDim, blockDim);
    uint32_t tensorNum = 0;
    std::string inputFormats = NA;
    std::string inputDataTypes = NA;
    std::string inputShapes = NA;
    std::string outputFormats = NA;
    std::string outputDataTypes = NA;
    std::string outputShapes = NA;
    if (desc->tensorDesc && desc->tensorDesc->tensorNum > 0)
    {
        tensorNum = desc->tensorDesc->tensorNum;
        auto tensorFields = TensorDescFormatter::Format(desc->tensorDesc->tensorData, tensorNum);
        inputFormats = tensorFields.inputFormats;
        inputDataTypes = tensorFields.inputDataTypes;
        inputShapes = tensorFields.inputShapes;
        outputFormats = tensorFields.outputFormats;
        outputDataTypes = tensorFields.outputDataTypes;
        outputShapes = tensorFields.outputShapes;
    }
    data.emplace_back(task->modelId, opName, task->streamId, task->taskId, blockNum, mixBlockNum, NA, taskType, opType,
                      task->requestId, task->threadId, task->timeStamp, task->batchId, tensorNum, inputFormats,
                      inputDataTypes, inputShapes, outputFormats, outputDataTypes, outputShapes, task->deviceId,
                      task->contextId, NA, NA, gridDim, blockDim);
}

void CANNTraceDBDumper::ProcessRuntimeTrackInfo(const std::shared_ptr<ParserCompactInfo> &runtimeTrack,
                                                uint32_t &blockNum, uint32_t &mixBlockNum, std::string &gridDim,
                                                std::string &blockDim)
{
    if (!runtimeTrack || runtimeTrack->dataLen != MSPROF_COMPACT_INFO_DATA_LENGTH)
    {
        return;
    }
    auto taskTypeVal = runtimeTrack->data.runtimeTrack.taskType;
    auto taskType = TypeData::GetInstance().Get(MSPROF_REPORT_RUNTIME_LEVEL, taskTypeVal);
    if (taskType == KERNEL_SIMT_TASK_TYPE)
    {
        auto &simtInfo = runtimeTrack->data.runtimeTrack.simtKernelInfo;
        gridDim =
            Utils::Join(std::vector<std::string>{std::to_string(simtInfo.gridDim.x), std::to_string(simtInfo.gridDim.y),
                                                 std::to_string(simtInfo.gridDim.z)},
                        ",");
        blockDim = Utils::Join(
            std::vector<std::string>{std::to_string(simtInfo.blockDim.x), std::to_string(simtInfo.blockDim.y),
                                     std::to_string(simtInfo.blockDim.z)},
            ",");
    }
    else
    {
        auto &kernelInfo = runtimeTrack->data.runtimeTrack.kernelInfo;
        blockNum = kernelInfo.numBlocks;
        mixBlockNum = kernelInfo.numBlocks * kernelInfo.ratio;
    }
}

void CANNTraceDBDumper::AddTaskInfo(const std::shared_ptr<HostTask> &task, TaskInfoData &data, bool isLevel0)
{
    if (!task->op || !task->op->opDesc)
    {
        return;
    }
    if (task->op->type == OpType::OPTYPE_RESERVED)
    {
        AddTaskInfoForOnlyTaskTrack(task, data, isLevel0);
        return;
    }
    if (isLevel0)
    {
        auto desc = task->op->opDesc;
        if (desc->tensorDesc && desc->tensorDesc->tensorNum > 0)
        {
            AddTensorShapeInfo(desc->tensorDesc, nullptr, data, task);
            return;
        }
        uint32_t blockNum = 0;
        uint32_t mixBlockNum = 0;
        std::string gridDim = NA;
        std::string blockDim = NA;
        auto name = ResolveTaskOpName(task, HashData::GetInstance().Get(task->op->name));
        ProcessRuntimeTrackInfo(task->op->opDesc->runtimeTrackDesc, blockNum, mixBlockNum, gridDim, blockDim);
        data.emplace_back(task->modelId, name, task->streamId, task->taskId, blockNum, mixBlockNum, NA, NA, NA,
                          task->requestId, task->threadId, task->timeStamp, task->batchId, 0, NA, NA, NA, NA, NA, NA,
                          task->deviceId, task->contextId, NA, NA, gridDim, blockDim);
        return;
    }

    auto desc = task->op->opDesc;
    // 此处desc必非空，函数开头已校验
    if (!desc->nodeDesc)
    {
        if (IsReferToKernelName(task->op->name))
        {
            AddTaskInfoForReferToKernelName(task, data);
            return;
        }
        ERROR("Can't find node desc for api: %, timestamp is %", task->kernelName, task->timeStamp);
        return;
    }
    auto node = desc->nodeDesc;
    auto attr = desc->nodeAttr;
    auto nodeBasicInfo = node->data.nodeBasicInfo;
    auto tensorDesc = desc->tensorDesc;
    if (!tensorDesc)
    {
        auto hashId = attr ? std::to_string(attr->data.nodeAttrInfo.hashId) : NA;
        auto blockNum = nodeBasicInfo.blockNum & 0xffff;
        auto mixBlockNum = blockNum * (nodeBasicInfo.blockNum >> 16);
        auto opFlag = nodeBasicInfo.opFlag ? "YES" : "NO";
        auto opState = std::to_string(nodeBasicInfo.opState);
        auto runtimeTrackDesc = desc->runtimeTrackDesc;
        std::string gridDim = NA;
        std::string blockDim = NA;
        ProcessRuntimeTrackInfo(runtimeTrackDesc, blockNum, mixBlockNum, gridDim, blockDim);
        data.emplace_back(task->modelId, ResolveTaskOpName(task, HashData::GetInstance().Get(nodeBasicInfo.opName)),
                          task->streamId, task->taskId, blockNum, mixBlockNum, opState,
                          ResolveDumpedTaskType(nodeBasicInfo.taskType, task->taskType),
                          HashData::GetInstance().Get(nodeBasicInfo.opType), task->requestId, task->threadId,
                          task->timeStamp, task->batchId, 0, NA, NA, NA, NA, NA, NA, task->deviceId, task->contextId,
                          opFlag, hashId, gridDim, blockDim);
        return;
    }
    AddTensorShapeInfo(tensorDesc, &nodeBasicInfo, data, task);
}

void CANNTraceDBDumper::DumpHcclTasks(const HostTasks &hcclTasks)
{
    if (hcclTasks.empty())
    {
        INFO("Empty hccl tasks");
        return;
    }
    Utils::TimeLogger t{"DumpHcclTasks start"};
    HCCLDB hcclDB;
    std::string hcclTaskDBPath = Utils::File::PathJoin({hostFilePath_, "sqlite", hcclDB.GetDBName()});
    DBRunner hcclTaskDBRunner(hcclTaskDBPath);
    HcclTasksDumpData data;
    if (!Utils::Reserve(data, hcclTasks.size()))
    {
        result_ = false;
        return;
    }
    for (const auto &task : hcclTasks)
    {
        if (!task || !task->op || !task->op->hcclSmallOpDesc)
        {
            ERROR("Empty op or desc");
            continue;
        }
        auto desc = task->op->hcclSmallOpDesc;
        if (!desc->hcclInfo || !desc->hcclInfo->data)
        {
            data.emplace_back(task->modelId, task->requestId, NA, NA, INVALID_VALUE, std::to_string(task->timeStamp),
                              task->streamId, task->taskId, task->contextId, task->batchId, task->deviceId,
                              desc->isMaster, INVALID_VALUE, INVALID_VALUE, NA, INVALID_VALUE, NA, NA, NA, NA,
                              task->threadId, 0, task->connectionId);
            continue;
        }
        auto hcclTrace = desc->hcclInfo->hcclInfo;
        data.emplace_back(
            task->modelId, task->requestId, HashData::GetInstance().Get(hcclTrace.itemId),
            std::to_string(hcclTrace.groupName), hcclTrace.planeID, std::to_string(task->timeStamp), task->streamId,
            task->taskId, task->contextId, task->batchId, task->deviceId, desc->isMaster, hcclTrace.localRank,
            hcclTrace.remoteRank, NumberMapping::Get(MappingType::HCCL_TRANSPORT_TYPE, hcclTrace.transportType),
            static_cast<double>(hcclTrace.dataSize),
            NumberMapping::Get(MappingType::HCCL_DATA_TYPE, hcclTrace.dataType),
            NumberMapping::Get(MappingType::HCCL_LINK_TYPE, hcclTrace.linkType), std::to_string(hcclTrace.notifyID),
            NumberMapping::Get(MappingType::HCCL_RDMA_TYPE, hcclTrace.rdmaType), task->threadId, hcclTrace.rankSize,
            task->connectionId);
    }
    if (!DumpRows(hcclTaskDBRunner, "HCCLTask", hcclDB.GetTableCols("HCCLTask"), data))
    {
        result_ = false;
        ERROR("DumpHcclTasks: persist HCCLTask failed");
    }
}

void CANNTraceDBDumper::DumpGeFusionOps(const GeFusionOpInfos &geFusionOps)
{
    if (geFusionOps.empty())
    {
        INFO("Empty geFusionOps");
        return;
    }
    Utils::TimeLogger t{"DumpGeFusionOps start"};
    GeModelInfoDB geModelInfoDb;
    std::string geModelInfoDbPath = Utils::File::PathJoin({hostFilePath_, "sqlite", geModelInfoDb.GetDBName()});
    DBRunner geFusionOpDBRunner(geModelInfoDbPath);
    GeFusionOpsDumpData data;
    if (!Utils::Reserve(data, geFusionOps.size()))
    {
        result_ = false;
        return;
    }
    for (const auto &geFusionOp : geFusionOps)
    {
        auto fusionStruct = geFusionOp->fusionOpInfo;
        std::vector<std::string> fusionOpNames;
        if (!Utils::Reserve(fusionOpNames, fusionStruct->fusionOpNum))
        {
            break;
        }
        for (uint32_t i = 0; i < fusionStruct->fusionOpNum; i++)
        {
            fusionOpNames.emplace_back(HashData::GetInstance().Get(fusionStruct->fusionOpId[i]));
        }
        data.emplace_back(geFusionOp->modelId, HashData::GetInstance().Get(fusionStruct->opName),
                          fusionStruct->fusionOpNum, Utils::Join(fusionOpNames, ","),
                          std::to_string(fusionStruct->inputMemsize), std::to_string(fusionStruct->outputMemsize),
                          std::to_string(fusionStruct->weightMemSize), std::to_string(fusionStruct->workspaceMemSize),
                          std::to_string(fusionStruct->totalMemSize));
    }
    if (!DumpRows(geFusionOpDBRunner, "GeFusionOpInfo", geModelInfoDb.GetTableCols("GeFusionOpInfo"), data))
    {
        result_ = false;
        ERROR("DumpGeFusionOps: persist GeFusionOpInfo failed");
        return;
    }
    // 落库成功后把同一批行写数据中心（零过滤）：内存列按读方 SQL 的 /1024.0 复现为 KB 文本。
    if (publishInventory_ || publishBuffer_ != nullptr)
    {
        std::vector<HostGeFusionOpRow> samples;
        if (!Utils::Reserve(samples, data.size()))
        {
            ERROR("DumpGeFusionOps: reserve for GeFusionOpInfo samples failed");
            return;
        }
        for (const auto &row : data)
        {
            samples.push_back({std::get<0>(row),                        // model_id
                               std::get<1>(row),                        // fusion_name
                               std::get<2>(row),                        // fusion_op_nums
                               std::get<3>(row),                        // op_names
                               FormatKiloByteText(std::get<4>(row)),    // memory_input
                               FormatKiloByteText(std::get<5>(row)),    // memory_output
                               FormatKiloByteText(std::get<6>(row)),    // memory_weight
                               FormatKiloByteText(std::get<7>(row)),    // memory_workspace
                               FormatKiloByteText(std::get<8>(row))});  // memory_total
        }
        if (publishBuffer_ != nullptr)
        {
            publishBuffer_->AppendFusionOp(samples);
        }
        else
        {
            InjectHostSamples(samples, "GeFusionOpInfo");
        }
    }
}
}  // namespace Domain
}  // namespace Analysis
