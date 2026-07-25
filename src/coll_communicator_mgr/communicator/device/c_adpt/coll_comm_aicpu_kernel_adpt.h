/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef COLL_COMM_AICPU_KERNEL_ADPT_H
#define COLL_COMM_AICPU_KERNEL_ADPT_H

#include "hccl_common.h"

#include <string>

class CollCommAicpu;

extern thread_local CollCommAicpu *g_aicpuComm;

struct HcclChannelUrmaRes;
struct ThreadMgrAicpuParam;
struct NotifyMgrAicpuParam;
struct HcclDfxOpInfo;

HcclResult CollCommAicpuChannelInit(HcclChannelUrmaRes *commParam);
HcclResult CollCommAicpuChannelUpdate(HcclChannelUrmaRes *commParam);
HcclResult CollCommAicpuThreadInit(ThreadMgrAicpuParam *param);
HcclResult CollCommAicpuNotifyInit(NotifyMgrAicpuParam *param);
HcclResult CollCommAicpuDfxOpInfoInit(HcclDfxOpInfo *aicpuDfxInfo, const std::string& commTag);

#endif // COLL_COMM_AICPU_KERNEL_ADPT_H
