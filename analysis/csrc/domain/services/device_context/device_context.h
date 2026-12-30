/* -------------------------------------------------------------------------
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
 * -------------------------------------------------------------------------*/

#ifndef ANALYSIS_DOMAIN_SERVICES_DEVICE_CONTEXT_DEVICE_CONTEXT_H
#define ANALYSIS_DOMAIN_SERVICES_DEVICE_CONTEXT_DEVICE_CONTEXT_H
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "analysis/csrc/domain/entities/hal/include/hal_pmu.h"
#include "analysis/csrc/infrastructure/context/include/context.h"
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "analysis/csrc/infrastructure/resource/chip_id.h"
#include "analysis/csrc/infrastructure/utils/common_constant.h"
#include "analysis/csrc/infrastructure/utils/time_utils.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
using namespace Analysis::Infra;

enum class AicMetricsEventsType
{
    AIC_ARITHMETIC_UTILIZATION = 0,
    AIC_PIPE_UTILIZATION,
    AIC_PIPE_UTILIZATION_EXCT,
    AIC_MEMORY,
    AIC_MEMORY_L0,
    AIC_RESOURCE_CONFLICT_RATIO,
    AIC_MEMORY_UB,
    AIC_L2_CACHE,
    AIC_PIPELINE_EXECUTE_UTILIZATION,
    AIC_MEMORY_ACCESS,
    AIC_CUSTOM,
    AIC_METRICS_UNKNOWN
};
const std::unordered_map<std::string, AicMetricsEventsType> aicMetricsMap = {
    {"ArithmeticUtilization", AicMetricsEventsType::AIC_ARITHMETIC_UTILIZATION},
    {"PipeUtilization", AicMetricsEventsType::AIC_PIPE_UTILIZATION},
    {"PipeUtilizationExct", AicMetricsEventsType::AIC_PIPE_UTILIZATION_EXCT},
    {"Memory", AicMetricsEventsType::AIC_MEMORY},
    {"MemoryL0", AicMetricsEventsType::AIC_MEMORY_L0},
    {"ResourceConflictRatio", AicMetricsEventsType::AIC_RESOURCE_CONFLICT_RATIO},
    {"MemoryUB", AicMetricsEventsType::AIC_MEMORY_UB},
    {"L2Cache", AicMetricsEventsType::AIC_L2_CACHE},
    {"PipelineExecuteUtilization", AicMetricsEventsType::AIC_PIPELINE_EXECUTE_UTILIZATION},
    {"MemoryAccess", AicMetricsEventsType::AIC_MEMORY_ACCESS}};

enum class AivMetricsEventsType
{
    AIV_ARITHMETIC_UTILIZATION = 0,
    AIV_PIPE_UTILIZATION,
    AIV_MEMORY,
    AIV_MEMORY_L0,
    AIV_RESOURCE_CONFLICT_RATIO,
    AIV_MEMORY_UB,
    AIV_L2_CACHE,
    AIV_PIPELINE_EXECUTE_UTILIZATION,
    AIV_MEMORY_ACCESS,
    AIV_CUSTOM,
    AIV_METRICS_UNKNOWN
};
const std::unordered_map<std::string, AivMetricsEventsType> aivMetricsMap = {
    {"ArithmeticUtilization", AivMetricsEventsType::AIV_ARITHMETIC_UTILIZATION},
    {"PipeUtilization", AivMetricsEventsType::AIV_PIPE_UTILIZATION},
    {"Memory", AivMetricsEventsType::AIV_MEMORY},
    {"MemoryL0", AivMetricsEventsType::AIV_MEMORY_L0},
    {"ResourceConflictRatio", AivMetricsEventsType::AIV_RESOURCE_CONFLICT_RATIO},
    {"MemoryUB", AivMetricsEventsType::AIV_MEMORY_UB},
    {"L2Cache", AivMetricsEventsType::AIV_L2_CACHE},
    {"PipelineExecuteUtilization", AivMetricsEventsType::AIV_PIPELINE_EXECUTE_UTILIZATION},
    {"MemoryAccess", AivMetricsEventsType::AIV_MEMORY_ACCESS}};

enum class ProfilingMode
{
    PROFILING_MODE_SAMPLE_BASED = 0,  // "sample-based"
    PROFILING_MODE_TASK_BASED,        // "task-based"
    PROFILING_UNKNOWN
};
const std::unordered_map<std::string, ProfilingMode> profilingMap = {
    {"sample-based", ProfilingMode::PROFILING_MODE_SAMPLE_BASED},
    {"task-based", ProfilingMode::PROFILING_MODE_TASK_BASED}};

struct DeviceInfo
{
    uint32_t chipID;
    uint32_t deviceId;
    uint32_t aicFrequency;
    uint32_t aiCoreNum;
    uint32_t aivFrequency;
    uint32_t aivNum;
    double hwtsFrequency;
    std::string collectionVersion;
};

struct CpuInfo
{
    double frequency{1000};
};

struct SampleInfo
{
    // aic sample info
    bool aiCoreProfiling = false;
    AicMetricsEventsType aiCoreMetrics = AicMetricsEventsType::AIC_METRICS_UNKNOWN;
    std::string aiCoreProfilingEventsStr;
    std::vector<uint32_t> aiCoreProfilingEvents;
    uint32_t aiCoreProfilingCnt = 0;
    ProfilingMode aiCoreProfilingMode = ProfilingMode::PROFILING_UNKNOWN;
    uint32_t aiCoreSamplingInterval = 0;

    // aiv sample info
    bool aivProfiling = false;
    AivMetricsEventsType aivMetrics = AivMetricsEventsType::AIV_METRICS_UNKNOWN;
    std::string aivProfilingEventsStr;
    std::vector<uint32_t> aivProfilingEvents;
    ProfilingMode aivProfilingMode = ProfilingMode::PROFILING_UNKNOWN;
    uint32_t aivSamplingInterval = 0;

    // dynamic
    bool dynamic = false;
    bool isLevel0 = false;

    // llc
    std::string llcProfiling;

    // l2 cache task profiling events
    std::string l2CacheTaskProfilingEventsStr;
    std::string npuEventsStr;

    // hbm sample info
    std::string hbmProfilingEvents;

    // ddr sample info
    bool ddrMaster = false;

    SampleInfo() : aiCoreProfilingEvents(DEFAULT_PMU_LENGTH), aivProfilingEvents(DEFAULT_PMU_LENGTH) {}
};

struct DfxInfo
{
    std::string stopAt;
};

struct HostStartLog
{
    uint64_t clockMonotonicRaw{0};
    uint64_t cntVct{0};
    uint64_t cntVctDiff{0};
};

struct DeviceStartLog
{
    uint64_t clockMonotonicRaw{0};
    uint64_t cntVct{0};
    uint64_t cntVctDiff{0};  // device.start.log没有该字段，填充值
};

struct DeviceStartInfo
{
    uint64_t collectionTimeBegin{0};
    uint64_t clockMonotonicRaw{0};
};

struct DeviceContextInfo
{
    std::string deviceFilePath;
    std::string collectionVersion{"1.0"};
    DeviceInfo deviceInfo;
    SampleInfo sampleInfo;
    DfxInfo dfxInfo;
    HostStartLog hostStartLog;
    DeviceStartLog deviceStart;
    CpuInfo cpuInfo;
    DeviceStartInfo startInfo;
};

class DeviceContext : public Infra::Context
{
   public:
    static std::shared_ptr<DeviceContext> Create(uint32_t chip = 0)
    {
        auto context = std::shared_ptr<DeviceContext>(new DeviceContext, [](DeviceContext *value) { delete value; });
        context->deviceContextInfo.deviceInfo.chipID = chip;
        return context;
    }

    // getters
    void Getter(std::string &deviceFilePath) const { deviceFilePath = this->deviceContextInfo.deviceFilePath; };

    void Getter(DeviceInfo &deviceInfo) const { deviceInfo = this->deviceContextInfo.deviceInfo; };

    void Getter(SampleInfo &sampleInfo) const { sampleInfo = this->deviceContextInfo.sampleInfo; };

    void Getter(DfxInfo &dfxInfo) const { dfxInfo = this->deviceContextInfo.dfxInfo; };

    void Getter(HostStartLog &hostStartLog) const { hostStartLog = this->deviceContextInfo.hostStartLog; };

    void Getter(DeviceStartLog &deviceStart) const { deviceStart = this->deviceContextInfo.deviceStart; };
    void Getter(CpuInfo &cpuInfo) const { cpuInfo = this->deviceContextInfo.cpuInfo; };

    void Getter(DeviceStartInfo &startInfo) const { startInfo = this->deviceContextInfo.startInfo; };

    uint32_t GetChipID() const override { return deviceContextInfo.deviceInfo.chipID; }

    bool isChipV6() const
    {
        return GetChipID() == CHIP_V6_1_0 || GetChipID() == CHIP_V6_1_1 || GetChipID() == CHIP_V6_2_0;
    }

    std::string GetDeviceFilePath() const { return this->deviceContextInfo.deviceFilePath; }

    const std::string &GetCollectionVersion() const { return this->deviceContextInfo.collectionVersion; }

    // 获取 syscnt 转 wall-clock 所需的换算参数，源数据取自本 context 已加载的 host/device 启动日志
    // 内联实现以复用宿主数据的换算逻辑，避免各调用侧重复定义相同换算代码
    Analysis::Utils::SyscntConversionParams GetSyscntConversionParams() const
    {
        uint64_t hostMonotonic = deviceContextInfo.hostStartLog.clockMonotonicRaw;
        // host侧高频计数导致 host 单调时钟与实际开机时长存在偏差，用 cntVctDiff 校正
        if (!Analysis::Utils::IsDoubleEqual(deviceContextInfo.cpuInfo.frequency, 0.0) &&
            deviceContextInfo.hostStartLog.cntVctDiff)
        {
            uint64_t diffTime =
                static_cast<uint64_t>(deviceContextInfo.hostStartLog.cntVctDiff * Analysis::Common::MILLI_SECOND /
                                      deviceContextInfo.cpuInfo.frequency);
            if (UINT64_MAX - deviceContextInfo.hostStartLog.clockMonotonicRaw >= diffTime)
            {
                hostMonotonic = deviceContextInfo.hostStartLog.clockMonotonicRaw + diffTime;
            }
        }
        return Analysis::Utils::SyscntConversionParams(deviceContextInfo.deviceInfo.hwtsFrequency,
                                                       deviceContextInfo.deviceStart.cntVct, hostMonotonic);
    }

    const std::string &GetDfxStopAtName() const override { return deviceContextInfo.dfxInfo.stopAt; }

    /**
     * @brief 数据中心按此 deviceId 切分设备数据。
     * @note 优先级：info.json 解析出的 deviceId > Init() 时按设备目录名解析的结果。
     *       未经 Init 的 context（如单测直接构造）沿用缺省键，读写行为与按设备切分前一致。
     */
    uint16_t GetDeviceId() const override
    {
        if (deviceContextInfo.deviceInfo.deviceId != 0)
        {
            return static_cast<uint16_t>(deviceContextInfo.deviceInfo.deviceId);
        }
        return Infra::Context::GetDeviceId();
    }

    bool Init(const std::string &devicePath);

    void SetStopAt(const std::string &stopAt) { deviceContextInfo.dfxInfo.stopAt = stopAt; }

   private:
    DeviceContextInfo deviceContextInfo;
    bool isInitialized_;  // 标记是否已初始化
    DeviceContext() : isInitialized_(false) { deviceContextInfo.deviceInfo = {0, 0, 0, 0, 0, 0, 0, Common::NA}; };
    ~DeviceContext() = default;
    bool GetInfoJson();
    bool GetSampleJson();
    bool GetDeviceStart();
    bool GetHostStart();
    bool GetCpuInfo();
    bool GetStartInfo();
};
// Executes exactly one device. 数据中心为进程级单例（DataInventory::GetInstance），调用方不再持有 inventory。
bool RunSingleDevice(const std::string &devicePath, DeviceContext &context, std::string &statistics,
                     const char *stopAt = nullptr);
// 返回处理的设备目录数（原返回 vector<DataInventory>，其 .size() 即设备目录数；单例化后不再按设备返回 inventory）。
std::size_t DeviceContextEntry(const char *targetDir, const char *stopAt);
std::vector<std::string> GetDeviceDirectories(const std::string &path);
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_SERVICES_DEVICE_CONTEXT_DEVICE_CONTEXT_H
