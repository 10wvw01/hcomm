/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef DL_IBV_EXTEND_FUNCTION_H
#define DL_IBV_EXTEND_FUNCTION_H

#include <infiniband/verbs.h>
#include "ibv_extend.h"

#if defined(HNS_ROCE_LLT) || defined(DEFINE_HNS_LLT)
#define STATIC
#else
#define STATIC static
#endif

struct RsIbvExtendOps {
    const char *(*rsIbvExtendGetVersion)(uint32_t *major, uint32_t *minor, uint32_t *patch);
    int (*rsIbvExtendCheckVersion)(uint32_t driverMajor, uint32_t driverMinor, uint32_t driverPatch);
    struct ibv_context_extend *(*rsIbvExtendOpenExtend)(struct ibv_context *context);
    int (*rsIbvExtendCloseExtend)(struct ibv_context_extend *context);
    int (*rsIbvExtendQueryDeviceExtend)(struct ibv_context_extend *context, struct ibv_device_attr_extend *extDevAttr);
    struct ibv_qp_extend *(*rsIbvExtendCreateQpExtend)(struct ibv_context_extend *context,
        struct ibv_qp_init_attr_extend *qpInitAttr);
    struct ibv_cq_extend *(*rsIbvExtendCreateCqExtend)(struct ibv_context_extend *context,
        struct ibv_cq_init_attr_extend *cqInitAttr);
    int (*rsIbvExtendDestroyQpExtend)(struct ibv_context_extend *context, struct ibv_qp_extend *qpExtend);
    int (*rsIbvExtendDestroyCqExtend)(struct ibv_context_extend *context, struct ibv_cq_extend *cqExtend);
    int (*rsIbvExtendModifyQpExtend)(struct ibv_context_extend *context, struct ibv_qp_attr_extend *attr, int attr_mask);
};

int RsIbvExtendApiInit(void);
void RsIbvExtendApiDeinit(void);
const char *RsIbvExtendGetVersion(uint32_t *major, uint32_t *minor, uint32_t *patch);
int RsIbvExtendCheckVersion(uint32_t driverMajor, uint32_t driverMinor, uint32_t driverPatch);
struct ibv_context_extend *RsIbvExtendOpenExtend(struct ibv_context *context);
int RsIbvExtendCloseExtend(struct ibv_context_extend *context);
int RsIbvExtendQueryDeviceExtend(struct ibv_context_extend *context, struct ibv_device_attr_extend *extDevAttr);
struct ibv_cq_extend *RsIbvExtendCreateCqExtend(struct ibv_context_extend *context,
    struct ibv_cq_init_attr_extend *cqInitAttr);
int RsIbvExtendDestroyCqExtend(struct ibv_context_extend *context, void *ibvCqExt);
struct ibv_qp_extend *RsIbvExtendCreateQpExtend(struct ibv_context_extend *context,
    struct ibv_qp_init_attr_extend *qpInitAttr);
int RsIbvExtendDestroyQpExtend(struct ibv_context_extend *context, struct ibv_qp_extend *qpExtend);
int RsIbvExtendModifyQpExtend(struct ibv_context_extend *context, struct ibv_qp_attr_extend *attr, int attr_mask);

#endif // DL_IBV_EXTEND_FUNCTION_H
