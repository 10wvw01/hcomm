/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef RA_HOST_VERBS_H
#define RA_HOST_VERBS_H

#include "ra.h"

extern int RaQpCreateWithCQWithAttrs(void *rdevHandle, struct QpExtAttrs *extAttrs,
    unsigned int sendCqn, unsigned int recvCqn, void **qpHandle);
extern int RaTypicalCqCreate(void *rdevHandle, unsigned int cqDepth, unsigned int *cqn,
    void **cqHandle);
extern int RaTypicalCqDestroy(void *rdevHandle, unsigned int cqn, void *cqHandle);
extern int RaQpDestroyWithoutCQ(void *qpHandle);
extern int RaSendWrVerbs(void *qpHandle, struct SendWrVerbs *wr, struct SendWrRsp *opRsp);
extern int RaRecvWrVerbs(void *qpHandle, struct RecvWrVerbs *wr);
extern int RaPollTypicalCq(void *cqHandle, unsigned int numEntries, void *wc);

#endif // RA_HOST_VERBS_H
