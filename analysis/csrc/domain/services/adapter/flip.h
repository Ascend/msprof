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

#ifndef ANALYSIS_PARSER_ADAPTER_FLIP_H
#define ANALYSIS_PARSER_ADAPTER_FLIP_H

#include <memory>
#include <unordered_map>
#include <vector>

#include "analysis/csrc/infrastructure/utils/parser_struct.h"
#include "analysis/csrc/infrastructure/utils/prof_struct.h"
namespace Analysis
{
namespace Domain
{
namespace Adapter
{
struct FlipTask
{
    uint16_t deviceId;
    uint32_t streamId;
    uint16_t taskId;
    uint32_t flipNum;
    uint64_t timeStamp;
};

// 该类作用是根据FlipTask计算每个task的batch id
class Flip
{
   public:
    static void ComputeBatchId(std::vector<std::shared_ptr<ParserCompactInfo>> &taskTrack,
                               std::vector<std::shared_ptr<FlipTask>> &flipTask,
                               RuntimeTrackFormat runtimeTrackFormat = RuntimeTrackFormat::V1);
    static uint16_t GetTaskId(const ParserCompactInfo &task);
    static uint16_t GetBatchId(const ParserCompactInfo &task);
    static std::shared_ptr<FlipTask> CreateFlipTask(ParserCompactInfo *taskTrack);

   private:
    using CompactInfoMap = std::unordered_map<uint64_t, std::vector<std::shared_ptr<ParserCompactInfo>>>;
    using FlipTaskMap = std::unordered_map<uint64_t, std::vector<std::shared_ptr<FlipTask>>>;
    static void CalibrateFlipTaskIdNotZero(std::vector<std::shared_ptr<ParserCompactInfo>> &taskTrack,
                                           const std::shared_ptr<FlipTask> &flip, uint32_t taskIdx, uint32_t batchId,
                                           RuntimeTrackFormat runtimeTrackFormat = RuntimeTrackFormat::V1);
    static CompactInfoMap SepTaskTrack(const std::vector<std::shared_ptr<ParserCompactInfo>> &taskTrack);
    static FlipTaskMap SepFlipTask(const std::vector<std::shared_ptr<FlipTask>> &flipTask);
    static void SetBatchId(ParserCompactInfo &task, uint32_t batchId);

};  // class Flip
}  // namespace Adapter
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_PARSER_ADAPTER_FLIP_H
