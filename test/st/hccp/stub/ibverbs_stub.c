/* Wave2 host-RoCE (seg_host_path 阶段3.5 增量2): host 变体 post_send WRITE/READ 走
 * process_vm_writev/readv (HOST 进程经 LD_LIBRARY_PATH=host:common 命中 host/libibverbs.so);
 * device 变体保持 memcpy/pool 不变 (零回归)。IBV_STUB_HOST 宏由 CMake
 * create_ibverbs_library(host) 注入, 仅分叉 post_send 的 WRITE/READ 数据搬运。 */
#define _GNU_SOURCE             /* process_vm_writev/readv, PR_SET_PTRACER_ANY */

#include <ccan/list.h>
#include <infiniband/driver.h>
#include <infiniband/verbs.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <pthread.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/types.h>
#include <signal.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <sys/eventfd.h>
#include <sys/uio.h>            /* process_vm_writev/readv, struct iovec */
#include <sys/prctl.h>          /* prctl PR_SET_PTRACER (yama ptrace_scope=1) */

#include "hccp_shm_infra.h"   /* Wave2: 数据面 API (hccp_shm_open/pkt_enqueue/dequeue/alloc_unique_id) */

#define IBV_DEV_NUM_MAX (1)

/* ===================== Wave2 host 变体: peer pid 自发现 + process_vm ===================== */
/* (b) peer pid 来源 —— 适配 need 机制 A。need 原拟 hccp_bind_peer_pid 绑 ibverbs g_qp_table,
 * 但 hccp_test.bin 不 link libibverbs(-Wl,--no-undefined + 运行期 dlopen), 桩内绑定 helper 对
 * 测试不可调用。改用 self-scan: ibverbs host 变体 attach 与 libascend_hal 同段的 h2d_info
 * (SHM_KEY 0x1234ABCD, 同段非新建, IV-2), 扫 hostPid==getpid() 定位本端 phyId, 取另一非 0
 * hostPid 为 peer_pid (2-host 用例 {1,5})。h2d_info[phyId].hostPid 由测试框架
 * InitHalStubForHost→setHostPid(getpid(),phyId) 填入。达成 need 同效: peer_pid=h2d_info[peer].hostPid。
 * 无新 shm 段/无结构改/无竞态(fork+execve 后每进程 h2d_info 独立 attach 同段)。 */
/* KEY 去重 (Wave2 h2d_info 统一项②): 原硬编码 0x1234ABCD 与 ascend_hal_stub.h:6 SHM_KEY /
 * hccp_shm_infra.h:47 HCCP_SHM_KEY_H2D 三处重复, 现统一引用 hccp_shm_infra.h:47 单一定义
 * HCCP_SHM_KEY_H2D (本文件已 include hccp_shm_infra.h:25), 同段 attach 语义不变。 */
#define IBV_H2D_MAX_DEV   64                     /* 须与 ascend_hal_stub.h MAX_DEV_ID 一致 */
#define IBV_HOST_OS_MAX   4                       /* 须与 ascend_hal_stub.h HOST_OS_MAX 一致 (★host_id_ip 2D 维度) */
/* struct 去重 fallback (Wave2 项②): 直接 #include "ascend_hal_stub.h" 复用 h2d_info_t(:54) 经实测
 * 不可行 —— 该头内 struct hdc_msg_head 成员 `struct drvHdcMsg msg;` 依赖 ascend_hal.h 的完整类型
 * 定义 (ascend_hal_common.c:25 先 include ascend_hal.h 再 :26 include 本桩头), 而 ibverbs_stub.c
 * 为独立 ibverbs 桩不引 hal 头, 缺 drvHdcMsg → incomplete type 编译失败 (probe 实测)。
 * 故保留本 ibv_h2d_info_t, 布局与 h2d_info_t(ascend_hal_stub.h:54-62) 逐字段等价 (7×4B=28B:
 * hostPid/devPid/hostLogicId/devLogicId/hostPhyId/devPhyId/deviceReady), 真正去重待 #16/后续统一。
 * ★dev_ready_barrier (R7 修正): 同步加 deviceReady(24B→28B), 与 h2d_info_t 步长一致。
 *   原决策(保持 24B)依据"ibv 仅读 hostPid@offset0"被代码证伪 —— ibv_host_get_peer_pid(:88)
 *   遍历全 64 槽 h2d[i].hostPid(步长=sizeof(ibv_h2d_info_t)); C1 使 h2d_info_t 条目 24→28B 后,
 *   24B 步长对 i≥1 错位 → 读到错误字段当 hostPid → peer_pid 错(实测=2=kthreadd) → process_vm EPERM
 *   → host-RoCE 128100 回归(a2 代码评审 🔴-1 实跑坐实)。同步 28B 恢复步长对齐修复。
 *   并给 ibv attach shmget(:75) 加 stale-EINVAL 容错(Wave1 §4 已警告): 28B 请求遇旧 24B 段 →
 *   EINVAL → h2d=NULL → peer_pid=0 → 仍 128100; 容错自愈后 attach 成功。 */
typedef struct {
    pid_t hostPid;
    pid_t devPid;
    unsigned int hostLogicId;
    unsigned int devLogicId;
    unsigned int hostPhyId;
    unsigned int devPhyId;
    volatile unsigned int deviceReady;           /* ★dev_ready_barrier: 同步 28B 对齐 h2d_info_t 步长 (ibv self-scan 遍历全槽) */
} ibv_h2d_info_t;                                /* 布局须与 ascend_hal_stub.h:54 h2d_info_t 等价 (28B) */

/* (d) ptrace: yama ptrace_scope=1, 兄弟 HOST 进程 process_vm_{read,write}v 默认 EPERM。
 * PR_SET_PTRACER_ANY 允许任意进程 process_vm 本进程。fork 不继承/execve 保留
 * (记忆 yama-prset-ptracer) → 每进程 ctor 各设。device 变体同设无害。 */
static void ibv_stub_set_ptracer_any(void)
{
    (void)prctl(PR_SET_PTRACER, PR_SET_PTRACER_ANY, 0, 0, 0);
}

#ifdef IBV_STUB_HOST
/* 返回 peer host 进程 pid (self-scan h2d_info)。失败返回 0。 */
static pid_t ibv_host_get_peer_pid(void)
{
    static ibv_h2d_info_t (*h2d)[IBV_H2D_MAX_DEV] = NULL;
    static int attached = 0;
    if (!attached) {
        int shmid = shmget(HCCP_SHM_KEY_H2D, sizeof(ibv_h2d_info_t) * IBV_H2D_MAX_DEV * IBV_HOST_OS_MAX, 0666 | IPC_CREAT);
        if (shmid == -1 && errno == EINVAL) {
            /* ★host_id_ip stale-size 容错: ibv 段 1792→7168 后, 若存前序崩溃残留的旧 1792(或 1536)
             * 段, shmget(KEY, 7168, IPC_CREAT) 因已存在段<请求 → EINVAL → h2d=NULL → peer_pid=0
             * → host-RoCE 128100。探测旧段(size=0 且无 IPC_CREAT, 纯探测不创建) → IPC_RMID 删陈旧段
             * → 重试。镜像 ascend_hal_common.c ShmInitHostPid/GetH2dInfo 同款容错。 */
            int stale = shmget(HCCP_SHM_KEY_H2D, 0, 0666);
            if (stale != -1) {
                shmctl(stale, IPC_RMID, NULL);
            }
            shmid = shmget(HCCP_SHM_KEY_H2D, sizeof(ibv_h2d_info_t) * IBV_H2D_MAX_DEV * IBV_HOST_OS_MAX, 0666 | IPC_CREAT);
        }
        if (shmid != -1) {
            void *p = shmat(shmid, NULL, 0);
            if (p != (void *)-1) {
                h2d = (ibv_h2d_info_t (*)[IBV_H2D_MAX_DEV])p;
            }
        }
        attached = 1;   /* 仅尝试一次, 失败保持 h2d=NULL (peer_pid=0 → process_vm 不执行) */
    }
    if (h2d == NULL) {
        return 0;
    }
    pid_t me = getpid();
    /* ★host_id_ip: self-scan host_id=0 切片 (h2d[0][i]), 步长仍 28B (ibv_h2d_info_t 不变)。 */
    for (int i = 0; i < IBV_H2D_MAX_DEV; i++) {
        if (h2d[0][i].hostPid == me || h2d[0][i].hostPid == 0) {
            continue;
        }
        /* task#16 stale-segment 鲁棒性: 前序崩溃残留的陈旧 H2D 段 (ipcs 见 nattch 0 段) 含死
         * hostPid 条目。self-scan 若命中死 pid 直接返回, process_vm_writev/readv 对死进程失败
         * → host-RoCE 用例偶发 ret=128100 completeNum=0。kill(pid,0) 校验存活, ESRCH(死) 跳过
         * 取下一个非 0 hostPid。Option 2 (SetUp purge creator 存活) 已由现有 purge_stale 覆盖
         * (hccp_shm_infra.c:323 kill(shm_cpid,0) ESRCH 删段), 但构造期(ascend_hal_common.c:57
         * ShmInitHostPid)先以 IPC_CREAT attach 陈旧段、IPC_RMID 延后释放, 段内死 pid 条目仍可
         * 被本 self-scan 读到 → 此处为有效兜底层。EPERM(进程在但无权限)视作存活不跳过。 */
        if (kill(h2d[0][i].hostPid, 0) != 0 && errno == ESRCH) {
            continue;   /* 死 pid 跳过取下一个存活 hostPid */
        }
        return h2d[0][i].hostPid;   /* 另一存活 host 进程的 pid (2-host 用例) */
    }
    return 0;
}

/* process_vm 全量搬运 (短读短写重试, 不静默截断)。
 *   is_write=1 → process_vm_writev (本端 local → 对端 remote)
 *   is_write=0 → process_vm_readv  (对端 remote → 本端 local)
 * 返回搬运字节数; 失败(EFAULT/EPERM/ESRCH/无进展)返回 -1。 */
static ssize_t ibv_pvm_xfer(int is_write, pid_t peer_pid,
                            void *local_addr, void *remote_addr, size_t len)
{
    size_t done = 0;
    while (done < len) {
        struct iovec l = { .iov_base = (char *)local_addr + done, .iov_len = len - done };
        struct iovec r = { .iov_base = (char *)remote_addr + done, .iov_len = len - done };
        ssize_t n = is_write ? process_vm_writev(peer_pid, &l, 1, &r, 1, 0)
                             : process_vm_readv(peer_pid, &l, 1, &r, 1, 0);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;   /* EFAULT/EPERM/ESRCH 等, 不静默 */
        }
        if (n == 0) {
            return -1;   /* 无进展, 防死循环 */
        }
        done += (size_t)n;
    }
    return (ssize_t)done;
}
#endif /* IBV_STUB_HOST */

/* ===================================================================== */
/* 共享内存 RDMA 数据面 (软件模拟两个 device 进程间的"线上"数据搬运)        */
/* 复用 shmget/shmat 机制, 独立 SHM 段, 不影响 ascend_hal_common.c 的 h2d_info */
/* ===================================================================== */
#define RDMA_SHM_KEY      0x1234ABCE          /* 区别于 h2d_info 的 SHM_KEY */
#define RDMA_SHM_MAGIC    0x52444D41u         /* 'RDMA' */
#define RDMA_RING_SLOTS   64                  /* 共享环形槽位数 */
#define RDMA_MAX_MSG      (64 * 1024)         /* 单次 send 最大搬运长度 */
#define RDMA_MAX_CQE      1024                /* 每个 CQ 完成队列容量 */
#define RDMA_MAX_RECV_WR  64                  /* 每个 QP 本地 recv WR 队列容量 */
#define RDMA_MAX_SGE      16                  /* 单个 WR 最大 SGE 数 */
#define MAX_CQS           256                 /* 打桩支持的最大 CQ 数量 */

/* 本地记录的 recv WR (sg_list 缓冲地址/长度, 跨进程不可直接解引用, 由本进程拷贝) */
typedef struct {
    uint64_t wr_id;
    int num_sge;
    struct ibv_sge sge[RDMA_MAX_SGE];
} rdma_recv_wr_t;

struct _compat_ibv_port_attr {
	enum ibv_port_state state;
	enum ibv_mtu max_mtu;
	enum ibv_mtu active_mtu;
	int gid_tbl_len;
	uint32_t port_cap_flags;
	uint32_t max_msg_sz;
	uint32_t bad_pkey_cntr;
	uint32_t qkey_viol_cntr;
	uint16_t pkey_tbl_len;
	uint16_t lid;
	uint16_t sm_lid;
	uint8_t lmc;
	uint8_t max_vl_num;
	uint8_t sm_sl;
	uint8_t subnet_timeout;
	uint8_t init_type_reply;
	uint8_t active_width;
	uint8_t active_speed;
	uint8_t phys_state;
	uint8_t link_layer;
	uint8_t flags;
};

static struct ibv_context_ops g_ibv_context_ops;

#define MAX_QPS 128 // 打桩支持的最大QP数量

// ===================== 全局状态表：跟踪每个标准ibv_qp的状态 =====================
typedef struct {
    struct ibv_qp *qp;          // 指向标准ibv_qp（唯一标识）
    int in_use;                  // 是否被使用
    // QP完整状态与属性
    enum ibv_qp_state qp_state;
    enum ibv_qp_state cur_qp_state;
    uint8_t port_num;
    uint16_t pkey_index;
    uint32_t qkey;
    uint32_t rq_psn;
    uint32_t sq_psn;
    uint32_t dest_qp_num;
    enum ibv_mtu path_mtu;
    uint8_t min_rnr_timer;
    uint8_t timeout;
    uint8_t retry_cnt;
    uint8_t rnr_retry;
    uint8_t max_rd_atomic;
    uint8_t max_dest_rd_atomic;
    struct ibv_qp_cap cap;
    struct ibv_qp_init_attr init_attr;
    /* 本地 recv WR 队列 (FIFO): post_recv 入队, 收到数据后按序匹配出队 */
    rdma_recv_wr_t recv_q[RDMA_MAX_RECV_WR];
    int recv_head;
    int recv_tail;
    int recv_count;
} qp_state_entry_t;

static qp_state_entry_t g_qp_table[MAX_QPS] = {0};

// ===================== 辅助函数：通过ibv_qp指针查找状态表 =====================
static qp_state_entry_t* find_qp_state(struct ibv_qp *qp)
{
    for (int i = 0; i < MAX_QPS; i++) {
        if (g_qp_table[i].in_use && g_qp_table[i].qp == qp) {
            return &g_qp_table[i];
        }
    }
    return NULL;
}

#define MAX_MRS 128

// ===================== 全局状态表：跟踪标准ibv_mr的属性 =====================
typedef struct {
    struct ibv_mr ibv_mr;
    int in_use;
    // 保存MR的完整属性
    struct ibv_pd *pd;
    void *addr;
    size_t length;
    int access;
    uint32_t lkey;
    uint32_t rkey;
} mr_t;

static mr_t g_mr_table[MAX_MRS] = {0};

// ===================== 辅助函数：查找mock MR =====================
static mr_t* find_mock_mr(struct ibv_mr *mr)
{
    for (int i = 0; i < MAX_MRS; i++) {
        if (g_mr_table[i].in_use && &g_mr_table[i].ibv_mr == mr) {
            return &g_mr_table[i];
        }
    }
    return NULL;
}

#define MAX_MOCK_MWS 128

// ===================== 全局状态表：跟踪标准ibv_mw的状态 =====================
typedef struct {
    struct ibv_mw *mw;          // 指向标准ibv_mw（唯一标识）
    int in_use;                  // 是否被使用
    int is_bound;                // 是否已绑定
    // 绑定信息
    struct ibv_qp *qp;           // 绑定到的QP
    void *addr;                  // 绑定的地址
    size_t length;               // 绑定的长度
    int access;                  // 绑定的访问权限
    uint32_t rkey;               // 当前rkey
} mw_state_entry_t;

static mw_state_entry_t g_mw_table[MAX_MOCK_MWS] = {0};

static mw_state_entry_t* find_mw_state(struct ibv_mw *mw)
{
    for (int i = 0; i < MAX_MOCK_MWS; i++) {
        if (g_mw_table[i].in_use && g_mw_table[i].mw == mw) {
            return &g_mw_table[i];
        }
    }
    return NULL;
}

/* ===================== MR lkey 唯一化计数器 ===================== */
static uint32_t g_next_lkey = 1;   /* 进程内自增, 保证 post_send 可按 lkey 唯一定位源 MR */

static mr_t* find_mr_by_lkey(uint32_t lkey)
{
    for (int i = 0; i < MAX_MRS; i++) {
        if (g_mr_table[i].in_use && g_mr_table[i].lkey == lkey) {
            return &g_mr_table[i];
        }
    }
    return NULL;
}

/* ===================== CQ 完成队列状态表 ===================== */
typedef struct {
    struct ibv_cq *cq;
    int in_use;
    struct ibv_wc wcq[RDMA_MAX_CQE];   /* 已完成 WC 环形队列 */
    int head;
    int tail;
    int count;
} cq_state_t;

static cq_state_t g_cq_table[MAX_CQS] = {0};

static cq_state_t* find_cq_state(struct ibv_cq *cq)
{
    for (int i = 0; i < MAX_CQS; i++) {
        if (g_cq_table[i].in_use && g_cq_table[i].cq == cq) {
            return &g_cq_table[i];
        }
    }
    return NULL;
}

static void cq_register(struct ibv_cq *cq)
{
    if (cq == NULL) return;
    if (find_cq_state(cq) != NULL) return;   /* 已注册 */
    for (int i = 0; i < MAX_CQS; i++) {
        if (!g_cq_table[i].in_use) {
            memset(&g_cq_table[i], 0, sizeof(g_cq_table[i]));
            g_cq_table[i].in_use = 1;
            g_cq_table[i].cq = cq;
            return;
        }
    }
}

static void cq_unregister(struct ibv_cq *cq)
{
    cq_state_t *cqs = find_cq_state(cq);
    if (cqs != NULL) {
        memset(cqs, 0, sizeof(*cqs));
    }
}

static void cq_push(struct ibv_cq *cq, const struct ibv_wc *wc)
{
    cq_state_t *cqs = find_cq_state(cq);
    if (cqs == NULL || wc == NULL) return;
    if (cqs->count >= RDMA_MAX_CQE) return;   /* 队列满, 丢弃 (模拟 CQ overflow) */
    cqs->wcq[cqs->tail] = *wc;
    cqs->tail = (cqs->tail + 1) % RDMA_MAX_CQE;
    cqs->count++;
}

/* ===================== 共享内存 RDMA 数据面 ===================== */
/* 槽位结构上提至 hccp_shm_infra.h 的 hccp_pkt_slot_t (两桩字节等价, Wave1 §1.1.1)。
 * rdma_shm_t.slots 复用 hccp_pkt_slot_t (rdma 的 dst_qp_num/src_qp_num 映射到 dst_id/
 * src_id, 同型同偏移, sizeof 不变 → stale/size 检测不变, R3/R6)。 */
typedef struct {
    uint32_t magic;                 /* RDMA_SHM_MAGIC: 标记初始化完成 */
    pid_t creator_pid;              /* 创建者 PID, 用于跨运行检测陈旧段 */
    pthread_mutex_t lock;           /* PTHREAD_PROCESS_SHARED 跨进程锁 */
    uint64_t next_seq;              /* 全局递增入队序号 */
    uint32_t next_qp_num;           /* 全局递增 QP 号(跨进程唯一, 供 RDMA_SHM 按 dst_qp_num 路由) */
    hccp_pkt_slot_t slots[RDMA_RING_SLOTS];
} rdma_shm_t;

static rdma_shm_t *g_rdma_shm = NULL;

/* 建段/attach/stale 抢占上提至 hccp_shm_open (逐行等价, Wave1 §1.2.1)。creator 初始化
 * 只动公共前缀(magic/creator_pid/lock/next_seq/next_qp_num), 由 hccp_shm_open 内部完成,
 * 桩侧无残余逻辑。constructor 建段时机不变(不删 constructor)。 */
__attribute__((constructor)) static void rdma_shm_ctor(void)
{
    ibv_stub_set_ptracer_any();   /* (d) Wave2: 每进程 ctor 设 PR_SET_PTRACER_ANY, 兄弟 HOST process_vm 免 EPERM */
    g_rdma_shm = (rdma_shm_t *)hccp_shm_open(RDMA_SHM_KEY, sizeof(rdma_shm_t), RDMA_SHM_MAGIC);
}

/* 唯一 QP 号分配 / 环形入出队上提至 hccp_shm_infra (逐行等价, Wave1 §1.2.2-1.2.4)。
 * 桩保留 g_rdma_shm==NULL 守卫与回退语义, 守卫后调 infra (见各调用点)。 */

/* 将本 QP 已到达的待投递数据匹配到已 post 的 recv WR, 产生 RECV 完成事件 */
static void rdma_drain_recv(qp_state_entry_t *entry)
{
    if (entry == NULL || entry->qp == NULL) return;
    uint32_t my_qpn = entry->qp->qp_num;
    struct ibv_cq *recv_cq = entry->qp->recv_cq;

    /* 内部出队改调 hccp_pkt_dequeue(替代 rdma_pkt_dequeue, 逐行等价, Wave1 §1.2.3/Y2);
     * drain 主体(sg_list 散拷 + ibv_wc 填充)保留为协议适配层。 */
    hccp_pkt_slot_t pkt;
    while (entry->recv_count > 0 && g_rdma_shm != NULL &&
           hccp_pkt_dequeue(&g_rdma_shm->lock, g_rdma_shm->slots, RDMA_RING_SLOTS,
                            my_qpn, &pkt)) {
        rdma_recv_wr_t *r = &entry->recv_q[entry->recv_head];
        /* 将数据按 sg_list 顺序分散拷入本进程的 recv 缓冲 (本进程内指针可直接写) */
        uint32_t off = 0;
        for (int i = 0; i < r->num_sge && off < pkt.byte_len; i++) {
            uint32_t copy = r->sge[i].length;
            if (copy > pkt.byte_len - off) copy = pkt.byte_len - off;
            if (copy > 0) {
                memcpy((void *)(uintptr_t)r->sge[i].addr, pkt.data + off, copy);
            }
            off += copy;
        }
        /* 对端 recv CQ 产生 IBV_WC_RECV 完成, byte_len = 实际长度 */
        struct ibv_wc wc;
        memset(&wc, 0, sizeof(wc));
        wc.wr_id = r->wr_id;
        wc.status = IBV_WC_SUCCESS;
        wc.opcode = IBV_WC_RECV;
        wc.byte_len = pkt.byte_len;
        wc.qp_num = my_qpn;
        cq_push(recv_cq, &wc);

        entry->recv_head = (entry->recv_head + 1) % RDMA_MAX_RECV_WR;
        entry->recv_count--;
    }
}


static int query_device(struct ibv_context *context,
			     struct ibv_device_attr *device_attr)
{
    // 1. 空指针校验（防止上层传错）
    if (!context || !device_attr) {
        return -1; // 打桩可选返回失败，通常返回0即可
    }

    // 2. 清零结构体（避免未定义内存）
    memset(device_attr, 0, sizeof(struct ibv_device_attr));

    // 3. 填充真实、合理的设备属性（模拟通用 RDMA 网卡）
    // --------------------------
    // 核心标识信息
    // --------------------------
    device_attr->vendor_id = 0x19e5;        // 模拟华为（HUAWEI）厂商ID
    device_attr->vendor_part_id = 0x0001;   // 模拟设备型号
    device_attr->hw_ver = 0x10;              // 硬件版本
    strncpy(device_attr->fw_ver, "24.04.0000", sizeof(device_attr->fw_ver)); // 固件版本

    // --------------------------
    // GUID 信息（全球唯一标识）
    // --------------------------
    device_attr->node_guid = 0x1122334455667788;    // 节点 GUID
    device_attr->sys_image_guid = 0x1122334455667788; // 系统镜像 GUID

    // --------------------------
    // 内存管理能力
    // --------------------------
    device_attr->max_mr_size = 0xffffffffffffffff; // 最大 MR 大小（64位全1，无限制）
    device_attr->page_size_cap = 0xfffff000;       // 支持的页面大小（4k/2M/1G等）
    device_attr->local_ca_ack_delay = 16;           // 本地 CA 确认延迟

    // --------------------------
    // QP 能力
    // --------------------------
    device_attr->max_qp = 16384;                    // 最大 QP 数量
    device_attr->max_qp_wr = 16384;                 // 每个 QP 最大工作请求数
    device_attr->max_sge = 32;                       // 最大 SGE（分散/聚集元素）数量
    device_attr->max_sge_rd = 32;                    // RDMA READ 最大 SGE 数量
    device_attr->max_cq = 8192;                      // 最大 CQ 数量
    device_attr->max_cqe = 16384;                    // 每个 CQ 最大完成队列元素数
    device_attr->max_mr = 16384;                     // 最大 MR 数量
    device_attr->max_pd = 8192;                      // 最大 PD 数量
    device_attr->max_ah = 8192;                      // 最大 AH 数量

    // --------------------------
    // 原子操作与多播能力
    // --------------------------
    device_attr->max_mcast_grp = 4096;               // 最大多播组数量
    device_attr->max_mcast_qp_attach = 16384;        // 每个多播组最大 QP 附着数
    device_attr->max_total_mcast_qp_attach = 16384;  // 总多播 QP 附着数

    // --------------------------
    // 端口与其他能力
    // --------------------------
    device_attr->phys_port_cnt = 1;                   // 物理端口数量
    device_attr->max_pkeys = 128;                     // 最大 PKey 数量
    device_attr->max_srq = 8192;                      // 最大 SRQ 数量
    device_attr->max_srq_wr = 16384;                  // 每个 SRQ 最大工作请求数
    device_attr->max_srq_sge = 32;                    // SRQ 最大 SGE 数量

    // 4. 返回成功
    return 0;
}

static int query_port(struct ibv_context *context,
			   uint8_t port_num,
			   struct _compat_ibv_port_attr *port_attr)
{
    if (!context || !port_attr || port_num == 0) {
        errno = EINVAL;
        return -1;
    }

    memset(port_attr, 0, sizeof(*port_attr));

    port_attr->state           = IBV_PORT_ACTIVE;          // 端口逻辑状态：已激活
    port_attr->max_mtu         = IBV_MTU_4096;             // 硬件支持最大MTU
    port_attr->active_mtu      = IBV_MTU_2048;             // 当前生效MTU
    port_attr->gid_tbl_len     = 128;                      // GID表长度（默认128）
    port_attr->port_cap_flags  = IBV_PORT_IP_BASED_GIDS;    // 端口能力标志
    port_attr->max_msg_sz      = 1073741824U;              // 最大消息大小(1GB)
    port_attr->bad_pkey_cntr   = 0;                        // 错误分区键计数器
    port_attr->qkey_viol_cntr  = 0;                        // QKey违规计数器
    port_attr->pkey_tbl_len    = 128;                      // 分区键表长度
    port_attr->lid             = 0x0001;                   // 本地标识符
    port_attr->sm_lid          = 0x0001;                   // 子网管理器LID
    port_attr->lmc             = 0;                        // 链路掩码计数
    port_attr->max_vl_num      = 1;                        // 最大虚拟通道数
    port_attr->sm_sl           = 0;                        // 子网管理器服务级别
    port_attr->subnet_timeout  = 0;                        // 子网超时参数
    port_attr->init_type_reply = 0;                        // 初始化类型响应
    port_attr->active_width    = 4;                        // 链路宽度：4x
    port_attr->active_speed    = 1;                        // 链路速率：100Gbps
    port_attr->phys_state      = 5;                        // 物理状态：已链接
    port_attr->link_layer      = IBV_LINK_LAYER_ETHERNET;   // 链路层：以太网
    port_attr->flags           = 0;                        // 扩展标志


    return 0;
}

static void *alloc_pd(struct ibv_context *context)
{
    if (!context) {
        errno = EINVAL;
        return NULL;
    }

    struct ibv_pd *pd = (struct ibv_pd *)malloc(sizeof(struct ibv_pd));
    if (!pd) {
        errno = ENOMEM;
        return NULL;
    }
    pd->context = context;
    return pd;
}

static int dealloc_pd(struct ibv_pd *pd)
{
    free(pd);
    return 0;
}

static struct ibv_mr *reg_mr(struct ibv_pd *pd, void *addr,
				  size_t length, int access)
{
    mr_t *mock_mr = NULL;
    for (int i = 0; i < MAX_MRS; i++) {
        if (!g_mr_table[i].in_use) {
            mock_mr = &g_mr_table[i];
            break;
        }
    }
    if (!mock_mr) return NULL;

    /* ★ reg_mr 用调用方 addr 做 mock (pre-seg_direct_rw 语义, 零回归)。
     *   历史教训: seg_direct_rw Wave2 曾把 reg_mr 改成无条件 hccp_shm_alloc 取固定 VA 池缓冲并
     * 忽略调用方 addr, 但 ibv_reg_mr 是通用入口, 会被真实驱动 rdev-init 代码 RsDrvRegNotifyMr
     * (rs_drv_rdma.c) 复用注册「内部 1MB notify MR」(堆地址, 控制面, 非块①数据面 buffer)。该路径
     * 在 ibverbs 桩进程内池未初始化 → hccp_shm_alloc 返回 NULL → reg_mr 返回 NULL → ibv_reg_mr
     * errno[22] → rdev init ret[-13] → d2dRdmaSendRecv FAIL。故 reg_mr 不可无条件池化。
     *   块① 数据面 buffer 约束 (API 层锁死) 只在 URMA 侧 hccp_seg_register 强制 (UB WRITE/READ
     * 用例覆盖); ibverbs 侧无 WRITE/READ 用例 (d2dRdmaSendRecv 走 SEND/RECV + RaSocket), post_send
     * 的 RDMA_WRITE/READ 分叉为骨架 (架构师标注: 待补 import_mr), 不依赖 reg_mr 池化。 */
    memset(mock_mr, 0, sizeof(*mock_mr));
    mock_mr->in_use = 1;
    mock_mr->pd = pd;
    mock_mr->addr = addr;
    mock_mr->length = length;
    mock_mr->access = access;
    /* MR lkey 唯一化: 自增计数器, 使 post_send 能按 lkey 唯一定位源缓冲 */
    mock_mr->lkey = g_next_lkey++;
    mock_mr->rkey = mock_mr->lkey;

    // 同步到标准ibv_mr
    mock_mr->ibv_mr.pd = pd;
    mock_mr->ibv_mr.addr = addr;
    mock_mr->ibv_mr.length = length;
    mock_mr->ibv_mr.lkey = mock_mr->lkey;
    mock_mr->ibv_mr.rkey = mock_mr->rkey;

    return &mock_mr->ibv_mr;
}

static int rereg_mr(struct ibv_mr *mr, int flags, void *addr,
			 size_t length, int access,
			 struct ibv_pd *pd)
{
    if (!mr) return -1;
    mr_t *mock_mr = find_mock_mr(mr);
    if (!mock_mr) return -1;

    // --------------------------
    // 严格按你给出的3个枚举值处理
    // --------------------------
    // 1. IBV_REREG_MR_CHANGE_TRANSLATION：改变地址翻译（addr/length）
    if (flags & IBV_REREG_MR_CHANGE_TRANSLATION) {
        mock_mr->addr = addr;
        mock_mr->length = length;
        mock_mr->ibv_mr.addr = addr;
        mock_mr->ibv_mr.length = length;
    }

    // 2. IBV_REREG_MR_CHANGE_PD：改变PD
    if (flags & IBV_REREG_MR_CHANGE_PD) {
        mock_mr->pd = pd;
        mock_mr->ibv_mr.pd = pd;
    }

    // 3. IBV_REREG_MR_CHANGE_ACCESS：改变访问权限
    if (flags & IBV_REREG_MR_CHANGE_ACCESS) {
        mock_mr->access = access;
        // 可选：模拟重新生成lkey/rkey
        // mock_mr->lkey = 0xabcdef01;
        // mock_mr->rkey = 0x10fedcba;
        // mock_mr->ibv_mr.lkey = mock_mr->lkey;
        // mock_mr->ibv_mr.rkey = mock_mr->rkey;
    }

    return 0;
}

static int dereg_mr(struct ibv_mr *mr)
{
    if (!mr) return 0;
    mr_t *mock_mr = find_mock_mr(mr);
    if (!mock_mr) return -1;

    memset(mock_mr, 0, sizeof(*mock_mr));
    return 0;
}

static struct ibv_mw *alloc_mw(struct ibv_pd *pd, enum ibv_mw_type type)
{
    // 1. 找空的状态表项
    mw_state_entry_t *entry = NULL;
    for (int i = 0; i < MAX_MOCK_MWS; i++) {
        if (!g_mw_table[i].in_use) {
            entry = &g_mw_table[i];
            break;
        }
    }
    if (!entry) return NULL;

    // 2. 动态分配标准ibv_mw
    struct ibv_mw *mw = calloc(1, sizeof(struct ibv_mw));
    if (!mw) return NULL;

    // 3. 初始化状态表
    memset(entry, 0, sizeof(*entry));
    entry->mw = mw;
    entry->in_use = 1;
    entry->is_bound = 0; // 初始未绑定
    entry->rkey = 0x12345678;

    // 4. 填充标准ibv_mw
    mw->pd = pd;
    mw->type = type;
    mw->rkey = entry->rkey;

    return mw;
}

static int bind_mw(struct ibv_qp *qp, struct ibv_mw *mw,
			 struct ibv_mw_bind *mw_bind)
{
    if (!mw || !mw_bind) return -1;
    mw_state_entry_t *entry = find_mw_state(mw);
    if (!entry) return -1;

    // 更新绑定状态
    entry->is_bound = 1;
    entry->qp = qp;
    entry->addr = (void *)mw_bind->bind_info.addr;
    entry->length = mw_bind->bind_info.length;
    entry->access = mw_bind->bind_info.mw_access_flags;

    // 可选：模拟重新生成rkey
    // entry->rkey = 0xabcdef01;
    // mw->rkey = entry->rkey;

    return 0;
}

static int dealloc_mw(struct ibv_mw *mw)
{
    if (!mw) return 0;
    mw_state_entry_t *entry = find_mw_state(mw);
    if (!entry) return -1;

    // 释放标准ibv_mw
    free(mw);
    // 清空状态表
    memset(entry, 0, sizeof(*entry));
    return 0;
}

static struct ibv_cq *create_cq(struct ibv_context *context, int cqe,
				      void *cq_context,
				      struct ibv_comp_channel *channel,
				      int comp_vector)
{
    if (!context) {
        errno = EINVAL;
        return NULL;
    }
    struct ibv_cq *cq = calloc(1, sizeof(struct ibv_cq));
    if (!cq) {
        errno = ENOMEM;
        return NULL;
    }
    cq->context = context;
    cq->channel = channel;
    cq->cq_context = cq_context;
    cq->cqe = cqe;
    cq_register(cq);   /* 登记到完成队列状态表, 供 poll_cq 取完成事件 */
    return cq;
}

static int poll_cq(struct ibv_cq *cq, int num_entries, struct ibv_wc *wc)
{
    if (cq == NULL || wc == NULL || num_entries <= 0) return 0;
    cq_state_t *cqs = find_cq_state(cq);
    if (cqs == NULL) return 0;

    /* 先把已到达本 CQ 关联 QP 的 recv 数据匹配出队, 转为 RECV 完成事件 */
    for (int i = 0; i < MAX_QPS; i++) {
        qp_state_entry_t *e = &g_qp_table[i];
        if (e->in_use && e->qp != NULL && e->qp->recv_cq == cq) {
            rdma_drain_recv(e);
        }
    }

    /* 按 num_entries 返回已完成 ibv_wc, 无完成返回 0 */
    int n = 0;
    while (n < num_entries && cqs->count > 0) {
        wc[n] = cqs->wcq[cqs->head];
        cqs->head = (cqs->head + 1) % RDMA_MAX_CQE;
        cqs->count--;
        n++;
    }
    return n;
}

static int req_notify_cq(struct ibv_cq *cq, int solicited_only)
{
    return 0;
}

static int cq_event(struct ibv_comp_channel *channel,
			  struct ibv_cq **cq, void **cq_context)
{
    return 0;
}

static int resize_cq(struct ibv_cq *cq, int cqe)
{
    return 0;
}

static int destroy_cq(struct ibv_cq *cq)
{
    if (!cq) return 0;
    cq_unregister(cq);
    free(cq);
    return 0;
}

static struct ibv_srq *create_srq(struct ibv_pd *pd,
					struct ibv_srq_init_attr *attr)
{
    return NULL;
}

static int modify_srq(struct ibv_srq *srq, struct ibv_srq_attr *attr,
			   int attr_mask)
{
    return 0;
}

static int query_srq(struct ibv_srq *srq, struct ibv_srq_attr *attr)
{
    return 0;
}

static int destroy_srq(struct ibv_srq *srq)
{
    return 0;
}

static int post_srq_recv(struct ibv_srq *srq,
			      struct ibv_recv_wr *recv_wr,
			      struct ibv_recv_wr **bad_recv_wr)
{
    return 0;
}

static struct ibv_qp *create_qp(struct ibv_pd *pd,
				     struct ibv_qp_init_attr *attr)
{
        // 1. 找一个空的状态表项
    qp_state_entry_t *entry = NULL;
    for (int i = 0; i < MAX_QPS; i++) {
        if (!g_qp_table[i].in_use) {
            entry = &g_qp_table[i];
            break;
        }
    }
    if (!entry) return NULL;

    // 2. 动态分配标准ibv_qp
    struct ibv_qp *qp = calloc(1, sizeof(struct ibv_qp));
    if (!qp) return NULL;

    // 3. 初始化状态表
    memset(entry, 0, sizeof(*entry));
    entry->qp = qp;
    entry->in_use = 1;
    entry->qp_state = IBV_QPS_RESET;
    entry->cur_qp_state = IBV_QPS_RESET;

    // 4. 保存初始化属性,并绑定 qp 与 context/pd/cq 的关联
    //    (ibv_post_send/recv/poll_cq 是 verbs.h 中的 static inline 函数,
    //     会通过 qp->context->ops 路由到 stub 的 post_send/post_recv/poll_cq)
    if (attr) {
        memcpy(&entry->init_attr, attr, sizeof(*attr));
        entry->cap = attr->cap;
        qp->context = (attr->send_cq != NULL) ? attr->send_cq->context : NULL;
        qp->send_cq = attr->send_cq;
        qp->recv_cq = attr->recv_cq;
        qp->srq = attr->srq;
        qp->qp_type = attr->qp_type;
    }
    qp->pd = pd;
    if (qp->context == NULL && pd != NULL) {
        qp->context = pd->context;
    }
    qp->state = IBV_QPS_RESET;
    uint32_t uniq = (g_rdma_shm != NULL) ? hccp_alloc_unique_id(&g_rdma_shm->next_qp_num) : 0;
    qp->qp_num = (uniq != 0) ? uniq : (uint32_t)((entry - g_qp_table) + 1);

    entry->port_num = 1;
    entry->pkey_index = 0;
    entry->qkey = 0x11111111;
    entry->rq_psn = 0;
    entry->sq_psn = 0;
    entry->dest_qp_num = 0;
    entry->path_mtu = IBV_MTU_1024;
    entry->min_rnr_timer = 12;
    entry->timeout = 14;
    entry->retry_cnt = 7;
    entry->rnr_retry = 7;
    entry->max_rd_atomic = 1;
    entry->max_dest_rd_atomic = 1;

    return qp;
}

static int query_qp(struct ibv_qp *qp, struct ibv_qp_attr *attr,
			 int attr_mask, struct ibv_qp_init_attr *init_attr)
{
    if (!qp) return -1;
    qp_state_entry_t *entry = find_qp_state(qp);
    /* QP not in g_qp_table (e.g. created via ibv_exp_create_qp in the
     * hns provider stub). Return success with default fields so the
     * caller's IBV_QP_CAP / IBV_QP_STATE queries proceed. */
    if (!entry) {
        if (attr) {
            memset(attr, 0, sizeof(*attr));
            attr->qp_state = qp->state;
            attr->cur_qp_state = qp->state;
            attr->port_num = 1;
            attr->path_mtu = IBV_MTU_1024;
        }
        if (init_attr) {
            memset(init_attr, 0, sizeof(*init_attr));
            init_attr->qp_type = qp->qp_type;
            init_attr->send_cq = qp->send_cq;
            init_attr->recv_cq = qp->recv_cq;
            init_attr->srq = qp->srq;
        }
        return 0;
    }

    // 填充qp_attr
    if (attr) {
        memset(attr, 0, sizeof(*attr));
        if (attr_mask & IBV_QP_STATE)           attr->qp_state = entry->qp_state;
        if (attr_mask & IBV_QP_CUR_STATE)       attr->cur_qp_state = entry->cur_qp_state;
        if (attr_mask & IBV_QP_PORT)             attr->port_num = entry->port_num;
        if (attr_mask & IBV_QP_PKEY_INDEX)       attr->pkey_index = entry->pkey_index;
        if (attr_mask & IBV_QP_QKEY)             attr->qkey = entry->qkey;
        if (attr_mask & IBV_QP_PATH_MTU)         attr->path_mtu = entry->path_mtu;
        if (attr_mask & IBV_QP_TIMEOUT)          attr->timeout = entry->timeout;
        if (attr_mask & IBV_QP_RETRY_CNT)        attr->retry_cnt = entry->retry_cnt;
        if (attr_mask & IBV_QP_RNR_RETRY)        attr->rnr_retry = entry->rnr_retry;
        if (attr_mask & IBV_QP_RQ_PSN)           attr->rq_psn = entry->rq_psn;
        if (attr_mask & IBV_QP_MAX_QP_RD_ATOMIC) attr->max_rd_atomic = entry->max_rd_atomic;
        if (attr_mask & IBV_QP_MIN_RNR_TIMER)    attr->min_rnr_timer = entry->min_rnr_timer;
        if (attr_mask & IBV_QP_SQ_PSN)           attr->sq_psn = entry->sq_psn;
        if (attr_mask & IBV_QP_MAX_DEST_RD_ATOMIC) attr->max_dest_rd_atomic = entry->max_dest_rd_atomic;
        if (attr_mask & IBV_QP_CAP)              attr->cap = entry->cap;
        if (attr_mask & IBV_QP_DEST_QPN)         attr->dest_qp_num = entry->dest_qp_num;
    }

    // 填充init_attr
    if (init_attr) {
        memcpy(init_attr, &entry->init_attr, sizeof(*init_attr));
    }

    return 0;
}

static int modify_qp(struct ibv_qp *qp, struct ibv_qp_attr *attr,
			  int attr_mask)
{
    if (!qp || !attr) return -1;
    qp_state_entry_t *entry = find_qp_state(qp);
    /* QP not in g_qp_table (e.g. created via ibv_exp_create_qp).
     * Update qp->state in place so subsequent ibv_query_qp reads see the
     * new state; skip the strict state-machine check used for the
     * standard-path QPs. */
    if (!entry) {
        if (attr_mask & IBV_QP_STATE) {
            qp->state = attr->qp_state;
        }
        return 0;
    }

    // --------------------------
    // 【核心】标准RDMA QP状态机转换检查
    // --------------------------
    if (attr_mask & IBV_QP_STATE) {
        enum ibv_qp_state old_state = entry->qp_state;
        enum ibv_qp_state new_state = attr->qp_state;
        int valid = 0;

        switch (old_state) {
            case IBV_QPS_RESET: valid = (new_state == IBV_QPS_INIT); break;
            case IBV_QPS_INIT:  valid = (new_state == IBV_QPS_RTR || new_state == IBV_QPS_RESET); break;
            case IBV_QPS_RTR:   valid = (new_state == IBV_QPS_RTS || new_state == IBV_QPS_INIT || new_state == IBV_QPS_RESET); break;
            case IBV_QPS_RTS:   valid = (new_state == IBV_QPS_SQD || new_state == IBV_QPS_ERR || new_state == IBV_QPS_RTR || new_state == IBV_QPS_RESET); break;
            default: valid = 1; break;
        }

        if (!valid) return -1;
        entry->qp_state = new_state;
        entry->cur_qp_state = new_state;
    }

    // --------------------------
    // 全属性修改（标准attr_mask）
    // --------------------------
    if (attr_mask & IBV_QP_CUR_STATE)     entry->cur_qp_state = attr->cur_qp_state;
    if (attr_mask & IBV_QP_PORT)           entry->port_num = attr->port_num;
    if (attr_mask & IBV_QP_PKEY_INDEX)     entry->pkey_index = attr->pkey_index;
    if (attr_mask & IBV_QP_QKEY)           entry->qkey = attr->qkey;
    if (attr_mask & IBV_QP_PATH_MTU)       entry->path_mtu = attr->path_mtu;
    if (attr_mask & IBV_QP_TIMEOUT)         entry->timeout = attr->timeout;
    if (attr_mask & IBV_QP_RETRY_CNT)      entry->retry_cnt = attr->retry_cnt;
    if (attr_mask & IBV_QP_RNR_RETRY)      entry->rnr_retry = attr->rnr_retry;
    if (attr_mask & IBV_QP_RQ_PSN)         entry->rq_psn = attr->rq_psn;
    if (attr_mask & IBV_QP_MAX_QP_RD_ATOMIC) entry->max_rd_atomic = attr->max_rd_atomic;
    if (attr_mask & IBV_QP_MIN_RNR_TIMER)  entry->min_rnr_timer = attr->min_rnr_timer;
    if (attr_mask & IBV_QP_SQ_PSN)         entry->sq_psn = attr->sq_psn;
    if (attr_mask & IBV_QP_MAX_DEST_RD_ATOMIC) entry->max_dest_rd_atomic = attr->max_dest_rd_atomic;
    if (attr_mask & IBV_QP_CAP)            entry->cap = attr->cap;
    if (attr_mask & IBV_QP_DEST_QPN)       entry->dest_qp_num = attr->dest_qp_num;

    return 0;
}

static int destroy_qp(struct ibv_qp *qp)
{
    if (!qp) return 0;
    qp_state_entry_t *entry = find_qp_state(qp);
    if (!entry) {
        /* QP not in g_qp_table (e.g. created via ibv_exp_create_qp).
         * Just free the mock QP. */
        free(qp);
        return 0;
    }

    // 释放标准ibv_qp
    free(qp);
    // 清空状态表
    memset(entry, 0, sizeof(*entry));
    return 0;
}

static int post_send(struct ibv_qp *qp, struct ibv_send_wr *wr,
			  struct ibv_send_wr **bad_wr)
{
    if (qp == NULL || wr == NULL) {
        if (bad_wr) *bad_wr = wr;
        return -1;
    }

    qp_state_entry_t *entry = find_qp_state(qp);
    if (entry == NULL) {
        /* 非 g_qp_table 内的 QP (如 ibv_exp_create_qp 路径): 保持旧空实现语义, 不破坏 */
        if (bad_wr) *bad_wr = NULL;
        return 0;
    }

    /* 校验 QP 状态: 仅 RTS 才允许 post_send, 否则返回 -1 (复用 find_qp_state 的 qp_state) */
    if (entry->qp_state != IBV_QPS_RTS) {
        if (bad_wr) *bad_wr = wr;
        return -1;
    }

    struct ibv_send_wr *cur = wr;
    while (cur != NULL) {
        /* ★ Wave2 (seg_direct_rw): post_send 按 wr->opcode 分叉 (Wave1 §5.3 + need.txt 裁决):
         *   IBV_WR_SEND/SEND_WITH_IMM/SEND_WITH_INV → ② 队列 hccp_pkt_enqueue + IBV_WC_SEND (逐行等价, 零回归)
         *   IBV_WR_RDMA_WRITE/RDMA_WRITE_WITH_IMM   → ① 直写对端 va (memcpy 到 wr.rdma.remote_addr) + IBV_WC_RDMA_WRITE
         *   IBV_WR_RDMA_READ                        → ① 直读对端 va (memcpy remote_addr→本端 MR) + IBV_WC_RDMA_READ
         *   其他 (NOP/atomic)                       → no-op
         * ★ 已知限制 (Wave1 §5.3): ibverbs 桩无 import_mr/rkey→对端 va 解析路径, wr.rdma.remote_addr 的
         *   合法性 (是否固定 VA 池内 va) 缺校验机制; 当前无 ibverbs RDMA WRITE/READ 用例 (d2dRdmaSendRecv 走
         *   RaSocket socket 不经 post_send), 此分支为骨架 (grep 审计可命中), 留待补 import_mr 时功能完整。 */
        enum ibv_wr_opcode opc = cur->opcode;
        uint32_t total = 0;

        if (opc == IBV_WR_RDMA_WRITE || opc == IBV_WR_RDMA_WRITE_WITH_IMM) {
            /* WRITE: src=本端 sg_list[0] MR, dst=wr.rdma.remote_addr (对端 va) */
            uint64_t remote_addr = cur->wr.rdma.remote_addr;
            if (cur->num_sge > 0) {
                struct ibv_sge *sge = &cur->sg_list[0];
                mr_t *mr = find_mr_by_lkey(sge->lkey);
                uint64_t src_addr = (mr != NULL) ? (uint64_t)(uintptr_t)mr->addr : sge->addr;
                uint32_t copy_len = sge->length;
                if (copy_len > RDMA_MAX_MSG) copy_len = RDMA_MAX_MSG;
                if (copy_len > 0 && src_addr != 0 && remote_addr != 0) {
#ifdef IBV_STUB_HOST
                    /* Wave2 host 变体: RaPeerSendWrlist→RsSendNormalWrlist→ibv_post_send→此处在 HOST 进程执行。
                     * WRITE local=本端 src MR, remote=对端 dst va; process_vm_writev 搬至 peer (host↔host)。 */
                    pid_t peer_pid = ibv_host_get_peer_pid();
                    if (getenv("W2_PROBE") != NULL) {   /* AC2 getpid 探针: 证 normal post_send 在 HOST 执行 */
                        static int probed = 0;
                        if (!probed) {
                            printf("[W2_PROBE] post_send WRITE pid=%d (malloc/host pid) peer_pid=%d len=%u\n",
                                   getpid(), (int)peer_pid, copy_len);
                            probed = 1;
                        }
                    }
                    ssize_t n = (peer_pid > 0)
                        ? ibv_pvm_xfer(1, peer_pid, (void *)(uintptr_t)src_addr, (void *)(uintptr_t)remote_addr, copy_len)
                        : -1;
                    if (n < 0) {
                        if (bad_wr) *bad_wr = cur;
                        return -1;   /* EFAULT/EPERM/ESRCH 不静默 */
                    }
                    total = (uint32_t)n;
#else
                    memcpy((void *)(uintptr_t)remote_addr, (void *)(uintptr_t)src_addr, copy_len);
                    total = copy_len;
#endif
                }
            }
            struct ibv_wc wc;
            memset(&wc, 0, sizeof(wc));
            wc.wr_id = cur->wr_id;
            wc.status = IBV_WC_SUCCESS;
            wc.opcode = IBV_WC_RDMA_WRITE;
            wc.byte_len = total;
            wc.qp_num = qp->qp_num;
            cq_push(qp->send_cq, &wc);
        } else if (opc == IBV_WR_RDMA_READ) {
            /* READ: src=wr.rdma.remote_addr (对端 va), dst=本端 sg_list[0] MR */
            uint64_t remote_addr = cur->wr.rdma.remote_addr;
            if (cur->num_sge > 0) {
                struct ibv_sge *sge = &cur->sg_list[0];
                mr_t *mr = find_mr_by_lkey(sge->lkey);
                uint64_t dst_addr = (mr != NULL) ? (uint64_t)(uintptr_t)mr->addr : sge->addr;
                uint32_t copy_len = sge->length;
                if (copy_len > RDMA_MAX_MSG) copy_len = RDMA_MAX_MSG;
                if (copy_len > 0 && dst_addr != 0 && remote_addr != 0) {
#ifdef IBV_STUB_HOST
                    /* Wave2 host 变体: READ local=本端 dst MR, remote=对端 src va;
                     * process_vm_readv 从 peer 搬入本端 (方向与 WRITE 反, 搞反 EFAULT)。 */
                    pid_t peer_pid = ibv_host_get_peer_pid();
                    if (getenv("W2_PROBE") != NULL) {
                        static int probed_r = 0;
                        if (!probed_r) {
                            printf("[W2_PROBE] post_send READ pid=%d (malloc/host pid) peer_pid=%d len=%u\n",
                                   getpid(), (int)peer_pid, copy_len);
                            probed_r = 1;
                        }
                    }
                    ssize_t n = (peer_pid > 0)
                        ? ibv_pvm_xfer(0, peer_pid, (void *)(uintptr_t)dst_addr, (void *)(uintptr_t)remote_addr, copy_len)
                        : -1;
                    if (n < 0) {
                        if (bad_wr) *bad_wr = cur;
                        return -1;
                    }
                    total = (uint32_t)n;
#else
                    memcpy((void *)(uintptr_t)dst_addr, (void *)(uintptr_t)remote_addr, copy_len);
                    total = copy_len;
#endif
                }
            }
            struct ibv_wc wc;
            memset(&wc, 0, sizeof(wc));
            wc.wr_id = cur->wr_id;
            wc.status = IBV_WC_SUCCESS;
            wc.opcode = IBV_WC_RDMA_READ;
            wc.byte_len = total;
            wc.qp_num = qp->qp_num;
            cq_push(qp->send_cq, &wc);
        } else if (opc == IBV_WR_SEND || opc == IBV_WR_SEND_WITH_IMM || opc == IBV_WR_SEND_WITH_INV) {
            /* SEND: 遍历 sg_list, 按 lkey 定位源 MR, 把源缓冲数据内容(非指针)拷贝入临时缓冲 (逐行等价, 零回归) */
            uint8_t buf[RDMA_MAX_MSG];
            int nsge = cur->num_sge;
            if (nsge > RDMA_MAX_SGE) nsge = RDMA_MAX_SGE;
            for (int i = 0; i < nsge && total < RDMA_MAX_MSG; i++) {
                struct ibv_sge *sge = &cur->sg_list[i];
                (void)find_mr_by_lkey(sge->lkey);   /* 按 lkey 定位源 MR (契约 §4.3) */
                uint32_t copy_len = sge->length;
                if (copy_len > RDMA_MAX_MSG - total) copy_len = RDMA_MAX_MSG - total;
                if (copy_len > 0 && sge->addr != 0) {
                    memcpy(buf + total, (void *)(uintptr_t)sge->addr, copy_len);
                    total += copy_len;
                }
            }

            /* 投递到对端 QP (按本地 QP 的 dest_qp_num 映射对端)。入队改调 hccp_pkt_enqueue
             * (替代 rdma_pkt_enqueue, 逐行等价, Wave1 §1.2.2); g_rdma_shm 不可用时跳过(原
             * enqueue 返回 -1 被忽略, 行为不变)。 */
            if (entry->dest_qp_num != 0 && g_rdma_shm != NULL) {
                (void)hccp_pkt_enqueue(&g_rdma_shm->lock, g_rdma_shm->slots, RDMA_RING_SLOTS,
                                       &g_rdma_shm->next_seq, entry->dest_qp_num, qp->qp_num,
                                       buf, total);
            }

            /* 本地 send CQ 产生 IBV_WC_SEND 完成 (wr_id=wr->wr_id, status=SUCCESS) */
            struct ibv_wc wc;
            memset(&wc, 0, sizeof(wc));
            wc.wr_id = cur->wr_id;
            wc.status = IBV_WC_SUCCESS;
            wc.opcode = IBV_WC_SEND;
            wc.byte_len = total;
            wc.qp_num = qp->qp_num;
            cq_push(qp->send_cq, &wc);
        }
        /* NOP/atomic: no-op (不产完成) */

        cur = cur->next;   /* 支持链式 wr */
    }

    if (bad_wr) *bad_wr = NULL;
    return 0;
}

static int post_recv(struct ibv_qp *qp, struct ibv_recv_wr *wr,
			  struct ibv_recv_wr **bad_wr)
{
    if (qp == NULL || wr == NULL) {
        if (bad_wr) *bad_wr = wr;
        return -1;
    }

    qp_state_entry_t *entry = find_qp_state(qp);
    if (entry == NULL) {
        /* 非 g_qp_table 内的 QP: 保持旧空实现语义 */
        if (bad_wr) *bad_wr = NULL;
        return 0;
    }

    /* 记录 recv WR 到该 QP 的 recv 队列 (sg_list 缓冲地址/长度) */
    struct ibv_recv_wr *cur = wr;
    while (cur != NULL) {
        if (entry->recv_count >= RDMA_MAX_RECV_WR) {
            if (bad_wr) *bad_wr = cur;
            return -1;
        }
        rdma_recv_wr_t *r = &entry->recv_q[entry->recv_tail];
        r->wr_id = cur->wr_id;
        int nsge = cur->num_sge;
        if (nsge > RDMA_MAX_SGE) nsge = RDMA_MAX_SGE;
        r->num_sge = nsge;
        for (int i = 0; i < nsge; i++) {
            r->sge[i] = cur->sg_list[i];   /* 拷贝 addr/length/lkey */
        }
        entry->recv_tail = (entry->recv_tail + 1) % RDMA_MAX_RECV_WR;
        entry->recv_count++;
        cur = cur->next;   /* 支持链式 wr */
    }

    /* 若共享内存已有对本端待投递数据, 立即写入 recv sg_list 并产生 IBV_WC_RECV 完成 */
    rdma_drain_recv(entry);

    if (bad_wr) *bad_wr = NULL;
    return 0;
}

static struct ibv_ah *create_ah(struct ibv_pd *pd, struct ibv_ah_attr *attr)
{
    if (!pd) {
        errno = EINVAL;
        return NULL;
    }
    struct ibv_ah *ah = calloc(1, sizeof(struct ibv_ah));
    if (!ah) {
        errno = ENOMEM;
        return NULL;
    }
    ah->pd = pd;
    ah->context = (pd->context != NULL) ? pd->context : NULL;
    return ah;
}

static int destroy_ah(struct ibv_ah *ah)
{
    if (!ah) return 0;
    free(ah);
    return 0;
}

static int attach_mcast(struct ibv_qp *qp, const union ibv_gid *gid,
			      uint16_t lid)
{
    return 0;
}

static int detach_mcast(struct ibv_qp *qp, const union ibv_gid *gid,
			      uint16_t lid)
{
    return 0;
}

static int async_event(struct ibv_async_event *event)
{
    return 0;
}

static void __attribute__((constructor)) init_dev_list(void)
{
    ibv_stub_set_ptracer_any();   /* (d) Wave2: 每进程 ctor 设 PR_SET_PTRACER_ANY (双 ctor 冗余覆盖 fork/execve 各进程入口) */
    g_ibv_context_ops._compat_query_device = query_device;
    g_ibv_context_ops._compat_query_port = query_port;
    g_ibv_context_ops._compat_alloc_pd = (void *(*)(void))alloc_pd;
    g_ibv_context_ops._compat_dealloc_pd = (void *(*)(void))dealloc_pd;
    g_ibv_context_ops._compat_reg_mr = (void *(*)(void))reg_mr;
    g_ibv_context_ops._compat_rereg_mr = (void *(*)(void))rereg_mr;
    g_ibv_context_ops._compat_dereg_mr = (void *(*)(void))dereg_mr;
    g_ibv_context_ops.alloc_mw = alloc_mw;
    g_ibv_context_ops.bind_mw = bind_mw;
    g_ibv_context_ops.dealloc_mw = dealloc_mw;
    g_ibv_context_ops._compat_create_cq = (void *(*)(void))create_cq;
    g_ibv_context_ops.poll_cq = poll_cq;
    g_ibv_context_ops.req_notify_cq = req_notify_cq;
    g_ibv_context_ops._compat_cq_event = (void *(*)(void))cq_event;
    g_ibv_context_ops._compat_resize_cq = (void *(*)(void))resize_cq;
    g_ibv_context_ops._compat_destroy_cq = (void *(*)(void))destroy_cq;
    g_ibv_context_ops._compat_create_srq = (void *(*)(void))create_srq;
    g_ibv_context_ops._compat_modify_srq = (void *(*)(void))modify_srq;
    g_ibv_context_ops._compat_query_srq = (void *(*)(void))query_srq;
    g_ibv_context_ops._compat_destroy_srq = (void *(*)(void))destroy_srq;
    g_ibv_context_ops.post_srq_recv = post_srq_recv;
    g_ibv_context_ops._compat_create_qp = (void *(*)(void))create_qp;
    g_ibv_context_ops._compat_query_qp = (void *(*)(void))query_qp;
    g_ibv_context_ops._compat_modify_qp = (void *(*)(void))modify_qp;
    g_ibv_context_ops._compat_destroy_qp = (void *(*)(void))destroy_qp;
    g_ibv_context_ops.post_send = post_send;
    g_ibv_context_ops.post_recv = post_recv;
    g_ibv_context_ops._compat_create_ah = (void *(*)(void))create_ah;
    g_ibv_context_ops._compat_destroy_ah = (void *(*)(void))destroy_ah;
    g_ibv_context_ops._compat_attach_mcast = (void *(*)(void))attach_mcast;
    g_ibv_context_ops._compat_detach_mcast = (void *(*)(void))detach_mcast;
    g_ibv_context_ops._compat_async_event = (void *(*)(void))async_event;
}
int ibv_query_device(struct ibv_context *context, struct ibv_device_attr *device_attr)
{
    return query_device(context, device_attr);
};

#undef ibv_query_port
int ibv_query_port(struct ibv_context *context, uint8_t port_num,
		   struct _compat_ibv_port_attr *port_attr)
{
    return query_port(context, port_num, port_attr);
}

/* ★host_id_ip (A6): ibv_query_gid 需 hostphyid 派生 RoCE iface=2 GID (127.0.{hostphyid}.2)。
 * 桩仅持 gid_index, 须从 h2d_info 按 pid 自发现本端 hostphyid (与 ibv_host_get_peer_pid 同段
 * self-scan 模式)。host/device 两变体均编译 (device 不命中 hostPid → 返回 0 回退 index 派生)。
 * 返回 0 表示未找到 (回退 index 派生, 保向后兼容)。 */
static unsigned int ibv_host_get_phyid(void)
{
    static ibv_h2d_info_t (*h2d)[IBV_H2D_MAX_DEV] = NULL;
    static int attached = 0;
    if (!attached) {
        int shmid = shmget(HCCP_SHM_KEY_H2D, sizeof(ibv_h2d_info_t) * IBV_H2D_MAX_DEV * IBV_HOST_OS_MAX, 0666 | IPC_CREAT);
        if (shmid == -1 && errno == EINVAL) {
            int stale = shmget(HCCP_SHM_KEY_H2D, 0, 0666);
            if (stale != -1) {
                shmctl(stale, IPC_RMID, NULL);
            }
            shmid = shmget(HCCP_SHM_KEY_H2D, sizeof(ibv_h2d_info_t) * IBV_H2D_MAX_DEV * IBV_HOST_OS_MAX, 0666 | IPC_CREAT);
        }
        if (shmid != -1) {
            void *p = shmat(shmid, NULL, 0);
            if (p != (void *)-1) {
                h2d = (ibv_h2d_info_t (*)[IBV_H2D_MAX_DEV])p;
            }
        }
        attached = 1;
    }
    if (h2d == NULL) {
        return 0;
    }
    pid_t me = getpid();
    /* 匹配 hostPid (host 进程) 或 devPid (device 进程) — 两进程均需 GID 匹配 (host RaRdevInit +
     * device RaHdcRdevInit 各自 RsQueryGid)。host_id=0 切片, 返回对应 hostPhyId。 */
    for (int i = 0; i < IBV_H2D_MAX_DEV; i++) {
        if (h2d[0][i].hostPid == me || h2d[0][i].devPid == me) {
            return h2d[0][i].hostPhyId;   /* 本端 hostphyid */
        }
    }
    return 0;
}

int ibv_query_gid(struct ibv_context* context, uint8_t port_num, int index, union ibv_gid* gid)
{
    if (!context || !gid || port_num < 1) {
        errno = EINVAL;
        return -1;
    }

    uint32_t* p = (uint32_t*)gid;
    p[0] = 0;
    p[1] = 0;
    p[2] = htonl(0x0000FFFF);
    /* ★host_id_ip (A6, 3D 纠正 a1 旧改 127.{index}.0.1): GID 暴露 3D 127.{host_id=0}.{hostphyid}.{iface}
     * (IPv4-mapped), 使 RsQueryGid 遍历 gid_index 时按 rdevInfo.localIp 匹配。
     * RsQueryGid(rs.c:686) 遍历 0..gid_tbl_len 取首个 RsCompareIpGid==0 的 index, 故 GID 表须覆盖
     * 各用例 localIp 的 iface: RaSocket/RDMA iface=0 (d2dRdma localIp=127.0.{phyid}.0) + RoCE iface=2
     * (d2dHostRoce localIp=127.0.{phyid}.2)。按 index%3 轮转 iface (0/1/2) → index 0 命中 iface=0,
     * index 2 命中 iface=2, 各用例首匹配 index 不同, 互不干扰。
     * hostphyid 由 ibv_host_get_phyid 从 h2d_info 按 pid self-scan 得 (host_id=0 切片); 未找到回退 index。
     * 注: 桩 QP/AH/post_send 不消费 gid_index, gidIdx 仅用于 RsQueryGid 匹配, 无数据面副作用。 */
    unsigned int phyid = ibv_host_get_phyid();
    unsigned int iface = (unsigned int)index % 3u;   /* 轮转 iface 0/1/2 覆盖各用例 localIp */
    if (phyid != 0) {
        p[3] = htonl((127u << 24) | ((uint32_t)phyid << 8) | iface);   /* 127.0.{hostphyid}.{iface} */
    } else {
        p[3] = htonl((127u << 24) | ((uint32_t)index << 8) | iface);   /* 回退: 127.0.{index}.{iface} */
    }

    return 0;
}

struct ibv_pd* ibv_alloc_pd(struct ibv_context* context)
{
    return alloc_pd(context);
}

int ibv_dealloc_pd(struct ibv_pd* pd)
{
    free(pd);
    return 0;
};

struct ibv_cq* ibv_create_cq(struct ibv_context* context, int cqe, void* cq_context,
struct ibv_comp_channel* channel, int comp_vector)
{
    return create_cq(context, cqe, cq_context, channel, comp_vector);
};

int ibv_destroy_cq(struct ibv_cq* cq)
{
    return destroy_cq(cq);
};

struct ibv_comp_channel* ibv_create_comp_channel(struct ibv_context* context)
{
    // 1. 参数校验
    if (!context) {
        errno = EINVAL;
        return NULL;
    }

    // 2. 分配内存
    struct ibv_comp_channel* channel = (struct ibv_comp_channel*)calloc(1, sizeof(struct ibv_comp_channel));
    if (!channel) {
        errno = ENOMEM;
        return NULL;
    }

    // 3. 绑定设备上下文
    channel->context = context;

    // 4. 分配一个真实的 fd,供 epoll_ctl(EPOLL_CTL_ADD) 使用
    //    上层 RsQpcbInit 会把 channel->fd 加入 epoll,需要一个有效且可读的 fd。
    //    eventfd(0, EFD_NONBLOCK) 提供一个轻量的伪 fd,满足 epoll 注册语义。
    int fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    if (fd < 0) {
        free(channel);
        errno = ENOMEM;
        return NULL;
    }
    channel->fd = fd;

    return channel;
};

int ibv_destroy_comp_channel(struct ibv_comp_channel* channel)
{
    if (!channel) return 0;
    if (channel->fd > 0) {
        close(channel->fd);
    }
    free(channel);
    return 0;
};

struct ibv_srq* ibv_create_srq(struct ibv_pd *pd, struct ibv_srq_init_attr *srqInitAttr)
{
    return NULL;
};

int ibv_destroy_srq(struct ibv_srq* srq)
{
    return 0;
};

int ibv_query_gid_type(struct ibv_context* context, uint8_t port_num, unsigned int index,
    enum ibv_gid_type_sysfs* gid_type)
{
        *gid_type = IBV_GID_TYPE_SYSFS_ROCE_V2;
    return 0;
};

struct ibv_ah* ibv_create_ah(struct ibv_pd* pd, struct ibv_ah_attr* attr)
{
    return create_ah(pd, attr);
};

int ibv_destroy_ah(struct ibv_ah* ah)
{
    return destroy_ah(ah);
};

int ibv_query_qp(struct ibv_qp* qp, struct ibv_qp_attr* attr, int attr_mask,
                 struct ibv_qp_init_attr* init_attr)
{
    return query_qp(qp, attr, attr_mask, init_attr);
}

int ibv_get_cq_event(struct ibv_comp_channel* channel, struct ibv_cq** cq, void** cq_context)
{
    return 0;
};

void ibv_ack_cq_events(struct ibv_cq* cq, unsigned int num_events)
{
    return;
};

int ibv_modify_qp(struct ibv_qp* qp, struct ibv_qp_attr* attr, int attr_mask)
{
    return modify_qp(qp, attr, attr_mask);
}

#undef ibv_reg_mr
struct ibv_mr* ibv_reg_mr(struct ibv_pd *pd, void *addr,size_t length, int access)
{
    return reg_mr(pd, addr, length, access);
};

int ibv_dereg_mr(struct ibv_mr* mr)
{
    return dereg_mr(mr);
};

struct ibv_qp* ibv_create_qp(struct ibv_pd *pd, struct ibv_qp_init_attr *init_attr)
{
    return create_qp(pd, init_attr);
}

int ibv_destroy_qp(struct ibv_qp *qp)
{
    return destroy_qp(qp);
}

struct ibv_device** ibv_get_device_list (int *num)
{
    static struct ibv_device **g_dev_list = NULL;
    if(g_dev_list == NULL) {
        g_dev_list = calloc(IBV_DEV_NUM_MAX + 1,sizeof(struct ibv_device *));
    }
    *num = IBV_DEV_NUM_MAX;
    for(int i = 0; i < IBV_DEV_NUM_MAX; i++) {
        if(g_dev_list[i] != NULL) continue;
        g_dev_list[i] = calloc(1,sizeof(struct ibv_device));
        g_dev_list[i]->node_type = IBV_NODE_RNIC;
        g_dev_list[i]->transport_type = IBV_TRANSPORT_IB;
        sprintf(g_dev_list[i]->dev_name, "uverbs%d", i);
        sprintf(g_dev_list[i]->name, "rdma%d", i);
        sprintf(g_dev_list[i]->dev_path, "/sys/class/infiniband_verbs/mock%d", i);
        sprintf(g_dev_list[i]->ibdev_path, "/sys/class/infiniband/mock%d", i);
    }
    return g_dev_list;
};

void ibv_free_device_list(struct ibv_device** list)
{
    if (!list) return;

    for (int i = 0; list[i] != NULL; i++) {
        free(list[i]);
    }
    free(list);
    return;
}

const char* ibv_get_device_name(struct ibv_device* device)
{
    /* w3_fix: 返回 device->name (对标真实 libibverbs 语义; ibv_get_device_list 已填 name="rdma%d")。
     * 原 return NULL 致 peer 路径 RsGetHostRdevIndex(rs.c:741) 取 devName=NULL→-EINVAL/128003,
     * host-RoCE rdev-init 不可达。HDC 路径不经此(设备侧枚举),故既有用例未暴露。*/
    if (device == NULL) {
        return NULL;
    }
    return device->name;
};

int ibv_close_device(struct ibv_context* context)
{
    free(context);
    return 0;
};

struct ibv_context* ibv_open_device(struct ibv_device* device)
{
    struct ibv_context *ctx = calloc(1, sizeof(struct ibv_context));
    ctx->device = device;
    ctx->ops = g_ibv_context_ops;
    return ctx;
}

const char* ibv_wc_status_str(enum ibv_wc_status status)
{
    return NULL;
};
