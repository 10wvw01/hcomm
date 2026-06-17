/*
 * ascend_rdma_lite_stub.c — ST 软件模拟的 rdma_lite 数据面
 *
 * 生产环境中 libascend_rdma_lite.so 由驱动提供, 在 host 侧 doorbell 设备完成收发。
 * ST 环境无真实硬件, 本桩将 rdma_lite_* 数据面 API 桥接到 ibverbs 桩
 * (ibverbs_stub.c 的 ibv_post_send/post_recv/poll_cq, 共享内存跨进程数据搬运),
 * 使 d2dRdmaSendRecv 两 host 进程经 RDMA_SHM 真实收发数据。
 *
 * 桥接模型: 每个 host 进程在 rdma_lite_create_qp 时创建一个真实 ibv_qp (登记入
 * ibverbs_stub 的 g_qp_table, qp_num 跨进程唯一), 经 RDMA_SHM 会合(rendezvous)与对端
 * QP 配对(dest_qp_num), 并驱动 QP 状态机到 RTS; post_send/post_recv/poll_cq 直接调用
 * ibv_post_send/ibv_post_recv/ibv_poll_cq, 复用 Wave1 共享内存数据面。
 *
 * 修改范围: 仅 test/st/hccp (R9 约束)。
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <pthread.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <unistd.h>
#include <signal.h>
#include "rdma_lite.h"
#include <infiniband/verbs.h>

/* ===================== 共享内存 QP 会合区 (两 host 进程交换 qp_num 配对) ===================== */
/* Wave2: 由 0x1234ABCF 改为独立 KEY 0x1234ABD1, 消除与 urma 数据面 (stub/urma.c:46
 * URMA_SHM_KEY=0x1234ABCF) 的 KEY 冲突。magic 'RLIT'/struct/会合逻辑全不变,
 * 两 host 进程经同一桩 constructor 同步 attach 新 KEY (Wave1 §6)。 */
#define RDMA_LITE_RENDEZVOUS_KEY 0x1234ABD1
#define RDMA_LITE_RENDEZVOUS_MAGIC 0x524C4954u  /* 'RLIT' */
#define RDMA_LITE_MAX_HOST 2

typedef struct {
    uint32_t magic;
    pid_t creator_pid;
    pthread_mutex_t lock;
    uint32_t count;                       /* 已登记的 QP 数 (会合索引) */
    uint32_t qp_num[RDMA_LITE_MAX_HOST];  /* 各 host 的 ibv qp_num */
} rdma_lite_rendezvous_t;

static rdma_lite_rendezvous_t *g_rendezvous = NULL;

static void rdma_lite_rendezvous_init(void)
{
    int shmid = shmget(RDMA_LITE_RENDEZVOUS_KEY, sizeof(rdma_lite_rendezvous_t), 0666);
    if (shmid >= 0) {
        rdma_lite_rendezvous_t *tmp = (rdma_lite_rendezvous_t *)shmat(shmid, NULL, 0);
        if (tmp != (rdma_lite_rendezvous_t *)-1) {
            if (tmp->magic == RDMA_LITE_RENDEZVOUS_MAGIC && tmp->creator_pid != 0 &&
                kill(tmp->creator_pid, 0) != 0) {
                shmdt(tmp);
                shmctl(shmid, IPC_RMID, NULL);
            } else {
                g_rendezvous = tmp;
                for (int spin = 0; g_rendezvous->magic != RDMA_LITE_RENDEZVOUS_MAGIC && spin < 5000; spin++) {
                    usleep(1000);
                }
                return;
            }
        }
    }

    shmid = shmget(RDMA_LITE_RENDEZVOUS_KEY, sizeof(rdma_lite_rendezvous_t), IPC_CREAT | IPC_EXCL | 0666);
    if (shmid < 0) {
        shmid = shmget(RDMA_LITE_RENDEZVOUS_KEY, sizeof(rdma_lite_rendezvous_t), 0666);
        if (shmid < 0) return;
        g_rendezvous = (rdma_lite_rendezvous_t *)shmat(shmid, NULL, 0);
        if (g_rendezvous == (rdma_lite_rendezvous_t *)-1) { g_rendezvous = NULL; return; }
        for (int spin = 0; g_rendezvous->magic != RDMA_LITE_RENDEZVOUS_MAGIC && spin < 5000; spin++) {
            usleep(1000);
        }
        return;
    }

    g_rendezvous = (rdma_lite_rendezvous_t *)shmat(shmid, NULL, 0);
    if (g_rendezvous == (rdma_lite_rendezvous_t *)-1) { g_rendezvous = NULL; return; }
    memset(g_rendezvous, 0, sizeof(*g_rendezvous));
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_setpshared(&attr, PTHREAD_PROCESS_SHARED);
    pthread_mutex_init(&g_rendezvous->lock, &attr);
    pthread_mutexattr_destroy(&attr);
    g_rendezvous->creator_pid = getpid();
    __sync_synchronize();
    g_rendezvous->magic = RDMA_LITE_RENDEZVOUS_MAGIC;
}

__attribute__((constructor)) static void rdma_lite_rendezvous_ctor(void)
{
    rdma_lite_rendezvous_init();
}

/* 返回对端 qp_num, 并把本端 qp_num 登记到会合区 (两进程各 1 QP 配对) */
static uint32_t rdma_lite_rendezvous_pair(uint32_t my_qp_num)
{
    if (g_rendezvous == NULL) return 0;
    pthread_mutex_lock(&g_rendezvous->lock);
    uint32_t idx = g_rendezvous->count++;
    if (idx >= RDMA_LITE_MAX_HOST) {
        pthread_mutex_unlock(&g_rendezvous->lock);
        return 0;
    }
    g_rendezvous->qp_num[idx] = my_qp_num;
    __sync_synchronize();
    uint32_t peer_idx = (idx == 0) ? 1 : 0;
    pthread_mutex_unlock(&g_rendezvous->lock);

    /* 等待对端登记 (有界, 避免挂起) */
    for (int spin = 0; spin < 10000; spin++) {
        uint32_t peer = g_rendezvous->qp_num[peer_idx];
        if (peer != 0) {
            return peer;
        }
        usleep(1000);
    }
    return 0;
}

/* ===================== lite 对象 → ibv 对象 侧表 ===================== */
#define RLITE_MAX_CTX 4
#define RLITE_MAX_CQ  16
#define RLITE_MAX_QP  16

typedef struct {
    struct rdma_lite_context *lite_ctx;
    struct ibv_context *ibv_ctx;
    struct ibv_pd *ibv_pd;
    int in_use;
} rlite_ctx_entry_t;

typedef struct {
    struct rdma_lite_cq *lite_cq;
    struct ibv_cq *ibv_cq;
    int in_use;
} rlite_cq_entry_t;

typedef struct {
    struct rdma_lite_qp *lite_qp;
    struct ibv_qp *ibv_qp;
    int in_use;
} rlite_qp_entry_t;

static rlite_ctx_entry_t g_ctx_tab[RLITE_MAX_CTX];
static rlite_cq_entry_t g_cq_tab[RLITE_MAX_CQ];
static rlite_qp_entry_t g_qp_tab[RLITE_MAX_QP];

static struct ibv_pd *rlite_find_pd(struct rdma_lite_context *lite_ctx)
{
    for (int i = 0; i < RLITE_MAX_CTX; i++) {
        if (g_ctx_tab[i].in_use && g_ctx_tab[i].lite_ctx == lite_ctx) {
            return g_ctx_tab[i].ibv_pd;
        }
    }
    return NULL;
}

static struct ibv_cq *rlite_find_ibv_cq(struct rdma_lite_cq *lite_cq)
{
    for (int i = 0; i < RLITE_MAX_CQ; i++) {
        if (g_cq_tab[i].in_use && g_cq_tab[i].lite_cq == lite_cq) {
            return g_cq_tab[i].ibv_cq;
        }
    }
    return NULL;
}

static struct ibv_qp *rlite_find_ibv_qp(struct rdma_lite_qp *lite_qp)
{
    for (int i = 0; i < RLITE_MAX_QP; i++) {
        if (g_qp_tab[i].in_use && g_qp_tab[i].lite_qp == lite_qp) {
            return g_qp_tab[i].ibv_qp;
        }
    }
    return NULL;
}

/* ===================== rdma_lite API 实现 (桥接 ibv) ===================== */

struct rdma_lite_context *rdma_lite_alloc_context(u8 phyId, struct dev_cap_info *cap)
{
    (void)phyId;
    (void)cap;
    int num = 0;
    struct ibv_device **dev_list = ibv_get_device_list(&num);
    if (dev_list == NULL || num <= 0) {
        if (dev_list) ibv_free_device_list(dev_list);
        return NULL;
    }
    struct ibv_context *ibv_ctx = ibv_open_device(dev_list[0]);
    ibv_free_device_list(dev_list);
    if (ibv_ctx == NULL) return NULL;

    struct ibv_pd *pd = ibv_alloc_pd(ibv_ctx);
    if (pd == NULL) { ibv_close_device(ibv_ctx); return NULL; }

    struct rdma_lite_context *lite_ctx = (struct rdma_lite_context *)calloc(1, sizeof(struct rdma_lite_context));
    if (lite_ctx == NULL) { ibv_dealloc_pd(pd); ibv_close_device(ibv_ctx); return NULL; }

    for (int i = 0; i < RLITE_MAX_CTX; i++) {
        if (!g_ctx_tab[i].in_use) {
            g_ctx_tab[i].lite_ctx = lite_ctx;
            g_ctx_tab[i].ibv_ctx = ibv_ctx;
            g_ctx_tab[i].ibv_pd = pd;
            g_ctx_tab[i].in_use = 1;
            break;
        }
    }
    return lite_ctx;
}

void rdma_lite_free_context(struct rdma_lite_context *lite_ctx)
{
    if (lite_ctx == NULL) return;
    for (int i = 0; i < RLITE_MAX_CTX; i++) {
        if (g_ctx_tab[i].in_use && g_ctx_tab[i].lite_ctx == lite_ctx) {
            if (g_ctx_tab[i].ibv_pd) ibv_dealloc_pd(g_ctx_tab[i].ibv_pd);
            if (g_ctx_tab[i].ibv_ctx) ibv_close_device(g_ctx_tab[i].ibv_ctx);
            memset(&g_ctx_tab[i], 0, sizeof(g_ctx_tab[i]));
            break;
        }
    }
    free(lite_ctx);
}

int rdma_lite_init_mem_pool(struct rdma_lite_context *lite_ctx, struct rdma_lite_mem_attr *lite_mem_attr)
{
    (void)lite_ctx;
    (void)lite_mem_attr;
    return 0;
}

int rdma_lite_deinit_mem_pool(struct rdma_lite_context *lite_ctx, u32 mem_idx)
{
    (void)lite_ctx;
    (void)mem_idx;
    return 0;
}

struct rdma_lite_cq *rdma_lite_create_cq(struct rdma_lite_context *lite_ctx,
    struct rdma_lite_cq_attr *lite_cq_attr)
{
    (void)lite_cq_attr;
    struct ibv_pd *pd = rlite_find_pd(lite_ctx);
    if (pd == NULL || pd->context == NULL) return NULL;
    struct ibv_cq *ibv_cq = ibv_create_cq(pd->context, 64, NULL, NULL, 0);
    if (ibv_cq == NULL) return NULL;

    struct rdma_lite_cq *lite_cq = (struct rdma_lite_cq *)calloc(1, sizeof(struct rdma_lite_cq));
    if (lite_cq == NULL) { ibv_destroy_cq(ibv_cq); return NULL; }
    lite_cq->ctx = lite_ctx;

    for (int i = 0; i < RLITE_MAX_CQ; i++) {
        if (!g_cq_tab[i].in_use) {
            g_cq_tab[i].lite_cq = lite_cq;
            g_cq_tab[i].ibv_cq = ibv_cq;
            g_cq_tab[i].in_use = 1;
            break;
        }
    }
    return lite_cq;
}

int rdma_lite_destroy_cq(struct rdma_lite_cq *lite_cq)
{
    if (lite_cq == NULL) return 0;
    for (int i = 0; i < RLITE_MAX_CQ; i++) {
        if (g_cq_tab[i].in_use && g_cq_tab[i].lite_cq == lite_cq) {
            if (g_cq_tab[i].ibv_cq) ibv_destroy_cq(g_cq_tab[i].ibv_cq);
            memset(&g_cq_tab[i], 0, sizeof(g_cq_tab[i]));
            break;
        }
    }
    free(lite_cq);
    return 0;
}

/* 驱动 ibv QP 状态机 RESET→INIT→RTR(dest_qp_num)→RTS */
static int rlite_bringup_qp(struct ibv_qp *qp, uint32_t dest_qp_num)
{
    struct ibv_qp_attr attr;
    int ret;

    memset(&attr, 0, sizeof(attr));
    attr.qp_state = IBV_QPS_INIT;
    attr.port_num = 1;
    attr.pkey_index = 0;
    ret = ibv_modify_qp(qp, &attr, IBV_QP_STATE | IBV_QP_PORT | IBV_QP_PKEY_INDEX);
    if (ret) return ret;

    memset(&attr, 0, sizeof(attr));
    attr.qp_state = IBV_QPS_RTR;
    attr.dest_qp_num = dest_qp_num;
    ret = ibv_modify_qp(qp, &attr, IBV_QP_STATE | IBV_QP_DEST_QPN);
    if (ret) return ret;

    memset(&attr, 0, sizeof(attr));
    attr.qp_state = IBV_QPS_RTS;
    ret = ibv_modify_qp(qp, &attr, IBV_QP_STATE);
    if (ret) return ret;

    return 0;
}

struct rdma_lite_qp *rdma_lite_create_qp(struct rdma_lite_context *lite_ctx,
    struct rdma_lite_qp_attr *lite_qp_attr)
{
    struct ibv_pd *pd = rlite_find_pd(lite_ctx);
    if (pd == NULL || lite_qp_attr == NULL) return NULL;

    struct ibv_cq *send_cq = rlite_find_ibv_cq(lite_qp_attr->send_cq);
    struct ibv_cq *recv_cq = rlite_find_ibv_cq(lite_qp_attr->recv_cq);
    if (send_cq == NULL || recv_cq == NULL) return NULL;

    struct ibv_qp_init_attr init_attr;
    memset(&init_attr, 0, sizeof(init_attr));
    init_attr.qp_context = NULL;
    init_attr.send_cq = send_cq;
    init_attr.recv_cq = recv_cq;
    init_attr.qp_type = IBV_QPT_RC;
    init_attr.cap.max_send_wr = 64;
    init_attr.cap.max_recv_wr = 64;
    init_attr.cap.max_send_sge = 16;
    init_attr.cap.max_recv_sge = 16;
    init_attr.cap.max_inline_data = 64;

    struct ibv_qp *ibv_qp = ibv_create_qp(pd, &init_attr);
    if (ibv_qp == NULL) return NULL;

    /* 会合配对: 与对端 host 的 ibv QP 交换 qp_num, 驱动到 RTS */
    uint32_t peer_qp = rdma_lite_rendezvous_pair(ibv_qp->qp_num);
    if (peer_qp == 0 || rlite_bringup_qp(ibv_qp, peer_qp) != 0) {
        ibv_destroy_qp(ibv_qp);
        return NULL;
    }

    struct rdma_lite_qp *lite_qp = (struct rdma_lite_qp *)calloc(1, sizeof(struct rdma_lite_qp));
    if (lite_qp == NULL) { ibv_destroy_qp(ibv_qp); return NULL; }
    lite_qp->ctx = lite_ctx;
    lite_qp->send_cq = lite_qp_attr->send_cq;
    lite_qp->recv_cq = lite_qp_attr->recv_cq;
    lite_qp->qp_type = lite_qp_attr->qp_type;
    lite_qp->qp_state = RDMA_LITE_QPS_RTS;
    lite_qp->qp_num = ibv_qp->qp_num;

    for (int i = 0; i < RLITE_MAX_QP; i++) {
        if (!g_qp_tab[i].in_use) {
            g_qp_tab[i].lite_qp = lite_qp;
            g_qp_tab[i].ibv_qp = ibv_qp;
            g_qp_tab[i].in_use = 1;
            break;
        }
    }
    return lite_qp;
}

int rdma_lite_destroy_qp(struct rdma_lite_qp *lite_qp)
{
    if (lite_qp == NULL) return 0;
    for (int i = 0; i < RLITE_MAX_QP; i++) {
        if (g_qp_tab[i].in_use && g_qp_tab[i].lite_qp == lite_qp) {
            if (g_qp_tab[i].ibv_qp) ibv_destroy_qp(g_qp_tab[i].ibv_qp);
            memset(&g_qp_tab[i], 0, sizeof(g_qp_tab[i]));
            break;
        }
    }
    free(lite_qp);
    return 0;
}

int rdma_lite_post_send(struct rdma_lite_qp *lite_qp, struct rdma_lite_send_wr *wr,
    struct rdma_lite_send_wr **bad_wr, struct rdma_lite_post_send_attr *attr,
    struct rdma_lite_post_send_resp *resp)
{
    (void)attr;
    if (resp) memset(resp, 0, sizeof(*resp));
    if (bad_wr) *bad_wr = NULL;
    struct ibv_qp *ibv_qp = rlite_find_ibv_qp(lite_qp);
    if (ibv_qp == NULL || wr == NULL) { if (bad_wr) *bad_wr = wr; return -EINVAL; }

    struct ibv_sge sge[16];
    struct ibv_send_wr swr;
    memset(&swr, 0, sizeof(swr));
    int nsge = wr->num_sge;
    if (nsge > 16) nsge = 16;
    for (int i = 0; i < nsge; i++) {
        sge[i].addr = wr->sg_list[i].addr;
        sge[i].length = wr->sg_list[i].length;
        sge[i].lkey = wr->sg_list[i].lkey;
    }
    swr.wr_id = wr->wr_id;
    swr.next = NULL;
    swr.sg_list = sge;
    swr.num_sge = nsge;
    swr.opcode = IBV_WR_SEND;
    swr.send_flags = (wr->send_flags & RDMA_LITE_SEND_SIGNALED) ? IBV_SEND_SIGNALED : 0;

    struct ibv_send_wr *bad = NULL;
    int ret = ibv_post_send(ibv_qp, &swr, &bad);
    if (ret) { if (bad_wr) *bad_wr = wr; return ret; }
    return 0;
}

int rdma_lite_post_recv(struct rdma_lite_qp *lite_qp, struct rdma_lite_recv_wr *wr,
    struct rdma_lite_recv_wr **bad_wr)
{
    if (bad_wr) *bad_wr = NULL;
    struct ibv_qp *ibv_qp = rlite_find_ibv_qp(lite_qp);
    if (ibv_qp == NULL || wr == NULL) { if (bad_wr) *bad_wr = wr; return -EINVAL; }

    struct ibv_sge sge[16];
    struct ibv_recv_wr rwr;
    memset(&rwr, 0, sizeof(rwr));
    int nsge = wr->num_sge;
    if (nsge > 16) nsge = 16;
    for (int i = 0; i < nsge; i++) {
        sge[i].addr = wr->sg_list[i].addr;
        sge[i].length = wr->sg_list[i].length;
        sge[i].lkey = wr->sg_list[i].lkey;
    }
    rwr.wr_id = wr->wr_id;
    rwr.next = NULL;
    rwr.sg_list = sge;
    rwr.num_sge = nsge;

    struct ibv_recv_wr *bad = NULL;
    int ret = ibv_post_recv(ibv_qp, &rwr, &bad);
    if (ret) { if (bad_wr) *bad_wr = wr; return ret; }
    return 0;
}

/* ibv_wc → rdma_lite_wc_v2 转换 (opcode/status 枚举值已对齐: SEND=0, RECV=128, SUCCESS=0) */
static void rlite_translate_wc(const struct ibv_wc *ibv_wc, struct rdma_lite_wc_v2 *lite_wc)
{
    memset(lite_wc, 0, sizeof(*lite_wc));
    lite_wc->wc.wr_id = ibv_wc->wr_id;
    lite_wc->wc.status = (enum rdma_lite_wc_status)ibv_wc->status;
    lite_wc->wc.opcode = (enum rdma_lite_wc_opcode)ibv_wc->opcode;
    lite_wc->wc.vendor_err = ibv_wc->vendor_err;
    lite_wc->wc.byte_len = ibv_wc->byte_len;
    lite_wc->wc.qp_num = ibv_wc->qp_num;
    lite_wc->wc.wc_flags = 0;
}

int rdma_lite_poll_cq(struct rdma_lite_cq *lite_cq, int num_entries, struct rdma_lite_wc *lite_wc)
{
    (void)lite_cq;
    (void)num_entries;
    (void)lite_wc;
    return 0;  /* ST 用 v2 接口 */
}

int rdma_lite_poll_cq_v2(struct rdma_lite_cq *lite_cq, int num_entries, struct rdma_lite_wc_v2 *lite_wc)
{
    struct ibv_cq *ibv_cq = rlite_find_ibv_cq(lite_cq);
    if (ibv_cq == NULL || lite_wc == NULL || num_entries <= 0) return 0;

    struct ibv_wc ibv_wc[16];
    int n = (num_entries > 16) ? 16 : num_entries;
    int got = ibv_poll_cq(ibv_cq, n, ibv_wc);
    if (got <= 0) return 0;
    for (int i = 0; i < got; i++) {
        rlite_translate_wc(&ibv_wc[i], &lite_wc[i]);
    }
    return got;
}

int rdma_lite_set_qp_sl(struct rdma_lite_qp *lite_qp, int sl)
{
    (void)lite_qp;
    (void)sl;
    return 0;
}

int rdma_lite_clean_qp(struct rdma_lite_qp *lite_qp)
{
    (void)lite_qp;
    return 0;
}

int rdma_lite_restore_snapshot(struct rdma_lite_context *lite_ctx)
{
    (void)lite_ctx;
    return 0;
}

unsigned int rdma_lite_get_api_version(void)
{
    return 1;
}
