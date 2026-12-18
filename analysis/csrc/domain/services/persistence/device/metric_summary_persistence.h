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

#ifndef ANALYSIS_DOMAIN_SERVICES_PERSISTENCE_METRIC_SUMMARY_PERSISTENCE_H
#define ANALYSIS_DOMAIN_SERVICES_PERSISTENCE_METRIC_SUMMARY_PERSISTENCE_H

#include <tuple>

#include "analysis/csrc/domain/entities/hal/include/hal_metric.h"
#include "analysis/csrc/domain/services/association/calculator/include/metric_calculator_factory.h"
#include "analysis/csrc/domain/services/persistence/device/persistence_utils.h"
#include "analysis/csrc/infrastructure/process/include/process.h"

namespace Analysis
{
namespace Domain
{
enum PmuHeaderType
{
    TASK_ID = 0,
    AIC_TOTAL_CYCLE,
    AIC_TOTAL_TIME,
    AIC_PMU_RESULT,
    AIV_TOTAL_CYCLE,
    AIV_TOTAL_TIME,
    AIV_PMU_RESULT,
    PMU_TIMESTAMP
};
// V6BlockPmu表落盘数据行: stream_id, task_id, subtask_id, batch_id, start_time, duration, core_type, core_id
using V6BlockPmuData = std::tuple<uint32_t, uint32_t, uint32_t, uint32_t, uint64_t, double, uint8_t, uint8_t>;
using namespace Infra;
class MetricSummaryPersistence : public Process
{
   private:
    ~MetricSummaryPersistence() override;
    uint32_t ProcessEntry(const Context& context) override;
    TableColumns GetTableColumn(const DeviceContext& context);
    // samples 收集与落库行同源同量的 MetricSummary 行，落库成功后由 ProcessEntry 发布到数据中心
    uint32_t GenerateAndSavePmuData(const std::map<TaskId, std::vector<DeviceTask>>& deviceTask, std::string& dbPath,
                                    uint16_t deviceId, std::vector<MetricSummaryRow>& samples);
    uint32_t SaveDataToDb(const std::map<TaskId, std::vector<DeviceTask>>& deviceTask, std::string& dbPath,
                          DBInfo& dbInfo, uint16_t deviceId, std::vector<MetricSummaryRow>& samples);
    bool BindAndExecuteInsert(std::unordered_map<PmuHeaderType, std::vector<uint64_t>>& ids,
                              std::unordered_map<PmuHeaderType, std::vector<double>>& pmu);
    bool ConstructData(std::unordered_map<PmuHeaderType, std::vector<uint64_t>>& ids,
                       std::unordered_map<PmuHeaderType, std::vector<double>>& result, const DeviceTask& task,
                       int aicLength, int aivLength);
    void CreateConnection(const std::string& dbPath);
    uint32_t SaveV6BlockPmuData(const DeviceContext& deviceContext, const std::string& dbPath);

   private:
    std::unique_ptr<MetricCalculator> aicCalculator_;
    std::unique_ptr<MetricCalculator> aivCalculator_;
    int aicLength_ = 0;
    int aivLength_ = 0;
    sqlite3* db_ = nullptr;
    sqlite3_stmt* stmt_ = nullptr;
    bool dynamicFlag = false;
};

class MetricSummaryDB : public Database
{
   public:
    MetricSummaryDB(TableColumns columns);
};
}  // namespace Domain
}  // namespace Analysis
#endif  // ANALYSIS_DOMAIN_SERVICES_PERSISTENCE_METRIC_SUMMARY_PERSISTENCE_H
