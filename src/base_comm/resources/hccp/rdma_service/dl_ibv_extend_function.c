/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <pthread.h>
#include "hccp_dl.h"
#include "dl_ibv_extend_function.h"

void *gRoceIbvExtendApiHandle = NULL;
#ifndef CA_CONFIG_LLT
STATIC struct RsIbvExtendOps gIbvExtendOps = {0};
#else
struct RsIbvExtendOps gIbvExtendOps = {
    .rsIbvExtendGetVersion = ibv_extend_get_version,
    .rsIbvExtendCheckVersion = ibv_extend_check_version,
    .rsIbvExtendOpenExtend = ibv_open_extend,
    .rsIbvExtendCloseExtend = ibv_close_extend,
    .rsIbvExtendQueryDeviceExtend = ibv_query_device_extend,
    .rsIbvExtendCreateQpExtend = ibv_create_qp_extend,
    .rsIbvExtendCreateCqExtend = ibv_create_cq_extend,
    .rsIbvExtendDestroyQpExtend = ibv_destroy_qp_extend,
    .rsIbvExtendDestroyCqExtend = ibv_destroy_cq_extend,
    .rsIbvExtendModifyQpExtend = ibv_modify_qp_extend,
};
#endif

STATIC int RsIbvExtendIbvApiInit(void)
{
#ifndef CA_CONFIG_LLT
    gIbvExtendOps.rsIbvExtendGetVersion = (const char* (*)(uint32_t *, uint32_t *, uint32_t *))
        HccpDlsym(gRoceIbvExtendApiHandle, "ibv_extend_get_version");
    DL_API_RET_IS_NULL_CHECK(gIbvExtendOps.rsIbvExtendGetVersion, "ibv_extend_get_version");
    gIbvExtendOps.rsIbvExtendCheckVersion = (int (*)(uint32_t, uint32_t, uint32_t))
        HccpDlsym(gRoceIbvExtendApiHandle, "ibv_extend_check_version");
    DL_API_RET_IS_NULL_CHECK(gIbvExtendOps.rsIbvExtendCheckVersion, "ibv_extend_check_version");
    gIbvExtendOps.rsIbvExtendOpenExtend = (struct ibv_context_extend* (*)(struct ibv_context *))
        HccpDlsym(gRoceIbvExtendApiHandle, "ibv_open_extend");
    DL_API_RET_IS_NULL_CHECK(gIbvExtendOps.rsIbvExtendOpenExtend, "ibv_open_extend");
    gIbvExtendOps.rsIbvExtendCloseExtend = (int (*)(struct ibv_context_extend *))
        HccpDlsym(gRoceIbvExtendApiHandle, "ibv_close_extend");
    DL_API_RET_IS_NULL_CHECK(gIbvExtendOps.rsIbvExtendCloseExtend, "ibv_close_extend");
    gIbvExtendOps.rsIbvExtendQueryDeviceExtend = (int (*)(struct ibv_context_extend *, struct ibv_device_attr_extend *))
        HccpDlsym(gRoceIbvExtendApiHandle, "ibv_query_device_extend");
    DL_API_RET_IS_NULL_CHECK(gIbvExtendOps.rsIbvExtendQueryDeviceExtend, "ibv_query_device_extend");
    gIbvExtendOps.rsIbvExtendCreateQpExtend = (struct ibv_qp_extend* (*)(struct ibv_context_extend *,
        struct ibv_qp_init_attr_extend *)) HccpDlsym(gRoceIbvExtendApiHandle, "ibv_create_qp_extend");
    DL_API_RET_IS_NULL_CHECK(gIbvExtendOps.rsIbvExtendCreateQpExtend, "ibv_create_qp_extend");
    gIbvExtendOps.rsIbvExtendCreateCqExtend = (struct ibv_cq_extend* (*)(struct ibv_context_extend *,
        struct ibv_cq_init_attr_extend *)) HccpDlsym(gRoceIbvExtendApiHandle, "ibv_create_cq_extend");
    DL_API_RET_IS_NULL_CHECK(gIbvExtendOps.rsIbvExtendCreateCqExtend, "ibv_create_cq_extend");
    gIbvExtendOps.rsIbvExtendDestroyQpExtend = (int (*)(struct ibv_context_extend *,
        struct ibv_qp_extend *)) HccpDlsym(gRoceIbvExtendApiHandle, "ibv_destroy_qp_extend");
    DL_API_RET_IS_NULL_CHECK(gIbvExtendOps.rsIbvExtendDestroyQpExtend, "ibv_destroy_qp_extend");
    gIbvExtendOps.rsIbvExtendDestroyCqExtend = (int (*)(struct ibv_context_extend *,
        struct ibv_cq_extend *)) HccpDlsym(gRoceIbvExtendApiHandle, "ibv_destroy_cq_extend");
    DL_API_RET_IS_NULL_CHECK(gIbvExtendOps.rsIbvExtendDestroyCqExtend, "ibv_destroy_cq_extend");
    gIbvExtendOps.rsIbvExtendModifyQpExtend = (int (*)(struct ibv_context_extend *context, struct ibv_qp_attr_extend *attr,
        int attr_mask)) HccpDlsym(gRoceIbvExtendApiHandle, "ibv_modify_qp_extend");
#endif
    return 0;
}

STATIC int RsOpenIbvExtendSo(void)
{
#ifndef CA_CONFIG_LLT
    if (gRoceIbvExtendApiHandle == NULL) {
        gRoceIbvExtendApiHandle = HccpDlopen("libibv_extend.so", RTLD_NOW | RTLD_GLOBAL);
        if (gRoceIbvExtendApiHandle != NULL) {
            return 0;
        }
        return -EINVAL;
    } else {
        hccp_run_info("IbvExtendApi dlopen again!");
    }
#endif
    return 0;
}

STATIC void RsCloseIbvExtendSo(void)
{
#ifndef CA_CONFIG_LLT
    if (gRoceIbvExtendApiHandle != NULL) {
        (void)HccpDlclose(gRoceIbvExtendApiHandle);
        gRoceIbvExtendApiHandle = NULL;
    }
#endif
    return;
}

int RsIbvExtendApiInit(void)
{
#ifndef CA_CONFIG_LLT
    int ret = 0;

    ret = RsOpenIbvExtendSo();
    if (ret != 0) {
        hccp_warn("HccpDlopen[libibv_extend.so] doesn't exist!");
        return 0;
    }

    ret = RsIbvExtendIbvApiInit();
    if (ret != 0) {
        hccp_err("RsIbvExtendIbvApiInit failed! ret:%d", ret);
        RsCloseIbvExtendSo();
        return ret;
    }
#endif
    return 0;
}

void RsIbvExtendApiDeinit(void)
{
    RsCloseIbvExtendSo();
    return;
}

const char *RsIbvExtendGetVersion(uint32_t *major, uint32_t *minor, uint32_t *patch)
{
    if (gIbvExtendOps.rsIbvExtendGetVersion == NULL) {
#ifndef CA_CONFIG_LLT
        return NULL;
#endif
    }
    return gIbvExtendOps.rsIbvExtendGetVersion(major, minor, patch);
}

int RsIbvExtendCheckVersion(uint32_t driverMajor, uint32_t driverMinor, uint32_t driverPatch)
{
    if (gIbvExtendOps.rsIbvExtendCheckVersion == NULL) {
#ifndef CA_CONFIG_LLT
        return -EINVAL;
#endif
    }
    return gIbvExtendOps.rsIbvExtendCheckVersion(driverMajor, driverMinor, driverPatch);
}

struct ibv_context_extend *RsIbvExtendOpenExtend(struct ibv_context *context)
{
    if (gIbvExtendOps.rsIbvExtendOpenExtend == NULL) {
#ifndef CA_CONFIG_LLT
        return NULL;
#endif
    }
    return gIbvExtendOps.rsIbvExtendOpenExtend(context);
}

int RsIbvExtendCloseExtend(struct ibv_context_extend *context)
{
    if (context == NULL) {
        return 0;
    }

    if (gIbvExtendOps.rsIbvExtendCloseExtend == NULL) {
#ifndef CA_CONFIG_LLT
        return 0;
#endif
    }
    return gIbvExtendOps.rsIbvExtendCloseExtend(context);
}

int RsIbvExtendQueryDeviceExtend(struct ibv_context_extend *context, struct ibv_device_attr_extend *extDevAttr)
{
    if (gIbvExtendOps.rsIbvExtendQueryDeviceExtend == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rsIbvExtendQueryDeviceExtend is null");
        return -EINVAL;
#endif
    }
    return gIbvExtendOps.rsIbvExtendQueryDeviceExtend(context, extDevAttr);
}

struct ibv_cq_extend *RsIbvExtendCreateCqExtend(struct ibv_context_extend *context,
    struct ibv_cq_init_attr_extend *cqInitAttr)
{
    if (gIbvExtendOps.rsIbvExtendCreateCqExtend == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rsIbvExtendCreateCqExtend is null");
        return NULL;
#endif
    }
    return gIbvExtendOps.rsIbvExtendCreateCqExtend(context, cqInitAttr);
}

int RsIbvExtendDestroyCqExtend(struct ibv_context_extend *context, void *ibvCqExt)
{
    struct ibv_cq_extend *cqExtend = (struct ibv_cq_extend *)ibvCqExt;

    if (gIbvExtendOps.rsIbvExtendDestroyCqExtend == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rsIbvExtendDestroyCqExtend is null");
        return -EINVAL;
#endif
    }
    return gIbvExtendOps.rsIbvExtendDestroyCqExtend(context, cqExtend);
}

struct ibv_qp_extend *RsIbvExtendCreateQpExtend(struct ibv_context_extend *context,
    struct ibv_qp_init_attr_extend *qpInitAttr)
{
    if (gIbvExtendOps.rsIbvExtendCreateQpExtend == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rsIbvExtendCreateQpExtend is null");
        return NULL;
#endif
    }
    return gIbvExtendOps.rsIbvExtendCreateQpExtend(context, qpInitAttr);
}

int RsIbvExtendDestroyQpExtend(struct ibv_context_extend *context, struct ibv_qp_extend *qpExtend)
{
    if (gIbvExtendOps.rsIbvExtendDestroyQpExtend == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rsIbvExtendDestroyQpExtend is null");
        return -EINVAL;
#endif
    }
    return gIbvExtendOps.rsIbvExtendDestroyQpExtend(context, qpExtend);
}

int RsIbvExtendModifyQpExtend(struct ibv_context_extend *context, struct ibv_qp_attr_extend *attr, int attr_mask)
{
    if (gIbvExtendOps.rsIbvExtendModifyQpExtend == NULL) {
#ifndef CA_CONFIG_LLT
        // if rsIbvExtendModifyQpExtend is null, return 0 for compatibility
        return 0;
#endif
    }
    return gIbvExtendOps.rsIbvExtendModifyQpExtend(context, attr, attr_mask);
}
