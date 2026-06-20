/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <unistd.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <sys/wait.h>
#include <sys/shm.h>
#include <errno.h>
#include <string.h>
/* ★dev_ready_barrier: 取 SHM_KEY/h2d_info_t/MAX_DEV_ID 写 deviceReady。
 * 须先 include ascend_hal.h (镜像 ascend_hal_common.c:25-26): ascend_hal_stub.h 内
 * struct hdc_msg_head 成员 `struct drvHdcMsg msg;` 依赖 ascend_hal.h 完整类型定义,
 * 且 pid_t/bool 亦由其间接提供; 单独 include 桩头会 incomplete type (ibv 桩 probe 实测同)。
 * hccp_stub 编译含 -I.../include/driver, ascend_hal.h 可解析。 */
#include "ascend_hal.h"
#include "ascend_hal_stub.h"

typedef enum {
    TSD_HCCP = 0,    /**< HCCP*/
    TSD_COMPUTE, /**< Compute_process*/
    TSD_CUSTOM_COMPUTE, /**< Custom Compute_process*/
    TSD_QS,
    TSD_WAITTYPE_MAX /**< Max*/
} TsdWaitType;

int32_t SendStartUpFinishMsg(const uint32_t deviceId, const TsdWaitType waitType,
                             const uint32_t hostPid, const uint32_t vfId)
{
    /* ★dev_ready_barrier: device 启动就绪通知。此处 = HccpInit 返回后 = RsInit 已填 gRsCbList
     * (rs.c:436) 之后 (main.c:144 在 HccpInit 后调本函数)。写 h2d_info[0][deviceId].deviceReady=1
     * 通知 host 可 RaInit(SET_PID 此刻 gRsCbList 必已填 → 不再 -19 → 不再 128000)。
     * 自含 shmget+shmat (镜像 ibverbs_stub.c 独立 attach 模式, 不依赖 GetH2dInfo 符号)。
     * deviceId 入参 = main.c:144 传入的 param.logicId = phyId (understand 坐实, 与 host 索引一致)。
     * ★host_id_ip: 2D [HOST_ID_0][deviceId] 索引 + 段 size 7168 (=28*64*HOST_OS_MAX, C7 同步)。 */
    (void)waitType; (void)hostPid; (void)vfId;
    int shmid = shmget(SHM_KEY, sizeof(h2d_info_t) * MAX_DEV_ID * HOST_OS_MAX, 0666 | IPC_CREAT);
    if (shmid != -1) {
        h2d_info_t (*info)[MAX_DEV_ID] = (h2d_info_t (*)[MAX_DEV_ID])shmat(shmid, NULL, 0);
        if (info != (void *)-1) {
            if (deviceId < MAX_DEV_ID) {
                info[HOST_ID_0][deviceId].deviceReady = 1;
            }
            shmdt(info);
        }
    }

    /* 保留原 sigwait(SIGUSR1) 死等 — device main 靠它卡住保活, 后台 HDC/数据面线程期间服务;
     * ★绝不能删 (删则 main 跑到 HccpDeinit 拆数据面 → 用例中途死)。
     * host CleanupDeviceProcess kill(SIGUSR1) 后返回。 */
    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGUSR1);
    sigprocmask(SIG_BLOCK, &mask, NULL);
    int sig;
    sigwait(&mask, &sig);
    return 0;
}

int32_t ReportProcessStartUpErrorCode(const uint32_t deviceId, const TsdWaitType waitType,
                                      const uint32_t hostPid, const uint32_t vfId,
                                      const char *errCode, const uint32_t errLen)
{
    return 0;
}