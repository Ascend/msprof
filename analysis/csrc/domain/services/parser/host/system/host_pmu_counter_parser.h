/* -------------------------------------------------------------------------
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
 * -------------------------------------------------------------------------*/
#ifndef ANALYSIS_DOMAIN_HOST_PMU_COUNTER_PARSER_H
#define ANALYSIS_DOMAIN_HOST_PMU_COUNTER_PARSER_H

#include <memory>
#include <string>
#include <vector>

#include "analysis/csrc/domain/entities/viewer_data/system/include/pmu_counter_data.h"
#include "analysis/csrc/domain/services/parser/host/parser_status.h"
#include "analysis/csrc/domain/services/parser/host/text_base_parser.h"

namespace Analysis
{
namespace Domain
{
using PmuBundles = std::vector<std::shared_ptr<PmuCounterBundle>>;

// Reads the host PMU collector's text artifact: <profPath>/host/data/pmu/host_pmu_<pid|all>.data.
// Each file carries its own info line and counter list; one bundle is produced per accepted file.
class HostPmuCounterParser final : public FileTextParser<PmuBundles>
{
   public:
    explicit HostPmuCounterParser(const std::string &path, const std::string &parserName);
    // Kept for callers that still call Init after construction; files are discovered in the constructor.
    void Init();
    template <typename T>
    std::vector<std::shared_ptr<T>> ParseData();

   protected:
    ParserStatus ParseFile(const std::string &path, const std::vector<std::string> &lines, PmuBundles &output) override;

   private:
    void ParseAll();
    static bool DecodeLine(const std::string &path, size_t lineNo, const std::string &line, PmuCounterBundle &bundle,
                           std::string &errorMsg);
    static bool ParseHeaderLine(const std::string &path, const std::string &line, std::string &errorMsg);
    static bool ParseInfoLine(const std::string &path, const std::string &line, PmuCounterBundle &bundle,
                              std::string &errorMsg);
    static bool ParseColumnLine(const std::string &path, const std::string &line, PmuCounterBundle &bundle,
                                std::string &errorMsg);
    static bool ParseDataLine(const std::string &path, size_t lineNo, const std::string &line, PmuCounterBundle &bundle,
                              std::string &errorMsg);
    // Closes a bundle: reports the truncated-file case, then merges the timing sidecar.
    static bool FinishFile(const std::string &path, size_t lineNo, PmuCounterBundle &bundle, std::string &errorMsg);

   private:
    PmuBundles bundles_;
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_HOST_PMU_COUNTER_PARSER_H
