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

#include "kernel_parser_worker.h"

#include <utility>

#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/domain/services/modeling/npu_op_mem_calculator.h"
#include "analysis/csrc/domain/services/parser/host/cann/addition_info_parser.h"
#include "analysis/csrc/domain/services/parser/host/cann/hash_data.h"
#include "analysis/csrc/domain/services/parser/host/cann/msproftx_parser.h"
#include "analysis/csrc/domain/services/parser/host/cann/rt_add_info_center.h"
#include "analysis/csrc/domain/services/parser/host/cann/type_data.h"
#include "analysis/csrc/domain/services/parser/host/system/host_pmu_counter_parser.h"
#include "analysis/csrc/domain/services/persistence/host/hash_db_dumper.h"
#include "analysis/csrc/domain/services/persistence/host/msproftx_db_dumper.h"
#include "analysis/csrc/domain/services/persistence/host/npu_op_mem_db_dumper.h"
#include "analysis/csrc/domain/services/persistence/host/pmu_counter_db_dumper.h"
#include "analysis/csrc/domain/services/persistence/host/type_info_db_dumper.h"
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "host_trace_worker.h"

namespace Analysis
{
namespace Domain
{
using HostTraceWorker = Analysis::Domain::HostTraceWorker;
using namespace Analysis::Domain::Environment;
using namespace Analysis::Domain::Host::Cann;

// 解析流程控制类，传入host data所在路径，启动采集流程并返回结果
KernelParserWorker::KernelParserWorker(std::string hostFilePath) : hostFilePath_(std::move(hostFilePath)), result_(true)
{
}

int KernelParserWorker::Run(bool loadEnvironment)
{
    std::set<std::string> profPaths{Utils::File::PathJoin({hostFilePath_, ".."})};
    if (loadEnvironment && !Context::GetInstance().Load(profPaths))
    {
        ERROR("Context load failed.");
        return ANALYSIS_ERROR;
    }
    INFO("Start run KernelParserWorker");
    // 先创建目录
    std::string sqlBaseDir = Utils::File::PathJoin({hostFilePath_, "sqlite"});
    if (!Utils::File::CreateDir(sqlBaseDir))
    {
        ERROR("Create path failed");
        return ANALYSIS_ERROR;
    }
    // Hash 与 TypeInfo 都写入 ge_hash.db，不能并行打开同一库
    INFO("Start parse hash data");
    DumpHashData();
    if (!result_)
    {
        return ANALYSIS_ERROR;
    }
    INFO("Start parse type info data");
    DumpTypeInfoData();
    if (!result_)
    {
        return ANALYSIS_ERROR;
    }
    DumpMsprofTxData();
    if (!result_)
    {
        return ANALYSIS_ERROR;
    }
    DumpNpuOpMemData();
    if (!result_)
    {
        return ANALYSIS_ERROR;
    }
    INFO("Start parse host PMU counter data");
    DumpPmuCounterData();
    if (!result_)
    {
        return ANALYSIS_ERROR;
    }
    LaunchTraceParser();
    if (!result_)
    {
        ERROR("Parse failed or dump failed");
        return ANALYSIS_ERROR;
    }
    DEBUG("Host parser completed hash, type, memory and trace stages.");
    return ANALYSIS_OK;
}

void KernelParserWorker::DumpHashData()
{
    auto dataPath = Utils::File::PathJoin({hostFilePath_, "data"});
    INFO("Hash data load from path: %", dataPath);
    if (!HashData::GetInstance().Load(dataPath) &&
        !Utils::File::GetOriginData(dataPath, {"unaging.additional.hash_dic.slice", "aging.additional.hash_dic.slice"},
                                    {"done", "complete"})
             .empty())
    {
        ERROR("Hash data load failed");
        result_ = false;
        return;
    }
    auto hashDataContent = HashData::GetInstance().GetAll();
    INFO("success get hash data");
    if (hashDataContent.empty())
    {
        WARN("Empty hash data");
        return;
    }
    // 落库的同时把同一批行发布到数据中心（键为 Common::HOST_ID），供 export 侧直接取用。
    std::shared_ptr<HashDBDumper> hashDbDumper(new (std::nothrow) HashDBDumper(hostFilePath_));
    if (!hashDbDumper)
    {
        result_ = false;
        return;
    }
    INFO("success get hashDbDumper");
    if (!hashDbDumper->DumpData(hashDataContent))
    {
        ERROR("Hash data parse failed");
        result_ = false;
    }
}

void KernelParserWorker::DumpTypeInfoData()
{
    auto dataPath = Utils::File::PathJoin({hostFilePath_, "data"});
    INFO("Typeinfo data load from path: %", dataPath);
    if (!TypeData::GetInstance().Load(dataPath) &&
        !Utils::File::GetOriginData(dataPath,
                                    {"unaging.additional.type_info_dic.slice", "aging.additional.type_info_dic.slice"},
                                    {"done", "complete"})
             .empty())
    {
        ERROR("Type info data load failed");
        result_ = false;
        return;
    }
    auto typeInfoContent = TypeData::GetInstance().GetAll();
    if (typeInfoContent.empty())
    {
        WARN("Empty type info data");
        return;
    }
    TypeInfoDBDumper typeDbDumper(hostFilePath_);
    auto dumpresult = typeDbDumper.DumpData(typeInfoContent);
    if (!dumpresult)
    {
        ERROR("Type info parse failed");
        result_ = false;
    }
}

void KernelParserWorker::DumpMsprofTxData()
{
    MsprofTxParser parser(Utils::File::PathJoin({hostFilePath_, "data"}));
    MsprofTxHostRows rows;
    if (!parser.Parse(HashData::GetInstance().GetAll(), rows))
    {
        ERROR("Failed to parse Host msprof_tx data.");
        result_ = false;
        return;
    }
    MsprofTxDBDumper dumper(hostFilePath_);
    if (!dumper.DumpData(std::move(rows)))
    {
        ERROR("Failed to dump Host msprof_tx data.");
        result_ = false;
    }
}

void KernelParserWorker::DumpNpuOpMemData()
{
    const auto dataPath = Utils::File::PathJoin({hostFilePath_, "data"});
    Host::Cann::TaskMemoryParser parser(dataPath);
    auto rawData = parser.ParseData<ParserAdditionalInfo>();
    if (parser.GetStatus() == ParserStatus::NOT_EXIST)
    {
        INFO("Npu op memory data does not exist");
        return;
    }
    if (parser.GetStatus() == ParserStatus::ERROR)
    {
        ERROR("Npu op memory data parse failed");
        result_ = false;
        return;
    }
    if (rawData.empty())
    {
        WARN("Empty npu op memory data");
        return;
    }

    Host::NpuOpMemCalculationResult calculationResult;
    Host::NpuOpMemCalculator calculator;
    if (!calculator.Calculate(rawData, HashData::GetInstance().GetAll(), calculationResult))
    {
        ERROR("Npu op memory data calculate failed");
        result_ = false;
        return;
    }

    // 落库的同时把同一批行发布到数据中心（键为 Common::HOST_ID），供 export 侧直接取用。
    NpuOpMemRawDBDumper rawDumper(hostFilePath_);
    if (!rawDumper.DumpData(rawData))
    {
        ERROR("Npu op memory raw data dump failed");
        result_ = false;
        return;
    }
    if (calculationResult.memoryRecords.empty() || calculationResult.operatorMemory.empty())
    {
        return;
    }

    NpuOpMemRecordDBDumper recordDumper(hostFilePath_);
    NpuOpMemLifecycleDBDumper lifecycleDumper(hostFilePath_);
    if (!recordDumper.DumpData(calculationResult.memoryRecords) ||
        !lifecycleDumper.DumpData(calculationResult.operatorMemory))
    {
        ERROR("Npu op memory calculated data dump failed");
        result_ = false;
    }
}

void KernelParserWorker::DumpPmuCounterData()
{
    // The parser resolves <prof>/host/data/pmu itself, so hand it the profile root rather than the host directory
    // every dumper here takes.
    const std::string profPath = Utils::File::PathJoin({hostFilePath_, ".."});
    HostPmuCounterParser parser(profPath, "HostPmuCounterParser");
    parser.Init();
    auto bundles = parser.ParseData<PmuCounterBundle>();
    if (parser.GetStatus() == ParserStatus::ERROR)
    {
        ERROR("Host PMU counter data parse failed: %.", parser.GetError());
        result_ = false;
        return;
    }
    if (bundles.empty())
    {
        WARN("Empty host PMU counter data");
        return;
    }
    PmuCounterMetaDBDumper metaDumper(hostFilePath_);
    if (!metaDumper.DumpData(bundles))
    {
        ERROR("Host PMU counter meta dump failed");
        result_ = false;
        return;
    }
    PmuCounterDictDBDumper dictDumper(hostFilePath_);
    if (!dictDumper.DumpData(bundles))
    {
        ERROR("Host PMU counter dict dump failed");
        result_ = false;
        return;
    }
    PmuCounterSampleDBDumper sampleDumper(hostFilePath_);
    if (!sampleDumper.DumpData(bundles))
    {
        ERROR("Host PMU counter sample dump failed");
        result_ = false;
    }
}

void KernelParserWorker::LaunchTraceParser()
{
    HostTraceWorker hostTraceWorker{hostFilePath_};
    if (!hostTraceWorker.Run())
    {
        ERROR("Host trace parse failed");
        result_ = false;
    }
}
}  // namespace Domain
}  // namespace Analysis
