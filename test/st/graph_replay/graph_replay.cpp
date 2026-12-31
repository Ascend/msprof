// -------------------------------------------------------------------------
// Copyright (c) 2026 Huawei Technologies Co., Ltd.
// This file is part of the MindStudio project.
//
// MindStudio is licensed under Mulan PSL v2.
// You can use this software according to the terms and conditions of the Mulan PSL v2.
// You may obtain a copy of Mulan PSL v2 at:
//
//    http://license.coscl.org.cn/MulanPSL2
//
// THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
// EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
// MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
// See the Mulan PSL v2 for more details.
// -------------------------------------------------------------------------

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <poll.h>
#include <unistd.h>
#include <string>
#include <vector>

#include "acl/acl.h"
#include "acl/acl_rt.h"

namespace
{

constexpr uint32_t kBlockDim = 8U;
constexpr uint32_t kElementCount = 8U * 2048U;
constexpr size_t kBufferSize = kElementCount * sizeof(uint16_t);
constexpr uint64_t kLoopSpin = 1000000ULL;

struct KernelArgs
{
    void *x;
    void *y;
    void *z;
    void *loop;
};

int Check(const aclError ret, const char* const expr, const int line)
{
    if (ret == ACL_SUCCESS)
    {
        return 0;
    }
    std::fprintf(stderr, "ACL failure: line=%d expr=%s ret=%d\n", line, expr, static_cast<int>(ret));
    return -1;
}

#define CHECK_ACL(expr)                            \
    do {                                           \
        if (Check((expr), #expr, __LINE__) != 0) { \
            return 1;                              \
        }                                          \
    } while (0)

int Replay(const std::vector<aclmdlRI> &models, const std::vector<aclrtStream> &streams)
{
    for (size_t i = 0; i < models.size(); ++i)
    {
        CHECK_ACL(aclmdlRIExecuteAsync(models[i], streams[i]));
    }
    for (aclrtStream stream : streams)
    {
        CHECK_ACL(aclrtSynchronizeStream(stream));
    }
    return 0;
}

bool Signal(const std::string &name, size_t count)
{
    std::ofstream output(name);
    return static_cast<bool>(output << count << std::endl);
}
class ReplayWorker
{
public:
    ReplayWorker() = default;
    ReplayWorker(const ReplayWorker &) = delete;
    ReplayWorker &operator=(const ReplayWorker &) = delete;
    ~ReplayWorker();
    int Run(const std::string &kernelPath, bool post);

private:
    // ASCEND_RT_VISIBLE_DEVICES maps the leased card to logical device 0.
    const int deviceId = 0;
    bool initialized = false;
    bool deviceSet = false;
    aclrtBinHandle binHandle = nullptr;
    aclrtFuncHandle funcHandle = nullptr;
    void *xDevice = nullptr;
    void *yDevice = nullptr;
    void *zDevice = nullptr;
    void *loopDevice = nullptr;
    void *argsDevice = nullptr;
    std::vector<aclrtStream> streams;
    std::vector<aclmdlRI> models;
};

int ReplayWorker::Run(const std::string &kernelPath, bool post)
{
    const uint32_t graphCount = post ? 24U : 1U;
    streams.resize(graphCount, nullptr);
    models.resize(graphCount, nullptr);
    CHECK_ACL(aclInit(nullptr));
    initialized = true;
    CHECK_ACL(aclrtSetDevice(deviceId));
    deviceSet = true;
    CHECK_ACL(aclrtBinaryLoadFromFile(kernelPath.c_str(), nullptr, &binHandle));
    CHECK_ACL(aclrtBinaryGetFunction(binHandle, "blocking_kernel", &funcHandle));
    CHECK_ACL(aclrtMalloc(&xDevice, kBufferSize, ACL_MEM_MALLOC_HUGE_FIRST));
    CHECK_ACL(aclrtMalloc(&yDevice, kBufferSize, ACL_MEM_MALLOC_HUGE_FIRST));
    CHECK_ACL(aclrtMalloc(&zDevice, kBufferSize, ACL_MEM_MALLOC_HUGE_FIRST));
    CHECK_ACL(aclrtMalloc(&loopDevice, sizeof(kLoopSpin), ACL_MEM_MALLOC_HUGE_FIRST));
    CHECK_ACL(aclrtMalloc(&argsDevice, sizeof(KernelArgs), ACL_MEM_MALLOC_HUGE_FIRST));

    std::vector<uint16_t> xHost(kElementCount, 0x3C00U);
    std::vector<uint16_t> yHost(kElementCount, 0x4000U);
    CHECK_ACL(aclrtMemcpy(xDevice, kBufferSize, xHost.data(), kBufferSize, ACL_MEMCPY_HOST_TO_DEVICE));
    CHECK_ACL(aclrtMemcpy(yDevice, kBufferSize, yHost.data(), kBufferSize, ACL_MEMCPY_HOST_TO_DEVICE));
    CHECK_ACL(aclrtMemcpy(loopDevice, sizeof(kLoopSpin), &kLoopSpin, sizeof(kLoopSpin), ACL_MEMCPY_HOST_TO_DEVICE));
    const KernelArgs args{xDevice, yDevice, zDevice, loopDevice};
    CHECK_ACL(aclrtMemcpy(argsDevice, sizeof(args), &args, sizeof(args), ACL_MEMCPY_HOST_TO_DEVICE));

    for (uint32_t i = 0U; i < graphCount; ++i)
    {
        CHECK_ACL(aclrtCreateStream(&streams[i]));
        CHECK_ACL(aclmdlRICaptureBegin(streams[i], ACL_MODEL_RI_CAPTURE_MODE_GLOBAL));
        CHECK_ACL(aclrtLaunchKernel(funcHandle, kBlockDim, argsDevice, sizeof(args), streams[i]));
        CHECK_ACL(aclmdlRICaptureEnd(streams[i], &models[i]));
    }

    // Bind the queues before msprof attaches only in the post-replay case.
    if (post && Replay(models, streams) != 0)
    {
        return 1;
    }
    if (!Signal("ready", graphCount))
    {
        return 1;
    }
    const uint32_t rounds = post ? 1U : 2U;
    for (uint32_t round = 1; round <= rounds; ++round)
    {
        uint32_t batches = 0;
        if (!(std::cin >> batches) || batches == 0)
        {
            return 1;
        }
        for (uint32_t i = 0; i < batches; ++i)
        {
            if (Replay(models, streams) != 0)
            {
                return 1;
            }
        }
        if (post)
        {
            pollfd input{STDIN_FILENO, POLLIN, 0};
            int status = 0;
            while ((status = poll(&input, 1, 0)) == 0)
            {
                if (Replay(models, streams) != 0)
                {
                    return 1;
                }
                ++batches;
            }
            if (status < 0)
            {
                return 1;
            }
        }
        if (!Signal("done" + std::to_string(round), batches * graphCount))
        {
            return 1;
        }
    }
    // Keep the same graphs alive until the last profiler session has stopped.
    std::string command;
    if (!(std::cin >> command) || command != "quit")
    {
        return 1;
    }
    return 0;
}

ReplayWorker::~ReplayWorker()
{
    for (aclmdlRI model : models)
    {
        if (model != nullptr)
        {
            (void)aclmdlRIDestroy(model);
        }
    }
    for (aclrtStream stream : streams)
    {
        if (stream != nullptr)
        {
            (void)aclrtDestroyStream(stream);
        }
    }
    for (void *buffer : {argsDevice, loopDevice, zDevice, yDevice, xDevice})
    {
        if (buffer != nullptr)
        {
            (void)aclrtFree(buffer);
        }
    }
    if (binHandle != nullptr)
    {
        (void)aclrtBinaryUnLoad(binHandle);
    }
    if (deviceSet)
    {
        (void)aclrtResetDevice(deviceId);
    }
    if (initialized)
    {
        (void)aclFinalize();
    }
}
}  // namespace

int main(int argc, char **argv)
{
    if (argc != 3)
    {
        return 2;
    }
    const std::string mode = argv[2];
    if (mode != "repeat" && mode != "post")
    {
        return 2;
    }
    ReplayWorker worker;
    return worker.Run(argv[1], mode == "post");
}
