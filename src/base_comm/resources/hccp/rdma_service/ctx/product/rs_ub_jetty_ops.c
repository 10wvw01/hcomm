/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <errno.h>
#include "rs.h"
#include "user_log.h"
#include "rs_ub_jetty_ops.h"

static struct RsUbJettyOps gRsUbJettyOps = {
    .version = RS_UB_JETTY_OPS_VERSION_NULL,
    .deleteJfcExt = NULL,
    .JfcCreateExt = NULL,
    .extJettyCreate = NULL,
    .extJettyDelete = NULL,
    .vaMunmapBatch = NULL,
    .freeJettyIdBatch = NULL,
};

#define RS_UB_JETTY_OPS_MAX_NUM 8
static const struct RsUbJettyOpsEntry *gRsUbJettyOpsTable[RS_UB_JETTY_OPS_MAX_NUM];
static int gRsUbJettyOpsNum = 0;

void RsUbJettyOpsRegister(const struct RsUbJettyOpsEntry *entry)
{
    if (gRsUbJettyOpsNum >= RS_UB_JETTY_OPS_MAX_NUM) {
        hccp_err("Rs Ub Jetty Ops register failed, table full");
        return;
    }
    gRsUbJettyOpsTable[gRsUbJettyOpsNum] = entry;
    gRsUbJettyOpsNum++;
    return;
}

int RsUbJettyApiInit(void)
{
    enum ProductType type = RsGetProductType(0);
    int i;

    for (i = 0; i < gRsUbJettyOpsNum; i++) {
        if (gRsUbJettyOpsTable[i]->type == type) {
            gRsUbJettyOps = gRsUbJettyOpsTable[i]->getOps();
            hccp_run_info("Rs Ub Jetty Ops init successfully, version:%s", gRsUbJettyOpsTable[i]->versionName);
            return 0;
        }
    }

    gRsUbJettyOps = RsUbJettyOpsNull();
    hccp_err("Rs Ub Jetty Ops init failed, version:null");
    return -EINVAL;
}

void RsUbJettyApiDeinit(void)
{
    gRsUbJettyOps = RsUbJettyOpsNull();
    hccp_run_info("Rs Ub Jetty Ops deinit successfully");
    return;
}

int RsUbDeleteJfcExt(struct RsUbDevCb *devCb, struct RsCtxJfcCb *jfcCb)
{
    CHK_PRT_RETURN(gRsUbJettyOps.deleteJfcExt == NULL,
        hccp_err("rs ub jfc api have not been inited, ops version:%d", gRsUbJettyOps.version), -EINVAL);
    return gRsUbJettyOps.deleteJfcExt(devCb, jfcCb);
}

int RsUbCtxJfcCreateExt(struct RsCtxJfcCb *ctxJfcCb, urma_jfc_cfg_t *jfcCfg, urma_jfc_t **jfc)
{
    CHK_PRT_RETURN(gRsUbJettyOps.JfcCreateExt == NULL,
        hccp_err("rs ub jfc api have not been inited, ops version:%d", gRsUbJettyOps.version), -EINVAL);
    return gRsUbJettyOps.JfcCreateExt(ctxJfcCb, jfcCfg, jfc);
}

int RsUbCtxExtJettyCreate(struct RsCtxJettyCb *jettyCb, urma_jetty_cfg_t *jettyCfg)
{
    CHK_PRT_RETURN(gRsUbJettyOps.extJettyCreate == NULL,
        hccp_err("rs ub jetty api have not been inited, ops version:%d", gRsUbJettyOps.version), -EINVAL);

    gRsUbJettyOps.extJettyCreate(jettyCb, jettyCfg);
    return 0;
}

int RsUbCtxExtJettyDelete(struct RsCtxJettyCb *jettyCb)
{
    CHK_PRT_RETURN(gRsUbJettyOps.extJettyDelete == NULL,
        hccp_err("rs ub jetty api have not been inited, ops version:%d", gRsUbJettyOps.version), -EINVAL);

    gRsUbJettyOps.extJettyDelete(jettyCb);
    return 0;
}

int RsUbVaMunmapBatch(struct RsCtxJettyCb **jettyCbArr, unsigned int num)
{
    CHK_PRT_RETURN(gRsUbJettyOps.vaMunmapBatch == NULL,
        hccp_err("rs ub jetty api have not been inited, ops version:%d", gRsUbJettyOps.version), -EINVAL);

    gRsUbJettyOps.vaMunmapBatch(jettyCbArr, num);
    return 0;
}

int RsUbFreeJettyIdBatch(struct RsCtxJettyCb **jettyCbArr, unsigned int num)
{
    CHK_PRT_RETURN(gRsUbJettyOps.freeJettyIdBatch == NULL,
        hccp_err("rs ub jetty api have not been inited, ops version:%d", gRsUbJettyOps.version), -EINVAL);

    gRsUbJettyOps.freeJettyIdBatch(jettyCbArr, num);
    return 0;
}

