/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

/**
 * 对应文档 docs/zh/aclgraph/AclGraph介绍.md §2.1 的 4 步生命周期：
 *   1. aclmdlRICaptureBegin  —— 在主流上开始捕获
 *   2. HcclAllReduce         —— 通信任务被记录，不立即执行
 *   3. aclmdlRICaptureEnd    —— 结束捕获，产出 aclmdlRI
 *   4. aclmdlRIExecuteAsync  —— 整体重放（可多次）
 *
 * 运行前提：CANN >= 8.5（通信 kernel 下发 stream 能进入 model_ri）；多卡环境通过 MPI 拉起。
 * 编译示例（链接 hccl / acl / mpi）：
 *   mpic++ -std=c++14 allreduce_aclgraph_demo.cpp -lhccl -lacl -lmpi -o allreduce_aclgraph_demo
 * 运行示例：
 *   mpirun -n 2 ./allreduce_aclgraph_demo
 */

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include <hccl/hccl.h>
#include <hccl/hccl_types.h>
#include <mpi.h>

#define ACLCHECK(ret)                                                                          \
    do {                                                                                       \
        if ((ret) != ACL_SUCCESS) {                                                            \
            printf("[ACL ERROR] %s:%d retcode=%d\n", __FILE__, __LINE__, (ret));               \
            return ret;                                                                        \
        }                                                                                      \
    } while (0)

#define HCCLCHECK(ret)                                                                         \
    do {                                                                                       \
        if ((ret) != HCCL_SUCCESS) {                                                           \
            printf("[HCCL ERROR] %s:%d retcode=%d\n", __FILE__, __LINE__, (ret));              \
            return ret;                                                                        \
        }                                                                                      \
    } while (0)

// 重放次数：捕获一次、重放多次，把 Host 调度开销摊销到一次 capture。
static constexpr int32_t REPLAY_TIMES = 4;

int main(int argc, char *argv[])
{
    // ===== 0. MPI + ACL + HCCL 初始化（与 examples/01_communicators 同一套路）=====
    MPI_Init(&argc, &argv);
    int procSize = 0;
    int procRank = 0;
    MPI_Comm_size(MPI_COMM_WORLD, &procSize);
    MPI_Comm_rank(MPI_COMM_WORLD, &procRank);
    const uint32_t devId = static_cast<uint32_t>(procRank);
    const uint32_t devCount = static_cast<uint32_t>(procSize);

    ACLCHECK(aclInit(nullptr));
    ACLCHECK(aclrtSetDevice(static_cast<int32_t>(devId)));

    // rank0 生成 rootInfo 并广播给通信域内其余 rank。
    HcclRootInfo rootInfo{};
    const uint32_t rootRank = 0;
    if (devId == rootRank) {
        HCCLCHECK(HcclGetRootInfo(&rootInfo));
    }
    MPI_Bcast(&rootInfo, HCCL_ROOT_INFO_BYTES, MPI_CHAR, rootRank, MPI_COMM_WORLD);
    MPI_Barrier(MPI_COMM_WORLD);

    HcclCommConfig config;
    HcclCommConfigInit(&config);
    config.hcclDeterministic = 1;  // 开启确定性归约，便于多卡结果比对
    HcclComm hcclComm = nullptr;
    HCCLCHECK(HcclCommInitRootInfoConfig(devCount, &rootInfo, devId, &config, &hcclComm));

    // ===== 1. 捕获前准备：内存分配 + 数据初始化 + H2D 拷贝 =====
    //    关键约束（§2.3 约束 3）：capture 期间 aclrtMemcpy / aclrtMemset 在 GLOBAL 模式下非法，
    //    因此所有同步内存操作必须在 CaptureBegin 之前完成。
    const uint64_t count = devCount;  // 每个 rank 输入 1 个 float，count = 卡数
    const size_t mallocSize = count * sizeof(float);

    void *sendBuf = nullptr;
    void *recvBuf = nullptr;
    ACLCHECK(aclrtMalloc(&sendBuf, mallocSize, ACL_MEM_MALLOC_HUGE_ONLY));
    ACLCHECK(aclrtMalloc(&recvBuf, mallocSize, ACL_MEM_MALLOC_HUGE_ONLY));

    void *hostBuf = nullptr;
    ACLCHECK(aclrtMallocHost(&hostBuf, mallocSize));
    auto *tmpHost = static_cast<float *>(hostBuf);
    for (uint64_t i = 0; i < count; ++i) {
        tmpHost[i] = static_cast<float>(devId);  // rank k 的输入全为 k
    }
    ACLCHECK(aclrtMemcpy(sendBuf, mallocSize, hostBuf, mallocSize, ACL_MEMCPY_HOST_TO_DEVICE));

    // 主流：capture 必须在同一个非默认 stream 上 Begin/End（§2.3 约束 1）。
    aclrtStream stream;
    ACLCHECK(aclrtCreateStream(&stream));

    // ===== 2. 捕获：Begin → HcclAllReduce → End =====
    //    捕获期间 HCCL 会自动把"通信主 stream / 通信 kernel 下发 stream"纳入 model_ri（§5.3），
    //    用户只需在主流上提交 HcclAllReduce，无需关心内部多 stream 拓扑。
    aclmdlRI modelRI = nullptr;
    ACLCHECK(aclmdlRICaptureBegin(stream, ACL_MODEL_RI_CAPTURE_MODE_GLOBAL));
    HCCLCHECK(HcclAllReduce(sendBuf, recvBuf, count, HCCL_DATA_TYPE_FP32, HCCL_REDUCE_SUM,
                            hcclComm, stream));
    ACLCHECK(aclmdlRICaptureEnd(stream, &modelRI));
    // CaptureEnd 内部完成 aclmdlRIBuildModel，modelRI 已是可执行图对象。

    // ===== 3. 重放：一次 capture，多次 1-syscall replay =====
    //    注意：被捕获的 sendBuf/recvBuf 地址已固化进图，每次 replay 操作同一块显存。
    //    如需逐次更换输入，走 §3 的任务更新（TaskUpdate）或重新捕获，本 demo 不展开。
    for (int32_t i = 0; i < REPLAY_TIMES; ++i) {
        ACLCHECK(aclmdlRIExecuteAsync(modelRI, stream));
        ACLCHECK(aclrtSynchronizeStream(stream));
    }

    // ===== 4. 取回结果并打印 =====
    //    期望：每张卡 recvBuf = sum(0..devCount-1) = devCount*(devCount-1)/2。
    void *resultBuf = nullptr;
    ACLCHECK(aclrtMallocHost(&resultBuf, mallocSize));
    ACLCHECK(aclrtMemcpy(resultBuf, mallocSize, recvBuf, mallocSize, ACL_MEMCPY_DEVICE_TO_HOST));
    auto *tmpRes = static_cast<float *>(resultBuf);
    printf("[rank %u] AllReduce(sum) replayed %d times, recvBuf = [", devId, REPLAY_TIMES);
    for (uint64_t i = 0; i < count; ++i) {
        printf(" %.0f", tmpRes[i]);
    }
    printf(" ]\n");

    // ===== 5. 释放（顺序约束见 §2.4）=====
    //    先销毁图对象 → 再销毁通信域 → 最后释放设备资源。
    //    颠倒会因通信域 work 元数据指向已释放 buffer 导致 use-after-free。
    ACLCHECK(aclmdlRIDestroy(modelRI));
    ACLCHECK(aclrtFreeHost(resultBuf));
    ACLCHECK(aclrtFree(sendBuf));
    ACLCHECK(aclrtFree(recvBuf));
    ACLCHECK(aclrtFreeHost(hostBuf));
    ACLCHECK(aclrtDestroyStream(stream));
    HCCLCHECK(HcclCommDestroy(hcclComm));
    ACLCHECK(aclrtResetDevice(static_cast<int32_t>(devId)));
    ACLCHECK(aclFinalize());
    MPI_Finalize();
    return 0;
}

