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
#include "ra_rs_err.h"
#include "hccp_dl.h"
#include "dl_nda_function.h"

void *gRoceNdaApiHandle = NULL;
#ifndef CA_CONFIG_LLT
STATIC struct RsNdaOps gNdaOps = {0};
#else
struct RsNdaOps gNdaOps = {
    .rsNdaIbvExtendGetVersion = ibv_extend_get_version,
    .rsNdaIbvExtendCheckVersion = ibv_extend_check_version,
    .rsNdaIbvOpenExtend = ibv_open_extend,
    .rsNdaIbvCloseExtend = ibv_close_extend,
    .rsNdaIbvQueryDeviceExtend = ibv_query_device_extend,
    .rsNdaIbvCreateQpExtend = ibv_create_qp_extend,
    .rsNdaIbvCreateCqExtend = ibv_create_cq_extend,
    .rsNdaIbvDestroyQpExtend = ibv_destroy_qp_extend,
    .rsNdaIbvDestroyCqExtend = ibv_destroy_cq_extend,
    .rsNdaIbvModifyQpExtend = ibv_modify_qp_extend,
    .rsIbvQueryQpSupportedHyroceFeature = ibv_query_qp_supported_hyroce_feature,
    .rsIbvNegoQpHyroceFeature = ibv_nego_qp_hyroce_feature,
};
#endif

STATIC int RsNdaIbvApiInit(void)
{
#ifndef CA_CONFIG_LLT
    gNdaOps.rsNdaIbvExtendGetVersion = (const char* (*)(uint32_t *, uint32_t *, uint32_t *))
        HccpDlsym(gRoceNdaApiHandle, "ibv_extend_get_version");
    DL_API_RET_IS_NULL_CHECK(gNdaOps.rsNdaIbvExtendGetVersion, "ibv_extend_get_version");
    gNdaOps.rsNdaIbvExtendCheckVersion = (int (*)(uint32_t, uint32_t, uint32_t))
        HccpDlsym(gRoceNdaApiHandle, "ibv_extend_check_version");
    DL_API_RET_IS_NULL_CHECK(gNdaOps.rsNdaIbvExtendCheckVersion, "ibv_extend_check_version");
    gNdaOps.rsNdaIbvOpenExtend = (struct ibv_context_extend* (*)(struct ibv_context *))
        HccpDlsym(gRoceNdaApiHandle, "ibv_open_extend");
    DL_API_RET_IS_NULL_CHECK(gNdaOps.rsNdaIbvOpenExtend, "ibv_open_extend");
    gNdaOps.rsNdaIbvCloseExtend = (int (*)(struct ibv_context_extend *))
        HccpDlsym(gRoceNdaApiHandle, "ibv_close_extend");
    DL_API_RET_IS_NULL_CHECK(gNdaOps.rsNdaIbvCloseExtend, "ibv_close_extend");
    gNdaOps.rsNdaIbvQueryDeviceExtend = (int (*)(struct ibv_context_extend *, struct ibv_device_attr_extend *))
        HccpDlsym(gRoceNdaApiHandle, "ibv_query_device_extend");
    DL_API_RET_IS_NULL_CHECK(gNdaOps.rsNdaIbvQueryDeviceExtend, "ibv_query_device_extend");
    gNdaOps.rsNdaIbvCreateQpExtend = (struct ibv_qp_extend* (*)(struct ibv_context_extend *,
        struct ibv_qp_init_attr_extend *)) HccpDlsym(gRoceNdaApiHandle, "ibv_create_qp_extend");
    DL_API_RET_IS_NULL_CHECK(gNdaOps.rsNdaIbvCreateQpExtend, "ibv_create_qp_extend");
    gNdaOps.rsNdaIbvCreateCqExtend = (struct ibv_cq_extend* (*)(struct ibv_context_extend *,
        struct ibv_cq_init_attr_extend *)) HccpDlsym(gRoceNdaApiHandle, "ibv_create_cq_extend");
    DL_API_RET_IS_NULL_CHECK(gNdaOps.rsNdaIbvCreateCqExtend, "ibv_create_cq_extend");
    gNdaOps.rsNdaIbvDestroyQpExtend = (int (*)(struct ibv_context_extend *,
        struct ibv_qp_extend *)) HccpDlsym(gRoceNdaApiHandle, "ibv_destroy_qp_extend");
    DL_API_RET_IS_NULL_CHECK(gNdaOps.rsNdaIbvDestroyQpExtend, "ibv_destroy_qp_extend");
    gNdaOps.rsNdaIbvDestroyCqExtend = (int (*)(struct ibv_context_extend *,
        struct ibv_cq_extend *)) HccpDlsym(gRoceNdaApiHandle, "ibv_destroy_cq_extend");
    DL_API_RET_IS_NULL_CHECK(gNdaOps.rsNdaIbvDestroyCqExtend, "ibv_destroy_cq_extend");
    gNdaOps.rsNdaIbvModifyQpExtend = (int (*)(struct ibv_context_extend *context, struct ibv_qp_attr_extend *attr,
        int attr_mask)) HccpDlsym(gRoceNdaApiHandle, "ibv_modify_qp_extend");
    gNdaOps.rsIbvQueryQpSupportedHyroceFeature = (int (*)(struct ibv_context_extend *context, struct ibv_qp *qp,
        uint32_t sl, uint32_t tc, struct ibv_hyroce_feature *feature))
        HccpDlsym(gRoceNdaApiHandle, "ibv_query_qp_supported_hyroce_feature");
    gNdaOps.rsIbvNegoQpHyroceFeature = (int (*)(struct ibv_context_extend *context, struct ibv_qp *qp,
        const struct ibv_hyroce_feature *input, struct ibv_hyroce_feature *output, uint32_t *needMoreNego))
        HccpDlsym(gRoceNdaApiHandle, "ibv_nego_qp_hyroce_feature");
#endif
    return 0;
}

STATIC int RsOpenNdaSo(void)
{
#ifndef CA_CONFIG_LLT
    if (gRoceNdaApiHandle == NULL) {
        gRoceNdaApiHandle = HccpDlopen("libibv_extend.so", RTLD_NOW | RTLD_GLOBAL);
        if (gRoceNdaApiHandle != NULL) {
            return 0;
        }
        return -EINVAL;
    } else {
        hccp_run_info("NdaApi dlopen again!");
    }
#endif
    return 0;
}

STATIC void RsCloseNdaSo(void)
{
#ifndef CA_CONFIG_LLT
    if (gRoceNdaApiHandle != NULL) {
        (void)HccpDlclose(gRoceNdaApiHandle);
        gRoceNdaApiHandle = NULL;
    }
#endif
    return;
}

int RsNdaApiInit(void)
{
#ifndef CA_CONFIG_LLT
    int ret = 0;

    ret = RsOpenNdaSo();
    if (ret != 0) {
        hccp_warn("HccpDlopen[libibv_extend.so] doesn't exist!");
        return 0;
    }

    ret = RsNdaIbvApiInit();
    if (ret != 0) {
        hccp_err("RsNdaIbvApiInit failed! ret:%d", ret);
        RsCloseNdaSo();
        return ret;
    }
#endif
    return 0;
}

void RsNdaApiDeinit(void)
{
    RsCloseNdaSo();
    return;
}

const char *RsNdaIbvExtendGetVersion(uint32_t *major, uint32_t *minor, uint32_t *patch)
{
    if (gNdaOps.rsNdaIbvExtendGetVersion == NULL) {
#ifndef CA_CONFIG_LLT
        return NULL;
#endif
    }
    return gNdaOps.rsNdaIbvExtendGetVersion(major, minor, patch);
}

int RsNdaIbvExtendCheckVersion(uint32_t driverMajor, uint32_t driverMinor, uint32_t driverPatch)
{
    if (gNdaOps.rsNdaIbvExtendCheckVersion == NULL) {
#ifndef CA_CONFIG_LLT
        return -EINVAL;
#endif
    }
    return gNdaOps.rsNdaIbvExtendCheckVersion(driverMajor, driverMinor, driverPatch);
}

struct ibv_context_extend *RsNdaIbvOpenExtend(struct ibv_context *context)
{
    if (gNdaOps.rsNdaIbvOpenExtend == NULL) {
#ifndef CA_CONFIG_LLT
        return NULL;
#endif
    }
    return gNdaOps.rsNdaIbvOpenExtend(context);
}

int RsNdaIbvCloseExtend(struct ibv_context_extend *context)
{
    if (context == NULL) {
        return 0;
    }

    if (gNdaOps.rsNdaIbvCloseExtend == NULL) {
#ifndef CA_CONFIG_LLT
        return 0;
#endif
    }
    return gNdaOps.rsNdaIbvCloseExtend(context);
}

int RsNdaIbvQueryDeviceExtend(struct ibv_context_extend *context, struct ibv_device_attr_extend *extDevAttr)
{
    if (gNdaOps.rsNdaIbvQueryDeviceExtend == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rsNdaIbvQueryDeviceExtend is null");
        return -EINVAL;
#endif
    }
    return gNdaOps.rsNdaIbvQueryDeviceExtend(context, extDevAttr);
}

struct ibv_cq_extend *RsNdaIbvCreateCqExtend(struct ibv_context_extend *context,
    struct ibv_cq_init_attr_extend *cqInitAttr)
{
    if (gNdaOps.rsNdaIbvCreateCqExtend == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rsNdaIbvCreateCqExtend is null");
        return NULL;
#endif
    }
    return gNdaOps.rsNdaIbvCreateCqExtend(context, cqInitAttr);
}

int RsNdaIbvDestroyCqExtend(struct ibv_context_extend *context, void *ibvCqExt)
{
    struct ibv_cq_extend *cqExtend = (struct ibv_cq_extend *)ibvCqExt;

    if (gNdaOps.rsNdaIbvDestroyCqExtend == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rsNdaIbvDestroyCqExtend is null");
        return -EINVAL;
#endif
    }
    return gNdaOps.rsNdaIbvDestroyCqExtend(context, cqExtend);
}

struct ibv_qp_extend *RsNdaIbvCreateQpExtend(struct ibv_context_extend *context,
    struct ibv_qp_init_attr_extend *qpInitAttr)
{
    if (gNdaOps.rsNdaIbvCreateQpExtend == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rsNdaIbvCreateQpExtend is null");
        return NULL;
#endif
    }
    return gNdaOps.rsNdaIbvCreateQpExtend(context, qpInitAttr);
}

int RsNdaIbvDestroyQpExtend(struct ibv_context_extend *context, struct ibv_qp_extend *qpExtend)
{
    if (gNdaOps.rsNdaIbvDestroyQpExtend == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rsNdaIbvDestroyQpExtend is null");
        return -EINVAL;
#endif
    }
    return gNdaOps.rsNdaIbvDestroyQpExtend(context, qpExtend);
}

int RsNdaIbvModifyQpExtend(struct ibv_context_extend *context, struct ibv_qp_attr_extend *attr, int attr_mask)
{
    if (gNdaOps.rsNdaIbvModifyQpExtend == NULL) {
#ifndef CA_CONFIG_LLT
        return 0;
#endif
    }
    return gNdaOps.rsNdaIbvModifyQpExtend(context, attr, attr_mask);
}

int RsIbvQueryQpSupportedHyroceFeature(struct ibv_context_extend *context, struct ibv_qp *qp,
    uint32_t sl, uint32_t tc, struct ibv_hyroce_feature *feature)
{
    if (gNdaOps.rsIbvQueryQpSupportedHyroceFeature == NULL) {
        hccp_run_warn("rsRoceQueryQpSupportedHyroceFeature is null");
        return 0;
    }
    return gNdaOps.rsIbvQueryQpSupportedHyroceFeature(context, qp, sl, tc, feature);
}

int RsIbvNegoQpHyroceFeature(struct ibv_context_extend *context, struct ibv_qp *qp,
    const struct ibv_hyroce_feature *input, struct ibv_hyroce_feature *output, uint32_t *needMoreNego)
{
    if (gNdaOps.rsIbvNegoQpHyroceFeature == NULL) {
        hccp_run_warn("rsRoceNegoQpHyroceFeature is null");
        return -ENOTSUPP;
    }
    return gNdaOps.rsIbvNegoQpHyroceFeature(context, qp, input, output, needMoreNego);
}
