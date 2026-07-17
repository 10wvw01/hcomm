/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

/*
 * This translation unit exists solely to guard against ABI/ layout incompatible
 * changes in the underlying ubengine (urma/udma) headers.  Every struct that the
 * rs / rdma_service code touches directly (by accessing members, copying, or
 * passing to the urma/udma API) is pinned here with _Static_assert checks on
 * member offsets and overall sizes.  If a header upgrade reorders, inserts, or
 * resizes fields, the build will fail immediately at compile time.
 *
 * Headers covered:  urma_opcode.h / urma_types.h / udma_u_ctl.h
 *                  ibv_extend.h (nda)
 * (external_depends/ubengine, external_depends/nda)
 */

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <pthread.h>
#ifndef __cplusplus
#include <stdatomic.h>
#else
#include <atomic>
#endif
#include <sys/socket.h>
#include <arpa/inet.h>

#include <urma_opcode.h>
#include <urma_types.h>
#include <udma_u_ctl.h>
#include <infiniband/verbs.h>
#include "ibv_extend.h"

/* Convenience macro to keep the assertions readable. */
#define URMA_CHECK_OFF(type, member, expected) \
    _Static_assert(offsetof(type, member) == (expected), \
        "ABI break: offset of " #type "::" #member " changed (expected " #expected ")")
#define URMA_CHECK_SIZE(type, expected) \
    _Static_assert(sizeof(type) == (expected), \
        "ABI break: sizeof(" #type ") changed (expected " #expected ")")

/* =========================================================================
 *  Completion record – urma_cr_t
 *  Returned by urma_poll_jfc / urma_flush_jetty and parsed in rs_ub_dfx.c,
 *  rs_ping_urma.c etc.
 * ========================================================================= */
URMA_CHECK_OFF(urma_cr_t, status, 0);
URMA_CHECK_OFF(urma_cr_t, user_ctx, 8);
URMA_CHECK_OFF(urma_cr_t, opcode, 16);
URMA_CHECK_OFF(urma_cr_t, flag, 20);
URMA_CHECK_OFF(urma_cr_t, completion_len, 24);
URMA_CHECK_OFF(urma_cr_t, local_id, 28);
URMA_CHECK_OFF(urma_cr_t, remote_id, 32);
URMA_CHECK_OFF(urma_cr_t, imm_data, 56);
URMA_CHECK_OFF(urma_cr_t, invalid_token, 56);
URMA_CHECK_OFF(urma_cr_t, tpn, 64);
URMA_CHECK_OFF(urma_cr_t, user_data, 72);
URMA_CHECK_SIZE(urma_cr_t, 80);

URMA_CHECK_SIZE(urma_cr_flag_t, 1);
URMA_CHECK_SIZE(urma_cr_token_t, 8);

/* =========================================================================
 *  JFS work request – urma_jfs_wr_t
 *  Built in RsUbCtxInitJfsWr / RsUbCtxInitRwWr and posted via udma user-ctl.
 * ========================================================================= */
URMA_CHECK_OFF(urma_jfs_wr_t, opcode, 0);
URMA_CHECK_OFF(urma_jfs_wr_t, flag, 4);
URMA_CHECK_OFF(urma_jfs_wr_t, tjetty, 8);
URMA_CHECK_OFF(urma_jfs_wr_t, user_ctx, 16);
URMA_CHECK_OFF(urma_jfs_wr_t, rw, 24);
URMA_CHECK_OFF(urma_jfs_wr_t, send, 24);
URMA_CHECK_OFF(urma_jfs_wr_t, cas, 24);
URMA_CHECK_OFF(urma_jfs_wr_t, faa, 24);
URMA_CHECK_OFF(urma_jfs_wr_t, next, 72);
URMA_CHECK_SIZE(urma_jfs_wr_t, 80);

URMA_CHECK_SIZE(urma_jfs_wr_flag_t, 4);

/* rw / send sub-structures */
URMA_CHECK_OFF(urma_rw_wr_t, src, 0);
URMA_CHECK_OFF(urma_rw_wr_t, dst, 16);
URMA_CHECK_OFF(urma_rw_wr_t, target_hint, 32);
URMA_CHECK_OFF(urma_rw_wr_t, notify_data, 40);
URMA_CHECK_SIZE(urma_rw_wr_t, 48);

URMA_CHECK_OFF(urma_send_wr_t, src, 0);
URMA_CHECK_OFF(urma_send_wr_t, target_hint, 16);
URMA_CHECK_OFF(urma_send_wr_t, imm_data, 24);
URMA_CHECK_OFF(urma_send_wr_t, tseg, 32);
URMA_CHECK_SIZE(urma_send_wr_t, 40);

URMA_CHECK_SIZE(urma_cas_wr_t, 32);
URMA_CHECK_SIZE(urma_faa_wr_t, 24);

/* =========================================================================
 *  JFR work request – urma_jfr_wr_t
 * ========================================================================= */
URMA_CHECK_OFF(urma_jfr_wr_t, src, 0);
URMA_CHECK_OFF(urma_jfr_wr_t, user_ctx, 16);
URMA_CHECK_OFF(urma_jfr_wr_t, next, 24);
URMA_CHECK_SIZE(urma_jfr_wr_t, 32);

URMA_CHECK_SIZE(urma_jfr_wr_flag_t, 4);

/* =========================================================================
 *  Scatter-gather entries – urma_sge_t / urma_sg_t
 *  Filled in RsUbCtxFillLsge / RsUbCtxFillRsge and ping code.
 * ========================================================================= */
URMA_CHECK_OFF(urma_sge_t, addr, 0);
URMA_CHECK_OFF(urma_sge_t, len, 8);
URMA_CHECK_OFF(urma_sge_t, tseg, 16);
URMA_CHECK_OFF(urma_sge_t, user_tseg, 24);
URMA_CHECK_SIZE(urma_sge_t, 32);

URMA_CHECK_OFF(urma_sg_t, sge, 0);
URMA_CHECK_OFF(urma_sg_t, num_sge, 8);
URMA_CHECK_SIZE(urma_sg_t, 16);

URMA_CHECK_OFF(urma_user_tseg_t, attr, 0);
URMA_CHECK_OFF(urma_user_tseg_t, token_id, 4);
URMA_CHECK_OFF(urma_user_tseg_t, token_value, 8);
URMA_CHECK_SIZE(urma_user_tseg_t, 12);

/* =========================================================================
 *  Segment configuration – urma_seg_cfg_t / urma_seg_t / urma_target_seg_t
 *  Used by RsUbInitSegCb / RsUbCtxRmemImport.
 * ========================================================================= */
URMA_CHECK_OFF(urma_seg_cfg_t, va, 0);
URMA_CHECK_OFF(urma_seg_cfg_t, len, 8);
URMA_CHECK_OFF(urma_seg_cfg_t, token_id, 16);
URMA_CHECK_OFF(urma_seg_cfg_t, token_value, 24);
URMA_CHECK_OFF(urma_seg_cfg_t, flag, 28);
URMA_CHECK_OFF(urma_seg_cfg_t, user_ctx, 32);
URMA_CHECK_OFF(urma_seg_cfg_t, iova, 40);
URMA_CHECK_SIZE(urma_seg_cfg_t, 48);

URMA_CHECK_OFF(urma_seg_t, ubva, 0);
URMA_CHECK_OFF(urma_seg_t, len, 32);
URMA_CHECK_OFF(urma_seg_t, attr, 40);
URMA_CHECK_OFF(urma_seg_t, token_id, 44);
URMA_CHECK_SIZE(urma_seg_t, 48);

URMA_CHECK_OFF(urma_target_seg_t, seg, 0);
URMA_CHECK_OFF(urma_target_seg_t, user_ctx, 48);
URMA_CHECK_OFF(urma_target_seg_t, mva, 56);
URMA_CHECK_OFF(urma_target_seg_t, urma_ctx, 64);
URMA_CHECK_OFF(urma_target_seg_t, token_id, 72);
URMA_CHECK_OFF(urma_target_seg_t, handle, 80);
URMA_CHECK_SIZE(urma_target_seg_t, 88);

URMA_CHECK_OFF(urma_ubva_t, eid, 0);
URMA_CHECK_OFF(urma_ubva_t, uasid, 16);
URMA_CHECK_OFF(urma_ubva_t, va, 20);
URMA_CHECK_SIZE(urma_ubva_t, 28);

URMA_CHECK_SIZE(urma_seg_attr_t, 4);
URMA_CHECK_SIZE(urma_reg_seg_flag_t, 4);
URMA_CHECK_SIZE(urma_import_seg_flag_t, 4);

/* =========================================================================
 *  JFC configuration – urma_jfc_cfg_t / urma_jfc_attr_t
 *  Built in RsUbCtxJfcCreate and RsUbCtxJfcCreateExt.
 * ========================================================================= */
URMA_CHECK_OFF(urma_jfc_cfg_t, depth, 0);
URMA_CHECK_OFF(urma_jfc_cfg_t, flag, 4);
URMA_CHECK_OFF(urma_jfc_cfg_t, ceqn, 8);
URMA_CHECK_OFF(urma_jfc_cfg_t, jfce, 16);
URMA_CHECK_OFF(urma_jfc_cfg_t, user_ctx, 24);
URMA_CHECK_SIZE(urma_jfc_cfg_t, 32);

URMA_CHECK_OFF(urma_jfc_attr_t, mask, 0);
URMA_CHECK_OFF(urma_jfc_attr_t, moderate_count, 4);
URMA_CHECK_OFF(urma_jfc_attr_t, moderate_period, 6);
URMA_CHECK_SIZE(urma_jfc_attr_t, 8);

URMA_CHECK_SIZE(urma_jfc_flag_t, 4);

/* =========================================================================
 *  JFS configuration – urma_jfs_cfg_t / urma_jfs_attr_t
 *  Filled in RsUbCtxFillJfsCfg.
 * ========================================================================= */
URMA_CHECK_OFF(urma_jfs_cfg_t, depth, 0);
URMA_CHECK_OFF(urma_jfs_cfg_t, flag, 4);
URMA_CHECK_OFF(urma_jfs_cfg_t, trans_mode, 8);
URMA_CHECK_OFF(urma_jfs_cfg_t, priority, 12);
URMA_CHECK_OFF(urma_jfs_cfg_t, max_sge, 13);
URMA_CHECK_OFF(urma_jfs_cfg_t, max_rsge, 14);
URMA_CHECK_OFF(urma_jfs_cfg_t, max_inline_data, 16);
URMA_CHECK_OFF(urma_jfs_cfg_t, rnr_retry, 20);
URMA_CHECK_OFF(urma_jfs_cfg_t, err_timeout, 21);
URMA_CHECK_OFF(urma_jfs_cfg_t, jfc, 24);
URMA_CHECK_OFF(urma_jfs_cfg_t, user_ctx, 32);
URMA_CHECK_SIZE(urma_jfs_cfg_t, 40);

URMA_CHECK_OFF(urma_jfs_attr_t, mask, 0);
URMA_CHECK_OFF(urma_jfs_attr_t, state, 4);
URMA_CHECK_SIZE(urma_jfs_attr_t, 8);

URMA_CHECK_SIZE(urma_jfs_flag_t, 4);

/* =========================================================================
 *  JFR configuration – urma_jfr_cfg_t / urma_jfr_attr_t
 *  Filled in RsUbCtxFillJfrCfg.
 * ========================================================================= */
URMA_CHECK_OFF(urma_jfr_cfg_t, id, 0);
URMA_CHECK_OFF(urma_jfr_cfg_t, depth, 4);
URMA_CHECK_OFF(urma_jfr_cfg_t, flag, 8);
URMA_CHECK_OFF(urma_jfr_cfg_t, trans_mode, 12);
URMA_CHECK_OFF(urma_jfr_cfg_t, max_sge, 16);
URMA_CHECK_OFF(urma_jfr_cfg_t, min_rnr_timer, 17);
URMA_CHECK_OFF(urma_jfr_cfg_t, jfc, 24);
URMA_CHECK_OFF(urma_jfr_cfg_t, token_value, 32);
URMA_CHECK_OFF(urma_jfr_cfg_t, user_ctx, 40);
URMA_CHECK_SIZE(urma_jfr_cfg_t, 48);

URMA_CHECK_OFF(urma_jfr_attr_t, mask, 0);
URMA_CHECK_OFF(urma_jfr_attr_t, rx_threshold, 4);
URMA_CHECK_OFF(urma_jfr_attr_t, state, 8);
URMA_CHECK_SIZE(urma_jfr_attr_t, 12);

URMA_CHECK_SIZE(urma_jfr_flag_t, 4);

/* =========================================================================
 *  Jetty configuration – urma_jetty_cfg_t / urma_jetty_attr_t
 *  Built in RsUbCtxJettyCreate / RsUbCtxExtJettyCreate.
 * ========================================================================= */
URMA_CHECK_OFF(urma_jetty_cfg_t, id, 0);
URMA_CHECK_OFF(urma_jetty_cfg_t, flag, 4);
URMA_CHECK_OFF(urma_jetty_cfg_t, jfs_cfg, 8);
URMA_CHECK_OFF(urma_jetty_cfg_t, shared, 48);
URMA_CHECK_OFF(urma_jetty_cfg_t, jfr_cfg, 48);
URMA_CHECK_OFF(urma_jetty_cfg_t, jetty_grp, 64);
URMA_CHECK_OFF(urma_jetty_cfg_t, user_ctx, 72);
URMA_CHECK_SIZE(urma_jetty_cfg_t, 80);

URMA_CHECK_OFF(urma_jetty_attr_t, mask, 0);
URMA_CHECK_OFF(urma_jetty_attr_t, rx_threshold, 4);
URMA_CHECK_OFF(urma_jetty_attr_t, state, 8);
URMA_CHECK_SIZE(urma_jetty_attr_t, 12);

URMA_CHECK_SIZE(urma_jetty_flag_t, 4);
URMA_CHECK_SIZE(urma_import_jetty_flag_t, 4);

/* =========================================================================
 *  Jetty group configuration – urma_jetty_grp_cfg_t
 * ========================================================================= */
URMA_CHECK_OFF(urma_jetty_grp_cfg_t, name, 0);
URMA_CHECK_OFF(urma_jetty_grp_cfg_t, flag, 64);
URMA_CHECK_OFF(urma_jetty_grp_cfg_t, token_value, 68);
URMA_CHECK_OFF(urma_jetty_grp_cfg_t, id, 72);
URMA_CHECK_OFF(urma_jetty_grp_cfg_t, policy, 76);
URMA_CHECK_OFF(urma_jetty_grp_cfg_t, user_ctx, 80);
URMA_CHECK_SIZE(urma_jetty_grp_cfg_t, 88);

/* =========================================================================
 *  Identity types – urma_jetty_id_t / urma_eid_t / urma_token_t
 *  Embedded inside many config / wr structures and also serialised over the
 *  wire, so their layout is part of the wire protocol.
 * ========================================================================= */
URMA_CHECK_OFF(urma_jetty_id_t, eid, 0);
URMA_CHECK_OFF(urma_jetty_id_t, uasid, 16);
URMA_CHECK_OFF(urma_jetty_id_t, id, 20);
URMA_CHECK_SIZE(urma_jetty_id_t, 24);

URMA_CHECK_SIZE(urma_eid_t, 16);

URMA_CHECK_OFF(urma_token_t, token, 0);
URMA_CHECK_SIZE(urma_token_t, 4);

URMA_CHECK_SIZE(urma_token_id_flag_t, 4);

/* =========================================================================
 *  Remote jetty / jfr descriptors – urma_rjetty_t / urma_rjfr_t /
 *  urma_target_jetty_t
 *  Passed to urma_import_jetty / urma_import_jfr.
 * ========================================================================= */
URMA_CHECK_OFF(urma_rjetty_t, jetty_id, 0);
URMA_CHECK_OFF(urma_rjetty_t, trans_mode, 24);
URMA_CHECK_OFF(urma_rjetty_t, policy, 28);
URMA_CHECK_OFF(urma_rjetty_t, type, 32);
URMA_CHECK_OFF(urma_rjetty_t, flag, 36);
URMA_CHECK_OFF(urma_rjetty_t, tp_type, 40);
URMA_CHECK_SIZE(urma_rjetty_t, 48);

URMA_CHECK_OFF(urma_rjfr_t, jfr_id, 0);
URMA_CHECK_OFF(urma_rjfr_t, trans_mode, 24);
URMA_CHECK_OFF(urma_rjfr_t, flag, 28);
URMA_CHECK_OFF(urma_rjfr_t, tp_type, 32);
URMA_CHECK_SIZE(urma_rjfr_t, 40);

URMA_CHECK_OFF(urma_target_jetty_t, urma_ctx, 0);
URMA_CHECK_OFF(urma_target_jetty_t, id, 8);
URMA_CHECK_OFF(urma_target_jetty_t, handle, 32);
URMA_CHECK_OFF(urma_target_jetty_t, trans_mode, 40);
URMA_CHECK_OFF(urma_target_jetty_t, tp, 44);
URMA_CHECK_OFF(urma_target_jetty_t, type, 48);
URMA_CHECK_OFF(urma_target_jetty_t, flag, 52);
URMA_CHECK_OFF(urma_target_jetty_t, policy, 56);
URMA_CHECK_OFF(urma_target_jetty_t, tp_type, 60);
URMA_CHECK_SIZE(urma_target_jetty_t, 64);

/* =========================================================================
 *  User-ctl (ioctl-like) interface – urma_user_ctl_in_t / urma_user_ctl_out_t
 *  Used for POST_WR, UPDATE_CI, QUERY_TP_SPORT etc.
 * ========================================================================= */
URMA_CHECK_OFF(urma_user_ctl_in_t, addr, 0);
URMA_CHECK_OFF(urma_user_ctl_in_t, len, 8);
URMA_CHECK_OFF(urma_user_ctl_in_t, opcode, 12);
URMA_CHECK_SIZE(urma_user_ctl_in_t, 16);

URMA_CHECK_OFF(urma_user_ctl_out_t, addr, 0);
URMA_CHECK_OFF(urma_user_ctl_out_t, len, 8);
URMA_CHECK_OFF(urma_user_ctl_out_t, reserved, 12);
URMA_CHECK_SIZE(urma_user_ctl_out_t, 16);

/* =========================================================================
 *  TP (transport path) control structures
 *  Used in rs_ub_tp.c for get_tp_list / set_tp_attr.
 * ========================================================================= */
URMA_CHECK_OFF(urma_get_tp_cfg_t, flag, 0);
URMA_CHECK_OFF(urma_get_tp_cfg_t, trans_mode, 4);
URMA_CHECK_OFF(urma_get_tp_cfg_t, local_eid, 8);
URMA_CHECK_OFF(urma_get_tp_cfg_t, peer_eid, 24);
URMA_CHECK_SIZE(urma_get_tp_cfg_t, 40);

URMA_CHECK_OFF(urma_tp_info_t, tp_handle, 0);
URMA_CHECK_SIZE(urma_tp_info_t, 8);

URMA_CHECK_OFF(urma_tp_t, tpn, 0);
URMA_CHECK_SIZE(urma_tp_t, 4);

URMA_CHECK_OFF(urma_active_tp_cfg_t, tp_handle, 0);
URMA_CHECK_OFF(urma_active_tp_cfg_t, peer_tp_handle, 8);
URMA_CHECK_OFF(urma_active_tp_cfg_t, tag, 16);
URMA_CHECK_OFF(urma_active_tp_cfg_t, tp_attr, 24);
URMA_CHECK_SIZE(urma_active_tp_cfg_t, 40);

/* =========================================================================
 *  Network address / EID info
 *  Used in RsUbGetEidByIp / RsUbGetDevEidInfoList.
 * ========================================================================= */
URMA_CHECK_OFF(urma_net_addr_t, sin_family, 0);
URMA_CHECK_OFF(urma_net_addr_t, vlan, 24);
URMA_CHECK_OFF(urma_net_addr_t, mac, 32);
URMA_CHECK_OFF(urma_net_addr_t, prefix_len, 40);
URMA_CHECK_SIZE(urma_net_addr_t, 48);

URMA_CHECK_OFF(urma_eid_info_t, eid, 0);
URMA_CHECK_OFF(urma_eid_info_t, eid_index, 16);
URMA_CHECK_SIZE(urma_eid_info_t, 24);

URMA_CHECK_OFF(urma_net_addr_info_t, netaddr, 0);
URMA_CHECK_OFF(urma_net_addr_info_t, index, 48);
URMA_CHECK_SIZE(urma_net_addr_info_t, 56);

/* =========================================================================
 *  UDMA extended structures (udma_u_ctl.h)
 *  These wrap the base urma structures with vendor-specific fields and are
 *  passed through the urma_user_ctl interface.
 * ========================================================================= */

/* udma_u_jfs_wr_ex – wraps urma_jfs_wr_t + reduce fields */
URMA_CHECK_OFF(struct udma_u_jfs_wr_ex, wr, 0);
URMA_CHECK_OFF(struct udma_u_jfs_wr_ex, reduce_en, 80);
URMA_CHECK_OFF(struct udma_u_jfs_wr_ex, reduce_opcode, 81);
URMA_CHECK_OFF(struct udma_u_jfs_wr_ex, reduce_data_type, 82);
URMA_CHECK_SIZE(struct udma_u_jfs_wr_ex, 88);

/* udma_u_wr_ex – post-wr request envelope */
URMA_CHECK_OFF(struct udma_u_wr_ex, is_jetty, 0);
URMA_CHECK_OFF(struct udma_u_wr_ex, db_en, 1);
URMA_CHECK_OFF(struct udma_u_wr_ex, jfs, 8);
URMA_CHECK_OFF(struct udma_u_wr_ex, jetty, 8);
URMA_CHECK_OFF(struct udma_u_wr_ex, wr, 16);
URMA_CHECK_OFF(struct udma_u_wr_ex, bad_wr, 24);
URMA_CHECK_SIZE(struct udma_u_wr_ex, 32);

/* udma_u_post_info – post-wr response */
URMA_CHECK_OFF(struct udma_u_post_info, dwqe_addr, 0);
URMA_CHECK_OFF(struct udma_u_post_info, db_addr, 8);
URMA_CHECK_OFF(struct udma_u_post_info, ctrl, 16);
URMA_CHECK_OFF(struct udma_u_post_info, pi, 24);
URMA_CHECK_SIZE(struct udma_u_post_info, 32);

/* udma_u_update_ci – CI update request */
URMA_CHECK_OFF(struct udma_u_update_ci, ci, 0);
URMA_CHECK_OFF(struct udma_u_update_ci, is_jetty, 2);
URMA_CHECK_OFF(struct udma_u_update_ci, jfs, 8);
URMA_CHECK_OFF(struct udma_u_update_ci, jetty, 16);
URMA_CHECK_SIZE(struct udma_u_update_ci, 24);

/* udma_u_jfs_cfg_ex – extended JFS config */
URMA_CHECK_OFF(struct udma_u_jfs_cfg_ex, id, 0);
URMA_CHECK_OFF(struct udma_u_jfs_cfg_ex, base_cfg, 8);
URMA_CHECK_OFF(struct udma_u_jfs_cfg_ex, cstm_cfg, 48);
URMA_CHECK_OFF(struct udma_u_jfs_cfg_ex, jetty_type, 80);
URMA_CHECK_OFF(struct udma_u_jfs_cfg_ex, pi_type, 84);
URMA_CHECK_OFF(struct udma_u_jfs_cfg_ex, sqebb_num, 88);
URMA_CHECK_SIZE(struct udma_u_jfs_cfg_ex, 96);

/* udma_u_jfc_cfg_ex – extended JFC config */
URMA_CHECK_OFF(struct udma_u_jfc_cfg_ex, base_cfg, 0);
URMA_CHECK_OFF(struct udma_u_jfc_cfg_ex, jfc_mode, 32);
URMA_CHECK_SIZE(struct udma_u_jfc_cfg_ex, 40);

/* udma_u_jetty_cfg_ex – extended Jetty config */
URMA_CHECK_OFF(struct udma_u_jetty_cfg_ex, base_cfg, 0);
URMA_CHECK_OFF(struct udma_u_jetty_cfg_ex, jfr_cstm, 80);
URMA_CHECK_OFF(struct udma_u_jetty_cfg_ex, jfs_cstm, 128);
URMA_CHECK_OFF(struct udma_u_jetty_cfg_ex, jetty_type, 160);
URMA_CHECK_OFF(struct udma_u_jetty_cfg_ex, pi_type, 164);
URMA_CHECK_OFF(struct udma_u_jetty_cfg_ex, sqebb_num, 168);
URMA_CHECK_SIZE(struct udma_u_jetty_cfg_ex, 176);

/* =========================================================================
 *  Opt structures (live-migration / checkpoint restore)
 *  Accessed via urma_set_*_opt / urma_get_*_opt.
 * ========================================================================= */
URMA_CHECK_OFF(urma_jfs_opt_t, jfs_opt_mask, 0);
URMA_CHECK_OFF(urma_jfs_opt_t, is_actived, 8);
URMA_CHECK_OFF(urma_jfs_opt_t, urma_jfs_sqe_base_addr, 16);
URMA_CHECK_OFF(urma_jfs_opt_t, urma_jfs_db_addr, 24);
URMA_CHECK_OFF(urma_jfs_opt_t, urma_jfs_id, 32);
URMA_CHECK_OFF(urma_jfs_opt_t, urma_jfs_pi, 36);
URMA_CHECK_OFF(urma_jfs_opt_t, urma_jfs_pi_type, 38);
URMA_CHECK_OFF(urma_jfs_opt_t, urma_jfs_ci, 40);
URMA_CHECK_OFF(urma_jfs_opt_t, urma_jfs_db_status, 42);
URMA_CHECK_SIZE(urma_jfs_opt_t, 80);

URMA_CHECK_OFF(urma_jfc_opt_t, jfc_opt_mask, 0);
URMA_CHECK_OFF(urma_jfc_opt_t, is_actived, 8);
URMA_CHECK_OFF(urma_jfc_opt_t, urma_jfc_cqe_base_addr, 16);
URMA_CHECK_OFF(urma_jfc_opt_t, urma_jfc_db_addr, 24);
URMA_CHECK_OFF(urma_jfc_opt_t, urma_jfc_id, 32);
URMA_CHECK_SIZE(urma_jfc_opt_t, 80);

URMA_CHECK_OFF(urma_jfr_opt_t, jfr_opt_mask, 0);
URMA_CHECK_OFF(urma_jfr_opt_t, is_actived, 8);
URMA_CHECK_SIZE(urma_jfr_opt_t, 80);

URMA_CHECK_OFF(urma_jetty_opt_t, is_actived, 0);
URMA_CHECK_OFF(urma_jetty_opt_t, jfs_opt, 8);
URMA_CHECK_OFF(urma_jetty_opt_t, jfr_opt, 88);
URMA_CHECK_OFF(urma_jetty_opt_t, jfc_opt, 168);
URMA_CHECK_SIZE(urma_jetty_opt_t, 280);

/* =========================================================================
 *  NDA (ibv_extend.h) structures
 *  Used in rs_nda.c for direct-WQE / doorbell mapping / queue info.
 *
 *  Self-contained structs (no rdma-core value dependency) use absolute
 *  offsets.  For the *_init_attr_extend structs that embed rdma-core types
 *  by value, only relative offsets of trailing vendor fields are asserted
 *  (stable regardless of rdma-core version).
 * ========================================================================= */

/* doorbell_map_desc – accessed via desc->hva / desc->size / desc->type /
 * desc->ub_res.guid_l / .guid_h / .bits in RsNdaDbMmap / RsNdaDbUnmap */
URMA_CHECK_OFF(struct doorbell_map_desc, hva, 0);
URMA_CHECK_OFF(struct doorbell_map_desc, size, 24);
URMA_CHECK_OFF(struct doorbell_map_desc, type, 32);
URMA_CHECK_OFF(struct doorbell_map_desc, resv, 36);
URMA_CHECK_SIZE(struct doorbell_map_desc, 40);

/* ibv_extend_ops – function pointers filled in RsNdaCbInitCb */
URMA_CHECK_OFF(struct ibv_extend_ops, alloc, 0);
URMA_CHECK_OFF(struct ibv_extend_ops, free, 8);
URMA_CHECK_OFF(struct ibv_extend_ops, memset_s, 16);
URMA_CHECK_OFF(struct ibv_extend_ops, memcpy_s, 24);
URMA_CHECK_OFF(struct ibv_extend_ops, db_mmap, 32);
URMA_CHECK_OFF(struct ibv_extend_ops, db_unmap, 40);
URMA_CHECK_SIZE(struct ibv_extend_ops, 48);

/* iov_addr_desc – used in queue_info */
URMA_CHECK_OFF(struct iov_addr_desc, iov_base, 0);
URMA_CHECK_OFF(struct iov_addr_desc, iov_len, 8);
URMA_CHECK_SIZE(struct iov_addr_desc, 16);

/* queue_buf – accessed via .base / .entry_cnt / .entry_size in
 * RsNdaFillQueueInfo */
URMA_CHECK_OFF(struct queue_buf, base, 0);
URMA_CHECK_OFF(struct queue_buf, entry_cnt, 8);
URMA_CHECK_OFF(struct queue_buf, entry_size, 12);
URMA_CHECK_OFF(struct queue_buf, resv, 16);
URMA_CHECK_SIZE(struct queue_buf, 48);

/* queue_info – accessed via .qbuf / .dbr_pi_va / .dbr_ci_va / .db_hw_va
 * in RsNdaFillQueueInfo */
URMA_CHECK_OFF(struct queue_info, qbuf, 0);
URMA_CHECK_OFF(struct queue_info, dbr_pi_va, 48);
URMA_CHECK_OFF(struct queue_info, dbr_ci_va, 64);
URMA_CHECK_OFF(struct queue_info, db_hw_va, 80);
URMA_CHECK_OFF(struct queue_info, resv, 96);
URMA_CHECK_SIZE(struct queue_info, 128);

/* ibv_device_attr_extend – .ext_cap checked in RsNdaGetDirectFlag */
URMA_CHECK_OFF(struct ibv_device_attr_extend, ext_cap, 0);
URMA_CHECK_OFF(struct ibv_device_attr_extend, resv, 4);
URMA_CHECK_SIZE(struct ibv_device_attr_extend, 132);

/* ibv_context_extend – opaque handle, .context / .ops are pointers */
URMA_CHECK_OFF(struct ibv_context_extend, context, 0);
URMA_CHECK_OFF(struct ibv_context_extend, ops, 8);
URMA_CHECK_SIZE(struct ibv_context_extend, 16);

/* ibv_qp_extend – .qp is pointer, .sq_info / .rq_info accessed in
 * RsNdaQpCreateEx */
URMA_CHECK_OFF(struct ibv_qp_extend, qp, 0);
URMA_CHECK_OFF(struct ibv_qp_extend, sq_info, 8);
URMA_CHECK_OFF(struct ibv_qp_extend, rq_info, 136);
URMA_CHECK_OFF(struct ibv_qp_extend, resv, 264);
URMA_CHECK_SIZE(struct ibv_qp_extend, 520);

/* ibv_cq_extend – .cq is pointer, .cq_info accessed in RsNdaCqCreateEx */
URMA_CHECK_OFF(struct ibv_cq_extend, cq, 0);
URMA_CHECK_OFF(struct ibv_cq_extend, cq_info, 8);
URMA_CHECK_OFF(struct ibv_cq_extend, resv, 136);
URMA_CHECK_SIZE(struct ibv_cq_extend, 392);

/* ibv_srq_extend – .srq is pointer, .srq_info self-contained */
URMA_CHECK_OFF(struct ibv_srq_extend, srq, 0);
URMA_CHECK_OFF(struct ibv_srq_extend, srq_info, 8);
URMA_CHECK_OFF(struct ibv_srq_extend, resv, 136);
URMA_CHECK_SIZE(struct ibv_srq_extend, 392);

/*
 * ibv_qp_init_attr_extend – embeds ibv_qp_init_attr by value.
 * Absolute offsets depend on rdma-core; assert only the relative layout
 * of trailing vendor fields.
 * Fields accessed: .pd, .attr, .qp_cap_flag, .type, .ops (RsNdaQpInitExPrepare)
 */
_Static_assert(offsetof(struct ibv_qp_init_attr_extend, type) -
    offsetof(struct ibv_qp_init_attr_extend, qp_cap_flag) == 4,
    "ABI break: ibv_qp_init_attr_extend::type moved relative to qp_cap_flag");
_Static_assert(offsetof(struct ibv_qp_init_attr_extend, resv) -
    offsetof(struct ibv_qp_init_attr_extend, ops) == 8,
    "ABI break: ibv_qp_init_attr_extend::resv moved relative to ops");

/*
 * ibv_cq_init_attr_extend – embeds ibv_cq_init_attr_ex by value.
 * Fields accessed: .attr, .cq_cap_flag, .type, .ops (RsNdaCqInitExPrepare)
 */
_Static_assert(offsetof(struct ibv_cq_init_attr_extend, type) -
    offsetof(struct ibv_cq_init_attr_extend, cq_cap_flag) == 4,
    "ABI break: ibv_cq_init_attr_extend::type moved relative to cq_cap_flag");
_Static_assert(offsetof(struct ibv_cq_init_attr_extend, resv) -
    offsetof(struct ibv_cq_init_attr_extend, ops) == 8,
    "ABI break: ibv_cq_init_attr_extend::resv moved relative to ops");

/*
 * ibv_srq_init_attr_extend – embeds ibv_srq_init_attr by value.
 * Fields accessed: .pd, .attr, .comp_mask, .srq_cap_flag, .type, .ops
 */
_Static_assert(offsetof(struct ibv_srq_init_attr_extend, srq_cap_flag) -
    offsetof(struct ibv_srq_init_attr_extend, comp_mask) == 4,
    "ABI break: ibv_srq_init_attr_extend::srq_cap_flag moved relative to comp_mask");
_Static_assert(offsetof(struct ibv_srq_init_attr_extend, type) -
    offsetof(struct ibv_srq_init_attr_extend, srq_cap_flag) == 4,
    "ABI break: ibv_srq_init_attr_extend::type moved relative to srq_cap_flag");
_Static_assert(offsetof(struct ibv_srq_init_attr_extend, resv) -
    offsetof(struct ibv_srq_init_attr_extend, ops) == 8,
    "ABI break: ibv_srq_init_attr_extend::resv moved relative to ops");
