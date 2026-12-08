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

#ifndef ANALYSIS_APPLICATION_CONSUMER_LOG_SINK_H
#define ANALYSIS_APPLICATION_CONSUMER_LOG_SINK_H

#include <string>
#include <utility>

#include "analysis/csrc/application/deliverable_consumer.h"
#include "analysis/csrc/infrastructure/dfx/log.h"
#include "analysis/csrc/infrastructure/dfx/log_sink.h"

namespace Analysis
{
namespace Application
{
/*
 * 把 Log 的输出接到 DeliverableConsumer 的日志文本流，落盘由消费者线程承接，
 * 业务线程只做入队。构造时缓存流句柄，Write 不再逐行查找。
 * 交付件失败不影响日志写入：定位"后续文件为何失败"正需要这些日志；
 * 日志流自身的失败由 AcceptLogHandle 的流级 failed 检查拦截，不会自激。
 * 生命周期由注入方（执行拓扑的位置）保证覆盖整个执行过程。
 */
class ConsumerLogSink final : public Analysis::LogSink
{
   public:
    explicit ConsumerLogSink(std::string path)
        : path_(std::move(path)), handle_(DeliverableConsumer::Instance().GetLogStreamHandle(path_))
    {
    }
    ~ConsumerLogSink() override = default;

    void Write(const std::string &line) override { DeliverableConsumer::Instance().AcceptLogHandle(handle_, line); }

    void Flush() override { DeliverableConsumer::Instance().SyncLogHandle(handle_); }

   private:
    std::string path_;
    void *handle_ = nullptr;
};

/*
 * 作用域内的日志都经由消费者落盘，退出作用域时排空并恢复同步写。
 * 用于没有执行拓扑的入口（解析阶段），保证解析期日志同样不阻塞业务线程。
 */
class ConsumerLogSinkScope final
{
   public:
    explicit ConsumerLogSinkScope(const std::string &path) : sink_(path)
    {
        if (!path.empty())
        {
            Log::GetInstance().SetSink(&sink_);
        }
    }
    ~ConsumerLogSinkScope()
    {
        Log::GetInstance().Flush();
        Log::GetInstance().SetSink(nullptr);
    }
    ConsumerLogSinkScope(const ConsumerLogSinkScope &) = delete;
    ConsumerLogSinkScope &operator=(const ConsumerLogSinkScope &) = delete;

   private:
    ConsumerLogSink sink_;
};
}  // namespace Application
}  // namespace Analysis

#endif  // ANALYSIS_APPLICATION_CONSUMER_LOG_SINK_H
