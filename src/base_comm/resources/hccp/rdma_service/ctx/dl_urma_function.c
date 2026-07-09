/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <errno.h>
#include <urma_api.h>
#include "hccp_dl.h"
#include "dl_urma_function.h"
#include "time.h"

static pthread_mutex_t gUrmaApiLock = PTHREAD_MUTEX_INITIALIZER;
static int gUrmaApiRefcnt = 0;
void *gUrmaApiHandle = NULL;
#ifndef CA_CONFIG_LLT
struct RsUrmaOps gUrmaOps;
#else
struct RsUrmaOps gUrmaOps = {
    .rsUrmaInit = urma_init,
    .rsUrmaUninit = urma_uninit,
    .rsUrmaGetDeviceList = urma_get_device_list,
    .rsUrmaGetDeviceByEid = urma_get_device_by_eid,
    .rsUrmaFreeDeviceList = urma_free_device_list,
    .rsUrmaGetEidList = urma_get_eid_list,
    .rsUrmaFreeEidList = urma_free_eid_list,
    .rsUrmaQueryDevice = urma_query_device,
    .rsUrmaGetEidByIp = urma_get_eid_by_ip,
    .rsUrmaGetSmac = urma_get_smac,
    .rsUrmaGetDmac = urma_get_dmac,
    .rsUrmaCreateContext = urma_create_context,
    .rsUrmaDeleteContext = urma_delete_context,
    .rsUrmaCreateJfr = urma_create_jfr,
    .rsUrmaDeleteJfr = urma_delete_jfr,
    .rsUrmaDeleteJfrBatch = urma_delete_jfr_batch,
    .rsUrmaCreateJfc = urma_create_jfc,
    .rsUrmaModifyJfc = urma_modify_jfc,
    .rsUrmaDeleteJfc = urma_delete_jfc,
    .rsUrmaCreateJetty = urma_create_jetty,
    .rsUrmaModifyJetty = urma_modify_jetty,
    .rsUrmaQueryJetty = urma_query_jetty,
    .rsUrmaDeleteJetty = urma_delete_jetty,
    .rsUrmaDeleteJettyBatch = urma_delete_jetty_batch,
    .rsUrmaImportJetty = urma_import_jetty,
    .rsUrmaUnimportJetty = urma_unimport_jetty,
    .rsUrmaBindJetty = urma_bind_jetty,
    .rsUrmaUnbindJetty = urma_unbind_jetty,
    .rsUrmaFlushJetty = urma_flush_jetty,
    .rsUrmaCreateJfce = urma_create_jfce,
    .rsUrmaDeleteJfce = urma_delete_jfce,
    .rsUrmaGetAsyncEvent = urma_get_async_event,
    .rsUrmaAckAsyncEvent = urma_ack_async_event,
    .rsUrmaAllocTokenId = urma_alloc_token_id,
    .rsUrmaFreeTokenId = urma_free_token_id,
    .rsUrmaRegisterSeg = urma_register_seg,
    .rsUrmaUnregisterSeg = urma_unregister_seg,
    .rsUrmaImportSeg = urma_import_seg,
    .rsUrmaUnimportSeg = urma_unimport_seg,
    .rsUrmaPostJettySendWr = urma_post_jetty_send_wr,
    .rsUrmaPostJettyRecvWr = urma_post_jetty_recv_wr,
    .rsUrmaPollJfc = urma_poll_jfc,
    .rsUrmaRearmJfc = urma_rearm_jfc,
    .rsUrmaWaitJfc = urma_wait_jfc,
    .rsUrmaAckJfc = urma_ack_jfc,
    .rsUrmaUserCtl = urma_user_ctl,
    .rsUrmaGetTpList = urma_get_tp_list,
    .rsUrmaGetTpAttr = urma_get_tp_attr,
    .rsUrmaSetTpAttr = urma_set_tp_attr,
    .rsUrmaImportJettyEx = urma_import_jetty_ex,
    .rsUrmaAllocJetty = urma_alloc_jetty,
    .rsUrmaSetJettyOpt = urma_set_jetty_opt,
    .rsUrmaActiveJetty = urma_active_jetty,
    .rsUrmaGetJettyOpt = urma_get_jetty_opt,
    .rsUrmaDeactiveJetty = urma_deactive_jetty,
    .rsUrmaFreeJetty = urma_free_jetty,
    .rsUrmaAllocJfc = urma_alloc_jfc,
    .rsUrmaSetJfcOpt = urma_set_jfc_opt,
    .rsUrmaActiveJfc = urma_active_jfc,
    .rsUrmaGetJfcOpt = urma_get_jfc_opt,
    .rsUrmaDeactiveJfc = urma_deactive_jfc,
    .rsUrmaFreeJfc = urma_free_jfc,
};
#endif

void RsUbApiDeinit(void)
{
    if (gUrmaApiHandle != NULL) {
        (void)HccpDlclose(gUrmaApiHandle);
        gUrmaApiHandle = NULL;
    }
    return;
}

STATIC int RsUrmaDeviceApiInit(void)
{
#ifndef CA_CONFIG_LLT
    gUrmaOps.rsUrmaInit = (urma_status_t (*)(urma_init_attr_t *)) HccpDlsym(gUrmaApiHandle, "urma_init");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaInit, "urma_init");

    gUrmaOps.rsUrmaUninit = (urma_status_t (*)(void)) HccpDlsym(gUrmaApiHandle, "urma_uninit");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaUninit, "urma_uninit");

    gUrmaOps.rsUrmaGetDeviceList = (urma_device_t **(*)(int *))
        HccpDlsym(gUrmaApiHandle, "urma_get_device_list");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaGetDeviceList, "urma_get_device_list");

    gUrmaOps.rsUrmaGetDeviceByEid = (urma_device_t *(*)(urma_eid_t, urma_transport_type_t))
        HccpDlsym(gUrmaApiHandle, "urma_get_device_by_eid");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaGetDeviceByEid, "urma_get_device_by_eid");

    gUrmaOps.rsUrmaFreeDeviceList = (void (*)(urma_device_t **))
        HccpDlsym(gUrmaApiHandle, "urma_free_device_list");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaFreeDeviceList, "urma_free_device_list");

    gUrmaOps.rsUrmaGetEidList = (urma_eid_info_t *(*)(urma_device_t *, uint32_t *))
        HccpDlsym(gUrmaApiHandle, "urma_get_eid_list");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaGetEidList, "urma_get_eid_list");

    gUrmaOps.rsUrmaFreeEidList = (void (*)(urma_eid_info_t *))
        HccpDlsym(gUrmaApiHandle, "urma_free_eid_list");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaFreeEidList, "urma_free_eid_list");

    gUrmaOps.rsUrmaQueryDevice = (urma_status_t (*)(urma_device_t *, urma_device_attr_t *))
        HccpDlsym(gUrmaApiHandle, "urma_query_device");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaQueryDevice, "urma_query_device");

    gUrmaOps.rsUrmaGetEidByIp = (urma_status_t (*)(const urma_context_t *, const urma_net_addr_t *, urma_eid_t *))
        HccpDlsym(gUrmaApiHandle, "urma_get_eid_by_ip");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaGetEidByIp, "urma_get_eid_by_ip");

    gUrmaOps.rsUrmaGetSmac = (urma_status_t (*)(const urma_context_t *, uint8_t *))
        HccpDlsym(gUrmaApiHandle, "urma_get_smac");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaGetSmac, "urma_get_smac");

    gUrmaOps.rsUrmaGetDmac = (urma_status_t (*)(const urma_context_t *, const urma_net_addr_t *, uint8_t *))
        HccpDlsym(gUrmaApiHandle, "urma_get_dmac");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaGetDmac, "urma_get_dmac");

    gUrmaOps.rsUrmaCreateContext = (urma_context_t *(*)(urma_device_t *, uint32_t))
        HccpDlsym(gUrmaApiHandle, "urma_create_context");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaCreateContext, "urma_create_context");

    gUrmaOps.rsUrmaDeleteContext = (urma_status_t (*)(urma_context_t *))
        HccpDlsym(gUrmaApiHandle, "urma_delete_context");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaDeleteContext, "urma_delete_context");
#endif
    return 0;
}

STATIC int RsUrmaJettyApiInit(void)
{
#ifndef CA_CONFIG_LLT
    gUrmaOps.rsUrmaCreateJfr = (urma_jfr_t *(*)(urma_context_t *, urma_jfr_cfg_t *))
        HccpDlsym(gUrmaApiHandle, "urma_create_jfr");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaCreateJfr, "urma_create_jfr");

    gUrmaOps.rsUrmaDeleteJfr = (urma_status_t (*)(urma_jfr_t *))
        HccpDlsym(gUrmaApiHandle, "urma_delete_jfr");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaDeleteJfr, "urma_delete_jfr");

    gUrmaOps.rsUrmaDeleteJfrBatch = (urma_status_t (*)(urma_jfr_t **jfrArr, int jfrNum, urma_jfr_t **badJfr))
        HccpDlsym(gUrmaApiHandle, "urma_delete_jfr_batch");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaDeleteJfrBatch, "urma_delete_jfr_batch");

    gUrmaOps.rsUrmaCreateJetty = (urma_jetty_t *(*)(urma_context_t *, urma_jetty_cfg_t *))
        HccpDlsym(gUrmaApiHandle, "urma_create_jetty");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaCreateJetty, "urma_create_jetty");

    gUrmaOps.rsUrmaModifyJetty = (urma_status_t (*)(urma_jetty_t *, urma_jetty_attr_t *))
        HccpDlsym(gUrmaApiHandle, "urma_modify_jetty");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaModifyJetty, "urma_modify_jetty");

    gUrmaOps.rsUrmaQueryJetty = (urma_status_t (*)(urma_jetty_t *, urma_jetty_cfg_t *, urma_jetty_attr_t *))
        HccpDlsym(gUrmaApiHandle, "urma_query_jetty");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaQueryJetty, "urma_query_jetty");

    gUrmaOps.rsUrmaDeleteJetty = (urma_status_t (*)(urma_jetty_t *))
        HccpDlsym(gUrmaApiHandle, "urma_delete_jetty");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaDeleteJetty, "urma_delete_jetty");

    gUrmaOps.rsUrmaDeleteJettyBatch = (urma_status_t (*)(urma_jetty_t **jettyArr, int jettyNum,
        urma_jetty_t **badJetty))HccpDlsym(gUrmaApiHandle, "urma_delete_jetty_batch");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaDeleteJettyBatch, "urma_delete_jetty_batch");

    gUrmaOps.rsUrmaImportJetty = (urma_target_jetty_t *(*)(urma_context_t *, urma_rjetty_t *, urma_token_t *))
        HccpDlsym(gUrmaApiHandle, "urma_import_jetty");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaImportJetty, "urma_import_jetty");

    gUrmaOps.rsUrmaUnimportJetty = (urma_status_t (*)(urma_target_jetty_t *))
        HccpDlsym(gUrmaApiHandle, "urma_unimport_jetty");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaUnimportJetty, "urma_unimport_jetty");

    gUrmaOps.rsUrmaBindJetty = (urma_status_t (*)(urma_jetty_t *, urma_target_jetty_t *))
        HccpDlsym(gUrmaApiHandle, "urma_bind_jetty");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaBindJetty, "urma_bind_jetty");

    gUrmaOps.rsUrmaUnbindJetty = (urma_status_t (*)(urma_jetty_t *))
        HccpDlsym(gUrmaApiHandle, "urma_unbind_jetty");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaUnbindJetty, "urma_unbind_jetty");

    gUrmaOps.rsUrmaFlushJetty = (int (*)(urma_jetty_t *, int, urma_cr_t *))
        HccpDlsym(gUrmaApiHandle, "urma_flush_jetty");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaFlushJetty, "urma_flush_jetty");

    gUrmaOps.rsUrmaAllocJetty = (urma_status_t (*)(urma_context_t *, urma_jetty_cfg_t *, urma_jetty_t **))
        HccpDlsym(gUrmaApiHandle, "urma_alloc_jetty");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaAllocJetty, "urma_alloc_jetty");

    gUrmaOps.rsUrmaSetJettyOpt = (urma_status_t (*)(urma_jetty_t *, uint64_t, void *, uint32_t))
        HccpDlsym(gUrmaApiHandle, "urma_set_jetty_opt");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaSetJettyOpt, "urma_set_jetty_opt");

    gUrmaOps.rsUrmaActiveJetty = (urma_status_t (*)(urma_jetty_t *))
        HccpDlsym(gUrmaApiHandle, "urma_active_jetty");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaActiveJetty, "urma_active_jetty");

    gUrmaOps.rsUrmaGetJettyOpt = (urma_status_t (*)(urma_jetty_t *, uint64_t, void *, uint32_t))
        HccpDlsym(gUrmaApiHandle, "urma_get_jetty_opt");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaGetJettyOpt, "urma_get_jetty_opt");

    gUrmaOps.rsUrmaDeactiveJetty = (urma_status_t (*)(urma_jetty_t *))
        HccpDlsym(gUrmaApiHandle, "urma_deactive_jetty");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaDeactiveJetty, "urma_deactive_jetty");

    gUrmaOps.rsUrmaFreeJetty = (urma_status_t (*)(urma_jetty_t *))
        HccpDlsym(gUrmaApiHandle, "urma_free_jetty");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaFreeJetty, "urma_free_jetty");
#endif
    return 0;
}

STATIC int RsUrmaJfcApiInit(void)
{
#ifndef CA_CONFIG_LLT
    gUrmaOps.rsUrmaCreateJfc = (urma_jfc_t *(*)(urma_context_t *, urma_jfc_cfg_t *))
        HccpDlsym(gUrmaApiHandle, "urma_create_jfc");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaCreateJfc, "urma_create_jfc");

    gUrmaOps.rsUrmaModifyJfc = (urma_status_t (*)(urma_jfc_t *, urma_jfc_attr_t *))
        HccpDlsym(gUrmaApiHandle, "urma_modify_jfc");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaModifyJfc, "urma_modify_jfc");

    gUrmaOps.rsUrmaDeleteJfc = (urma_status_t (*)(urma_jfc_t *))
        HccpDlsym(gUrmaApiHandle, "urma_delete_jfc");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaDeleteJfc, "urma_delete_jfc");

    gUrmaOps.rsUrmaCreateJfce = (urma_jfce_t *(*)(urma_context_t *))
        HccpDlsym(gUrmaApiHandle, "urma_create_jfce");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaCreateJfce, "urma_create_jfce");

    gUrmaOps.rsUrmaDeleteJfce = (urma_status_t (*)(urma_jfce_t *))
        HccpDlsym(gUrmaApiHandle, "urma_delete_jfce");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaDeleteJfce, "urma_delete_jfce");

    gUrmaOps.rsUrmaGetAsyncEvent = (urma_status_t (*)(urma_context_t *, urma_async_event_t *))
        HccpDlsym(gUrmaApiHandle, "urma_get_async_event");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaGetAsyncEvent, "urma_get_async_event");

    gUrmaOps.rsUrmaAckAsyncEvent = (void (*)(urma_async_event_t *))
        HccpDlsym(gUrmaApiHandle, "urma_ack_async_event");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaAckAsyncEvent, "urma_ack_async_event");

    gUrmaOps.rsUrmaAllocJfc = (urma_status_t (*)(urma_context_t *, urma_jfc_cfg_t *, urma_jfc_t **))
    HccpDlsym(gUrmaApiHandle, "urma_alloc_jfc");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaAllocJfc, "urma_alloc_jfc");

    gUrmaOps.rsUrmaSetJfcOpt = (urma_status_t (*)(urma_jfc_t *, uint64_t , void *, uint32_t))
        HccpDlsym(gUrmaApiHandle, "urma_set_jfc_opt");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaSetJfcOpt, "urma_set_jfc_opt");

    gUrmaOps.rsUrmaActiveJfc = (urma_status_t (*)(urma_jfc_t *))
        HccpDlsym(gUrmaApiHandle, "urma_active_jfc");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaActiveJfc, "urma_active_jfc");

    gUrmaOps.rsUrmaGetJfcOpt = (urma_status_t (*)(urma_jfc_t *, uint64_t , void *, uint32_t))
        HccpDlsym(gUrmaApiHandle, "urma_get_jfc_opt");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaGetJfcOpt, "urma_get_jfc_opt");

    gUrmaOps.rsUrmaDeactiveJfc = (urma_status_t (*)(urma_jfc_t *))
        HccpDlsym(gUrmaApiHandle, "urma_deactive_jfc");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaDeactiveJfc, "urma_deactive_jfc");

    gUrmaOps.rsUrmaFreeJfc = (urma_status_t (*)(urma_jfc_t *))
        HccpDlsym(gUrmaApiHandle, "urma_free_jfc");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaFreeJfc, "urma_free_jfc");
#endif
    return 0;
}

STATIC int RsUrmaSegmentApiInit(void)
{
#ifndef CA_CONFIG_LLT
    gUrmaOps.rsUrmaAllocTokenId = (urma_token_id_t *(*)(urma_context_t *))
        HccpDlsym(gUrmaApiHandle, "urma_alloc_token_id");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaAllocTokenId, "urma_alloc_token_id");

    gUrmaOps.rsUrmaFreeTokenId = (urma_status_t (*)(urma_token_id_t *))
        HccpDlsym(gUrmaApiHandle, "urma_free_token_id");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaFreeTokenId, "urma_free_token_id");

    gUrmaOps.rsUrmaRegisterSeg = (urma_target_seg_t *(*)(urma_context_t *, urma_seg_cfg_t *))
        HccpDlsym(gUrmaApiHandle, "urma_register_seg");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaRegisterSeg, "urma_register_seg");

    gUrmaOps.rsUrmaUnregisterSeg = (urma_status_t (*)(urma_target_seg_t *))
        HccpDlsym(gUrmaApiHandle, "urma_unregister_seg");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaUnregisterSeg, "urma_unregister_seg");

    gUrmaOps.rsUrmaImportSeg = (urma_target_seg_t *(*)(urma_context_t *, urma_seg_t *,
        urma_token_t *, uint64_t, urma_import_seg_flag_t))
        HccpDlsym(gUrmaApiHandle, "urma_import_seg");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaImportSeg, "urma_import_seg");

    gUrmaOps.rsUrmaUnimportSeg = (urma_status_t (*)(urma_target_seg_t *))
        HccpDlsym(gUrmaApiHandle, "urma_unimport_seg");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaUnimportSeg, "urma_unimport_seg");
#endif
    return 0;
}

STATIC int RsUrmaDataApiInit(void)
{
#ifndef CA_CONFIG_LLT
    gUrmaOps.rsUrmaPostJettySendWr = (urma_status_t (*)(urma_jetty_t *, urma_jfs_wr_t *, urma_jfs_wr_t **))
        HccpDlsym(gUrmaApiHandle, "urma_post_jetty_send_wr");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaPostJettySendWr, "urma_post_jetty_send_wr");

    gUrmaOps.rsUrmaPostJettyRecvWr = (urma_status_t (*)(urma_jetty_t *, urma_jfr_wr_t *, urma_jfr_wr_t **))
        HccpDlsym(gUrmaApiHandle, "urma_post_jetty_recv_wr");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaPostJettyRecvWr, "urma_post_jetty_recv_wr");

    gUrmaOps.rsUrmaPollJfc = (int (*)(urma_jfc_t *, int, urma_cr_t *))
        HccpDlsym(gUrmaApiHandle, "urma_poll_jfc");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaPollJfc, "urma_poll_jfc");

    gUrmaOps.rsUrmaRearmJfc = (urma_status_t (*)(urma_jfc_t *, bool))
        HccpDlsym(gUrmaApiHandle, "urma_rearm_jfc");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaRearmJfc, "urma_rearm_jfc");

    gUrmaOps.rsUrmaWaitJfc = (int (*)(urma_jfce_t *, uint32_t, int, urma_jfc_t *[]))
        HccpDlsym(gUrmaApiHandle, "urma_wait_jfc");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaWaitJfc, "urma_wait_jfc");

    gUrmaOps.rsUrmaAckJfc = (void (*)(urma_jfc_t *[], uint32_t [], uint32_t))
        HccpDlsym(gUrmaApiHandle, "urma_ack_jfc");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaAckJfc, "urma_ack_jfc");

    gUrmaOps.rsUrmaUserCtl = (urma_status_t (*)(urma_context_t *, urma_user_ctl_in_t *, urma_user_ctl_out_t *))
        HccpDlsym(gUrmaApiHandle, "urma_user_ctl");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaUserCtl, "urma_user_ctl");

    gUrmaOps.rsUrmaGetTpList = (urma_status_t (*)(urma_context_t *, urma_get_tp_cfg_t *, uint32_t *,
        urma_tp_info_t *))HccpDlsym(gUrmaApiHandle, "urma_get_tp_list");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaGetTpList, "urma_get_tp_list");

    gUrmaOps.rsUrmaGetTpAttr = (urma_status_t (*)(const urma_context_t *, const uint64_t, uint8_t *, uint32_t *,
        urma_tp_attr_value_t *))HccpDlsym(gUrmaApiHandle, "urma_get_tp_attr");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaGetTpAttr, "urma_get_tp_attr");

    gUrmaOps.rsUrmaSetTpAttr = (urma_status_t (*)(const urma_context_t *, const uint64_t , const uint8_t,
        const uint32_t, const urma_tp_attr_value_t *))HccpDlsym(gUrmaApiHandle, "urma_set_tp_attr");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaSetTpAttr, "urma_set_tp_attr");

    gUrmaOps.rsUrmaImportJettyEx = (urma_target_jetty_t *(*)(urma_context_t *, urma_rjetty_t *, urma_token_t *,
        urma_import_jetty_ex_cfg_t *))HccpDlsym(gUrmaApiHandle, "urma_import_jetty_ex");
    DL_API_RET_IS_NULL_CHECK(gUrmaOps.rsUrmaImportJettyEx, "urma_import_jetty_ex");
#endif
    return 0;
}

STATIC int RsOpenUrmaSo(void)
{
    pthread_mutex_lock(&gUrmaApiLock);
#ifndef CA_CONFIG_LLT
    if (gUrmaApiHandle == NULL) {
        gUrmaApiHandle = HccpDlopen("liburma.so.0", RTLD_NOW);
        if (gUrmaApiHandle != NULL) {
            goto out;
        }

        gUrmaApiHandle = HccpDlopen("/lib64/liburma.so.0", RTLD_NOW);
        if (gUrmaApiHandle != NULL) {
            goto out;
        }
        pthread_mutex_unlock(&gUrmaApiLock);
        return -EINVAL;
    } else {
        hccp_run_info("urma_api dlopen again, gUrmaApiRefcnt:%d", gUrmaApiRefcnt + 1);
    }
out:
#endif
    gUrmaApiRefcnt++;
    pthread_mutex_unlock(&gUrmaApiLock);
    return 0;
}

STATIC void RsCloseUrmaSo(void)
{
    pthread_mutex_lock(&gUrmaApiLock);
#ifndef CA_CONFIG_LLT
    if (gUrmaApiHandle != NULL) {
        gUrmaApiRefcnt--;
        if (gUrmaApiRefcnt > 0) {
            goto out;
        }

        hccp_run_info("dlclose urma_api, gUrmaApiRefcnt:%d", gUrmaApiRefcnt);
        (void)HccpDlclose(gUrmaApiHandle);
        gUrmaApiHandle = NULL;
        gUrmaApiRefcnt = 0;
    }
out:
#endif
    pthread_mutex_unlock(&gUrmaApiLock);
    return;
}

STATIC int RsUrmaApiInit(void)
{
    int ret;

    ret = RsOpenUrmaSo();
    CHK_PRT_RETURN(ret, hccp_err("HccpDlopen[liburma.so] failed! ret=[%d], "
    "Please check network adapter driver has been installed", ret), ret);

    ret = RsUrmaDeviceApiInit();
    if (ret != 0) {
        hccp_err("[rs_urma_device_api_init]HccpDlopen failed! ret=[%d]", ret);
        RsCloseUrmaSo();
        return ret;
    }

    ret = RsUrmaJettyApiInit();
    if (ret != 0) {
        hccp_err("[rs_urma_jetty_api_init]HccpDlopen failed! ret=[%d]", ret);
        RsCloseUrmaSo();
        return ret;
    }

    ret = RsUrmaJfcApiInit();
    if (ret != 0) {
        hccp_err("[rs_urma_jfc_api_init]HccpDlopen failed! ret=[%d]", ret);
        RsCloseUrmaSo();
        return ret;
    }

    ret = RsUrmaSegmentApiInit();
    if (ret != 0) {
        hccp_err("[rs_urma_segment_api_init]HccpDlopen failed! ret=[%d]", ret);
        RsCloseUrmaSo();
        return ret;
    }

    ret = RsUrmaDataApiInit();
    if (ret != 0) {
        hccp_err("[rs_urma_data_api_init]HccpDlopen failed! ret=[%d]", ret);
        RsCloseUrmaSo();
        return ret;
    }

    return 0;
}

int RsUbApiInit(void)
{
    int ret;

    ret = RsUrmaApiInit();
    CHK_PRT_RETURN(ret, hccp_err("rs_urma_api_init failed! ret=[%d]", ret), ret);

    return 0;
}

int RsUrmaInit(urma_init_attr_t *conf)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret = 0;
    clock_gettime(CLOCK_REALTIME, &t0);

    if (gUrmaOps.rsUrmaInit == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_init is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaInit(conf);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_init cost [%llu]ns", diff);
    return ret;
}

int RsUrmaUninit(void)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret = 0;
    clock_gettime(CLOCK_REALTIME, &t0);

    if (gUrmaOps.rsUrmaUninit == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_uninit is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaUninit();
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_uninit cost [%llu]ns", diff);
    return ret;
}

urma_device_t **RsUrmaGetDeviceList(int *numDevices)
{
    struct timespec t0, t1;
    uint64_t diff;
    urma_device_t **ret;
    clock_gettime(CLOCK_REALTIME, &t0);

    if (gUrmaOps.rsUrmaGetDeviceList == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_get_device_list is null");
        return NULL;
#endif
    }
    ret = gUrmaOps.rsUrmaGetDeviceList(numDevices);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_get_device_list cost [%llu]ns, numDevices[%d]", diff, *numDevices);
    return ret;
}

urma_device_t *RsUrmaGetDeviceByEid(urma_eid_t eid, urma_transport_type_t type)
{
    struct timespec t0, t1;
    uint64_t diff;
    urma_device_t *ret;
    clock_gettime(CLOCK_REALTIME, &t0);

    if (gUrmaOps.rsUrmaGetDeviceByEid == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_get_device_by_eid is null");
        return NULL;
#endif
    }
    ret = gUrmaOps.rsUrmaGetDeviceByEid(eid, type);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_get_device_by_eid cost [%llu]ns, eid[%llx:%llx], type[%d]",
        diff, eid.in6.subnet_prefix, eid.in6.interface_id, type);
    return ret;
}

void RsUrmaFreeDeviceList(urma_device_t **deviceList)
{
    struct timespec t0, t1;
    uint64_t diff;
    clock_gettime(CLOCK_REALTIME, &t0);

    if (gUrmaOps.rsUrmaFreeDeviceList == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_free_device_list is null");
        return;
#endif
    }
    gUrmaOps.rsUrmaFreeDeviceList(deviceList);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_free_device_list cost [%llu]ns", diff);
}

urma_eid_info_t *RsUrmaGetEidList(urma_device_t *dev, uint32_t *cnt)
{
    struct timespec t0, t1;
    uint64_t diff;
    urma_eid_info_t *ret;
    clock_gettime(CLOCK_REALTIME, &t0);

    if (gUrmaOps.rsUrmaGetEidList == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_get_eid_list is null");
        return NULL;
#endif
    }
    ret = gUrmaOps.rsUrmaGetEidList(dev, cnt);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_get_eid_list cost [%llu]ns, dev_name[%s], cnt[%u]", diff, dev->name, *cnt);
    return ret;
}

void RsUrmaFreeEidList(urma_eid_info_t *eidList)
{
    struct timespec t0, t1;
    uint64_t diff;
    clock_gettime(CLOCK_REALTIME, &t0);

    if (gUrmaOps.rsUrmaFreeEidList == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_free_eid_list is null");
        return;
#endif
    }
    gUrmaOps.rsUrmaFreeEidList(eidList);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_free_eid_list cost [%llu]ns", diff);
}

int RsUrmaQueryDevice(urma_device_t *dev, urma_device_attr_t *devAttr)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaQueryDevice == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_query_device is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaQueryDevice(dev, devAttr);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_query_device cost [%llu]ns, dev_name[%s]", diff, dev->name);
    return ret;
}

int RsUrmaGetEidByIp(const urma_context_t *ctx, const urma_net_addr_t *netAddr, urma_eid_t *eid)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaGetEidByIp == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_get_eid_by_ip is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaGetEidByIp(ctx, netAddr, eid);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_get_eid_by_ip cost [%llu]ns, eid[%llx:%llx]", diff, eid->in6.subnet_prefix, eid->in6.interface_id);
    return ret;
}

int RsUrmaGetSmac(const urma_context_t *ctx, uint8_t *mac)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaGetSmac == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rsUrmaGetSmac is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaGetSmac(ctx, mac);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_get_smac cost [%llu]ns, eid[%llx:%llx]",
        diff, ctx->eid.in6.subnet_prefix, ctx->eid.in6.interface_id);
    return ret;
}

int RsUrmaGetDmac(const urma_context_t *ctx, const urma_net_addr_t *netaddr, uint8_t *mac)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaGetDmac == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rsUrmaGetDmac is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaGetDmac(ctx, netaddr, mac);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_get_dmac cost [%llu]ns, eid[%llx:%llx]",
        diff, ctx->eid.in6.subnet_prefix, ctx->eid.in6.interface_id);
    return ret;
}

urma_context_t *RsUrmaCreateContext(urma_device_t *dev, uint32_t eidIndex)
{
    struct timespec t0, t1;
    uint64_t diff;
    urma_context_t *ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaCreateContext == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_create_context is null");
        return NULL;
#endif
    }
    ret = gUrmaOps.rsUrmaCreateContext(dev, eidIndex);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_create_context cost [%llu]ns, dev_name[%s], eid_idx[%u]",
        diff, dev->name, eidIndex);
    return ret;
}

int RsUrmaDeleteContext(urma_context_t *ctx)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaDeleteContext == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_delete_context is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaDeleteContext(ctx);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_delete_context cost [%llu]ns", diff);
    return ret;
}

urma_jfr_t *RsUrmaCreateJfr(urma_context_t *ctx, urma_jfr_cfg_t *jfrCfg)
{
    struct timespec t0, t1;
    uint64_t diff;
    urma_jfr_t *ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaCreateJfr == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_create_jfr is null");
        return NULL;
#endif
    }
    ret = gUrmaOps.rsUrmaCreateJfr(ctx, jfrCfg);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_create_jfr cost [%llu]ns, eid[%llx:%llx]",
        diff, ctx->eid.in6.subnet_prefix, ctx->eid.in6.interface_id);
    return ret;
}

int RsUrmaDeleteJfr(urma_jfr_t *jfr)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaDeleteJfr == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_delete_jfr is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaDeleteJfr(jfr);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_delete_jfr cost [%llu]ns", diff);
    return ret;
}

urma_jfc_t *RsUrmaCreateJfc(urma_context_t *ctx, urma_jfc_cfg_t *jfcCfg)
{
    struct timespec t0, t1;
    uint64_t diff;
    urma_jfc_t *ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaCreateJfc == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_create_jfc is null");
        return NULL;
#endif
    }
    ret = gUrmaOps.rsUrmaCreateJfc(ctx, jfcCfg);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_create_jfc cost [%llu]ns, eid[%llx:%llx]",
        diff, ctx->eid.in6.subnet_prefix, ctx->eid.in6.interface_id);
    return ret;
}

int RsUrmaModifyJfc(urma_jfc_t *jfc, urma_jfc_attr_t *attr)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaModifyJfc == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_modify_jfc is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaModifyJfc(jfc, attr);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_modify_jfc cost [%llu]ns", diff);
    return ret;
}

int RsUrmaDeleteJfc(urma_jfc_t *jfc)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaDeleteJfc == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_delete_jfc is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaDeleteJfc(jfc);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_delete_jfc cost [%llu]ns", diff);
    return ret;
}

urma_jetty_t *RsUrmaCreateJetty(urma_context_t *ctx, urma_jetty_cfg_t *jettyCfg)
{
    struct timespec t0, t1;
    uint64_t diff;
    urma_jetty_t *ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaCreateJetty == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_create_jetty is null");
        return NULL;
#endif
    }
    ret = gUrmaOps.rsUrmaCreateJetty(ctx, jettyCfg);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_create_jetty cost [%llu]ns, eid[%llx:%llx], jetty_id[%u]",
        diff, ctx->eid.in6.subnet_prefix, ctx->eid.in6.interface_id, ret->jetty_id.id);
    return ret;
}

int RsUrmaModifyJetty(urma_jetty_t *jetty, urma_jetty_attr_t *attr)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaModifyJetty == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_modify_jetty is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaModifyJetty(jetty, attr);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_modify_jetty cost [%llu]ns", diff);
    return ret;
}

int RsUrmaQueryJetty(urma_jetty_t *jetty, urma_jetty_cfg_t *cfg, urma_jetty_attr_t *attr)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaQueryJetty == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_query_jetty is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaQueryJetty(jetty, cfg, attr);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_query_jetty cost [%llu]ns", diff);
    return ret;
}

int RsUrmaDeleteJetty(urma_jetty_t *jetty)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaDeleteJetty == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_delete_jetty is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaDeleteJetty(jetty);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_delete_jetty cost [%llu]ns", diff);
    return ret;
}

urma_target_jetty_t *RsUrmaImportJetty(urma_context_t *ctx, urma_rjetty_t *rjetty,
                                          urma_token_t *tokenValue)
{
    struct timespec t0, t1;
    uint64_t diff;
    urma_target_jetty_t *ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaImportJetty == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_import_jetty is null");
        return NULL;
#endif
    }
    ret = gUrmaOps.rsUrmaImportJetty(ctx, rjetty, tokenValue);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_import_jetty cost [%llu]ns, eid[%llx:%llx], rjetty_id[%u]",
        diff, ctx->eid.in6.subnet_prefix, ctx->eid.in6.interface_id, rjetty->jetty_id.id);
    return ret;
}

int RsUrmaUnimportJetty(urma_target_jetty_t *tjetty)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaUnimportJetty == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_unimport_jetty is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaUnimportJetty(tjetty);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_unimport_jetty cost [%llu]ns", diff);
    return ret;
}

int RsUrmaBindJetty(urma_jetty_t *jetty, urma_target_jetty_t *tjetty)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaBindJetty == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_bind_jetty is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaBindJetty(jetty, tjetty);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_bind_jetty cost [%llu]ns", diff);
    return ret;
}

int RsUrmaUnbindJetty(urma_jetty_t *jetty)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaUnbindJetty == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_unbind_jetty is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaUnbindJetty(jetty);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_unbind_jetty cost [%llu]ns", diff);
    return ret;
}

int RsUrmaFlushJetty(urma_jetty_t *jetty, int crCnt, urma_cr_t *cr)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaFlushJetty == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_flush_jetty is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaFlushJetty(jetty, crCnt, cr);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_flush_jetty cost [%llu]ns", diff);
    return ret;
}

urma_jfce_t *RsUrmaCreateJfce(urma_context_t *ctx)
{
    struct timespec t0, t1;
    uint64_t diff;
    urma_jfce_t *ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaCreateJfce == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_create_jfce is null");
        return NULL;
#endif
    }
    ret = gUrmaOps.rsUrmaCreateJfce(ctx);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_create_jfce cost [%llu]ns, eid[%llx:%llx]",
        diff, ctx->eid.in6.subnet_prefix, ctx->eid.in6.interface_id);
    return ret;
}

int RsUrmaDeleteJfce(urma_jfce_t *jfce)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaDeleteJfce == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_delete_jfce is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaDeleteJfce(jfce);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_delete_jfce cost [%llu]ns", diff);
    return ret;
}

int RsUrmaGetAsyncEvent(urma_context_t *ctx, urma_async_event_t *event)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaGetAsyncEvent == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_get_async_event is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaGetAsyncEvent(ctx, event);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_get_async_event cost [%llu]ns", diff);
    return ret;
}

void RsUrmaAckAsyncEvent(urma_async_event_t *event)
{
    struct timespec t0, t1;
    uint64_t diff;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaAckAsyncEvent == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_ack_async_event is null");
        return;
#endif
    }
    gUrmaOps.rsUrmaAckAsyncEvent(event);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_ack_async_event cost [%llu]ns", diff);
}

urma_token_id_t *RsUrmaAllocTokenId(urma_context_t *ctx)
{
    struct timespec t0, t1;
    uint64_t diff;
    urma_token_id_t *ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaAllocTokenId == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_alloc_token_id is null");
        return NULL;
#endif
    }
    ret = gUrmaOps.rsUrmaAllocTokenId(ctx);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_alloc_token_id cost [%llu]ns, eid[%llx:%llx]",
        diff, ctx->eid.in6.subnet_prefix, ctx->eid.in6.interface_id);
    return ret;
}

int RsUrmaFreeTokenId(urma_token_id_t *tokenId)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaFreeTokenId == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_free_token_id is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaFreeTokenId(tokenId);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_free_token_id cost [%llu]ns", diff);
    return ret;
}

urma_target_seg_t *RsUrmaRegisterSeg(urma_context_t *ctx, urma_seg_cfg_t *segCfg)
{
    struct timespec t0, t1;
    uint64_t diff;
    urma_target_seg_t *ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaRegisterSeg == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_register_seg is null");
        return NULL;
#endif
    }
    ret = gUrmaOps.rsUrmaRegisterSeg(ctx, segCfg);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_register_seg cost [%llu]ns, eid[%llx:%llx], size[%llu]",
        diff, ctx->eid.in6.subnet_prefix, ctx->eid.in6.interface_id, segCfg->len);
    return ret;
}

int RsUrmaUnregisterSeg(urma_target_seg_t *targetSeg)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaUnregisterSeg == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_unregister_seg is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaUnregisterSeg(targetSeg);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_unregister_seg cost [%llu]ns", diff);
    return ret;
}

urma_target_seg_t *RsUrmaImportSeg(urma_context_t *ctx, urma_seg_t *seg, urma_token_t *tokenValue,
                                      uint64_t addr, urma_import_seg_flag_t flag)
{
    struct timespec t0, t1;
    uint64_t diff;
    urma_target_seg_t *ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaImportSeg == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_import_seg is null");
        return NULL;
#endif
    }
    ret = gUrmaOps.rsUrmaImportSeg(ctx, seg, tokenValue, addr, flag);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_import_seg cost [%llu]ns, eid[%llx:%llx], size[%llu]",
        diff, ctx->eid.in6.subnet_prefix, ctx->eid.in6.interface_id, seg->len);
    return ret;
}

int RsUrmaUnimportSeg(urma_target_seg_t *tseg)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaUnimportSeg == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_unimport_seg is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaUnimportSeg(tseg);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_import_seg cost [%llu]ns", diff);
    return ret;
}

int RsUrmaPostJettySendWr(urma_jetty_t *jetty, urma_jfs_wr_t *wr, urma_jfs_wr_t **badWr)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaPostJettySendWr == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_post_jetty_send_wr is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaPostJettySendWr(jetty, wr, badWr);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_post_jetty_send_wr cost [%llu]ns, eid[%llx:%llx], jetty_id[%u]",
        diff, jetty->urma_ctx->eid.in6.subnet_prefix, jetty->urma_ctx->eid.in6.interface_id, jetty->jetty_id.id);
    return ret;
}

int RsUrmaPostJettyRecvWr(urma_jetty_t *jetty, urma_jfr_wr_t *wr, urma_jfr_wr_t **badWr)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaPostJettyRecvWr == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_post_jetty_recv_wr is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaPostJettyRecvWr(jetty, wr, badWr);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_post_jetty_recv_wr cost [%llu]ns, jetty_id[%u]",
        diff, jetty->jetty_id.id);
    return ret;
}

int RsUrmaPollJfc(urma_jfc_t *jfc, int crCnt, urma_cr_t *cr)
{
    if (gUrmaOps.rsUrmaPollJfc == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_poll_jfc is null");
        return -EINVAL;
#endif
    }
    return gUrmaOps.rsUrmaPollJfc(jfc, crCnt, cr);
}

int RsUrmaRearmJfc(urma_jfc_t *jfc, bool solicitedOnly)
{
    if (gUrmaOps.rsUrmaRearmJfc == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_rearm_jfc is null");
        return -EINVAL;
#endif
    }
    return gUrmaOps.rsUrmaRearmJfc(jfc, solicitedOnly);
}

int RsUrmaWaitJfc(urma_jfce_t *jfce, uint32_t jfcCnt, int timeOut, urma_jfc_t *jfc[])
{
    if (gUrmaOps.rsUrmaWaitJfc == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_wait_jfc is null");
        return -EINVAL;
#endif
    }
    return gUrmaOps.rsUrmaWaitJfc(jfce, jfcCnt, timeOut, jfc);
}

void RsUrmaAckJfc(urma_jfc_t *jfc[], uint32_t nevents[], uint32_t jfcCnt)
{
    if (gUrmaOps.rsUrmaAckJfc == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_ack_jfc is null");
        return;
#endif
    }
    gUrmaOps.rsUrmaAckJfc(jfc, nevents, jfcCnt);
}

int RsUrmaUserCtl(urma_context_t *ctx, urma_user_ctl_in_t *in, urma_user_ctl_out_t *out)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaUserCtl == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_user_ctl is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaUserCtl(ctx, in, out);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_user_ctl cost [%llu]ns, eid[%llx:%llx], urma_op[%u]",
        diff, ctx->eid.in6.subnet_prefix, ctx->eid.in6.interface_id, in->opcode);
    return ret;
}

int RsUrmaGetTpList(urma_context_t *ctx, urma_get_tp_cfg_t *cfg, uint32_t *tpCnt, urma_tp_info_t *tpList)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaGetTpList == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_get_tp_list is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaGetTpList(ctx, cfg, tpCnt, tpList);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_get_tp_list cost [%llu]ns, local_eid[%llx:%llx], peer_eid[%llx:%llx]",
        diff, cfg->local_eid.in6.subnet_prefix, cfg->local_eid.in6.interface_id,
        cfg->peer_eid.in6.subnet_prefix, cfg->peer_eid.in6.interface_id);
    return ret;
}

int RsUrmaGetTpAttr(const urma_context_t *ctx, const uint64_t tpHandle, uint8_t *tpAttrCnt,
    uint32_t *tpAttrBitmap, urma_tp_attr_value_t *tpAttr)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaGetTpAttr == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_get_tp_attr is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaGetTpAttr(ctx, tpHandle, tpAttrCnt, tpAttrBitmap, tpAttr);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_get_tp_attr cost [%llu]ns, eid[%llx:%llx], tp_handle[%llu]",
        diff, ctx->eid.in6.subnet_prefix, ctx->eid.in6.interface_id, tpHandle);
    return ret;
}

int RsUrmaSetTpAttr(const urma_context_t *ctx, const uint64_t tpHandle, const uint8_t tpAttrCnt,
    const uint32_t tpAttrBitmap, const urma_tp_attr_value_t *tpAttr)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaSetTpAttr == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_set_tp_attr is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaSetTpAttr(ctx, tpHandle, tpAttrCnt, tpAttrBitmap, tpAttr);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_set_tp_attr cost [%llu]ns, eid[%llx:%llx], tp_handle[%llu]",
        diff, ctx->eid.in6.subnet_prefix, ctx->eid.in6.interface_id, tpHandle);
    return ret;
}

urma_target_jetty_t *RsUrmaImportJettyEx(urma_context_t *ctx, urma_rjetty_t *rjetty, urma_token_t *tokenValue,
    urma_import_jetty_ex_cfg_t *cfg)
{
    struct timespec t0, t1;
    uint64_t diff;
    urma_target_jetty_t *ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaImportJettyEx == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_import_jetty_ex is null");
        return NULL;
#endif
    }
    ret = gUrmaOps.rsUrmaImportJettyEx(ctx, rjetty, tokenValue, cfg);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_import_jetty_ex cost [%llu]ns, eid[%llx:%llx], rjetty_id[%u]",
        diff, ctx->eid.in6.subnet_prefix, ctx->eid.in6.interface_id, rjetty->jetty_id.id);
    return ret;
}

int RsUrmaDeleteJettyBatch(urma_jetty_t **jettyArr, int jettyNum, urma_jetty_t **badJetty)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaDeleteJettyBatch == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_delete_jetty_batch is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaDeleteJettyBatch(jettyArr, jettyNum, badJetty);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_delete_jetty_batch cost [%llu]ns, jetty_num[%d]",
        diff, jettyNum);
    return ret;
}

int RsUrmaDeleteJfrBatch(urma_jfr_t **jfrArr, int jfrNum, urma_jfr_t **badJfr)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaDeleteJfrBatch == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_delete_jfr_batch is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaDeleteJfrBatch(jfrArr, jfrNum, badJfr);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_delete_jfr_batch cost [%llu]ns, jfr_num[%d]",
        diff, jfrNum);
    return ret;
}

int RsUrmaAllocJetty(urma_context_t *urmaCtx, urma_jetty_cfg_t *cfg, urma_jetty_t **jetty)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaAllocJetty == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_alloc_jetty is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaAllocJetty(urmaCtx, cfg, jetty);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_alloc_jetty cost [%llu]ns, eid[%llx:%llx]",
        diff, urmaCtx->eid.in6.subnet_prefix, urmaCtx->eid.in6.interface_id);
    return ret;
}

int RsUrmaSetJettyOpt(urma_jetty_t *jetty, uint64_t opt, void *buf, uint32_t len)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaSetJettyOpt == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_set_jetty_opt is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaSetJettyOpt(jetty, opt, buf, len);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_set_jetty_opt cost [%llu]ns, eid[%llx:%llx]",
        diff, jetty->urma_ctx->eid.in6.subnet_prefix, jetty->urma_ctx->eid.in6.interface_id);
    return ret;
}

int RsUrmaActiveJetty(urma_jetty_t *jetty)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaActiveJetty == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_active_jetty is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaActiveJetty(jetty);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_active_jetty cost [%llu]ns, eid[%llx:%llx]",
        diff, jetty->urma_ctx->eid.in6.subnet_prefix, jetty->urma_ctx->eid.in6.interface_id);
    return ret;
}

int RsUrmaGetJettyOpt(urma_jetty_t *jetty, uint64_t opt, void *buf, uint32_t len)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaGetJettyOpt == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_get_jetty_opt is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaGetJettyOpt(jetty, opt, buf, len);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_get_jetty_opt cost [%llu]ns, eid[%llx:%llx]",
        diff, jetty->urma_ctx->eid.in6.subnet_prefix, jetty->urma_ctx->eid.in6.interface_id);
    return ret;
}

int RsUrmaDeactiveJetty(urma_jetty_t *jetty)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaDeactiveJetty == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_deactive_jetty is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaDeactiveJetty(jetty);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_deactive_jetty cost [%llu]ns", diff);
    return ret;
}

int RsUrmaFreeJetty(urma_jetty_t *jetty)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaFreeJetty == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_free_jetty is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaFreeJetty(jetty);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_free_jetty cost [%llu]ns", diff);
    return ret;
}

int RsUrmaAllocJfc(urma_context_t *urmaCtx, urma_jfc_cfg_t *cfg, urma_jfc_t **jfc)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaAllocJfc == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_alloc_jfc is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaAllocJfc(urmaCtx, cfg, jfc);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_alloc_jfc cost [%llu]ns, eid[%llx:%llx]",
        diff, urmaCtx->eid.in6.subnet_prefix, urmaCtx->eid.in6.interface_id);
    return ret;
}

int RsUrmaSetJfcOpt(urma_jfc_t *jfc, uint64_t opt, void *buf, uint32_t len)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaSetJfcOpt == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_set_jfc_opt is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaSetJfcOpt(jfc, opt, buf, len);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_set_jfc_opt cost [%llu]ns, eid[%llx:%llx]",
        diff, jfc->urma_ctx->eid.in6.subnet_prefix, jfc->urma_ctx->eid.in6.interface_id);
    return ret;
}

int RsUrmaActiveJfc(urma_jfc_t *jfc)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaActiveJfc == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_active_jfc is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaActiveJfc(jfc);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_active_jfc cost [%llu]ns, eid[%llx:%llx]",
        diff, jfc->urma_ctx->eid.in6.subnet_prefix, jfc->urma_ctx->eid.in6.interface_id);
    return ret;
}

int RsUrmaGetJfcOpt(urma_jfc_t *jfc, uint64_t opt, void *buf, uint32_t len)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaGetJfcOpt == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_get_jfc_opt is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaGetJfcOpt(jfc, opt, buf, len);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_get_jfc_opt cost [%llu]ns, eid[%llx:%llx]",
        diff, jfc->urma_ctx->eid.in6.subnet_prefix, jfc->urma_ctx->eid.in6.interface_id);
    return ret;
}

int RsUrmaDeactiveJfc(urma_jfc_t *jfc)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaDeactiveJfc == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_deactive_jfc is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaDeactiveJfc(jfc);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_deactive_jfc cost [%llu]ns", diff);
    return ret;
}

int RsUrmaFreeJfc(urma_jfc_t *jfc)
{
    struct timespec t0, t1;
    uint64_t diff;
    int ret;
    clock_gettime(CLOCK_REALTIME, &t0);
    if (gUrmaOps.rsUrmaFreeJfc == NULL) {
#ifndef CA_CONFIG_LLT
        hccp_err("rs_urma_free_jfc is null");
        return -EINVAL;
#endif
    }
    ret = gUrmaOps.rsUrmaFreeJfc(jfc);
    clock_gettime(CLOCK_REALTIME, &t1);
    diff = ((t1.tv_sec - t0.tv_sec) * 1000 * 1000 * 1000) + (t1.tv_nsec - t0.tv_nsec);
    hccp_run_info("[705dfx]urma_free_jfc cost [%llu]ns", diff);
    return ret;
}
