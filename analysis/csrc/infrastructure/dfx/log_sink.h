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

#ifndef ANALYSIS_DFX_LOG_SINK_H
#define ANALYSIS_DFX_LOG_SINK_H

#include <string>

namespace Analysis
{
/*
 * 日志落盘契约。Log 只负责拼行，落盘由上层注入的实现承接（当前为 DeliverableConsumer），
 * 便于把阻塞写换成异步写而不让 infrastructure 反向依赖 application。
 * 未注入时 Log 保持自身同步写文件，作为兜底。
 */
class LogSink
{
   public:
    LogSink() = default;
    virtual ~LogSink() = default;
    LogSink(const LogSink &) = delete;
    LogSink &operator=(const LogSink &) = delete;

    // 调用方为各业务线程，实现需保证线程安全；不得抛异常。
    virtual void Write(const std::string &line) = 0;
    // 排空已提交内容，供进程/任务收尾时调用。
    virtual void Flush() = 0;
};
}  // namespace Analysis

#endif  // ANALYSIS_DFX_LOG_SINK_H
