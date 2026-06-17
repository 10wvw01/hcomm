/*
 * SPDX-License-Identifier: MIT
 * Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
 *
 * urma.c — URMA 收发仿真桩 (liburma.so)
 *
 * 用共享内存拷贝仿真 UB 收发，范式对标 ibverbs_stub.c (RDMA verbs 仿真桩)。
 * URMA 的 QP/CQ/MR 等价抽象:
 *   jfs (jetty for send, 对应发送 QP) / jfr (jetty for recv, 对应接收 QP)
 *   jfc (jetty for completion, 对应 CQ) / seg (memory segment, 对应 MR)
 *   cr  (completion record, 对应 wc)
 *
 * 数据面: 一块 PTHREAD_PROCESS_SHARED 共享内存 (shmget/shmat), 内含
 *   - jetty-id 分配器 (跨进程唯一, 对标 rdma_alloc_unique_qp_num)
 *   - 每 jetty 环形队列槽位 (对标 rdma_pkt_enqueue/dequeue)
 *   - 跨进程会合区 (jfr-id / rjfr / token 交换表)
 *   - pthread_mutex_t(PROCESS_SHARED) 保护
 *
 * 完成事件语义: send 完成产生 send-cr (到 send 方 jfc); 数据落到对端 recv buf
 * 后产生 recv-cr (到 recv 方 jfc, byte_len=实际拷贝长度)。
 *
 * 设计契约: ub_st/design_docs/architecture_design_v1.0.md §3/§4
 * 仿真设计: urma_stub/design_docs/urma_stub_design_v1.0.md
 */

#include <urma/urma_api.h>
#include "udma_u_ctl.h"   /* udma_u_wr_ex / udma_u_post_info / udma_u_update_ci + UDMA_U_USER_CTL_* opcode (urma_user_ctl 数据面) */

#include <arpa/inet.h>
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#include "hccp_shm_infra.h"   /* Wave2: 数据面 API (hccp_shm_open/pkt_enqueue/dequeue/alloc_unique_id) */

/* ===================== 常量 ===================== */
#define URMA_DEV_NUM_MAX        1
#define URMA_SHM_KEY            0x1234ABCF   /* 区别于 ibverbs_stub 的 RDMA_SHM_KEY */
#define URMA_SHM_MAGIC          0x55524D41u  /* 'URMA' */
#define URMA_RING_SLOTS         64           /* 共享环形槽位数 */
/* 收发缓冲区独立共享内存段: 以固定虚拟地址挂载, 使 host/device(含两个 host 子进程各自
 * dlopen liburma.so 时内核分配的 g_urma_shm VA 不同)都能以相同 VA 访问同一缓冲区。
 * 否则设备侧 urma_pkt_enqueue/jfr_drain_recv 按 host 传入的 sge.addr/p->addr(host VA)
 * 解引用会 SIGSEGV(跨进程地址空间隔离)。
 * ★ Wave2 (seg_direct_rw): 缓冲池 (固定 VA + buf_in_use) 上提到 hccp_shm_infra.c
 *   (hccp_buf_pool_init/hccp_shm_alloc/free), 本桩不再持有池定义; hccp_test_alloc_shm_buf
 *   保留为薄封装 return hccp_shm_alloc(HCCP_BUF_SIZE)。
 * ★ Wave2 (seg_d1_fix) approach-B: 块① seg 直读写 buffer 由调用方(用例)自行从仿真 device
 *   分配器(固定 VA 池 hccp_shm_alloc) 取 buffer, hccp_seg_register 仅登记 caller va (尊重
 *   seg_cfg->va), 不再内部 hccp_shm_alloc (消除 D1 使用语义偏离)。 */

#define URMA_MAX_MSG            (64 * 1024)  /* 单次 send 最大搬运长度 */
#define URMA_MAX_CQE            1024         /* 每个 jfc 完成队列容量 */
#define URMA_MAX_RECV_WR        64           /* 每个 jfr 本地 recv WR 队列容量 */
#define URMA_MAX_RDV            64           /* 跨进程会合区条目数 */

#define URMA_MAX_JFCS           256
#define URMA_MAX_JFSS           256
#define URMA_MAX_JFRS           256
#define URMA_MAX_SEGS           256
#define URMA_MAX_TJFRS          256
#define URMA_MAX_JETTYS         256
#define URMA_JETTY_RECV_WR_NUM  16   /* 每 jetty 预投 recv WR 数, 供 jfr_drain_recv 交付 */

/* ===================== 私有状态 (side-table, 对标 ibverbs g_qp_table) ===================== */

/* 本地记录的 recv WR: 接收缓冲地址/长度/用户上下文 (本进程内指针, 由本进程拷贝) */
typedef struct {
    int      in_use;
    uint64_t buf;        /* 接收缓冲 VA (本进程地址空间) */
    uint32_t len;        /* 接收缓冲长度 */
    uint64_t user_ctx;   /* 用户上下文 (用于 recv-cr 回填) */
} urma_recv_wr_priv_t;

/* jfc (CQ) 私有状态: cr 环形队列 */
typedef struct {
    urma_jfc_t *jfc;     /* 公共句柄 (查表键) */
    int         in_use;
    urma_cr_t   crq[URMA_MAX_CQE];
    int         head;
    int         tail;
    int         count;
} urma_jfc_priv_t;

/* jfs (发送 QP) 私有状态 */
typedef struct {
    urma_jfs_t        *jfs;
    int                in_use;
    urma_jetty_state_t state;   /* idle -> ready(advise 后) -> error */
    uint32_t           jetty_id;/* jfs_id.id, 跨进程唯一 */
    urma_jfc_t        *jfc;     /* 完成队列 (取自 jfs_cfg.jfc) */
} urma_jfs_priv_t;

/* jfr (接收 QP) 私有状态 */
typedef struct {
    urma_jfr_t         *jfr;
    int                 in_use;
    urma_jfr_state_t    state;  /* reset -> ready -> error */
    uint32_t            jetty_id;/* jfr_id.id, 共享内存环形队列路由键 */
    urma_jfc_t         *jfc;    /* 完成队列 (取自 jfr_cfg.jfc) */
    urma_recv_wr_priv_t recv_q[URMA_MAX_RECV_WR];
    int                 recv_head;
    int                 recv_tail;
    int                 recv_count;
} urma_jfr_priv_t;

/* seg (MR) 私有状态 */
typedef struct {
    urma_target_seg_t *tseg;
    int                in_use;
    uint64_t           addr;    /* 本地 VA */
    uint64_t           len;
    uint32_t           seg_id;  /* 全局唯一, 等价 lkey */
    uint32_t           lkey;    /* = seg_id, post/send 时定位本地缓冲 */
    urma_token_t       token;
    int                owns_token; /* 1: token_id 由桩分配, unregister 时需 free */
} urma_seg_priv_t;

/* import_jfr 返回的 target_jetty 私有状态 */
typedef struct {
    urma_target_jetty_t *tjfr;
    int                  in_use;
    uint32_t             remote_jetty_id; /* 对端 jfr 的 jetty-id (环形队列 dst) */
} urma_tjfr_priv_t;

/* jetty 私有状态: 复用 jfr 的 jetty-id 与环形机制, jetty 内含 jfs(发)+共享 jfr(收)+jfc */
typedef struct {
    urma_jetty_t *jetty;
    int           in_use;
    urma_jfs_t   *jfs;        /* 内部发送 jfs (复用 urma_create_jfs 的 side-table) */
    urma_jfr_t   *jfr;        /* 共享接收 jfr (取自 jetty_cfg.shared.jfr) */
    urma_jfc_t   *send_jfc;   /* 发送完成队列 (取自 jfs_cfg.jfc) */
    uint32_t      jetty_id;   /* 路由键 = jetty_id (与 jfr 路由键对齐) */
    uint32_t      pi_counter; /* udma_u_post_info.pi 单调计数 */
} urma_jetty_priv_t;

static urma_jfc_priv_t   g_jfc_table[URMA_MAX_JFCS];
static urma_jfs_priv_t   g_jfs_table[URMA_MAX_JFSS];
static urma_jfr_priv_t   g_jfr_table[URMA_MAX_JFRS];
static urma_seg_priv_t   g_seg_table[URMA_MAX_SEGS];
static urma_tjfr_priv_t  g_tjfr_table[URMA_MAX_TJFRS];
static urma_jetty_priv_t g_jetty_table[URMA_MAX_JETTYS];

/* 全局 uasid (urma_init 分配, urma_get_uasid 返回) */
static uint32_t g_uasid = 0;
static int      g_inited = 0;

/* ===================== 共享内存数据面 ===================== */

/* 槽位结构上提至 hccp_shm_infra.h 的 hccp_pkt_slot_t (两桩字节等价, Wave1 §1.1.1)。
 * urma_shm_t.slots 复用 hccp_pkt_slot_t (urma 的 dst_jetty_id/src_jetty_id 映射到 dst_id/
 * src_id, 同型同偏移, sizeof 不变 → stale/size 检测不变, R3/R6)。 */

/* 跨进程会合区条目: create_jfr 发布, import_jfr 查找 */
typedef struct {
    int                   in_use;
    uint32_t              jetty_id;
    urma_transport_mode_t trans_mode;
    urma_token_t          token;
    pid_t                 owner_pid;
} urma_rdv_entry_t;

typedef struct {
    uint32_t          magic;        /* URMA_SHM_MAGIC: 标记初始化完成 */
    pid_t             creator_pid;  /* 创建者 PID, 用于跨运行检测陈旧段 */
    pthread_mutex_t   lock;         /* PTHREAD_PROCESS_SHARED 跨进程锁 */
    uint64_t          next_seq;     /* 全局递增入队序号 */
    uint32_t          next_jetty_id;/* 全局递增 jetty-id (跨进程唯一) */
    urma_rdv_entry_t  rdv[URMA_MAX_RDV];
    hccp_pkt_slot_t   slots[URMA_RING_SLOTS];
} urma_shm_t;

static urma_shm_t *g_urma_shm = NULL;

/* 建段/attach/stale 抢占上提至 hccp_shm_open (逐行等价, Wave1 §1.2.1)。creator 初始化
 * 只动公共前缀(magic/creator_pid/lock/next_seq/next_jetty_id), UB 的 rdv[] 由 hccp_shm_open
 * 内 memset 清零(无需额外 init), 桩侧无残余逻辑。建段调用点: urma_shm_ctor / urma_init 兜底。 */

/* ---------- 收发缓冲区共享内存(固定 VA) ----------
 * ★ Wave2 (seg_direct_rw): 池段建段/分配/回收已上提到 hccp_shm_infra.c
 *   (hccp_buf_pool_init/hccp_shm_alloc/hccp_shm_free), 本桩仅保留薄封装与 constructor 调用。 */

/* 分配一个跨进程共享(固定 VA)收发缓冲区。host/device 均以相同 VA 访问,
 * 使 urma_pkt_enqueue/jfr_drain_recv 的 memcpy src/dst 在设备进程内合法。
 * 返回 HCCP_BUF_SIZE(4096) 字节缓冲区, 多进程经共享 bitmap 互斥分配不同槽位。
 * ★ Wave2: 薄封装, 委托 hccp_shm_alloc (infra), 行为等价旧实现 (Wave1 §1.4/R2)。 */
void *hccp_test_alloc_shm_buf(void)
{
    return hccp_shm_alloc(HCCP_BUF_SIZE);
}

__attribute__((constructor)) static void urma_shm_ctor(void)
{
    /* urma 数据面段改调 hccp_shm_open (逐行等价, 不删 constructor)。 */
    g_urma_shm = (urma_shm_t *)hccp_shm_open(URMA_SHM_KEY, sizeof(urma_shm_t), URMA_SHM_MAGIC);
    /* ★ buf 段(固定 VA 0x600000000000 + 位图 schema)除外: 调 hccp_buf_pool_init (infra,
     * 保留固定 VA shmat + bitmap 建段逻辑), 误用 hccp_shm_open 会踩 buf_in_use 并丢固定 VA
     * → SIGSEGV (R2)。 */
    hccp_buf_pool_init();
}

/* 唯一 jetty-id 分配上提至 hccp_alloc_unique_id (逐行等价, Wave1 §1.2.4)。
 * 桩保留 g_urma_shm==NULL 守卫与回退语义(不可用时 return 0), 守卫后调 infra (见各调用点)。 */

/* 发布 jfr 到跨进程会合区 (供 import_jfr 查找) */
static void urma_rdv_publish(uint32_t jetty_id, urma_transport_mode_t trans_mode,
                             urma_token_t token)
{
    if (g_urma_shm == NULL) return;
    pthread_mutex_lock(&g_urma_shm->lock);
    int free_idx = -1;
    for (int i = 0; i < URMA_MAX_RDV; i++) {
        if (g_urma_shm->rdv[i].in_use && g_urma_shm->rdv[i].jetty_id == jetty_id) {
            /* 已发布, 更新 */
            g_urma_shm->rdv[i].trans_mode = trans_mode;
            g_urma_shm->rdv[i].token = token;
            g_urma_shm->rdv[i].owner_pid = getpid();
            pthread_mutex_unlock(&g_urma_shm->lock);
            return;
        }
        if (!g_urma_shm->rdv[i].in_use && free_idx < 0) {
            free_idx = i;
        }
    }
    if (free_idx >= 0) {
        g_urma_shm->rdv[free_idx].in_use = 1;
        g_urma_shm->rdv[free_idx].jetty_id = jetty_id;
        g_urma_shm->rdv[free_idx].trans_mode = trans_mode;
        g_urma_shm->rdv[free_idx].token = token;
        g_urma_shm->rdv[free_idx].owner_pid = getpid();
    }
    pthread_mutex_unlock(&g_urma_shm->lock);
}

/* 从会合区撤销 jfr */
static void urma_rdv_unpublish(uint32_t jetty_id)
{
    if (g_urma_shm == NULL) return;
    pthread_mutex_lock(&g_urma_shm->lock);
    for (int i = 0; i < URMA_MAX_RDV; i++) {
        if (g_urma_shm->rdv[i].in_use && g_urma_shm->rdv[i].jetty_id == jetty_id &&
            g_urma_shm->rdv[i].owner_pid == getpid()) {
            memset(&g_urma_shm->rdv[i], 0, sizeof(g_urma_shm->rdv[i]));
            break;
        }
    }
    pthread_mutex_unlock(&g_urma_shm->lock);
}

/* 环形入出队上提至 hccp_pkt_enqueue/hccp_pkt_dequeue (逐行等价, Wave1 §1.2.2/§1.2.3)。
 * 桩保留 g_urma_shm==NULL 守卫与回退语义, 守卫后调 infra (见各调用点; UB 双 send 路径
 * urma_send + urma_user_ctl(POST_WR) 都汇聚 enqueue, 改一处覆盖两路径, Y1)。 */

/* ===================== side-table 辅助函数 ===================== */

static urma_jfc_priv_t *jfc_find(urma_jfc_t *jfc)
{
    for (int i = 0; i < URMA_MAX_JFCS; i++) {
        if (g_jfc_table[i].in_use && g_jfc_table[i].jfc == jfc) {
            return &g_jfc_table[i];
        }
    }
    return NULL;
}

static urma_jfc_priv_t *jfc_register(urma_jfc_t *jfc)
{
    if (jfc == NULL) return NULL;
    urma_jfc_priv_t *p = jfc_find(jfc);
    if (p != NULL) return p;
    for (int i = 0; i < URMA_MAX_JFCS; i++) {
        if (!g_jfc_table[i].in_use) {
            memset(&g_jfc_table[i], 0, sizeof(g_jfc_table[i]));
            g_jfc_table[i].in_use = 1;
            g_jfc_table[i].jfc = jfc;
            return &g_jfc_table[i];
        }
    }
    return NULL;
}

static void jfc_unregister(urma_jfc_t *jfc)
{
    urma_jfc_priv_t *p = jfc_find(jfc);
    if (p != NULL) memset(p, 0, sizeof(*p));
}

/* 向 jfc 推送一条 cr (对标 cq_push) */
static void jfc_push_cr(urma_jfc_t *jfc, const urma_cr_t *cr)
{
    urma_jfc_priv_t *p = jfc_find(jfc);
    if (p == NULL || cr == NULL) return;
    if (p->count >= URMA_MAX_CQE) return;   /* 队列满, 丢弃 (模拟 CQ overflow) */
    p->crq[p->tail] = *cr;
    p->tail = (p->tail + 1) % URMA_MAX_CQE;
    p->count++;
}

static urma_jfs_priv_t *jfs_find(urma_jfs_t *jfs)
{
    for (int i = 0; i < URMA_MAX_JFSS; i++) {
        if (g_jfs_table[i].in_use && g_jfs_table[i].jfs == jfs) {
            return &g_jfs_table[i];
        }
    }
    return NULL;
}

static urma_jfr_priv_t *jfr_find(urma_jfr_t *jfr)
{
    for (int i = 0; i < URMA_MAX_JFRS; i++) {
        if (g_jfr_table[i].in_use && g_jfr_table[i].jfr == jfr) {
            return &g_jfr_table[i];
        }
    }
    return NULL;
}

static urma_seg_priv_t *seg_find(urma_target_seg_t *tseg)
{
    for (int i = 0; i < URMA_MAX_SEGS; i++) {
        if (g_seg_table[i].in_use && g_seg_table[i].tseg == tseg) {
            return &g_seg_table[i];
        }
    }
    return NULL;
}

static urma_seg_priv_t *seg_find_by_lkey(uint32_t lkey)
{
    for (int i = 0; i < URMA_MAX_SEGS; i++) {
        if (g_seg_table[i].in_use && g_seg_table[i].lkey == lkey) {
            return &g_seg_table[i];
        }
    }
    return NULL;
}

/* ===================== 块① seg 直读写面 (seg_direct_rw Wave2) =====================
 * 契约: seg_understand/design_docs/seg_direct_rw_understanding_v1.0.md §2.6/§3/§4/§7。
 * seg 族操作桩私有 g_seg_table (urma 协议适配层), 实现留本桩 (Wave1 §2.6 推荐, 无 ibverbs 同构);
 * 声明见 hccp_shm_infra.h 供 urma_register_seg/POST_WR 调用 + Wave3 grep 审计。 */

/* cr.opcode 载体双射映射 (opcode 方案 A, Wave1 §3.2): 用既有 urma_cr_opcode_t 值表达
 * WRITE/READ/SEND 三态, 不改 urma_opcode.h。映射可逆, Wave3 按 from_cr_opcode 还原 + rw_name 打印。 */
static urma_cr_opcode_t hccp_seg_rw_to_cr_opcode(hccp_seg_rw_kind_t k)
{
    switch (k) {
    case HCCP_SEG_RW_WRITE: return URMA_CR_OPC_WRITE_WITH_IMM;  /* WRITE 族唯一既有值, 语义最近 */
    case HCCP_SEG_RW_READ:  return URMA_CR_OPC_SEND_WITH_INV;   /* 借用既有值 (文档标注非本义) */
    case HCCP_SEG_RW_SEND:
    default:                return URMA_CR_OPC_SEND;
    }
}

__attribute__((unused)) static hccp_seg_rw_kind_t hccp_seg_rw_from_cr_opcode(urma_cr_opcode_t op)
{
    switch (op) {
    case URMA_CR_OPC_WRITE_WITH_IMM: return HCCP_SEG_RW_WRITE;
    case URMA_CR_OPC_SEND_WITH_INV:  return HCCP_SEG_RW_READ;
    case URMA_CR_OPC_SEND:
    default:                         return HCCP_SEG_RW_SEND;
    }
}

/* hccp_seg_register — 登记 seg: 以调用方 va 登记 {addr,len,lkey} 到 g_seg_table, 返回 lkey。
 * ★ Wave2 (seg_d1_fix) approach-B: 尊重 caller va, 不再内部 hccp_shm_alloc (消除 D1)。
 *   调用方(用例)自行从仿真 device 分配器(固定 VA 池 hccp_shm_alloc) 取 buffer 后, 经 va 入参传入;
 *   生产侧 rs_ub.c:RsUbInitSegCb 亦设 segCfg.va=memAttr->mem.addr (调用方 va)。
 *   va  : 调用方分配的缓冲 VA (固定 VA 池槽位); va==0 拒绝登记 (返回 0)
 *   len : 请求缓冲长度 (≤HCCP_BUF_SIZE 单槽)
 * 返回: lkey (= seg_id = hccp_alloc_unique_id(&next_jetty_id)); 失败 0。 */
uint32_t hccp_seg_register(uint64_t va, size_t len)
{
    if (va == 0) return 0;

    urma_seg_priv_t *p = NULL;
    for (int i = 0; i < URMA_MAX_SEGS; i++) {
        if (!g_seg_table[i].in_use) { p = &g_seg_table[i]; break; }
    }
    if (p == NULL) {
        return 0;
    }
    memset(p, 0, sizeof(*p));
    p->in_use = 1;
    p->addr = va;
    p->len = (len > 0 && len <= HCCP_BUF_SIZE) ? (uint64_t)len : (uint64_t)HCCP_BUF_SIZE;
    p->seg_id = (g_urma_shm != NULL) ? hccp_alloc_unique_id(&g_urma_shm->next_jetty_id) : 0;
    if (p->seg_id == 0) p->seg_id = 1;
    p->lkey = p->seg_id;
    return p->lkey;
}

int hccp_seg_find_by_lkey(uint32_t lkey, uint64_t *out_addr, uint64_t *out_len)
{
    urma_seg_priv_t *p = seg_find_by_lkey(lkey);
    if (p == NULL) return -1;
    if (out_addr != NULL) *out_addr = p->addr;
    if (out_len != NULL) *out_len = p->len;
    return 0;
}

/* hccp_seg_write — 直写对端内存 (WRITE): memcpy 本端 src → 对端 dst_va。
 * 不经环形队列, 对端被动 (无 RECV/无 drain)。src==0 时按 lkey 回退 seg addr。
 * dst_va 为对端固定 VA 池槽位 → 跨进程 memcpy 合法 (Wave1 §2.6/§6)。 */
int hccp_seg_write(uint32_t lkey, uint64_t dst_va, const void *src, uint32_t len)
{
    if (dst_va == 0 || len == 0) return 0;
    urma_seg_priv_t *p = seg_find_by_lkey(lkey);
    uint64_t src_va = (src != NULL) ? (uint64_t)(uintptr_t)src : ((p != NULL) ? p->addr : 0);
    if (src_va == 0) return -1;
    if (p != NULL && len > p->len) len = (uint32_t)p->len;   /* 越界 seg->len 截断 */
    memcpy((void *)(uintptr_t)dst_va, (const void *)(uintptr_t)src_va, len);
    return 0;
}

/* hccp_seg_read — 直读对端内存 (READ): memcpy 对端 src_va → 本端 dst。
 * dst==0 时按 lkey 回退 seg addr (本端目标 seg)。src_va 为对端固定 VA 池槽位 → 跨进程合法。 */
int hccp_seg_read(uint32_t lkey, void *dst, uint64_t src_va, uint32_t len)
{
    if (src_va == 0 || len == 0) return 0;
    urma_seg_priv_t *p = seg_find_by_lkey(lkey);
    uint64_t dst_va = (dst != NULL) ? (uint64_t)(uintptr_t)dst : ((p != NULL) ? p->addr : 0);
    if (dst_va == 0) return -1;
    if (p != NULL && len > p->len) len = (uint32_t)p->len;
    memcpy((void *)(uintptr_t)dst_va, (const void *)(uintptr_t)src_va, len);
    return 0;
}

static urma_tjfr_priv_t *tjfr_find(urma_target_jetty_t *tjfr)
{
    for (int i = 0; i < URMA_MAX_TJFRS; i++) {
        if (g_tjfr_table[i].in_use && g_tjfr_table[i].tjfr == tjfr) {
            return &g_tjfr_table[i];
        }
    }
    return NULL;
}

/* 将已到达本 jfr 的待投递数据匹配到已 post 的 recv WR, 产生 recv-cr (对标 rdma_drain_recv) */
static void jfr_drain_recv(urma_jfr_priv_t *p)
{
    if (p == NULL) return;

    /* 内部出队改调 hccp_pkt_dequeue(替代 urma_pkt_dequeue, 逐行等价, Wave1 §1.2.3/Y2);
     * drain 主体(单段拷贝 `if(copy>0 && r->buf!=0) memcpy` + urma_cr_t 填充)保留为协议适配层。 */
    hccp_pkt_slot_t pkt;
    while (p->recv_count > 0 && g_urma_shm != NULL &&
           hccp_pkt_dequeue(&g_urma_shm->lock, g_urma_shm->slots, URMA_RING_SLOTS,
                            p->jetty_id, &pkt)) {
        urma_recv_wr_priv_t *r = &p->recv_q[p->recv_head];
        uint32_t copy = pkt.byte_len;
        if (copy > r->len) copy = r->len;   /* 实际拷贝长度 = min(数据, 缓冲) */
        if (copy > 0 && r->buf != 0) {
            memcpy((void *)(uintptr_t)r->buf, pkt.data, copy);
        }

        /* recv 方 jfc 产生 recv-cr, completion_len = 实际拷贝长度 */
        urma_cr_t cr;
        memset(&cr, 0, sizeof(cr));
        cr.status = URMA_CR_SUCCESS;
        cr.user_ctx = r->user_ctx;
        cr.opcode = URMA_CR_OPC_SEND;
        cr.flag.bs.s_r = 1;            /* 1: recv */
        cr.completion_len = copy;
        cr.local_id = p->jetty_id;
        cr.remote_id.id = pkt.src_id;   /* hccp_pkt_slot_t.src_id (原 urma src_jetty_id) */
        jfc_push_cr(p->jfc, &cr);

        p->recv_head = (p->recv_head + 1) % URMA_MAX_RECV_WR;
        p->recv_count--;
    }
}

/* ===================== 公共 API: 初始化 / 设备 ===================== */

urma_status_t urma_init(urma_init_attr_t *conf)
{
    if (g_urma_shm == NULL) {
        /* 兜底 lazy-init (constructor 未跑时); 改调 hccp_shm_open (逐行等价)。 */
        g_urma_shm = (urma_shm_t *)hccp_shm_open(URMA_SHM_KEY, sizeof(urma_shm_t), URMA_SHM_MAGIC);
    }
    if (conf != NULL && conf->uasid != 0) {
        g_uasid = conf->uasid;
    } else {
        g_uasid = (uint32_t)getpid();   /* 随机非 0 值 (进程唯一) */
        if (g_uasid == 0) g_uasid = 1;
    }
    g_inited = 1;
    return URMA_SUCCESS;
}

urma_status_t urma_uninit(void)
{
    g_inited = 0;
    return URMA_SUCCESS;
}

static urma_device_t g_urma_devs[URMA_DEV_NUM_MAX];
static int g_urma_dev_inited = 0;

static void urma_dev_init_once(void)
{
    if (g_urma_dev_inited) return;
    for (int i = 0; i < URMA_DEV_NUM_MAX; i++) {
        snprintf(g_urma_devs[i].name, sizeof(g_urma_devs[i].name), "ub%u", i);
        snprintf(g_urma_devs[i].path, sizeof(g_urma_devs[i].path),
                 "/sys/class/ub/mock%u", i);
        g_urma_devs[i].type = URMA_TRANSPORT_UB;
        g_urma_devs[i].ops = NULL;
        g_urma_devs[i].sysfs_dev = NULL;
    }
    g_urma_dev_inited = 1;
}

urma_device_t **urma_get_device_list(int *num_devices)
{
    urma_dev_init_once();
    urma_device_t **list = (urma_device_t **)calloc(URMA_DEV_NUM_MAX + 1, sizeof(urma_device_t *));
    if (list == NULL) {
        if (num_devices) *num_devices = 0;
        return NULL;
    }
    for (int i = 0; i < URMA_DEV_NUM_MAX; i++) {
        list[i] = &g_urma_devs[i];
    }
    if (num_devices) *num_devices = URMA_DEV_NUM_MAX;
    return list;
}

void urma_free_device_list(urma_device_t **device_list)
{
    if (device_list == NULL) return;
    /* 设备为静态实例, 仅释放列表数组 */
    free(device_list);
}

urma_eid_info_t *urma_get_eid_list(urma_device_t *dev, uint32_t *cnt)
{
    (void)dev;
    urma_eid_info_t *eids = (urma_eid_info_t *)calloc(1, sizeof(urma_eid_info_t));
    if (eids == NULL) {
        if (cnt) *cnt = 0;
        return NULL;
    }
    eids->eid_index = 0;
    /* 构造一个 IPv4 映射的 eid (127.0.0.1) */
    urma_u32_to_eid(0x7f000001, &eids->eid);
    if (cnt) *cnt = 1;
    return eids;
}

void urma_free_eid_list(urma_eid_info_t *eid_list)
{
    free(eid_list);
}

urma_device_t *urma_get_device_by_name(char *dev_name)
{
    urma_dev_init_once();
    if (dev_name == NULL) return NULL;
    for (int i = 0; i < URMA_DEV_NUM_MAX; i++) {
        if (strcmp(g_urma_devs[i].name, dev_name) == 0) {
            return &g_urma_devs[i];
        }
    }
    return NULL;
}

urma_device_t *urma_get_device_by_eid(urma_eid_t eid, urma_transport_type_t type)
{
    (void)eid;
    (void)type;
    urma_dev_init_once();
    return &g_urma_devs[0];
}

urma_status_t urma_query_device(urma_device_t *dev, urma_device_attr_t *dev_attr)
{
    if (dev == NULL || dev_attr == NULL) return URMA_EINVAL;
    memset(dev_attr, 0, sizeof(*dev_attr));
    dev_attr->port_cnt = 1;
    dev_attr->dev_cap.max_jfc = 1024;
    dev_attr->dev_cap.max_jfs = 1024;
    dev_attr->dev_cap.max_jfr = 1024;
    dev_attr->dev_cap.max_jetty = 1024;
    dev_attr->dev_cap.max_jfc_depth = URMA_MAX_CQE;
    dev_attr->dev_cap.max_jfs_depth = 1024;
    dev_attr->dev_cap.max_jfr_depth = URMA_MAX_RECV_WR;
    dev_attr->dev_cap.max_jfs_sge = 8;
    dev_attr->dev_cap.max_jfr_sge = 8;
    dev_attr->dev_cap.max_msg_size = URMA_MAX_MSG;
    dev_attr->dev_cap.trans_mode = URMA_TM_RM | URMA_TM_RC | URMA_TM_UM;
    dev_attr->port_attr[0].state = URMA_PORT_ACTIVE;
    dev_attr->port_attr[0].max_mtu = URMA_MTU_4096;
    dev_attr->port_attr[0].active_mtu = URMA_MTU_4096;
    return URMA_SUCCESS;
}

/* ===================== 公共 API: context ===================== */

urma_context_t *urma_create_context(urma_device_t *dev, uint32_t eid_index)
{
    if (dev == NULL) return NULL;
    urma_context_t *ctx = (urma_context_t *)calloc(1, sizeof(urma_context_t));
    if (ctx == NULL) return NULL;
    ctx->dev = dev;
    ctx->ops = NULL;
    ctx->dev_fd = -1;
    /* async_fd 必须为有效 fd: 真实 rs_ub.c RsUbDevCbInit 会 RsEpollCtl(ADD, async_fd) 注册异步事件,
       若为 -1 则 epoll_ctl 失败 → RsUbCtxInit 失败 → RaCtxInit 失败(整个 ctx 链断裂)。
       桩不产生真实异步事件, 用 eventfd 占位使 epoll_ctl 通过即可。 */
    ctx->async_fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    ctx->eid_index = eid_index;
    ctx->uasid = g_uasid;
    ctx->aggr_mode = URMA_AGGR_MODE_STANDALONE;
    /* ctx->mutex/ref: glibc 下零初始化即合法默认锁/计数 */
    return ctx;
}

urma_status_t urma_delete_context(urma_context_t *ctx)
{
    if (ctx == NULL) return URMA_EINVAL;
    if (ctx->async_fd >= 0) {
        (void)close(ctx->async_fd);
        ctx->async_fd = -1;
    }
    free(ctx);
    return URMA_SUCCESS;
}

urma_status_t urma_set_context_opt(urma_context_t *ctx, urma_opt_name_t opt_name,
                                   const void *opt_value, size_t opt_len)
{
    (void)opt_value;
    (void)opt_len;
    if (ctx == NULL) return URMA_EINVAL;
    if (opt_name == URMA_OPT_AGGR_MODE) {
        /* 接受聚合模式设置, 桩内不生效 */
    }
    return URMA_SUCCESS;
}

/* ===================== 公共 API: jfc (CQ) ===================== */

urma_jfc_t *urma_create_jfc(urma_context_t *ctx, urma_jfc_cfg_t *jfc_cfg)
{
    if (ctx == NULL || jfc_cfg == NULL) return NULL;
    urma_jfc_t *jfc = (urma_jfc_t *)calloc(1, sizeof(urma_jfc_t));
    if (jfc == NULL) return NULL;
    jfc->urma_ctx = ctx;
    jfc->jfc_cfg = *jfc_cfg;
    jfc->jfc_id.id = (g_urma_shm != NULL) ? hccp_alloc_unique_id(&g_urma_shm->next_jetty_id) : 0;
    if (jfc->jfc_id.id == 0) jfc->jfc_id.id = 1;
    jfc->jfc_id.uasid = ctx->uasid;
    if (jfc_register(jfc) == NULL) {
        free(jfc);
        return NULL;
    }
    return jfc;
}

urma_status_t urma_delete_jfc(urma_jfc_t *jfc)
{
    if (jfc == NULL) return URMA_EINVAL;
    jfc_unregister(jfc);
    free(jfc);
    return URMA_SUCCESS;
}

urma_status_t urma_modify_jfc(urma_jfc_t *jfc, urma_jfc_attr_t *attr)
{
    (void)attr;
    if (jfc == NULL) return URMA_EINVAL;
    return URMA_SUCCESS;
}

urma_status_t urma_rearm_jfc(urma_jfc_t *jfc, bool solicited_only)
{
    (void)solicited_only;
    if (jfc == NULL) return URMA_EINVAL;
    return URMA_SUCCESS;   /* 桩无中断, rearm 空操作 */
}

/* ===================== 公共 API: jfs (发送 QP) ===================== */

urma_jfs_t *urma_create_jfs(urma_context_t *ctx, urma_jfs_cfg_t *jfs_cfg)
{
    if (ctx == NULL || jfs_cfg == NULL) return NULL;
    urma_jfs_t *jfs = (urma_jfs_t *)calloc(1, sizeof(urma_jfs_t));
    if (jfs == NULL) return NULL;
    jfs->urma_ctx = ctx;
    jfs->jfs_cfg = *jfs_cfg;
    jfs->jfs_id.id = (g_urma_shm != NULL) ? hccp_alloc_unique_id(&g_urma_shm->next_jetty_id) : 0;
    if (jfs->jfs_id.id == 0) jfs->jfs_id.id = 1;
    jfs->jfs_id.uasid = ctx->uasid;
    jfs->jfs_id.eid = ctx->eid;

    urma_jfs_priv_t *p = NULL;
    for (int i = 0; i < URMA_MAX_JFSS; i++) {
        if (!g_jfs_table[i].in_use) { p = &g_jfs_table[i]; break; }
    }
    if (p == NULL) { free(jfs); return NULL; }
    memset(p, 0, sizeof(*p));
    p->in_use = 1;
    p->jfs = jfs;
    p->state = URMA_JETTY_STATE_RESET;   /* idle */
    p->jetty_id = jfs->jfs_id.id;
    p->jfc = jfs_cfg->jfc;
    return jfs;
}

urma_status_t urma_delete_jfs(urma_jfs_t *jfs)
{
    if (jfs == NULL) return URMA_EINVAL;
    urma_jfs_priv_t *p = jfs_find(jfs);
    if (p != NULL) memset(p, 0, sizeof(*p));
    free(jfs);
    return URMA_SUCCESS;
}

urma_status_t urma_modify_jfs(urma_jfs_t *jfs, urma_jfs_attr_t *attr)
{
    if (jfs == NULL || attr == NULL) return URMA_EINVAL;
    urma_jfs_priv_t *p = jfs_find(jfs);
    if (p != NULL && (attr->mask & JFS_STATE)) {
        p->state = attr->state;
    }
    return URMA_SUCCESS;
}

urma_status_t urma_query_jfs(urma_jfs_t *jfs, urma_jfs_cfg_t *cfg, urma_jfs_attr_t *attr)
{
    if (jfs == NULL) return URMA_EINVAL;
    if (cfg) *cfg = jfs->jfs_cfg;
    if (attr) {
        memset(attr, 0, sizeof(*attr));
        urma_jfs_priv_t *p = jfs_find(jfs);
        attr->state = (p != NULL) ? p->state : URMA_JETTY_STATE_RESET;
    }
    return URMA_SUCCESS;
}

/* ===================== 公共 API: jfr (接收 QP) ===================== */

urma_jfr_t *urma_create_jfr(urma_context_t *ctx, urma_jfr_cfg_t *jfr_cfg)
{
    if (ctx == NULL || jfr_cfg == NULL) return NULL;
    urma_jfr_t *jfr = (urma_jfr_t *)calloc(1, sizeof(urma_jfr_t));
    if (jfr == NULL) return NULL;
    jfr->urma_ctx = ctx;
    jfr->jfr_cfg = *jfr_cfg;
    /* jetty-id: cfg.id 非 0 则用固定值 (支持 phyid 派生配对), 否则跨进程分配 (旁路逻辑保留, Y3) */
    uint32_t jetty_id = (jfr_cfg->id != 0) ? jfr_cfg->id
                       : ((g_urma_shm != NULL) ? hccp_alloc_unique_id(&g_urma_shm->next_jetty_id) : 0);
    if (jetty_id == 0) jetty_id = 1;
    jfr->jfr_id.id = jetty_id;
    jfr->jfr_id.uasid = ctx->uasid;
    jfr->jfr_id.eid = ctx->eid;

    urma_jfr_priv_t *p = NULL;
    for (int i = 0; i < URMA_MAX_JFRS; i++) {
        if (!g_jfr_table[i].in_use) { p = &g_jfr_table[i]; break; }
    }
    if (p == NULL) { free(jfr); return NULL; }
    memset(p, 0, sizeof(*p));
    p->in_use = 1;
    p->jfr = jfr;
    p->state = URMA_JFR_STATE_RESET;
    p->jetty_id = jetty_id;
    p->jfc = jfr_cfg->jfc;

    /* 发布到跨进程会合区, 供 import_jfr 查找 */
    urma_rdv_publish(jetty_id, jfr_cfg->trans_mode, jfr_cfg->token_value);
    return jfr;
}

urma_status_t urma_delete_jfr(urma_jfr_t *jfr)
{
    if (jfr == NULL) return URMA_EINVAL;
    urma_jfr_priv_t *p = jfr_find(jfr);
    if (p != NULL) {
        urma_rdv_unpublish(p->jetty_id);
        memset(p, 0, sizeof(*p));
    }
    free(jfr);
    return URMA_SUCCESS;
}

urma_status_t urma_modify_jfr(urma_jfr_t *jfr, urma_jfr_attr_t *attr)
{
    if (jfr == NULL || attr == NULL) return URMA_EINVAL;
    urma_jfr_priv_t *p = jfr_find(jfr);
    if (p != NULL && (attr->mask & JFR_STATE)) {
        p->state = attr->state;
    }
    return URMA_SUCCESS;
}

urma_status_t urma_query_jfr(urma_jfr_t *jfr, urma_jfr_cfg_t *cfg, urma_jfr_attr_t *attr)
{
    if (jfr == NULL) return URMA_EINVAL;
    if (cfg) *cfg = jfr->jfr_cfg;
    if (attr) {
        memset(attr, 0, sizeof(*attr));
        urma_jfr_priv_t *p = jfr_find(jfr);
        attr->state = (p != NULL) ? p->state : URMA_JFR_STATE_RESET;
    }
    return URMA_SUCCESS;
}

/* ===================== 公共 API: seg (MR) ===================== */

/* 前向声明: urma_register_seg 在 token_id 为空时复用 token id 分配/释放 (定义见文件后段) */
urma_token_id_t *urma_alloc_token_id(urma_context_t *ctx);
urma_status_t urma_free_token_id(urma_token_id_t *token_id);

urma_target_seg_t *urma_register_seg(urma_context_t *ctx, urma_seg_cfg_t *seg_cfg)
{
    if (ctx == NULL || seg_cfg == NULL) return NULL;
    urma_target_seg_t *tseg = (urma_target_seg_t *)calloc(1, sizeof(urma_target_seg_t));
    if (tseg == NULL) return NULL;
    tseg->urma_ctx = ctx;
    tseg->user_ctx = seg_cfg->user_ctx;
    /* ★ Wave2 (seg_d1_fix) approach-B: 尊重 caller va — tseg->seg.ubva.va 取 seg_cfg->va,
     * hccp_seg_register 仅登记 {addr=caller va, len, lkey}, 不再内部从池分配 (消除 D1)。
     * 调用方(用例)自行从仿真 device 分配器(固定 VA 池) 取 buffer 后, 经 seg_cfg->va
     * 传入; 生产侧 rs_ub.c:RsUbInitSegCb 亦设 segCfg.va=memAttr->mem.addr (调用方 va)。
     * segCb->segInfo.seg=tseg->seg 把 caller va 回填 MemKey (ubva.va), RaSocket 交换后对端 import_seg
     * 得对端 va (固定 VA 池槽位) → WRITE 分支 rw.dst.sge[0].tseg→seg_find→addr 解析对端 va 合法。 */
    tseg->seg.ubva.va = seg_cfg->va;     /* 尊重 caller va (approach-B) */
    uint32_t lkey = hccp_seg_register(seg_cfg->va, seg_cfg->len);
    if (lkey == 0) {
        free(tseg);
        return NULL;
    }
    tseg->seg.len = (seg_cfg->len > 0) ? seg_cfg->len : HCCP_BUF_SIZE;
    /* urma_target_seg_t.token_id 为指针: 注册时(urma_seg_cfg.token_id==NULL)由 urma 层分配
       有效 urma_token_id_t*, 否则 rs_ub.c:1231 `segment->token_id->token_id` 解 NULL 崩溃。
       seg_cfg->token_id 非空(user_token_id)时沿用调用方所有权, 桩不释放。 */
    if (seg_cfg->token_id != NULL) {
        tseg->token_id = seg_cfg->token_id;
    } else {
        tseg->token_id = urma_alloc_token_id(ctx);
    }

    /* hccp_seg_register 已登记 seg_priv {addr=caller va, len, lkey}; 反查回填 p->tseg/token */
    urma_seg_priv_t *p = seg_find_by_lkey(lkey);
    if (p == NULL) {
        /* 不应发生 (刚登记); 兜底清理 */
        if (seg_cfg->token_id == NULL) urma_free_token_id(tseg->token_id);
        free(tseg);
        return NULL;
    }
    p->tseg = tseg;
    p->token = seg_cfg->token_value;
    p->owns_token = (seg_cfg->token_id == NULL) ? 1 : 0;   /* 桩分配的 token_id 需在 unregister 释放 */
    tseg->handle = p->lkey;   /* 通过 handle 暴露 lkey 供调用方记录 */
    return tseg;
}

urma_status_t urma_unregister_seg(urma_target_seg_t *target_seg)
{
    if (target_seg == NULL) return URMA_EINVAL;
    urma_seg_priv_t *p = seg_find(target_seg);
    int owns_token = (p != NULL) ? p->owns_token : 0;
    if (owns_token && target_seg->token_id != NULL) {
        urma_free_token_id(target_seg->token_id);
        target_seg->token_id = NULL;
    }
    /* ★ Wave2 (seg_d1_fix) approach-B: seg 缓冲由调用方分配(固定 VA 池),
     * unregister 不再回收池槽位 (caller 自行回收, 避免双重 free), 仅 memset seg_priv 释放登记。
     * import_seg 登记的 seg 缓冲为对端所有, 不在此处理 (见 unimport)。 */
    if (p != NULL) {
        memset(p, 0, sizeof(*p));
    }
    free(target_seg);
    return URMA_SUCCESS;
}

/* ===================== 公共 API: import/advise jfr ===================== */

urma_target_jetty_t *urma_import_jfr(urma_context_t *ctx, urma_rjfr_t *rjfr,
                                     urma_token_t *token_value)
{
    if (ctx == NULL || rjfr == NULL) return NULL;
    urma_target_jetty_t *tjfr = (urma_target_jetty_t *)calloc(1, sizeof(urma_target_jetty_t));
    if (tjfr == NULL) return NULL;
    tjfr->urma_ctx = ctx;
    tjfr->id = rjfr->jfr_id;            /* 远端 jfr id (环形队列 dst 路由键) */
    tjfr->trans_mode = rjfr->trans_mode;
    tjfr->tp_type = rjfr->tp_type;
    tjfr->flag = rjfr->flag;
    if (token_value != NULL) {
        tjfr->flag.user_tag.stag = token_value->token;   /* 记录 token */
    }

    urma_tjfr_priv_t *p = NULL;
    for (int i = 0; i < URMA_MAX_TJFRS; i++) {
        if (!g_tjfr_table[i].in_use) { p = &g_tjfr_table[i]; break; }
    }
    if (p == NULL) { free(tjfr); return NULL; }
    memset(p, 0, sizeof(*p));
    p->in_use = 1;
    p->tjfr = tjfr;
    p->remote_jetty_id = rjfr->jfr_id.id;
    return tjfr;
}

urma_target_jetty_t *urma_import_jfr_ex(urma_context_t *ctx, urma_rjfr_t *rjfr,
                                        urma_token_t *token_value,
                                        urma_import_jfr_ex_cfg_t *cfg)
{
    (void)cfg;
    return urma_import_jfr(ctx, rjfr, token_value);
}

urma_status_t urma_unimport_jfr(urma_target_jetty_t *target_jfr)
{
    if (target_jfr == NULL) return URMA_EINVAL;
    urma_tjfr_priv_t *p = tjfr_find(target_jfr);
    if (p != NULL) memset(p, 0, sizeof(*p));
    free(target_jfr);
    return URMA_SUCCESS;
}

urma_status_t urma_advise_jfr(urma_jfs_t *jfs, urma_target_jetty_t *tjfr)
{
    if (jfs == NULL || tjfr == NULL) return URMA_EINVAL;
    urma_jfs_priv_t *p = jfs_find(jfs);
    if (p != NULL) {
        p->state = URMA_JETTY_STATE_READY;   /* 建链: 桩中置 ready (无真实建链) */
    }
    return URMA_SUCCESS;
}

urma_status_t urma_advise_jfr_async(urma_jfs_t *jfs, urma_target_jetty_t *tjfr,
                                    urma_advise_async_cb_func cb_fun, void *cb_arg)
{
    urma_status_t ret = urma_advise_jfr(jfs, tjfr);
    if (cb_fun != NULL) {
        cb_fun(ret, cb_arg);
    }
    return ret;
}

urma_status_t urma_unadvise_jfr(urma_jfs_t *jfs, urma_target_jetty_t *tjfr)
{
    (void)jfs;
    (void)tjfr;
    return URMA_SUCCESS;
}

/* ===================== 公共 API: 收发数据拷贝 ===================== */

urma_status_t urma_send(urma_jfs_t *jfs, urma_target_jetty_t *target_jfr,
                        urma_target_seg_t *src_tseg, uint64_t src, uint32_t len,
                        urma_jfs_wr_flag_t flag, uint64_t user_ctx)
{
    (void)flag;
    if (jfs == NULL || target_jfr == NULL) return URMA_EINVAL;

    urma_jfs_priv_t *jp = jfs_find(jfs);
    urma_tjfr_priv_t *tp = tjfr_find(target_jfr);
    if (jp == NULL || tp == NULL) return URMA_EINVAL;

    /* 按 lkey(src_tseg->handle) 定位本地源缓冲 (对标 find_mr_by_lkey);
     * src 为 0 时回退到 seg 记录的 addr */
    if (src_tseg != NULL) {
        urma_seg_priv_t *sp = seg_find_by_lkey((uint32_t)src_tseg->handle);
        if (sp != NULL && src == 0) {
            src = sp->addr;
        }
    }

    /* 把 src 按 len 拷入环形槽 (含路由信息), 目标为对端 jfr 的 jetty-id。
     * send 早到时数据暂存环形槽, 对端 recv 预投后交付 (不静默丢数据)。
     * 入队改调 hccp_pkt_enqueue (替代 urma_pkt_enqueue, 逐行等价); g_urma_shm 不可用时
     * 返回 -1 → URMA_EAGAIN (原 enqueue 守卫 return -1, 行为不变)。 */
    int enq_rc = (g_urma_shm != NULL)
        ? hccp_pkt_enqueue(&g_urma_shm->lock, g_urma_shm->slots, URMA_RING_SLOTS,
                           &g_urma_shm->next_seq, tp->remote_jetty_id, jp->jetty_id,
                           (const uint8_t *)(uintptr_t)src, len)
        : -1;
    if (enq_rc != 0) {
        return URMA_EAGAIN;   /* 环形队列满 */
    }

    /* send 方 jfc 产生 send-cr (completion_len = 发送长度) */
    urma_cr_t cr;
    memset(&cr, 0, sizeof(cr));
    cr.status = URMA_CR_SUCCESS;
    cr.user_ctx = user_ctx;
    cr.opcode = URMA_CR_OPC_SEND;
    cr.flag.bs.s_r = 0;            /* 0: send */
    cr.completion_len = len;
    cr.local_id = jp->jetty_id;
    jfc_push_cr(jp->jfc, &cr);
    return URMA_SUCCESS;
}

urma_status_t urma_recv(urma_jfr_t *jfr, urma_target_seg_t *recv_tseg, uint64_t buf,
                        uint32_t len, uint64_t user_ctx)
{
    (void)recv_tseg;
    if (jfr == NULL) return URMA_EINVAL;
    urma_jfr_priv_t *p = jfr_find(jfr);
    if (p == NULL) return URMA_EINVAL;

    /* 预投 recv WR: 记录接收 buf/len/user_ctx */
    if (p->recv_count >= URMA_MAX_RECV_WR) {
        return URMA_EAGAIN;
    }
    urma_recv_wr_priv_t *r = &p->recv_q[p->recv_tail];
    r->in_use = 1;
    r->buf = buf;
    r->len = len;
    r->user_ctx = user_ctx;
    p->recv_tail = (p->recv_tail + 1) % URMA_MAX_RECV_WR;
    p->recv_count++;

    /* 若共享内存已有对本端待投递数据, 立即写入 recv buf 并产生 recv-cr */
    jfr_drain_recv(p);
    return URMA_SUCCESS;
}

int urma_poll_jfc(urma_jfc_t *jfc, int cr_cnt, urma_cr_t *cr)
{
    if (jfc == NULL || cr == NULL || cr_cnt <= 0) return 0;
    urma_jfc_priv_t *p = jfc_find(jfc);
    if (p == NULL) return 0;

    /* 先把已到达本 jfc 关联 jfr 的 recv 数据匹配出队, 转为 recv-cr */
    for (int i = 0; i < URMA_MAX_JFRS; i++) {
        urma_jfr_priv_t *jp = &g_jfr_table[i];
        if (jp->in_use && jp->jfc == jfc) {
            jfr_drain_recv(jp);
        }
    }

    /* 按 cr_cnt 返回已完成 cr, 无完成返回 0 (不阻塞) */
    int n = 0;
    while (n < cr_cnt && p->count > 0) {
        cr[n] = p->crq[p->head];
        p->head = (p->head + 1) % URMA_MAX_CQE;
        p->count--;
        n++;
    }
    return n;
}

urma_status_t urma_write(urma_jfs_t *jfs, urma_target_jetty_t *target_jfr,
                         urma_target_seg_t *dst_tseg, urma_target_seg_t *src_tseg,
                         uint64_t dst, uint64_t src, uint32_t len, urma_jfs_wr_flag_t flag,
                         uint64_t user_ctx)
{
    (void)target_jfr;
    (void)flag;
    /* ★ Wave2 (seg_direct_rw): WRITE 走块① 直写 (hccp_seg_write), 不再退化 urma_send (Wave1 §4.2/§4.3)。
     *   lkey   = src_tseg->handle (本端源 seg)
     *   dst_va = dst (对端 va, 调用方经 import_seg 得); dst==0 时回退 dst_tseg→seg_find→addr (对端 va)
     *   src    = src (本端源 va); src==0 时回退 src lkey seg addr
     * 对端被动 (无 RECV/无入队), 经固定 VA 池跨进程 memcpy 合法。 */
    urma_jfs_priv_t *jp = (jfs != NULL) ? jfs_find(jfs) : NULL;
    uint32_t lkey = (src_tseg != NULL) ? (uint32_t)src_tseg->handle : 0;
    if (dst == 0 && dst_tseg != NULL) {
        urma_seg_priv_t *dp = seg_find(dst_tseg);
        if (dp != NULL) dst = dp->addr;   /* 对端 va (import seg 记录) */
    }
    (void)hccp_seg_write(lkey, dst, (const void *)(uintptr_t)src, len);

    /* send 方 jfc 产生 WRITE kind cr (cr.opcode 经 §3 双射映射 = URMA_CR_OPC_WRITE_WITH_IMM) */
    if (jp != NULL && jp->jfc != NULL) {
        urma_cr_t cr;
        memset(&cr, 0, sizeof(cr));
        cr.status = URMA_CR_SUCCESS;
        cr.user_ctx = user_ctx;
        cr.opcode = hccp_seg_rw_to_cr_opcode(HCCP_SEG_RW_WRITE);
        cr.flag.bs.s_r = 0;            /* 0: send 侧完成 */
        cr.completion_len = len;
        cr.local_id = jp->jetty_id;
        jfc_push_cr(jp->jfc, &cr);
    }
    return URMA_SUCCESS;
}

urma_status_t urma_read(urma_jfs_t *jfs, urma_target_jetty_t *target_jfr,
                        urma_target_seg_t *dst_tseg, urma_target_seg_t *src_tseg,
                        uint64_t dst, uint64_t src, uint32_t len, urma_jfs_wr_flag_t flag,
                        uint64_t user_ctx)
{
    (void)target_jfr;
    (void)flag;
    /* ★ Wave2 (seg_direct_rw): READ 走块① 直读 (hccp_seg_read), 不再本地 memcpy 占位 (Wave1 §4.2/§4.3)。
     *   lkey   = dst_tseg->handle (本端目标 seg)
     *   dst    = dst (本端目标 va); dst==0 时回退 dst lkey seg addr
     *   src_va = src (对端源 va, 经 import_seg 得); src==0 时回退 src_tseg→seg_find→addr (对端 va)
     * 经固定 VA 池跨进程 memcpy (对端→本端) 合法。 */
    urma_jfs_priv_t *jp = (jfs != NULL) ? jfs_find(jfs) : NULL;
    uint32_t lkey = (dst_tseg != NULL) ? (uint32_t)dst_tseg->handle : 0;
    if (src == 0 && src_tseg != NULL) {
        urma_seg_priv_t *sp = seg_find(src_tseg);
        if (sp != NULL) src = sp->addr;   /* 对端 va (import seg 记录) */
    }
    (void)hccp_seg_read(lkey, (void *)(uintptr_t)dst, src, len);

    /* send 方 jfc 产生 READ kind cr (cr.opcode = URMA_CR_OPC_SEND_WITH_INV) */
    if (jp != NULL && jp->jfc != NULL) {
        urma_cr_t cr;
        memset(&cr, 0, sizeof(cr));
        cr.status = URMA_CR_SUCCESS;
        cr.user_ctx = user_ctx;
        cr.opcode = hccp_seg_rw_to_cr_opcode(HCCP_SEG_RW_READ);
        cr.flag.bs.s_r = 0;            /* 0: send 侧完成 */
        cr.completion_len = len;
        cr.local_id = jp->jetty_id;
        jfc_push_cr(jp->jfc, &cr);
    }
    (void)user_ctx;
    return URMA_SUCCESS;
}

/* ===================== 公共 API: jfce / wait_jfc ===================== */

urma_jfce_t *urma_create_jfce(urma_context_t *ctx)
{
    if (ctx == NULL) return NULL;
    urma_jfce_t *jfce = (urma_jfce_t *)calloc(1, sizeof(urma_jfce_t));
    if (jfce == NULL) return NULL;
    jfce->urma_ctx = ctx;
    /* 分配一个真实 fd, 供 epoll 注册语义 (对标 ibverbs comp_channel) */
    jfce->fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    return jfce;
}

urma_status_t urma_delete_jfce(urma_jfce_t *jfce)
{
    if (jfce == NULL) return URMA_EINVAL;
    if (jfce->fd > 0) close(jfce->fd);
    free(jfce);
    return URMA_SUCCESS;
}

int urma_wait_jfc(urma_jfce_t *jfce, uint32_t jfc_cnt, int time_out, urma_jfc_t *jfc[])
{
    (void)jfce;
    (void)jfc_cnt;
    (void)jfc;
    /* 桩无真实中断事件: 有界等待后返回 0 (无 jfc 就绪), 不永久阻塞 */
    if (time_out < 0) {
        time_out = 100;   /* -1 无限超时退化为有界, 防挂死 */
    }
    int ms = time_out;
    while (ms > 0) {
        usleep(1000);
        ms--;
    }
    return 0;
}

void urma_ack_jfc(urma_jfc_t *jfc[], uint32_t nevents[], uint32_t jfc_cnt)
{
    (void)jfc;
    (void)nevents;
    (void)jfc_cnt;
}

urma_status_t urma_get_uasid(uint32_t *uasid)
{
    if (uasid == NULL) return URMA_EINVAL;
    if (!g_inited) {
        (void)urma_init(NULL);
    }
    *uasid = g_uasid;
    return URMA_SUCCESS;
}

/* ===================== 公共 API: 日志 ===================== */

static urma_vlog_level_t g_log_level = URMA_VLOG_LEVEL_ERR;
static char g_log_thread_tag[32] = "urma";

urma_status_t urma_register_log_func(urma_log_cb_t func)
{
    (void)func;
    return URMA_SUCCESS;
}

urma_status_t urma_unregister_log_func(void)
{
    return URMA_SUCCESS;
}

urma_vlog_level_t urma_log_get_level(void)
{
    return g_log_level;
}

void urma_log_set_level(urma_vlog_level_t level)
{
    if (level >= URMA_VLOG_LEVEL_EMERG && level < URMA_VLOG_LEVEL_MAX) {
        g_log_level = level;
    }
}

const char *urma_log_get_thread_tag(void)
{
    return g_log_thread_tag;
}

void urma_log_set_thread_tag(const char *tag)
{
    if (tag == NULL) return;
    snprintf(g_log_thread_tag, sizeof(g_log_thread_tag), "%s", tag);
}

/* ===================== post WR (批量/底层接口, 复用 send/recv 数据面) ===================== */

urma_status_t urma_post_jfs_wr(urma_jfs_t *jfs, urma_jfs_wr_t *wr, urma_jfs_wr_t **bad_wr)
{
    if (jfs == NULL || wr == NULL) {
        if (bad_wr) *bad_wr = wr;
        return URMA_EINVAL;
    }
    urma_jfs_wr_t *cur = wr;
    while (cur != NULL) {
        urma_jfs_wr_flag_t flag = cur->flag;
        uint64_t user_ctx = cur->user_ctx;
        urma_target_jetty_t *tjfr = cur->tjetty;
        urma_status_t ret = URMA_SUCCESS;
        if (cur->opcode == URMA_OPC_SEND || cur->opcode == URMA_OPC_SEND_IMM ||
            cur->opcode == URMA_OPC_SEND_INVALIDATE) {
            /* 从 send.src sg_list 取首段 addr/len */
            uint64_t src = 0;
            uint32_t len = 0;
            if (cur->send.src.num_sge > 0 && cur->send.src.sge != NULL) {
                src = cur->send.src.sge[0].addr;
                len = cur->send.src.sge[0].len;
            }
            ret = urma_send(jfs, tjfr, NULL, src, len, flag, user_ctx);
        } else if (cur->opcode == URMA_OPC_WRITE || cur->opcode == URMA_OPC_WRITE_IMM ||
                   cur->opcode == URMA_OPC_WRITE_NOTIFY) {
            /* ★ Wave2: WRITE 走块① 直写 (hccp_seg_write), 不再退化 urma_send。
             * src=本端 (rw.src.sge[0]), dst=对端 (rw.dst.sge[0]: addr 或 tseg→import seg addr)。 */
            uint64_t src = 0;
            uint32_t len = 0;
            urma_target_seg_t *src_tseg = NULL;
            if (cur->rw.src.num_sge > 0 && cur->rw.src.sge != NULL) {
                src = cur->rw.src.sge[0].addr;
                len = cur->rw.src.sge[0].len;
                src_tseg = cur->rw.src.sge[0].tseg;
            }
            uint64_t dst = 0;
            urma_target_seg_t *dst_tseg = NULL;
            if (cur->rw.dst.num_sge > 0 && cur->rw.dst.sge != NULL) {
                dst = cur->rw.dst.sge[0].addr;
                dst_tseg = cur->rw.dst.sge[0].tseg;
            }
            ret = urma_write(jfs, tjfr, dst_tseg, src_tseg, dst, src, len, flag, user_ctx);
        } else if (cur->opcode == URMA_OPC_READ) {
            /* ★ Wave2: READ 走块① 直读 (hccp_seg_read)。READ 的 rw.src=对端, rw.dst=本端。 */
            uint64_t dst = 0;
            uint32_t len = 0;
            urma_target_seg_t *dst_tseg = NULL;
            if (cur->rw.dst.num_sge > 0 && cur->rw.dst.sge != NULL) {
                dst = cur->rw.dst.sge[0].addr;
                len = cur->rw.dst.sge[0].len;
                dst_tseg = cur->rw.dst.sge[0].tseg;
            }
            uint64_t src = 0;
            urma_target_seg_t *src_tseg = NULL;
            if (cur->rw.src.num_sge > 0 && cur->rw.src.sge != NULL) {
                src = cur->rw.src.sge[0].addr;
                src_tseg = cur->rw.src.sge[0].tseg;
            }
            ret = urma_read(jfs, tjfr, dst_tseg, src_tseg, dst, src, len, flag, user_ctx);
        } else {
            /* 其他 opcode (atomic/nop) 桩不仿真, 视为成功完成 */
        }
        if (ret != URMA_SUCCESS) {
            if (bad_wr) *bad_wr = cur;
            return ret;
        }
        cur = cur->next;
    }
    if (bad_wr) *bad_wr = NULL;
    return URMA_SUCCESS;
}

urma_status_t urma_post_jfr_wr(urma_jfr_t *jfr, urma_jfr_wr_t *wr, urma_jfr_wr_t **bad_wr)
{
    if (jfr == NULL || wr == NULL) {
        if (bad_wr) *bad_wr = wr;
        return URMA_EINVAL;
    }
    urma_jfr_wr_t *cur = wr;
    while (cur != NULL) {
        uint64_t buf = 0;
        uint32_t len = 0;
        if (cur->src.num_sge > 0 && cur->src.sge != NULL) {
            buf = cur->src.sge[0].addr;
            len = cur->src.sge[0].len;
        }
        urma_status_t ret = urma_recv(jfr, NULL, buf, len, cur->user_ctx);
        if (ret != URMA_SUCCESS) {
            if (bad_wr) *bad_wr = cur;
            return ret;
        }
        cur = cur->next;
    }
    if (bad_wr) *bad_wr = NULL;
    return URMA_SUCCESS;
}

urma_status_t urma_post_jetty_send_wr(urma_jetty_t *jetty, urma_jfs_wr_t *wr,
                                      urma_jfs_wr_t **bad_wr)
{
    (void)jetty;
    if (bad_wr) *bad_wr = wr;
    return ENOTSUP;   /* jetty 路径非首用例路径 */
}

urma_status_t urma_post_jetty_recv_wr(urma_jetty_t *jetty, urma_jfr_wr_t *wr,
                                      urma_jfr_wr_t **bad_wr)
{
    (void)jetty;
    if (bad_wr) *bad_wr = wr;
    return ENOTSUP;
}

int urma_flush_jfs(urma_jfs_t *jfs, int cr_cnt, urma_cr_t *cr)
{
    (void)jfs;
    (void)cr_cnt;
    (void)cr;
    return 0;
}

int urma_flush_jetty(urma_jetty_t *jetty, int cr_cnt, urma_cr_t *cr)
{
    (void)jetty;
    (void)cr_cnt;
    (void)cr;
    return 0;
}

/* ===================== 其余 API: 桩最小实现 (返回 0/ENOTSUP/NULL, 不阻断链接) ===================== */

urma_status_t urma_alloc_jfc(urma_context_t *urma_ctx, urma_jfc_cfg_t *cfg, urma_jfc_t **jfc)
{
    if (urma_ctx == NULL || cfg == NULL || jfc == NULL) return URMA_EINVAL;
    *jfc = urma_create_jfc(urma_ctx, cfg);
    return (*jfc != NULL) ? URMA_SUCCESS : URMA_ENOMEM;
}

urma_status_t urma_set_jfc_opt(urma_jfc_t *jfc, uint64_t opt, void *buf, uint32_t len)
{
    (void)jfc; (void)opt; (void)buf; (void)len;
    return URMA_SUCCESS;
}

urma_status_t urma_active_jfc(urma_jfc_t *jfc)
{
    (void)jfc;
    return URMA_SUCCESS;
}

urma_status_t urma_get_jfc_opt(urma_jfc_t *jfc, uint64_t opt, void *buf, uint32_t len)
{
    (void)jfc; (void)opt; (void)buf; (void)len;
    return URMA_SUCCESS;
}

urma_status_t urma_deactive_jfc(urma_jfc_t *jfc)
{
    (void)jfc;
    return URMA_SUCCESS;
}

urma_status_t urma_free_jfc(urma_jfc_t *jfc)
{
    return urma_delete_jfc(jfc);
}

urma_status_t urma_delete_jfc_batch(urma_jfc_t **jfc_arr, int jfc_num, urma_jfc_t **bad_jfc)
{
    if (jfc_arr == NULL || jfc_num <= 0) return URMA_EINVAL;
    for (int i = 0; i < jfc_num; i++) {
        if (jfc_arr[i] != NULL) {
            urma_status_t ret = urma_delete_jfc(jfc_arr[i]);
            if (ret != URMA_SUCCESS) {
                if (bad_jfc) *bad_jfc = jfc_arr[i];
                return ret;
            }
        }
    }
    if (bad_jfc) *bad_jfc = NULL;
    return URMA_SUCCESS;
}

urma_status_t urma_alloc_jfs(urma_context_t *urma_ctx, urma_jfs_cfg_t *cfg, urma_jfs_t **jfs)
{
    if (urma_ctx == NULL || cfg == NULL || jfs == NULL) return URMA_EINVAL;
    *jfs = urma_create_jfs(urma_ctx, cfg);
    return (*jfs != NULL) ? URMA_SUCCESS : URMA_ENOMEM;
}

urma_status_t urma_set_jfs_opt(urma_jfs_t *jfs, uint64_t opt, void *buf, uint32_t len)
{
    (void)jfs; (void)opt; (void)buf; (void)len;
    return URMA_SUCCESS;
}

urma_status_t urma_active_jfs(urma_jfs_t *jfs)
{
    (void)jfs;
    return URMA_SUCCESS;
}

urma_status_t urma_get_jfs_opt(urma_jfs_t *jfs, uint64_t opt, void *buf, uint32_t len)
{
    (void)jfs; (void)opt; (void)buf; (void)len;
    return URMA_SUCCESS;
}

urma_status_t urma_deactive_jfs(urma_jfs_t *jfs)
{
    (void)jfs;
    return URMA_SUCCESS;
}

urma_status_t urma_free_jfs(urma_jfs_t *jfs)
{
    return urma_delete_jfs(jfs);
}

urma_status_t urma_delete_jfs_batch(urma_jfs_t **jfs_arr, int jfs_num, urma_jfs_t **bad_jfs)
{
    if (jfs_arr == NULL || jfs_num <= 0) return URMA_EINVAL;
    for (int i = 0; i < jfs_num; i++) {
        if (jfs_arr[i] != NULL) {
            urma_status_t ret = urma_delete_jfs(jfs_arr[i]);
            if (ret != URMA_SUCCESS) {
                if (bad_jfs) *bad_jfs = jfs_arr[i];
                return ret;
            }
        }
    }
    if (bad_jfs) *bad_jfs = NULL;
    return URMA_SUCCESS;
}

urma_status_t urma_alloc_jfr(urma_context_t *urma_ctx, urma_jfr_cfg_t *cfg, urma_jfr_t **jfr)
{
    if (urma_ctx == NULL || cfg == NULL || jfr == NULL) return URMA_EINVAL;
    *jfr = urma_create_jfr(urma_ctx, cfg);
    return (*jfr != NULL) ? URMA_SUCCESS : URMA_ENOMEM;
}

urma_status_t urma_set_jfr_opt(urma_jfr_t *jfr, uint64_t opt, void *buf, uint32_t len)
{
    (void)jfr; (void)opt; (void)buf; (void)len;
    return URMA_SUCCESS;
}

urma_status_t urma_active_jfr(urma_jfr_t *jfr)
{
    if (jfr == NULL) return URMA_EINVAL;
    urma_jfr_priv_t *p = jfr_find(jfr);
    if (p != NULL) p->state = URMA_JFR_STATE_READY;
    return URMA_SUCCESS;
}

urma_status_t urma_get_jfr_opt(urma_jfr_t *jfr, uint64_t opt, void *buf, uint32_t len)
{
    (void)jfr; (void)opt; (void)buf; (void)len;
    return URMA_SUCCESS;
}

urma_status_t urma_deactive_jfr(urma_jfr_t *jfr)
{
    (void)jfr;
    return URMA_SUCCESS;
}

urma_status_t urma_free_jfr(urma_jfr_t *jfr)
{
    return urma_delete_jfr(jfr);
}

urma_status_t urma_delete_jfr_batch(urma_jfr_t **jfr_arr, int jfr_num, urma_jfr_t **bad_jfr)
{
    if (jfr_arr == NULL || jfr_num <= 0) return URMA_EINVAL;
    for (int i = 0; i < jfr_num; i++) {
        if (jfr_arr[i] != NULL) {
            urma_status_t ret = urma_delete_jfr(jfr_arr[i]);
            if (ret != URMA_SUCCESS) {
                if (bad_jfr) *bad_jfr = jfr_arr[i];
                return ret;
            }
        }
    }
    if (bad_jfr) *bad_jfr = NULL;
    return URMA_SUCCESS;
}

/* ---------- jetty / notifier / jetty_grp ---------- */

/* udma_u_post_info 回填用的合法假值缓冲 (rs_ub.c:2269-2284 会 memcpy_s wrOut.ctrl, 需可读) */
static uint64_t g_jetty_dummy_dwqe[16];   /* dwqe_addr 假值 (128B) */
static uint64_t g_jetty_dummy_db[2];      /* db_addr 假值 */
static uint64_t g_jetty_dummy_ctrl[16];   /* ctrl 假值 (128B, memcpy_s 源) */

static urma_jetty_priv_t *jetty_find(urma_jetty_t *jetty)
{
    for (int i = 0; i < URMA_MAX_JETTYS; i++) {
        if (g_jetty_table[i].in_use && g_jetty_table[i].jetty == jetty) {
            return &g_jetty_table[i];
        }
    }
    return NULL;
}

/* 向 jfr 预投 N 个指向同一 recv 缓冲的 recv WR (不触发 drain), 供 jfr_drain_recv 交付数据。
 * recv 缓冲取本 ctx 最后注册的 seg (用例约定: recv lmem 在 QpCreate 前最后注册)。 */
static void urma_jetty_post_recv(urma_context_t *ctx, urma_jfr_priv_t *frp)
{
    if (ctx == NULL || frp == NULL) return;
    urma_seg_priv_t *recv_seg = NULL;
    for (int i = 0; i < URMA_MAX_SEGS; i++) {
        if (g_seg_table[i].in_use && g_seg_table[i].tseg != NULL &&
            g_seg_table[i].tseg->urma_ctx == ctx) {
            recv_seg = &g_seg_table[i];   /* 取最后一个匹配 ctx 的 seg */
        }
    }
    if (recv_seg == NULL) return;
    for (int k = 0; k < URMA_JETTY_RECV_WR_NUM; k++) {
        if (frp->recv_count >= URMA_MAX_RECV_WR) break;
        urma_recv_wr_priv_t *r = &frp->recv_q[frp->recv_tail];
        r->in_use = 1;
        r->buf = recv_seg->addr;
        r->len = (uint32_t)recv_seg->len;
        r->user_ctx = 0;
        frp->recv_tail = (frp->recv_tail + 1) % URMA_MAX_RECV_WR;
        frp->recv_count++;
    }
}

/* jetty 收面 drain: 把已到达本 jetty(jfr) 的待投递数据匹配到 recv WR, 产生 recv-cr。
 * 复用现有 jfr_drain_recv 机制 (路由键 jetty_id 与 urma_send/recv 对齐)。 */
static void urma_jetty_drain(urma_jetty_priv_t *gp)
{
    if (gp == NULL || gp->jfr == NULL) return;
    urma_jfr_priv_t *frp = jfr_find(gp->jfr);
    if (frp != NULL) jfr_drain_recv(frp);
}

urma_jetty_t *urma_create_jetty(urma_context_t *ctx, urma_jetty_cfg_t *jetty_cfg)
{
    if (ctx == NULL || jetty_cfg == NULL || jetty_cfg->shared.jfr == NULL) {
        return NULL;   /* jetty 需共享 jfr (rs_ub 先 RsUrmaCreateJfr 再 RsUrmaCreateJetty) */
    }

    urma_jetty_t *jetty = (urma_jetty_t *)calloc(1, sizeof(urma_jetty_t));
    if (jetty == NULL) return NULL;
    jetty->urma_ctx = ctx;
    jetty->jetty_cfg = *jetty_cfg;

    /* jetty-id: 尊重入参 id (用例约定 1000+phyid), 否则跨进程分配 (旁路逻辑保留, Y3) */
    uint32_t jetty_id = (jetty_cfg->id != 0) ? jetty_cfg->id
                       : ((g_urma_shm != NULL) ? hccp_alloc_unique_id(&g_urma_shm->next_jetty_id) : 0);
    if (jetty_id == 0) jetty_id = 1;
    jetty->jetty_id.id = jetty_id;
    jetty->jetty_id.uasid = ctx->uasid;
    jetty->jetty_id.eid = ctx->eid;
    jetty->remote_jetty = NULL;   /* bind 后非空 */

    /* 内部发送 jfs: 复用 urma_create_jfs 的 side-table 机制, 得到带 jfc 的发送队列 */
    urma_jfs_t *jfs = urma_create_jfs(ctx, &jetty_cfg->jfs_cfg);
    if (jfs == NULL) { free(jetty); return NULL; }
    /* 路由键对齐: jfs 的 jetty_id 与 jetty 一致 (send src 标签) */
    jfs->jfs_id.id = jetty_id;
    urma_jfs_priv_t *jp = jfs_find(jfs);
    if (jp != NULL) { jp->jetty_id = jetty_id; jp->state = URMA_JETTY_STATE_READY; }

    /* 共享 jfr: rs 设 jfr_cfg.id=0 (随机分配), 此处覆盖路由键为 jetty_id, 与 urma_send/recv 对齐 */
    urma_jfr_priv_t *frp = jfr_find(jetty_cfg->shared.jfr);
    if (frp != NULL) {
        frp->jetty_id = jetty_id;
        frp->jfr->jfr_id.id = jetty_id;
        frp->jfc = jetty_cfg->shared.jfc;
        urma_jetty_post_recv(ctx, frp);   /* 预投 recv WR (recv 缓冲=本 ctx recv seg) */
    }

    /* 登记到 g_jetty_table */
    urma_jetty_priv_t *gp = NULL;
    for (int i = 0; i < URMA_MAX_JETTYS; i++) {
        if (!g_jetty_table[i].in_use) { gp = &g_jetty_table[i]; break; }
    }
    if (gp == NULL) { free(jetty); return NULL; }
    memset(gp, 0, sizeof(*gp));
    gp->in_use = 1;
    gp->jetty = jetty;
    gp->jfs = jfs;
    gp->jfr = jetty_cfg->shared.jfr;
    gp->send_jfc = jetty_cfg->jfs_cfg.jfc;
    gp->jetty_id = jetty_id;

    /* 发布到跨进程会合区 (镜像 urma_create_jfr 的 rdv_publish; token 不参与路由, 置零) */
    urma_token_t zero_token = {0};
    urma_rdv_publish(jetty_id, jetty_cfg->jfs_cfg.trans_mode, zero_token);
    return jetty;
}

urma_status_t urma_modify_jetty(urma_jetty_t *jetty, urma_jetty_attr_t *attr)
{
    (void)attr;
    if (jetty == NULL) return URMA_EINVAL;
    return URMA_SUCCESS;   /* 仿真无真实属性, 返回 SUCCESS */
}

urma_status_t urma_query_jetty(urma_jetty_t *jetty, urma_jetty_cfg_t *cfg, urma_jetty_attr_t *attr)
{
    if (jetty == NULL) return URMA_EINVAL;
    if (cfg) *cfg = jetty->jetty_cfg;
    if (attr) {
        memset(attr, 0, sizeof(*attr));
        attr->state = URMA_JETTY_STATE_READY;
    }
    return URMA_SUCCESS;
}

urma_status_t urma_delete_jetty(urma_jetty_t *jetty)
{
    (void)jetty;
    return URMA_SUCCESS;
}

urma_status_t urma_delete_jetty_batch(urma_jetty_t **jetty_arr, int jetty_num, urma_jetty_t **bad_jetty)
{
    (void)jetty_arr; (void)jetty_num; (void)bad_jetty;
    return URMA_SUCCESS;
}

urma_target_jetty_t *urma_import_jetty(urma_context_t *ctx, urma_rjetty_t *rjetty,
                                      urma_token_t *token_value)
{
    if (ctx == NULL || rjetty == NULL) return NULL;
    urma_target_jetty_t *tjetty = (urma_target_jetty_t *)calloc(1, sizeof(urma_target_jetty_t));
    if (tjetty == NULL) return NULL;
    tjetty->urma_ctx = ctx;
    tjetty->id = rjetty->jetty_id;            /* 对端 jetty_id = 环形队列 dst 路由键 */
    tjetty->trans_mode = rjetty->trans_mode;
    tjetty->tp_type = rjetty->tp_type;
    tjetty->flag = rjetty->flag;
    tjetty->policy = rjetty->policy;
    tjetty->type = rjetty->type;
    if (token_value != NULL) {
        tjetty->flag.user_tag.stag = token_value->token;
    }

    /* 复用 g_tjfr_table 记录 remote_jetty_id (路由键), 镜像 urma_import_jfr */
    urma_tjfr_priv_t *p = NULL;
    for (int i = 0; i < URMA_MAX_TJFRS; i++) {
        if (!g_tjfr_table[i].in_use) { p = &g_tjfr_table[i]; break; }
    }
    if (p == NULL) { free(tjetty); return NULL; }
    memset(p, 0, sizeof(*p));
    p->in_use = 1;
    p->tjfr = tjetty;
    p->remote_jetty_id = rjetty->jetty_id.id;
    return tjetty;
}

urma_target_jetty_t *urma_import_jetty_ex(urma_context_t *ctx, urma_rjetty_t *rjetty,
                                          urma_token_t *token_value, urma_import_jetty_ex_cfg_t *cfg)
{
    (void)cfg;
    return urma_import_jetty(ctx, rjetty, token_value);   /* Ex 变体: 同语义 */
}

urma_status_t urma_unimport_jetty(urma_target_jetty_t *tjetty)
{
    (void)tjetty;
    return URMA_SUCCESS;
}

urma_status_t urma_advise_jetty(urma_jetty_t *jetty, urma_target_jetty_t *tjetty)
{
    (void)jetty; (void)tjetty;
    return ENOTSUP;
}

urma_status_t urma_unadvise_jetty(urma_jetty_t *jetty, urma_target_jetty_t *tjetty)
{
    (void)jetty; (void)tjetty;
    return URMA_SUCCESS;
}

urma_status_t urma_bind_jetty(urma_jetty_t *jetty, urma_target_jetty_t *tjetty)
{
    if (jetty == NULL || tjetty == NULL) return URMA_EINVAL;
    jetty->remote_jetty = tjetty;   /* 建链: 桩中仅记录对端 target_jetty (无真实链路) */
    return URMA_SUCCESS;            /* 仿真无真实链路, 返回 SUCCESS */
}

urma_status_t urma_bind_jetty_ex(urma_jetty_t *jetty, urma_target_jetty_t *tjetty,
                                urma_bind_jetty_ex_cfg_t *cfg)
{
    (void)jetty; (void)tjetty; (void)cfg;
    return ENOTSUP;
}

urma_status_t urma_unbind_jetty(urma_jetty_t *jetty)
{
    (void)jetty;
    return URMA_SUCCESS;
}

urma_target_jetty_t *urma_import_jetty_async(urma_notifier_t *notifier, const urma_rjetty_t *rjetty,
                                             const urma_token_t *token_value, uint64_t user_ctx, int timeout)
{
    (void)notifier; (void)rjetty; (void)token_value; (void)user_ctx; (void)timeout;
    return NULL;
}

urma_status_t urma_unimport_jetty_async(urma_target_jetty_t *tjetty)
{
    (void)tjetty;
    return URMA_SUCCESS;
}

urma_status_t urma_bind_jetty_async(urma_notifier_t *notifier, urma_jetty_t *jetty,
                                    urma_target_jetty_t *tjetty, uint64_t user_ctx, int timeout)
{
    (void)notifier; (void)jetty; (void)tjetty; (void)user_ctx; (void)timeout;
    return ENOTSUP;
}

urma_status_t urma_unbind_jetty_async(urma_jetty_t *jetty)
{
    (void)jetty;
    return URMA_SUCCESS;
}

urma_notifier_t *urma_create_notifier(urma_context_t *ctx)
{
    (void)ctx;
    return NULL;
}

urma_status_t urma_delete_notifier(urma_notifier_t *notifier)
{
    (void)notifier;
    return URMA_SUCCESS;
}

urma_status_t urma_alloc_jetty(urma_context_t *urma_ctx, urma_jetty_cfg_t *cfg, urma_jetty_t **jetty)
{
    (void)urma_ctx; (void)cfg; (void)jetty;
    return ENOTSUP;
}

urma_status_t urma_set_jetty_opt(urma_jetty_t *jetty, uint64_t opt, void *buf, uint32_t len)
{
    (void)jetty; (void)opt; (void)buf; (void)len;
    return URMA_SUCCESS;
}

urma_status_t urma_active_jetty(urma_jetty_t *jetty)
{
    (void)jetty;
    return URMA_SUCCESS;
}

urma_status_t urma_get_jetty_opt(urma_jetty_t *jetty, uint64_t opt, void *buf, uint32_t len)
{
    (void)jetty; (void)opt; (void)buf; (void)len;
    return URMA_SUCCESS;
}

urma_status_t urma_deactive_jetty(urma_jetty_t *jetty)
{
    (void)jetty;
    return URMA_SUCCESS;
}

urma_status_t urma_free_jetty(urma_jetty_t *jetty)
{
    (void)jetty;
    return URMA_SUCCESS;
}

int urma_wait_notify(urma_notifier_t *notifier, uint32_t cnt, urma_notify_t *notify, int timeout)
{
    (void)notifier; (void)cnt; (void)notify; (void)timeout;
    return 0;
}

urma_status_t urma_ack_notify(urma_context_t *ctx, uint32_t cnt, urma_notify_t *notify)
{
    (void)ctx; (void)cnt; (void)notify;
    return URMA_SUCCESS;
}

urma_jetty_grp_t *urma_create_jetty_grp(urma_context_t *ctx, urma_jetty_grp_cfg_t *cfg)
{
    (void)ctx; (void)cfg;
    return NULL;
}

urma_status_t urma_delete_jetty_grp(urma_jetty_grp_t *jetty_grp)
{
    (void)jetty_grp;
    return URMA_SUCCESS;
}

/* ---------- async event / token / seg import / user_ctl ---------- */

urma_status_t urma_get_async_event(urma_context_t *ctx, urma_async_event_t *event)
{
    (void)ctx; (void)event;
    return URMA_EAGAIN;
}

void urma_ack_async_event(urma_async_event_t *event)
{
    (void)event;
}

urma_token_id_t *urma_alloc_token_id(urma_context_t *ctx)
{
    if (ctx == NULL) return NULL;
    urma_token_id_t *tid = (urma_token_id_t *)calloc(1, sizeof(urma_token_id_t));
    if (tid == NULL) return NULL;
    tid->urma_ctx = ctx;
    tid->token_id = (g_urma_shm != NULL) ? hccp_alloc_unique_id(&g_urma_shm->next_jetty_id) : 0;
    if (tid->token_id == 0) tid->token_id = 1;
    return tid;
}

urma_token_id_t *urma_alloc_token_id_ex(urma_context_t *ctx, urma_token_id_flag_t flag)
{
    (void)flag;
    return urma_alloc_token_id(ctx);
}

urma_status_t urma_free_token_id(urma_token_id_t *token_id)
{
    if (token_id == NULL) return URMA_EINVAL;
    free(token_id);
    return URMA_SUCCESS;
}

urma_target_seg_t *urma_import_seg(urma_context_t *ctx, urma_seg_t *seg, urma_token_t *token_value,
                                   uint64_t addr, urma_import_seg_flag_t flag)
{
    (void)flag;
    if (ctx == NULL) return NULL;
    urma_target_seg_t *tseg = (urma_target_seg_t *)calloc(1, sizeof(urma_target_seg_t));
    if (tseg == NULL) return NULL;
    tseg->urma_ctx = ctx;
    if (seg != NULL) {
        tseg->seg = *seg;   /* 镜像 urma_register_seg: 拷贝远端 seg 描述 */
    }
    tseg->mva = addr;       /* mapping addr (远端 seg 的本地映射地址) */

    urma_seg_priv_t *p = NULL;
    for (int i = 0; i < URMA_MAX_SEGS; i++) {
        if (!g_seg_table[i].in_use) { p = &g_seg_table[i]; break; }
    }
    if (p == NULL) { free(tseg); return NULL; }
    memset(p, 0, sizeof(*p));
    p->in_use = 1;
    p->tseg = tseg;
    p->addr = (seg != NULL) ? seg->ubva.va : addr;
    p->len = (seg != NULL) ? seg->len : 0;
    p->seg_id = (g_urma_shm != NULL) ? hccp_alloc_unique_id(&g_urma_shm->next_jetty_id) : 0;   /* 全局唯一 id 复用为 seg_id/lkey */
    if (p->seg_id == 0) p->seg_id = 1;
    p->lkey = p->seg_id;
    if (token_value != NULL) p->token = *token_value;
    tseg->handle = p->lkey;   /* 通过 handle 暴露 lkey */
    return tseg;
}

urma_status_t urma_unimport_seg(urma_target_seg_t *tseg)
{
    /* ★ Wave2 (Wave1 §2.5/N6): 旧实现 no-op 不清理 seg_priv (残留)。补 memset 清理。
     * import_seg 登记的 seg 缓冲为对端所有 (p->addr=对端 va), 本端 unimport 不 free 对端池槽位
     * (由对端 unregister_seg 回收); 仅清本端 seg_priv 表项。 */
    if (tseg == NULL) return URMA_EINVAL;
    urma_seg_priv_t *p = seg_find(tseg);
    if (p != NULL) {
        memset(p, 0, sizeof(*p));   /* 清本端 import 登记项 (不 free 对端 va) */
    }
    free(tseg);
    return URMA_SUCCESS;
}

urma_status_t urma_user_ctl(urma_context_t *ctx, urma_user_ctl_in_t *in, urma_user_ctl_out_t *out)
{
    (void)ctx;
    if (in == NULL) return URMA_EINVAL;

    switch (in->opcode) {
    case UDMA_U_USER_CTL_POST_WR: {
        /* rs_ub.c:2256 RsUbCtxBatchSendWrExt → urma_user_ctl(POST_WR), in.addr 指向 udma_u_wr_ex */
        if (in->addr == 0 || in->len < sizeof(struct udma_u_wr_ex)) return URMA_EINVAL;
        struct udma_u_wr_ex *wrEx = (struct udma_u_wr_ex *)(uintptr_t)in->addr;

        /* 取发送 jfs + 对端 target_jetty(路由键) + send jfc */
        urma_jfc_t *send_jfc = NULL;
        uint32_t src_jetty_id = 0;
        urma_target_jetty_t *target = NULL;
        urma_jetty_priv_t *gp = NULL;

        if (wrEx->is_jetty && wrEx->jetty != NULL) {
            gp = jetty_find(wrEx->jetty);
            if (gp == NULL) return URMA_EINVAL;
            urma_jetty_drain(gp);   /* 先交付已到达本 jetty 收面的数据到 recv 缓冲 */
            send_jfc = gp->send_jfc;
            src_jetty_id = gp->jetty_id;
            target = (wrEx->wr != NULL) ? wrEx->wr->wr.tjetty : NULL;
            if (target == NULL) target = wrEx->jetty->remote_jetty;   /* bind 后的对端 */
        } else if (wrEx->jfs != NULL) {
            urma_jfs_priv_t *jp = jfs_find(wrEx->jfs);
            if (jp == NULL) return URMA_EINVAL;
            send_jfc = jp->jfc;
            src_jetty_id = jp->jetty_id;
            target = (wrEx->wr != NULL) ? wrEx->wr->wr.tjetty : NULL;
        } else {
            return URMA_EINVAL;
        }
        if (target == NULL) return URMA_EINVAL;
        uint32_t dst_jetty_id = target->id.id;   /* 对端 jetty_id = 环形队列 dst 路由键 */

        /* ★ Wave2 (seg_direct_rw): POST_WR 按 WR opcode 分叉 (Wave1 §4.3):
         *   SEND/SEND_IMM/SEND_INVALIDATE → ② 队列 hccp_pkt_enqueue + cr=SEND (逐行等价, 零回归)
         *   WRITE/WRITE_IMM/WRITE_NOTIFY   → ① hccp_seg_write (直写对端 va, 不入队, 对端无 RECV) + cr=WRITE
         *   READ                           → ① hccp_seg_read (直读对端 va→本端) + cr=READ
         *   NOP/ATOMIC                     → no-op (len=0)
         * cr.opcode 按 §3 双射映射填 (经 hccp_seg_rw_to_cr_opcode)。 */
        uint64_t src = 0;
        uint32_t len = 0;
        hccp_seg_rw_kind_t rw_kind = HCCP_SEG_RW_SEND;
        urma_opcode_t opc = (wrEx->wr != NULL) ? wrEx->wr->wr.opcode : URMA_OPC_NOP;
        if (wrEx->wr != NULL) {
            urma_jfs_wr_t *w = &wrEx->wr->wr;
            if (opc == URMA_OPC_WRITE || opc == URMA_OPC_WRITE_IMM || opc == URMA_OPC_WRITE_NOTIFY) {
                /* WRITE: src=本端 (rw.src), dst_va=对端 (rw.dst: addr 或 tseg→import seg addr) */
                rw_kind = HCCP_SEG_RW_WRITE;
                urma_target_seg_t *src_tseg = NULL;
                if (w->rw.src.num_sge > 0 && w->rw.src.sge != NULL) {
                    src = w->rw.src.sge[0].addr;
                    len = w->rw.src.sge[0].len;
                    src_tseg = w->rw.src.sge[0].tseg;
                    if (src == 0 && src_tseg != NULL) {
                        urma_seg_priv_t *sp = seg_find_by_lkey((uint32_t)src_tseg->handle);
                        if (sp != NULL) src = sp->addr;
                    }
                }
                uint64_t dst_va = 0;
                if (w->rw.dst.num_sge > 0 && w->rw.dst.sge != NULL) {
                    dst_va = w->rw.dst.sge[0].addr;
                    if (dst_va == 0 && w->rw.dst.sge[0].tseg != NULL) {
                        urma_seg_priv_t *dp = seg_find(w->rw.dst.sge[0].tseg);  /* rmemHandle(import)→对端 va */
                        if (dp != NULL) dst_va = dp->addr;
                    }
                }
                uint32_t lkey = (src_tseg != NULL) ? (uint32_t)src_tseg->handle : 0;
                (void)hccp_seg_write(lkey, dst_va, (const void *)(uintptr_t)src, len);
            } else if (opc == URMA_OPC_READ) {
                /* READ: dst=本端 (rw.dst), src_va=对端 (rw.src: addr 或 tseg→import seg addr) */
                rw_kind = HCCP_SEG_RW_READ;
                urma_target_seg_t *dst_tseg = NULL;
                if (w->rw.dst.num_sge > 0 && w->rw.dst.sge != NULL) {
                    src = w->rw.dst.sge[0].addr;   /* 复用 src 变量暂存本端 dst va */
                    len = w->rw.dst.sge[0].len;
                    dst_tseg = w->rw.dst.sge[0].tseg;
                }
                uint64_t remote_src_va = 0;
                if (w->rw.src.num_sge > 0 && w->rw.src.sge != NULL) {
                    remote_src_va = w->rw.src.sge[0].addr;
                    if (remote_src_va == 0 && w->rw.src.sge[0].tseg != NULL) {
                        urma_seg_priv_t *sp = seg_find(w->rw.src.sge[0].tseg);  /* import→对端 va */
                        if (sp != NULL) remote_src_va = sp->addr;
                    }
                }
                uint32_t lkey = (dst_tseg != NULL) ? (uint32_t)dst_tseg->handle : 0;
                (void)hccp_seg_read(lkey, (void *)(uintptr_t)src, remote_src_va, len);
            } else if (opc == URMA_OPC_SEND || opc == URMA_OPC_SEND_IMM || opc == URMA_OPC_SEND_INVALIDATE) {
                /* SEND: 取 send.src, 走队列 (逐行等价现状, 零回归) */
                rw_kind = HCCP_SEG_RW_SEND;
                if (w->send.src.num_sge > 0 && w->send.src.sge != NULL) {
                    src = w->send.src.sge[0].addr;
                    len = w->send.src.sge[0].len;
                }
            }
            /* NOP/ATOMIC: no-op (len=0), rw_kind 保持 SEND */
        }

        /* SEND 分支入共享内存环形队列 (★ 逐行等价现状, 零回归; WRITE/READ 不入队, 对端被动) */
        if (rw_kind == HCCP_SEG_RW_SEND && len > 0) {
            int enq_rc = (g_urma_shm != NULL)
                ? hccp_pkt_enqueue(&g_urma_shm->lock, g_urma_shm->slots, URMA_RING_SLOTS,
                                   &g_urma_shm->next_seq, dst_jetty_id, src_jetty_id,
                                   (const uint8_t *)(uintptr_t)src, len)
                : -1;
            if (enq_rc != 0) {
                if (wrEx->bad_wr != NULL) *wrEx->bad_wr = wrEx->wr;
                return URMA_EAGAIN;   /* 环形队列满 */
            }
        }

        /* 发送方 jfc 产生完成 (cr.opcode 按 §3 双射映射: SEND/WRITE/READ 三态可区分) */
        if (send_jfc != NULL) {
            urma_cr_t cr;
            memset(&cr, 0, sizeof(cr));
            cr.status = URMA_CR_SUCCESS;
            cr.opcode = hccp_seg_rw_to_cr_opcode(rw_kind);
            /* ★ Wave4 (seg_fix) need#5: POST_WR cr 填充处输出 rw_kind 运行时佐证
             * (WRITE 段=WRITE / READ 段=READ / SEND 段=SEND)。本桩无日志宏, 用 printf+fflush
             * 直出 (urma.c 数据面在 DEVICE 进程跑, stdout 经 fork/execl 继承自 MAIN, 进 ascend 日志)。
             * 仅诊断打印, 不改数据面语义; 修复 🔴-1 后运行时可达。 */
            printf("[URMA_SEG_RW] post_wr rw_kind=%s (opcode=%d)\n",
                   hccp_seg_rw_name(rw_kind), (int)cr.opcode);
            fflush(stdout);
            cr.flag.bs.s_r = 0;            /* 0: send 侧完成 */
            cr.completion_len = len;
            cr.local_id = src_jetty_id;
            cr.remote_id.id = dst_jetty_id;
            jfc_push_cr(send_jfc, &cr);
        }

        /* 回填 udma_u_post_info{pi 单调递增, ctrl/dwqe_addr/db_addr 合法假值}
         * 避免 rs_ub.c:2269-2284 memcpy_s(wrResp.dwqe, dwqeSize, wrOut.ctrl, ...) 越界 */
        if (out != NULL && out->addr != 0 && out->len >= sizeof(struct udma_u_post_info)) {
            struct udma_u_post_info *pi = (struct udma_u_post_info *)(uintptr_t)out->addr;
            pi->pi = (gp != NULL) ? (++gp->pi_counter) : 1;   /* per-jetty 单调递增 */
            pi->ctrl = g_jetty_dummy_ctrl;
            pi->dwqe_addr = g_jetty_dummy_dwqe;
            pi->db_addr = (void volatile *)g_jetty_dummy_db;
        }
        if (wrEx->bad_wr != NULL) *wrEx->bad_wr = NULL;
        return URMA_SUCCESS;
    }
    case UDMA_U_USER_CTL_UPDATE_CI: {
        /* rs_ub.c:2337 RsUbCtxJettyUpdateCi → urma_user_ctl(UPDATE_CI), in.addr 指向 udma_u_update_ci */
        if (in->addr != 0 && in->len >= sizeof(struct udma_u_update_ci)) {
            struct udma_u_update_ci *ci = (struct udma_u_update_ci *)(uintptr_t)in->addr;
            if (ci->is_jetty && ci->jetty != NULL) {
                urma_jetty_priv_t *gp = jetty_find(ci->jetty);
                urma_jetty_drain(gp);   /* UPDATE_CI 亦作收面回收点, 交付已到达数据 */
            }
        }
        return URMA_SUCCESS;   /* 仿真无真实 SQ 槽回收, no-op SUCCESS */
    }
    case UDMA_U_USER_CTL_QUERY_UE_INFO: {
        /* rs_ub.c:82 RsUbGetUeInfo → urma_user_ctl(QUERY_UE_INFO), out.addr 指向 udma_u_ue_info。
           桩无真实 UE, 回填合法占位值使 RsUbGetDevAttr 通过(值仅作设备属性描述, 不参与路由)。 */
        if (out != NULL && out->addr != 0 && out->len >= sizeof(struct udma_u_ue_info)) {
            struct udma_u_ue_info *ue = (struct udma_u_ue_info *)(uintptr_t)out->addr;
            ue->ue_id = 0;
            ue->chip_id = 0;
            ue->die_id = 0;
        }
        return URMA_SUCCESS;
    }
    default:
        return ENOTSUP;        /* 其余 opcode 桩不实现 */
    }
}

/* ---------- tp / net addr / eid 辅助 (user tp, 非首用例路径) ---------- */

int urma_get_tpn(urma_jetty_t *jetty)
{
    (void)jetty;
    return -1;
}

urma_net_addr_info_t *urma_get_net_addr_list(urma_context_t *ctx, uint32_t *cnt)
{
    (void)ctx;
    if (cnt) *cnt = 0;
    return NULL;
}

void urma_free_net_addr_list(urma_net_addr_info_t *net_addr_list)
{
    (void)net_addr_list;
}

int urma_modify_tp(urma_context_t *ctx, uint32_t tpn, urma_tp_cfg_t *cfg, urma_tp_attr_t *attr,
                   urma_tp_attr_mask_t mask)
{
    (void)ctx; (void)tpn; (void)cfg; (void)attr; (void)mask;
    return 0;
}

urma_status_t urma_get_tp_list(urma_context_t *ctx, urma_get_tp_cfg_t *cfg, uint32_t *tp_cnt,
                               urma_tp_info_t *tp_list)
{
    (void)ctx; (void)cfg; (void)tp_list;
    if (tp_cnt) *tp_cnt = 0;
    return URMA_SUCCESS;
}

urma_status_t urma_set_tp_attr(const urma_context_t *ctx, const uint64_t tp_handle,
                               const uint8_t tp_attr_cnt, const uint32_t tp_attr_bitmap,
                               const urma_tp_attr_value_t *tp_attr)
{
    (void)ctx; (void)tp_handle; (void)tp_attr_cnt; (void)tp_attr_bitmap; (void)tp_attr;
    return URMA_SUCCESS;
}

urma_status_t urma_get_tp_attr(const urma_context_t *ctx, const uint64_t tp_handle,
                               uint8_t *tp_attr_cnt, uint32_t *tp_attr_bitmap,
                               urma_tp_attr_value_t *tp_attr)
{
    (void)ctx; (void)tp_handle; (void)tp_attr;
    if (tp_attr_cnt) *tp_attr_cnt = 0;
    if (tp_attr_bitmap) *tp_attr_bitmap = 0;
    return URMA_SUCCESS;
}

urma_status_t urma_get_eid_by_ip(const urma_context_t *ctx, const urma_net_addr_t *net_addr,
                                 urma_eid_t *eid)
{
    (void)ctx;
    if (net_addr == NULL || eid == NULL) return URMA_EINVAL;
    memset(eid, 0, sizeof(*eid));
    eid->in4.prefix = htonl(URMA_IPV4_MAP_IPV6_PREFIX);
    if (net_addr->sin_family == AF_INET) {
        eid->in4.addr = net_addr->in4.s_addr;
    }
    return URMA_SUCCESS;
}

urma_status_t urma_get_ip_by_eid(const urma_context_t *ctx, const urma_eid_t *eid,
                                 urma_net_addr_t *net_addr)
{
    (void)ctx;
    if (eid == NULL || net_addr == NULL) return URMA_EINVAL;
    memset(net_addr, 0, sizeof(*net_addr));
    net_addr->sin_family = AF_INET;
    if (eid->in4.prefix == htonl(URMA_IPV4_MAP_IPV6_PREFIX)) {
        net_addr->in4.s_addr = eid->in4.addr;
    }
    return URMA_SUCCESS;
}

urma_status_t urma_get_smac(const urma_context_t *ctx, uint8_t *mac)
{
    (void)ctx;
    if (mac == NULL) return URMA_EINVAL;
    memset(mac, 0, URMA_MAC_BYTES);
    mac[0] = 0x02;   /* 本地管理 MAC */
    return URMA_SUCCESS;
}

urma_status_t urma_get_dmac(const urma_context_t *ctx, const urma_net_addr_t *net_addr, uint8_t *mac)
{
    (void)ctx; (void)net_addr;
    if (mac == NULL) return URMA_EINVAL;
    memset(mac, 0, URMA_MAC_BYTES);
    mac[0] = 0x02;
    mac[5] = 0x01;
    return URMA_SUCCESS;
}

/* ===================== urma_types.h 辅助函数 (公共 ABI, 避免未定义符号) ===================== */

void urma_u32_to_eid(uint32_t ipv4, urma_eid_t *eid)
{
    if (eid == NULL) return;
    memset(eid, 0, sizeof(*eid));
    eid->in4.reserved = 0;
    eid->in4.prefix = htonl(URMA_IPV4_MAP_IPV6_PREFIX);   /* IPv4 映射 IPv6 */
    eid->in4.addr = htonl(ipv4);
}

int urma_str_to_eid(const char *buf, urma_eid_t *eid)
{
    if (buf == NULL || eid == NULL) return -EINVAL;
    memset(eid, 0, sizeof(*eid));
    /* 支持 IPv4 点分格式 (如 "127.0.0.1") */
    struct in_addr in4;
    if (inet_pton(AF_INET, buf, &in4) == 1) {
        eid->in4.prefix = htonl(URMA_IPV4_MAP_IPV6_PREFIX);
        eid->in4.addr = in4.s_addr;
        return 0;
    }
    return -EINVAL;
}
