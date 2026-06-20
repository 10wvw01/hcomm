/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS FILE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

/*
 * hccp_shm_infra — 框架级共享内存段生命周期 API (最小版)
 *
 * 仅做段生命周期管理 (purge 陈旧段 / destroy 全段), 不参与桩数据面建段/attach
 * (建段仍由各桩 __attribute__((constructor)) 自管, 见 Wave1 理解文档 §2)。
 *
 * 契约来源: shm_lifecycle/modules/shm_understand/design_docs/
 *           hccp_shm_lifecycle_understanding_v1.0.md §4 (purge/destroy 精化契约)。
 *
 * 设计要点 (Wave1 §4.2):
 *   - creator 存活判定用内核 shmid_ds.shm_cpid (非段内 creator_pid 字段),
 *     因 h2d_info 段无 creator_pid/magic 字段, 只有内核 shm_cpid 可统一覆盖全 5 段。
 *   - magic 参数可传 0 跳过 (h2d 段无 magic)。
 *   - purge_stale 只删不建 (建段由桩 constructor)。
 */
#ifndef HCCP_SHM_INFRA_H
#define HCCP_SHM_INFRA_H

#include <sys/types.h>  /* key_t, size_t, pid_t */
#include <stdint.h>     /* uint32_t */
#include <pthread.h>    /* pthread_mutex_t (hccp_pkt_enqueue/dequeue 入参) */

#if defined(__cplusplus)
extern "C" {
#endif

/* ===================== 5 段 KEY 常量表 (架构契约 §1) =====================
 * 消除 0x1234ABCF 冲突: 原 lite 会合区与 urma 数据面共用 0x1234ABCF, 现 lite 改
 * 独立 KEY 0x1234ABD1, urma 0x1234ABCF 独占 (见 Wave1 §6 / architecture_design §1)。
 * 溯源 (stub 内各段 KEY 定义):
 *   H2D  : stub/ascend_hal_stub.h:6   #define SHM_KEY                0x1234ABCD
 *   RDMA : stub/ibverbs_stub.c:24     #define RDMA_SHM_KEY           0x1234ABCE
 *   UB   : stub/urma.c:46             #define URMA_SHM_KEY           0x1234ABCF  (独占)
 *   BUF  : stub/hccp_shm_infra.c:194  hccp_buf_pool_init (固定 VA 池; 旧 urma.c URMA_BUF_SHM_KEY/池实现已上提到本 infra, KEY 统一为 HCCP_SHM_KEY_BUF :50)
 *   LITE : stub/ascend_rdma_lite_stub.c   #define RDMA_LITE_RENDEZVOUS_KEY (Wave2 改 0x1234ABCF -> 0x1234ABD1)
 */
#define HCCP_SHM_KEY_H2D   ((key_t)0x1234ABCD)  /* h2d_info  host/dev pid 映射 (非数据面) */
#define HCCP_SHM_KEY_RDMA  ((key_t)0x1234ABCE)  /* RDMA 环形队列 (ibverbs 桩) */
#define HCCP_SHM_KEY_UB    ((key_t)0x1234ABCF)  /* UB/URMA 数据面 (urma 桩, 独占) */
#define HCCP_SHM_KEY_BUF   ((key_t)0x1234ABD0)  /* 固定 VA 池 (urma 桩, 0x600000000000) */
#define HCCP_SHM_KEY_LITE  ((key_t)0x1234ABD1)  /* lite 会合区 (两 host 交换 qp_num) */

/* ===================== 各段 expected_size / magic 表 =====================
 * expected_size = sizeof(对应 struct), 用于 purge_stale 的 size 演进/异类段判定。
 *
 * 因各桩 struct (rdma_shm_t/urma_shm_t/urma_buf_shm_t/rdma_lite_rendezvous_t) 为
 * 桩 .c 内 file-scope typedef (未导出到头), 为避免 include 桩内部头造成耦合, 此处
 * 独立 #define 精确值并标注来源 file:line (need.txt 授权的解耦方式)。
 *
 * ★ 这些值已在构建/运行平台 (x86_64, glibc, pthread_mutex_t=40B/align=8) 经编译期
 *   sizeof 探针核实, 与当前 build 各段 shm_segsz 完全一致。若移植到 pthread_mutex_t
 *   尺寸不同的平台须重算。
 *
 *   H2D : sizeof(h2d_info_t)*MAX_DEV_ID*HOST_OS_MAX = 28*64*4 = 7168
 *         h2d_info_t{hostPid,devPid,hostLogicId,devLogicId,hostPhyId,devPhyId,deviceReady} (7*4B)
 *         源: stub/ascend_hal_stub.h (struct h2d_info_t + MAX_DEV_ID=64 + HOST_OS_MAX=4)
 *         ★host_id_ip: 段布局 1D[64]→2D[HOST_OS_MAX][MAX_DEV_ID] (= [4][64]), SIZE 1792→7168
 *           (C7 必改, 否则 purge_stale step3 以 expected_size=1792 判活段(7168) stale → IPC_RMID
 *           误删 → deviceReady 写读落不同段 → 屏障静默失效 → 128000 回归)。
 *         magic: 无 (h2d 段无 magic 字段) → HCCP_SHM_MAGIC_H2D = 0
 *
 *   RDMA: sizeof(rdma_shm_t) = 4195904 (~4.0 MiB)
 *         源: stub/ibverbs_stub.c:243-250 (struct), :26 RDMA_RING_SLOTS=64,
 *             :27 RDMA_MAX_MSG=65536, :25 RDMA_SHM_MAGIC
 *         magic: 0x52444D41 ('RDMA')  源 stub/ibverbs_stub.c:25
 *
 *   URMA: sizeof(urma_shm_t) = 4197184 (~4.2 MiB)
 *         源: stub/urma.c:176-184 (struct), :48 URMA_RING_SLOTS=64, :59 URMA_MAX_MSG=65536,
 *             :62 URMA_MAX_RDV=64, :47 URMA_SHM_MAGIC
 *         magic: 0x55524D41 ('URMA')  源 stub/urma.c:47
 *
 *   BUF : sizeof(urma_buf_shm_t) = 131248 (~128 KiB)
 *         源: stub/urma.c:255-260 (struct), :56 URMA_BUF_SLOTS=32, :57 URMA_BUF_SIZE=4096,
 *             :55 URMA_BUF_SHM_MAGIC
 *         magic: 0x55524D42  源 stub/urma.c:55
 *
 *   LITE: sizeof(rdma_lite_rendezvous_t) = 64 (含 align=8 尾部 4B 填充, 非 60)
 *         源: stub/ascend_rdma_lite_stub.c:35-41 (struct), :33 RDMA_LITE_MAX_HOST=2,
 *             :32 RDMA_LITE_RENDEZVOUS_MAGIC
 *         magic: 0x524C4954 ('RLIT')  源 stub/ascend_rdma_lite_stub.c:32
 */
#define HCCP_SHM_SIZE_H2D   ((size_t)7168)           /* ★host_id_ip: 28*64*4 (2D [HOST_OS_MAX=4][MAX_DEV_ID=64], 原 1D 1792) */
#define HCCP_SHM_MAGIC_H2D  ((uint32_t)0)            /* h2d 无 magic, purge 时跳过 magic 校验 */

#define HCCP_SHM_SIZE_RDMA  ((size_t)4195904)
#define HCCP_SHM_MAGIC_RDMA ((uint32_t)0x52444D41u)  /* 'RDMA' */

#define HCCP_SHM_SIZE_UB    ((size_t)4197184)
#define HCCP_SHM_MAGIC_UB   ((uint32_t)0x55524D41u)  /* 'URMA' */

#define HCCP_SHM_SIZE_BUF   ((size_t)131248)
#define HCCP_SHM_MAGIC_BUF  ((uint32_t)0x55524D42u)

#define HCCP_SHM_SIZE_LITE  ((size_t)64)
#define HCCP_SHM_MAGIC_LITE ((uint32_t)0x524C4954u)  /* 'RLIT' */

/* ===================== 数据面 API (Wave2 扩充) =====================
 * 两桩(ibverbs_stub.c 的 rdma_* / urma.c 的 urma_*)的数据面是同一套 shm 环形队列
 * 范式的两份逐行同构拷贝。以下 API 把逐行同构的数据面设施上提为统一实现, 两桩删
 * 同构定义改调本 API, 行为逐字节等价(纯重构)。契约来源:
 *   infra_understand/design_docs/infra_isomorphism_diff_v1.0.md §1/§2 (0🔴 闭环)。
 *
 * 头结构前缀同构、尾部异构(Wave1 §1.1.2): rdma_shm_t 与 urma_shm_t 的公共前缀
 * {magic@0, creator_pid@4, lock@8, next_seq@48, next_id@56} 偏移完全对齐; UB 在
 * next_id 后嵌 rdv[64] 致 slots[] 偏移两桩不同(rdma@64 / urma@1344)。故入/出队/
 * 分配器**接受桩传入的字段指针**(解耦头布局), infra 不持桩私有头结构定义。
 * hccp_shm_open 只操作公共前缀(creator 初始化), UB 的 rdv[] 由 memset 清零即可。
 *
 * 数据面 API 全程指针入参, infra 内无全局/静态状态, 多 .so 各持 infra 副本不冲突。
 */

/* 单次 send 最大搬运长度 = RDMA_MAX_MSG = URMA_MAX_MSG (严格 64KiB, R3)。
 * 改变会变 slot size → sizeof 头变化 → stale 误删 + 数据截断。 */
#define HCCP_PKT_MAX_MSG (64 * 1024)

/* 统一槽位(两桩字节等价, Wave1 §1.1.1): in_use/dst_id/src_id/byte_len/seq/data[]。
 * rdma 的 dst_qp_num/src_qp_num 与 urma 的 dst_jetty_id/src_jetty_id 均映射到 dst_id/src_id
 * (同型同偏移, 仅命名差异)。字段顺序/类型严格对齐两桩 *_pkt_slot_t。 */
typedef struct {
    int      in_use;
    uint32_t dst_id;                          /* rdma: dst_qp_num ; urma: dst_jetty_id */
    uint32_t src_id;                          /* rdma: src_qp_num ; urma: src_jetty_id */
    uint32_t byte_len;
    uint64_t seq;
    uint8_t  data[HCCP_PKT_MAX_MSG];
} hccp_pkt_slot_t;

/*
 * hccp_shm_open — 建段/attach/stale 抢占(替代两桩 *_shm_init, 逐行等价 Wave1 §1.2.1)。
 *   key   : 段 KEY
 *   size  : sizeof(桩头结构) (creator 胜出时 memset(0, size) 清零整段, 含 UB 的 rdv[]/slots[])
 *   magic : 桩 SHM_MAGIC
 * 操作公共前缀: creator 胜出时 memset+mutex_init(pshared)+creator_pid=getpid+next_seq=1+
 *   next_id=1+__sync_synchronize+magic 置位; attach 方 spin<5000 等 magic。
 * ★ 沿用**段内 creator_pid 字段**+kill 判 stale, 不可改用内核 shm_cpid(字节等价要求, R1):
 *   段内 creator_pid 在 magic 置位前为 0, creator_pid!=0 守卫防半初始化段误判。
 * 返回: 映射段指针(各桩 cast 为自有头结构); 失败 NULL。
 */
void *hccp_shm_open(key_t key, size_t size, uint32_t magic);

/*
 * hccp_pkt_enqueue — 环形入队(替代 *_pkt_enqueue, 逐行等价 Wave1 §1.2.2)。
 *   lock/slots/nslots/next_seq 由桩传入(&g_shm->lock / g_shm->slots / RING_SLOTS / &g_shm->next_seq)。
 * 取 urma 的 data!=NULL 守卫(更安全, rdma 调用方传栈 buf 非空, 行为不变, R4)。
 * 返回: 成功 0, 满/不可用 -1。(桩保留 g_shm==NULL 守卫, 不可用时不调本函数)
 */
int hccp_pkt_enqueue(pthread_mutex_t *lock, hccp_pkt_slot_t *slots, uint32_t nslots,
                     uint64_t *next_seq, uint32_t dst_id, uint32_t src_id,
                     const uint8_t *data, uint32_t len);

/*
 * hccp_pkt_dequeue — 环形出队(替代 *_pkt_dequeue, 逐行等价 Wave1 §1.2.3)。
 * 取 dst_id 匹配且 seq 最小者拷出, 清 in_use/byte_len(不清 data, 残留无害)。
 * 返回: 取到 1, 无数据 0。
 */
int hccp_pkt_dequeue(pthread_mutex_t *lock, hccp_pkt_slot_t *slots, uint32_t nslots,
                     uint32_t dst_id, hccp_pkt_slot_t *out);

/*
 * hccp_alloc_unique_id — 唯一 ID 分配(替代 *_alloc_unique_qp_num / *_alloc_unique_jetty_id)。
 * __sync_fetch_and_add(next_id, 1)。桩保留 g_shm==NULL 守卫与回退语义(不可用时桩 return 0)。
 */
uint32_t hccp_alloc_unique_id(volatile uint32_t *next_id);

/* ===================== 块① 直读写面 API (seg_direct_rw Wave2 扩充) =====================
 * 契约来源: seg_understand/design_docs/seg_direct_rw_understanding_v1.0.md §1.4/§2.6/§3/§7。
 *
 * 固定 VA 共享缓冲池 (0x600000000000): 所有进程 shmat 同址挂载同一物理段 → 任意槽位 VA
 * 跨进程可解引用 → memcpy 合法 (块① 直读写基石)。池 schema = bitmap[32] + slots[32][4096]。
 *
 * ★ 池实现上提到本 infra (hccp_shm_infra.c): 旧 urma.c 内 urma_buf_shm_t/g_urma_buf_shm/
 *   urma_buf_shm_init/hccp_test_alloc_shm_buf 的池建段+分配逻辑搬入 infra, 使 hccp_shm_alloc/free
 *   同时编入 liburma.so 与 libibverbs.so (两 .so 各持 infra 副本, 指向同一共享段), 供两桩
 *   buffer 约束 (块① buffer 来自池) 共用。buf 段仍用固定 VA shmat 建段 (★ 禁用 hccp_shm_open:
 *   后者 shmat(NULL) 由内核选 VA, 会丢固定 VA → 跨进程解引用 SIGSEGV, 见 Wave1 R2)。
 *   urma.c 保留 hccp_test_alloc_shm_buf 薄封装 (return hccp_shm_alloc(HCCP_BUF_SIZE))。
 *
 * ★ seg 族 (hccp_seg_register/find_by_lkey/write/read) 操作 urma 桩私有 g_seg_table
 *   (urma 协议适配层, 非 ibverbs 同构), 故实现留 urma.c (Wave1 §2.6 推荐); 此处仅声明,
 *   供 urma.c 内 urma_register_seg/POST_WR 调用 + Wave3 grep 审计。ibverbs 桩不调用 seg 族
 *   (其 MR 表 g_mr_table 进程内独立, 见 ibverbs_stub.c reg_mr 裁决标注)。
 */
#define HCCP_BUF_SHM_ADDR  ((void *)0x600000000000ULL)  /* 固定 VA, 与旧 URMA_BUF_SHM_ADDR 一致 */
#define HCCP_BUF_SLOTS     32
#define HCCP_BUF_SIZE      4096

/* seg 直读写语义权威标签 (opcode 表达方案 A, Wave1 §3.2)。桩侧局部枚举, 不碰 urma_opcode.h
 * (该头在 test/st/hccp 外不可改, 且 urma_cr_opcode_t 缺 plain WRITE/READ)。
 * cr.opcode 载体双射映射 (urma_cr_opcode_t 既有值, 仅 urma 侧用, 见 urma.c):
 *   SEND  → URMA_CR_OPC_SEND          ; WRITE → URMA_CR_OPC_WRITE_WITH_IMM ; READ → URMA_CR_OPC_SEND_WITH_INV
 * 三态互异可逆, Wave3 按 hccp_seg_rw_from_cr_opcode 还原 + hccp_seg_rw_name 打印校验。 */
typedef enum {
    HCCP_SEG_RW_SEND  = 0,
    HCCP_SEG_RW_WRITE = 1,
    HCCP_SEG_RW_READ  = 2,
} hccp_seg_rw_kind_t;

/* 建段/attach 固定 VA 缓冲池 (lazy-init, 等价旧 urma_buf_shm_init; ★ 保留固定 VA shmat, 不用 hccp_shm_open)。 */
void hccp_buf_pool_init(void);

/* 从固定 VA 池分配一个共享缓冲槽 (上提自 urma.c hccp_test_alloc_shm_buf)。
 *   len : 请求长度; 当前槽位定长 HCCP_BUF_SIZE=4096, len>4096 仍返回单槽 (≤4096 取单槽, 零回归)。
 * 返回: 槽位 VA (固定 VA, 跨进程合法); 池未初始化或满 → NULL。 */
void *hccp_shm_alloc(size_t len);

/* 回收固定 VA 池槽位 (新增, 旧现状无 free)。按 va 算 slot idx 置 buf_in_use[idx]=0; 越界 va → no-op。 */
void hccp_shm_free(void *va);

/* 打印用语义标签 (Wave3 opcode 打印校验以此为准): "SEND"/"WRITE"/"READ"。 */
const char *hccp_seg_rw_name(hccp_seg_rw_kind_t k);

/* seg 族 (实现留 urma.c, 操作 g_seg_table; 此处声明供共用/审计) */
/* 登记 seg: 以调用方 va 登记 {addr,len,lkey} + 返回 lkey。★ Wave2 (seg_d1_fix) approach-B:
 *   尊重 caller va, 不再内部 hccp_shm_alloc (消除 D1); 调用方自行从固定 VA 池 hccp_shm_alloc
 *   取 buffer 后经 va 入参传入。
 *   va  : 调用方分配的缓冲 VA (固定 VA 池槽位); va==0 返回 0 (失败)
 *   len : 请求缓冲长度 (≤4096B 单槽)
 * 返回: lkey (= seg_id); 失败 0。 */
uint32_t hccp_seg_register(uint64_t va, size_t len);

/* 按 lkey 定位本端 seg。返回 0 成功 (填 addr/len), 非 0 未找到。 */
int hccp_seg_find_by_lkey(uint32_t lkey, uint64_t *out_addr, uint64_t *out_len);

/* 直写对端内存 (WRITE): memcpy 本端 src → 对端 dst_va。对端被动, 无 RECV, 无入队。返回 0 成功。
 *   lkey : 本端源 seg lkey (定位本端 src va; src==0 时回退 seg addr)
 *   dst_va: 对端目标 va (经 import_seg 得, 固定 VA 池 → 跨进程合法)
 *   src  : 本端源 va; len : 搬运长度 (越界 seg->len 截断) */
int hccp_seg_write(uint32_t lkey, uint64_t dst_va, const void *src, uint32_t len);

/* 直读对端内存 (READ): memcpy 对端 src_va → 本端 dst。返回 0 成功。
 *   lkey : 本端目标 seg lkey (定位本端 dst va; dst==0 时回退 seg addr)
 *   dst  : 本端目标 va; src_va : 对端源 va; len : 搬运长度 */
int hccp_seg_read(uint32_t lkey, void *dst, uint64_t src_va, uint32_t len);

/* ===================== 段生命周期 API (stage1, 不变) ===================== */

/*
 * hccp_shm_purge_stale — 删除陈旧/异类段, 保留活段 (幂等, 只删不建)。
 *   key           : 段 KEY
 *   expected_size : 期望段大小 (= sizeof(struct)); 传 0 跳过 size 校验
 *   magic         : 期望首 4 字节 magic; 传 0 跳过 magic 校验 (h2d 无 magic)
 * 返回: 1 = 删除了一个陈旧/异类段; 0 = 段不存在或为活段保留。
 * 逻辑 (Wave1 §4.2):
 *   1. shmget(key,0,0666)<0 → return 0 (段不存在, 幂等)
 *   2. shmctl(IPC_STAT) 失败 → return 0 (保守不动)
 *   3. expected_size!=0 && shm_segsz!=expected_size → IPC_RMID return 1 (size 演进/异类段)
 *   4. magic!=0 → shmat(SHM_RDONLY) 比首 4 字节, 不符 → IPC_RMID return 1 (异类段兜底)
 *   5. kill(shm_cpid,0)!=0 && errno==ESRCH → IPC_RMID return 1 (创建者已死, 陈旧段)
 *   6. return 0 (活段保留)
 */
int hccp_shm_purge_stale(key_t key, size_t expected_size, uint32_t magic);

/*
 * hccp_shm_destroy — 探测存在即 IPC_RMID (确定性销毁)。
 *   IPC_RMID 标记段销毁中, 实际释放在最后一个 attacher shmdt/退出后;
 *   即便调用时仍有进程 attached (如 main 对 h2d/urma/buf) 亦安全。
 * 返回: 1 = 删除了段; 0 = 段不存在。
 */
int hccp_shm_destroy(key_t key);

/* hccp_shm_destroy_all — 遍历全 5 KEY 调 destroy (Environment::TearDown 用)。 */
void hccp_shm_destroy_all(void);

/* hccp_shm_purge_all — 遍历全 5 KEY 调 purge_stale (按各段 size/magic 配对, Environment::SetUp 用)。 */
void hccp_shm_purge_all(void);

#if defined(__cplusplus)
}
#endif

#endif /* HCCP_SHM_INFRA_H */
