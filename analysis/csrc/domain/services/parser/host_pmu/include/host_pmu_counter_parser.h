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
#include "analysis/csrc/domain/services/parser/host/base_parser.h"
#include "analysis/csrc/domain/services/parser/host/chunk_generator.h"

namespace Analysis
{
namespace Domain
{
// Reads the host PMU collector's text artifact: <profPath>/host/data/pmu/host_pmu_<pid|all>.data.
// Each file carries its own info line and counter list, so one ChunkGenerator is built per file and a
// bundle is closed when that producer is exhausted; GetData returns one bundle per file.
class HostPmuCounterParser : public BaseParser<HostPmuCounterParser>
{
   public:
    explicit HostPmuCounterParser(const std::string &path, const std::string &parserName) : BaseParser(path, parserName)
    {
    }
    // Resolves the PMU directory and prepares the chunk producer. Call once before ParseData.
    void Init();
    template <typename T>
    std::vector<std::shared_ptr<T>> GetData();
    // Detail of the last failure; BaseParser exposes only the coarse ParserStatus.
    const std::string &GetError() const { return errorMsg_; }

   protected:
    int ProduceData() override;

   private:
    // Parses one file through its producer and appends the bundle when the file is sound.
    void ParseFile(const std::string &file, ChunkGenerator &producer);
    static bool ParseLine(const std::string &path, size_t lineNo, const std::string &line, PmuCounterBundle &bundle,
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
    std::vector<std::shared_ptr<PmuCounterBundle>> bundles_;
    std::vector<std::string> dataFiles_;  // Data files in processing order; one bundle each.
    std::string errorMsg_;
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_HOST_PMU_COUNTER_PARSER_H
