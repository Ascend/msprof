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

#ifndef ANALYSIS_DFX_LOG_H
#define ANALYSIS_DFX_LOG_H

#include <unistd.h>

#include <atomic>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#include "analysis/csrc/infrastructure/dfx/log_sink.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "analysis/csrc/infrastructure/utils/singleton.h"

namespace Analysis
{
enum class LogLevel
{
    DEBUG = 0,
    INFO = 1,
    WARN = 2,
    ERROR = 3
};

// Severity order is the threshold comparison used by ShouldLog.
static_assert(LogLevel::DEBUG < LogLevel::INFO && LogLevel::INFO < LogLevel::WARN && LogLevel::WARN < LogLevel::ERROR,
              "LogLevel order defines verbosity filtering");

#define ANALYSIS_LOG(level, ...)                                                     \
    do                                                                               \
    {                                                                                \
        auto &analysisLogger = ::Analysis::Log::GetInstance();                       \
        if (analysisLogger.ShouldLog(::Analysis::LogLevel::level))                   \
        {                                                                            \
            analysisLogger.LogMsg(::Analysis::Format(__VA_ARGS__), "[" #level "]",   \
                                  ::Analysis::Log::GetFileName(__FILE__), __LINE__); \
        }                                                                            \
    } while (0)

#define DEBUG(...) ANALYSIS_LOG(DEBUG, __VA_ARGS__)
#define INFO(...) ANALYSIS_LOG(INFO, __VA_ARGS__)
#define WARN(...) ANALYSIS_LOG(WARN, __VA_ARGS__)
#define ERROR(...) ANALYSIS_LOG(ERROR, __VA_ARGS__)

#define PRINT_INFO(format, ...)                                                                           \
    do                                                                                                    \
    {                                                                                                     \
        Log::GetInstance().PrintMsg(Format(format, ##__VA_ARGS__), "[INFO]", Log::GetFileName(__FILE__)); \
    } while (0)

#define PRINT_WARN(format, ...)                                                                           \
    do                                                                                                    \
    {                                                                                                     \
        Log::GetInstance().PrintMsg(Format(format, ##__VA_ARGS__), "[WARN]", Log::GetFileName(__FILE__)); \
    } while (0)

#define PRINT_ERROR(format, ...)                                                                           \
    do                                                                                                     \
    {                                                                                                      \
        Log::GetInstance().PrintMsg(Format(format, ##__VA_ARGS__), "[ERROR]", Log::GetFileName(__FILE__)); \
    } while (0)

// 该类主要用于日志处理
class Log : public Utils::Singleton<Log>
{
   public:
    void LogMsg(const std::string &message, const std::string &level, const std::string &fileName,
                const uint32_t &line);
    void PrintMsg(const std::string &message, const std::string &level, const std::string &fileName) const;
    int Init(const std::string &logDir);
    // 注入异步落盘实现后，LogMsg 只拼行并转交，不再自己写文件；传 nullptr 恢复同步写。
    void SetSink(LogSink *sink);
    // 排空 sink 中已提交的内容；无 sink 时为同步写，无需处理。
    void Flush();
    // Init 成功后返回当前日志文件路径；Init 未调用或失败时返回空。
    // 返回拷贝值，避免暴露内部可变状态的引用（与 Init 的并发写隔离）。
    std::string GetLogFilePath()
    {
        std::lock_guard<std::mutex> lock(logMutex_);
        return logFilePath_;
    }
    bool ShouldLog(LogLevel level) const { return level >= level_.load(std::memory_order_relaxed); }
    static std::string GetTime();
    static std::string GetFileName(const std::string &path);

   private:
    Utils::FileWriter logWriter_;
    std::mutex logMutex_;
    std::atomic<LogLevel> level_{LogLevel::INFO};
    std::atomic<LogSink *> sink_{nullptr};
    std::string logFilePath_;
    pid_t pid_ = getpid();
};  // class Log

template <class T>
std::string ToString(const T &val)
{
    std::ostringstream oss;
    oss << val;
    return oss.str();
}

template <class... Args>
std::string Format(const std::string &fmt, const Args &...args)
{
    if (sizeof...(args) == 0)
    {
        return fmt;
    }
    const std::vector<std::string> vs = {ToString(args)...};
    std::ostringstream res;
    size_t argIdx = 0;
    size_t idx = 0;
    while (idx < fmt.size())
    {
        if (fmt[idx] != '%')
        {  // 当前字符不是'%'时，直接输出
            res << fmt[idx];
        }
        else if (idx + 1 < fmt.size() && fmt[idx + 1] == '%')
        {  // 连续的两个"%%"时，输出'%'
            ++idx;
            res << fmt[idx];
        }
        else if (argIdx < vs.size())
        {  // 单独的%时，替换参数
            res << vs[argIdx];
            ++argIdx;
        }
        ++idx;
    }
    return res.str();
}
}  // namespace Analysis

#endif  // ANALYSIS_DFX_LOG_H
