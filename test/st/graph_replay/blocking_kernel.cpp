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

#include "kernel_operator.h"

using namespace AscendC;

constexpr int32_t TOTAL_LENGTH = 8 * 2048;
constexpr int32_t USE_CORE_NUM = 8;
constexpr int32_t BLOCK_LENGTH = TOTAL_LENGTH / USE_CORE_NUM;
constexpr int32_t TILE_NUM = 8;
constexpr int32_t BUFFER_NUM = 2;
constexpr int32_t TILE_LENGTH = BLOCK_LENGTH / TILE_NUM;

class KernelBlocking
{
public:

    __aicore__ inline void Init(GM_ADDR x, GM_ADDR y, GM_ADDR z, GM_ADDR loop)
    {
        xGm.SetGlobalBuffer((__gm__ half *)x + BLOCK_LENGTH * GetBlockIdx(), BLOCK_LENGTH);
        yGm.SetGlobalBuffer((__gm__ half *)y + BLOCK_LENGTH * GetBlockIdx(), BLOCK_LENGTH);
        zGm.SetGlobalBuffer((__gm__ half *)z + BLOCK_LENGTH * GetBlockIdx(), BLOCK_LENGTH);
        loopGm.SetGlobalBuffer((__gm__ uint64_t *)loop, 1);
        pipe.InitBuffer(inQueueX, BUFFER_NUM, TILE_LENGTH * sizeof(half));
        pipe.InitBuffer(inQueueY, BUFFER_NUM, TILE_LENGTH * sizeof(half));
        pipe.InitBuffer(outQueueZ, BUFFER_NUM, TILE_LENGTH * sizeof(half));
    }

    __aicore__ inline void Process()
    {
        const uint64_t loopSpin = loopGm.GetValue(0);
        for (int32_t t = 0; t < TILE_NUM; t++)
        {
            LocalTensor<half> xT = inQueueX.AllocTensor<half>();
            LocalTensor<half> yT = inQueueY.AllocTensor<half>();
            DataCopy(xT, xGm[t * TILE_LENGTH], TILE_LENGTH);
            DataCopy(yT, yGm[t * TILE_LENGTH], TILE_LENGTH);
            inQueueX.EnQue(xT);
            inQueueY.EnQue(yT);

            xT = inQueueX.DeQue<half>();
            yT = inQueueY.DeQue<half>();
            LocalTensor<half> zT = outQueueZ.AllocTensor<half>();
            if (t == 0)
            {
                for (uint64_t i = 0; i < loopSpin; i++)
                {
                    Add(zT, xT, yT, TILE_LENGTH);
                }
            }
            Add(zT, xT, yT, TILE_LENGTH);
            outQueueZ.EnQue(zT);
            inQueueX.FreeTensor(xT);
            inQueueY.FreeTensor(yT);

            zT = outQueueZ.DeQue<half>();
            DataCopy(zGm[t * TILE_LENGTH], zT, TILE_LENGTH);
            outQueueZ.FreeTensor(zT);
        }
    }

private:
    TPipe pipe;
    TQue<QuePosition::VECIN, BUFFER_NUM> inQueueX;
    TQue<QuePosition::VECIN, BUFFER_NUM> inQueueY;
    TQue<QuePosition::VECOUT, BUFFER_NUM> outQueueZ;
    GlobalTensor<half> xGm;
    GlobalTensor<half> yGm;
    GlobalTensor<half> zGm;
    GlobalTensor<uint64_t> loopGm;
};

extern "C" __global__ __aicore__ void blocking_kernel(GM_ADDR x, GM_ADDR y, GM_ADDR z, GM_ADDR loop)
{
    KernelBlocking op;
    op.Init(x, y, z, loop);
    op.Process();
}
