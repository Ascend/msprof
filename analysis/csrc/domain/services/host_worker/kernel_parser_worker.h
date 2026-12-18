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

#ifndef ANALYSIS_WORKER_KERNEL_PARSER_WORKER_H
#define ANALYSIS_WORKER_KERNEL_PARSER_WORKER_H

#include <atomic>
#include <string>

namespace Analysis
{
namespace Domain
{
// 解析流程控制类，传入host data所在路径，启动采集流程并返回结果
class KernelParserWorker
{
   public:
    // 初始化传入host路径；publishInventory 为是否把落库数据发布到数据中心（false 时仅解析场景不发布）。
    explicit KernelParserWorker(std::string hostFilePath, bool publishInventory = false);
    // 启动流程
    // The unified graph loads Environment once before the HostC node.
    int Run(bool loadEnvironment = true);

   private:
    // hashData解析落盘
    void DumpHashData();
    // typeInfo解析落盘
    void DumpTypeInfoData();
    // NPU算子内存解析、计算及落盘
    void DumpNpuOpMemData();
    // Host PMU计数器解析落盘
    void DumpPmuCounterData();
    // 启动CANN侧数据解析及分析流程
    void LaunchTraceParser();

    std::string hostFilePath_;
    bool publishInventory_ = false;
    // 用于子线程上报执行结果
    std::atomic<bool> result_;
};
}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_WORKER_KERNEL_PARSER_WORKER_H
