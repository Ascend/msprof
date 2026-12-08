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

#include "analysis/csrc/domain/services/parser/host/system/os_runtime_statistic_parser.h"

#include <cctype>
#include <chrono>
#include <sstream>
#include <unordered_set>

#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/dfx/log.h"
#include "analysis/csrc/infrastructure/utils/file.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Domain
{
namespace Host
{
namespace System
{
using namespace Analysis::Utils;
using namespace Analysis::Domain::Environment;
namespace
{
const std::string DATA_DIR = "data";
// Collected slices may be archived next to the raw text, the archive must not be parsed as slice text.
const std::string ZIP_SUFFIX = ".zip";
const std::string PTHREAD_ONCE = "pthread_once";
const std::string PTHREAD_LINE_HEAD = "[pid";
const std::string ARROW = "->";
const double SEC_TO_US = 1000000.0;
const double USTONS = 1000.0;
// syscall times and durations are in ms, pthread ones in seconds
const double MS_TO_US = 1000.0;
const double MS_TO_NS = 1000000.0;
const double NS_TIME_RATE = 1000000000.0;
const size_t PTHREAD_MIN_FIELD_NUM = 5;
const size_t PTHREAD_TID_INDEX = 1;
const size_t PTHREAD_TIME_INDEX = 2;
const size_t PTHREAD_EXE_INDEX = 3;
const size_t PTHREAD_API_INDEX = 4;

// Syscall names are matched by substring. Keep the list in sync with
// StrConstant.API_FUNC_NAME_FILTER, whose entries are literal names without regex syntax.
const std::unordered_set<std::string> API_NAME_FILTER = {
    "accept",
    "accept4",
    "acct",
    "alarm",
    "arch_prctl",
    "bind",
    "bpf",
    "brk",
    "chroot",
    "clock_nanosleep",
    "connect",
    "copy_file_range",
    "creat",
    "creat64",
    "dup",
    "dup2",
    "dup3",
    "epoll_ctl",
    "epoll_pwait",
    "epoll_wait",
    "fallocate",
    "fallocate64",
    "fcntl",
    "fdatasync",
    "flock",
    "fork",
    "fsync",
    "ftruncate",
    "futex",
    "ioctl",
    "ioperm",
    "iopl",
    "kill",
    "killpg",
    "listen",
    "membarrier",
    "mlock",
    "mlock2",
    "mlockall",
    "mmap",
    "mmap64",
    "mount",
    "move_pages",
    "mprotect",
    "mq_notify",
    "mq_open",
    "mq_receive",
    "mq_send",
    "mq_timedreceive",
    "mq_timedsend",
    "mremap",
    "msgctl",
    "msgget",
    "msgrcv",
    "msgsnd",
    "msync",
    "munmap",
    "nanosleep",
    "nfsservctl",
    "open",
    "open64",
    "openat",
    "openat64",
    "pause",
    "pipe",
    "pipe2",
    "pivot_root",
    "poll",
    "ppoll",
    "prctl",
    "pread",
    "pread64",
    "preadv",
    "preadv2",
    "preadv64",
    "process_vm_readv",
    "process_vm_writev",
    "pselect6",
    "ptrace",
    "pwrite",
    "pwrite64",
    "pwritev",
    "pwritev2",
    "pwritev64",
    "read",
    "readv",
    "reboot",
    "recv",
    "recvfrom",
    "recvmmsg",
    "recvmsg",
    "rt_sigaction",
    "rt_sigqueueinfo",
    "rt_sigsuspend",
    "rt_sigtimedwait",
    "sched_yield",
    "seccomp",
    "select",
    "semctl",
    "semget",
    "semop",
    "semtimedop",
    "send",
    "sendfile",
    "sendfile64",
    "sendmmsg",
    "sendmsg",
    "sendto",
    "shmat",
    "shmctl",
    "shmdt",
    "shmget",
    "shutdown",
    "sigaction",
    "sigsuspend",
    "sigtimedwait",
    "socket",
    "socketpair",
    "splice",
    "swapoff",
    "swapon",
    "sync",
    "sync_file_range",
    "syncfs",
    "tee",
    "tgkill",
    "tgsigqueueinfo",
    "tkill",
    "truncate",
    "umount2",
    "unshare",
    "uselib",
    "vfork",
    "vhangup",
    "vmsplice",
    "wait",
    "wait3",
    "wait4",
    "waitid",
    "waitpid",
    "write",
    "writev",
    "_sysctl",
};

std::vector<std::string> SplitWhitespace(const std::string &text)
{
    std::vector<std::string> fields;
    std::istringstream stream(text);
    std::string field;
    while (stream >> field)
    {
        fields.emplace_back(field);
    }
    return fields;
}

// Split the text before every whitespace followed by '('
std::vector<std::string> SplitBeforeOpenParen(const std::string &text)
{
    std::vector<std::string> parts;
    std::string::size_type begin = 0;
    for (std::string::size_type i = 0; i + 1 < text.size(); ++i)
    {
        if (std::isspace(static_cast<unsigned char>(text[i])) != 0 && text[i + 1] == '(')
        {
            parts.emplace_back(text.substr(begin, i - begin));
            begin = i + 2;
            ++i;
        }
    }
    parts.emplace_back(text.substr(begin));
    return parts;
}

// Match a leading decimal number (\d+\.\d+) only
bool MatchLeadingDecimal(const std::string &text, double &value)
{
    std::string::size_type pos = 0;
    while (pos < text.size() && std::isdigit(static_cast<unsigned char>(text[pos])) != 0)
    {
        ++pos;
    }
    if (pos == 0 || pos >= text.size() || text[pos] != '.')
    {
        return false;
    }
    const std::string::size_type intEnd = pos++;
    while (pos < text.size() && std::isdigit(static_cast<unsigned char>(text[pos])) != 0)
    {
        ++pos;
    }
    if (pos == intEnd + 1)
    {
        return false;
    }
    return StrToDouble(value, text.substr(0, pos)) == ANALYSIS_OK;
}

bool IsSyscallName(const std::string &name)
{
    for (const auto &filter : API_NAME_FILTER)
    {
        if (name.find(filter) != std::string::npos)
        {
            return true;
        }
    }
    return false;
}

std::string SubBefore(const std::string &text, char separator)
{
    const auto pos = text.find(separator);
    return pos == std::string::npos ? text : text.substr(0, pos);
}

}  // namespace

OsRuntimeStatisticParser::OsRuntimeStatisticParser(const std::string &profPath)
    : BaseParser(File::PathJoin({profPath, DATA_DIR}), "OsRuntimeStatisticParser"), profPath_(profPath)
{
    files_ = File::GetOriginDataBySliceNum(path_, filePrefix_, {"done", "complete", ZIP_SUFFIX});
    // Start from an empty producer so ParseData can reach ProduceData; every file gets its own
    // producer in the loop below.
    MAKE_SHARED_NO_OPERATION(chunkProducer_, ChunkGenerator, 0, path_, std::vector<std::string>(), ChunkMode::TEXT);
}

template <>
std::vector<std::shared_ptr<HostRuntimeApiRaw>> OsRuntimeStatisticParser::GetData()
{
    return apiData_;
}

void OsRuntimeStatisticParser::LoadContext()
{
    // Reuse the shared context: the pid comes from info.json and the collection start on the
    // monotonic clock from start_info.
    const std::string profPath = File::ParentPath(profPath_);
    pid_ = Context::GetInstance().GetPidFromInfoJson(Analysis::Common::HOST_ID, profPath);
    Utils::ProfTimeRecord record;
    if (!Context::GetInstance().GetProfTimeRecordInfo(record, profPath, Analysis::Common::HOST_ID))
    {
        WARN("Os runtime statistic parser can not get the collection start time, perf gap time is 0.");
        return;
    }
    collectionRawTimeNs_ = static_cast<double>(record.baseTimeNs);
    // Collected duration, used to drop calls truncated by the collection end.
    if (record.startTimeNs != UINT64_MAX && record.endTimeNs > record.startTimeNs)
    {
        collectionDurationSec_ = static_cast<double>(record.endTimeNs - record.startTimeNs) / NS_TIME_RATE;
    }
}

void OsRuntimeStatisticParser::UpdateGapTime(double startTimeUs, bool isPthread)
{
    bool &inited = isPthread ? pthreadGapInited_ : perfGapInited_;
    double &gapTimeUs = isPthread ? pthreadGapUs_ : perfGapUs_;
    if (inited || collectionRawTimeNs_ < 0)
    {
        return;
    }
    gapTimeUs = startTimeUs - collectionRawTimeNs_ / USTONS;
    inited = true;
}

void OsRuntimeStatisticParser::AppendRecord(const std::string &comm, uint64_t tid, const std::string &apiName,
                                            double startTimeNs, double durationNs, double endTimeNs,
                                            double transStartNs, double transEndNs)
{
    std::shared_ptr<HostRuntimeApiRaw> record;
    MAKE_SHARED0_RETURN_VOID(record, HostRuntimeApiRaw);
    record->comm = comm;
    record->pid = pid_;
    record->tid = tid;
    record->name = apiName;
    record->startTime = startTimeNs;
    record->duration = durationNs;
    record->endTime = endTimeNs;
    record->transStart = transStartNs;
    record->transEnd = transEndNs;
    apiData_.emplace_back(record);
}

void OsRuntimeStatisticParser::ParseSyscallLine(const std::string &line)
{
    const std::string text = Trim(line);
    if (text.empty())
    {
        return;
    }
    const auto parts = Split(text, ":");
    if (parts.size() < 2)
    {
        return;
    }
    const auto timeInfo = SplitBeforeOpenParen(parts[0]);
    if (timeInfo.size() != 2)
    {
        return;
    }
    double startValue = 0.0;
    double durationValue = 0.0;
    if (!MatchLeadingDecimal(Trim(timeInfo[0]), startValue) || !MatchLeadingDecimal(Trim(timeInfo[1]), durationValue))
    {
        return;
    }
    const double startUs = startValue * MS_TO_US;
    UpdateGapTime(startUs, false);

    std::string comm;
    std::string apiName;
    uint64_t tid = pid_;
    const auto commandApi = SplitWhitespace(Trim(parts[1]));
    const auto slashPos = parts[1].find('/');
    const auto parenPos = parts[1].find('(');
    if (slashPos != std::string::npos && (parenPos == std::string::npos || slashPos < parenPos))
    {
        // Arguments may contain blanks, the name sits at the head of the second token either way.
        if (commandApi.size() >= 2)
        {
            comm = SubBefore(commandApi[0], '/');
            // Take the text between the first '/' and the next one
            const auto slash = commandApi[0].find('/');
            if (slash != std::string::npos)
            {
                const auto tidBegin = slash + 1;
                const auto tidEnd = commandApi[0].find('/', tidBegin);
                const auto tidToken = commandApi[0].substr(tidBegin, tidEnd - tidBegin);
                StrToU64(tid, tidToken);
            }
            apiName = SubBefore(commandApi[1], '(');
        }
    }
    else
    {
        comm = "*";
        tid = pid_;
        apiName = commandApi.empty() ? "NA" : SubBefore(commandApi[0], '(');
    }
    if (!IsSyscallName(apiName))
    {
        return;
    }
    const double realStartUs = startUs - perfGapUs_;
    const double tranDurationUs = durationValue * MS_TO_US;
    const double realEndUs = realStartUs + tranDurationUs;
    const double endValue = startValue + durationValue;
    // A call that has not ended yet (end time later than now) is not saved
    const bool durationKnown = collectionDurationSec_ >= 0.0 && collectionRawTimeNs_ >= 0.0;
    const double elapsedSec = (realEndUs - collectionRawTimeNs_ / USTONS) / SEC_TO_US;
    if (durationKnown && elapsedSec > collectionDurationSec_)
    {
        return;
    }
    AppendRecord(comm, tid, apiName, startValue * MS_TO_NS, tranDurationUs * USTONS, endValue * MS_TO_NS,
                 realStartUs * USTONS, realEndUs * USTONS);
}

void OsRuntimeStatisticParser::ParsePthreadLine(const std::string &line)
{
    const auto fields = SplitWhitespace(Trim(line));
    if (fields.size() < PTHREAD_MIN_FIELD_NUM)
    {
        return;
    }
    const std::string &last = fields.back();
    // A duration is accepted only when the last token ends with '>'; the brackets are stripped
    if (last.empty() || last.back() != '>')
    {
        return;
    }
    std::string::size_type begin = 0;
    while (begin < last.size() && last[begin] == '<')
    {
        ++begin;
    }
    std::string::size_type end = last.size();
    while (end > begin && last[end - 1] == '>')
    {
        --end;
    }
    double durationSec = 0.0;
    if (!MatchLeadingDecimal(last.substr(begin, end - begin), durationSec))
    {
        return;
    }
    double startSec = 0.0;
    if (StrToDouble(startSec, fields[PTHREAD_TIME_INDEX]) != ANALYSIS_OK)
    {
        return;
    }
    std::string tidToken = fields[PTHREAD_TID_INDEX];
    if (!tidToken.empty() && tidToken.back() == ']')
    {
        tidToken.pop_back();
    }
    uint64_t tid = 0;
    if (StrToU64(tid, tidToken) != ANALYSIS_OK)
    {
        return;
    }
    double startUs = startSec * SEC_TO_US;
    UpdateGapTime(startUs, true);
    startUs -= pthreadGapUs_;
    std::string apiName = fields[PTHREAD_API_INDEX];
    const auto arrowPos = fields[PTHREAD_EXE_INDEX].find(ARROW);
    if (arrowPos != std::string::npos)
    {
        apiName = fields[PTHREAD_EXE_INDEX].substr(arrowPos + ARROW.size());
        apiName = SubBefore(apiName, '(');
    }
    if (apiName == PTHREAD_ONCE)
    {
        return;
    }
    const double endUs = startUs + durationSec * SEC_TO_US;
    AppendRecord("", tid, apiName, 0.0, durationSec * NS_TIME_RATE, 0.0, startUs * USTONS, endUs * USTONS);
}

int OsRuntimeStatisticParser::ProduceData()
{
    LoadContext();
    // The time axis offsets are shared by all slices; one producer per file
    for (const auto &file : files_)
    {
        MAKE_SHARED_RETURN_VALUE(chunkProducer_, ChunkGenerator, ANALYSIS_ERROR, 0, file, filePrefix_, ChunkMode::TEXT);
        if (chunkProducer_->ReadChunk() != ANALYSIS_OK)
        {
            ERROR("%: Read chunk failed: %.", parserName_, file);
            return ANALYSIS_ERROR;
        }
        ParseCurrentFile();
    }
    INFO("Os runtime statistic parser parsed % records.", apiData_.size());
    return ANALYSIS_OK;
}

void OsRuntimeStatisticParser::ParseCurrentFile()
{
    Reserve(apiData_, apiData_.size() + chunkProducer_->Size());
    while (!chunkProducer_->Empty())
    {
        std::unique_ptr<char[]> chunk(chunkProducer_->Pop());
        if (chunk == nullptr)
        {
            ERROR("%: Pop chunk failed.", parserName_);
            return;
        }
        std::string line(chunk.get());
        if (!line.empty() && line.back() == '\r')
        {
            line.pop_back();
        }
        const std::string trimmed = Trim(line);
        if (trimmed.compare(0, PTHREAD_LINE_HEAD.size(), PTHREAD_LINE_HEAD) == 0)
        {
            ParsePthreadLine(trimmed);
        }
        else
        {
            ParseSyscallLine(trimmed);
        }
    }
}
}  // namespace System
}  // namespace Host
}  // namespace Domain
}  // namespace Analysis
