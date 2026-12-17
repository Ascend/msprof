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

#ifndef ANALYSIS_DOMAIN_SERVICES_ASSOCIATION_CUSTOM_METRIC_CALCULATOR_H
#define ANALYSIS_DOMAIN_SERVICES_ASSOCIATION_CUSTOM_METRIC_CALCULATOR_H

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "analysis/csrc/domain/services/association/calculator/metric/metric_calculator.h"
#include "analysis/csrc/domain/services/device_context/custom_pmu_events.h"

namespace Analysis
{
namespace Domain
{
class CustomMetricCalculator : public MetricCalculator
{
   public:
    static std::unique_ptr<MetricCalculator> Create(const std::string& eventsStr, ChipId chipId)
    {
        std::vector<CustomPmuEvent> events;
        if (!ParseCustomPmuEvents(eventsStr, events))
        {
            ERROR("Invalid custom PMU events config: '%'.", eventsStr);
            return nullptr;
        }
        const size_t maxEvents = GetMaxCustomPmuEventCount(chipId);
        if (events.size() > maxEvents)
        {
            ERROR("Custom PMU event count (%) exceeds chip (%) limit (%).", events.size(),
                  static_cast<uint32_t>(chipId), maxEvents);
            return nullptr;
        }
        return std::unique_ptr<MetricCalculator>(new (std::nothrow) CustomMetricCalculator(std::move(events)));
    }

    std::vector<std::string> GetPmuHeader() override { return headers_; }

    bool CheckMetricEventValid(std::vector<uint32_t>& event) override
    {
        if (events_.empty() || events_.size() > event.size())
        {
            return false;
        }
        for (size_t i = 0; i < events_.size(); ++i)
        {
            if (event[i] != events_[i].eventId)
            {
                return false;
            }
        }
        return true;
    }

   private:
    explicit CustomMetricCalculator(std::vector<CustomPmuEvent> events) : events_(std::move(events))
    {
        headers_.reserve(events_.size());
        for (const auto& item : events_)
        {
            headers_.push_back(item.headerName);
        }
    }

    std::vector<double> SetAllParamsAndCalculator(CalculationElements& allParams, const DeviceContext&,
                                                  HalPmuData& pmuData) override
    {
        ComputeTotalTime(pmuData, allParams);
        std::vector<double> res;
        if (events_.size() > pmuData.pmu.pmuList.size())
        {
            ERROR("Custom PMU event count (%) exceeds hardware PMU counter count (%).", events_.size(),
                  pmuData.pmu.pmuList.size());
            return res;
        }
        res.reserve(events_.size());
        // 自定义 PMU 按配置顺序直接输出原始硬件计数，不做内置公式换算。
        for (size_t i = 0; i < events_.size(); ++i)
        {
            res.push_back(static_cast<double>(pmuData.pmu.pmuList[i]));
        }
        return res;
    }

   private:
    std::vector<CustomPmuEvent> events_;
    std::vector<std::string> headers_;
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_SERVICES_ASSOCIATION_CUSTOM_METRIC_CALCULATOR_H
