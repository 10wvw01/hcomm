
#include <ccan/list.h>
#include <infiniband/driver.h>
#include <infiniband/verbs.h>
#include <stdio.h>
#include <stdlib.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <sys/eventfd.h>

#define IBV_DEV_NUM_MAX (1)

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

    memset(mock_mr, 0, sizeof(*mock_mr));
    mock_mr->in_use = 1;
    mock_mr->pd = pd;
    mock_mr->addr = addr;
    mock_mr->length = length;
    mock_mr->access = access;
    mock_mr->lkey = 0x12345678;
    mock_mr->rkey = 0x87654321;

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
    entry->addr = mw_bind->bind_info.addr;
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
    return cq;
}

static int poll_cq(struct ibv_cq *cq, int num_entries, struct ibv_wc *wc)
{
    return 0;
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
    qp->qp_num = (uint32_t)((entry - g_qp_table) + 1);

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
    return 0;
}

static int post_recv(struct ibv_qp *qp, struct ibv_recv_wr *wr,
			  struct ibv_recv_wr **bad_wr)
{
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
    p[3] = 16777343;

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
    return NULL;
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
