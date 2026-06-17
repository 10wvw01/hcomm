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
 * hccp_shm_infra — 框架级共享内存段生命周期 API 实现 (最小版)。
 * 严格遵循 Wave1 §4 契约: creator 判定用内核 shm_cpid; magic 可传 0; purge 只删不建。
 * 依赖: 仅 libc (shmget/shmctl/shmat/shmdt/kill/errno), 无桩内部头耦合。
 */
#include "hccp_shm_infra.h"

#include <sys/shm.h>
#include <sys/ipc.h>
#include <signal.h>
#include <errno.h>
#include <stddef.h>  /* NULL */
#include <string.h>  /* memset/memcpy (hccp_shm_open/pkt_enqueue/dequeue) */
#include <pthread.h>
#include <unistd.h>  /* getpid */

/* ===================== 数据面 API 实现 (Wave2) =====================
 * 逐行等价两桩 ibverbs_stub.c::*_shm_init/*_pkt_enqueue/*_pkt_dequeue/*_alloc_unique_*
 * (契约: infra_isomorphism_diff_v1.0.md §1.2)。操作公共前缀, 沿用段内 creator_pid。
 *
 * 公共前缀镜像(字节等价两桩头前缀, 偏移 magic@0/creator_pid@4/lock@8/next_seq@48/
 * next_id@56, x86_64 glibc pthread_mutex_t=40B/align8)。仅供 hccp_shm_open 内部按
 * 偏移操作 creator 初始化, 不导出, 不持桩私有尾部(rdv[]/slots[])——slots[] 由桩持有。 */
typedef struct {
    uint32_t        magic;        /* @0 */
    pid_t           creator_pid;  /* @4 */
    pthread_mutex_t lock;         /* @8  (40B) */
    uint64_t        next_seq;     /* @48 */
    uint32_t        next_id;      /* @56 (rdma: next_qp_num ; urma: next_jetty_id) */
} hccp_shm_prefix_t;

void *hccp_shm_open(key_t key, size_t size, uint32_t magic)
{
    void *shm = NULL;

    /* 先用 size=0 探测既有段(避免段大小不匹配时 shmget 返回 EINVAL), 据 IPC_STAT 判定
     * 陈旧: 大小不符(结构体演进)或创建者已死 -> 销毁重建; 否则挂载既有段。 */
    int shmid = shmget(key, 0, 0666);
    if (shmid >= 0) {
        struct shmid_ds ds;
        int stale = 0;
        if (shmctl(shmid, IPC_STAT, &ds) == 0 && ds.shm_segsz != size) {
            stale = 1;   /* 结构体大小演进, 旧段不可用 */
        }
        if (!stale) {
            hccp_shm_prefix_t *tmp = (hccp_shm_prefix_t *)shmat(shmid, NULL, 0);
            if (tmp != (hccp_shm_prefix_t *)-1) {
                /* ★ 沿用段内 creator_pid 字段+kill 判 stale(非内核 shm_cpid, R1) */
                if (tmp->magic == magic && tmp->creator_pid != 0 &&
                    kill(tmp->creator_pid, 0) != 0) {
                    stale = 1;   /* 创建者已死, 陈旧段 */
                }
                shmdt(tmp);
            }
        }
        if (stale) {
            shmctl(shmid, IPC_RMID, NULL);
        } else {
            shm = shmat(shmid, NULL, 0);
            if (shm != (void *)-1) {
                hccp_shm_prefix_t *pfx = (hccp_shm_prefix_t *)shm;
                for (int spin = 0; pfx->magic != magic && spin < 5000; spin++) {
                    usleep(1000);
                }
                return shm;
            }
            shm = NULL;
        }
    }

    /* 抢占式创建新段 */
    shmid = shmget(key, size, IPC_CREAT | IPC_EXCL | 0666);
    if (shmid < 0) {
        /* 竞争失败: 兄弟进程已创建, 直接挂载并等待其初始化 */
        shmid = shmget(key, size, 0666);
        if (shmid < 0) return NULL;
        shm = shmat(shmid, NULL, 0);
        if (shm == (void *)-1) return NULL;
        hccp_shm_prefix_t *pfx = (hccp_shm_prefix_t *)shm;
        for (int spin = 0; pfx->magic != magic && spin < 5000; spin++) {
            usleep(1000);
        }
        return shm;
    }

    shm = shmat(shmid, NULL, 0);
    if (shm == (void *)-1) return NULL;
    /* creator 胜出: 清零整段(含 UB 的 rdv[]/slots[]), 初始化跨进程锁与公共前缀字段 */
    memset(shm, 0, size);

    hccp_shm_prefix_t *pfx = (hccp_shm_prefix_t *)shm;
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_setpshared(&attr, PTHREAD_PROCESS_SHARED);
    pthread_mutex_init(&pfx->lock, &attr);
    pthread_mutexattr_destroy(&attr);

    pfx->creator_pid = getpid();
    pfx->next_seq = 1;
    pfx->next_id = 1;
    __sync_synchronize();
    pfx->magic = magic;   /* 最后置位, 释放等待者 */
    return shm;
}

int hccp_pkt_enqueue(pthread_mutex_t *lock, hccp_pkt_slot_t *slots, uint32_t nslots,
                     uint64_t *next_seq, uint32_t dst_id, uint32_t src_id,
                     const uint8_t *data, uint32_t len)
{
    if (len > HCCP_PKT_MAX_MSG) len = HCCP_PKT_MAX_MSG;

    pthread_mutex_lock(lock);
    int found = -1;
    for (uint32_t i = 0; i < nslots; i++) {
        if (!slots[i].in_use) { found = (int)i; break; }
    }
    if (found < 0) {
        pthread_mutex_unlock(lock);
        return -1;   /* 环形队列满 */
    }
    hccp_pkt_slot_t *s = &slots[found];
    s->dst_id = dst_id;
    s->src_id = src_id;
    s->byte_len = len;
    s->seq = (*next_seq)++;
    /* 取 urma 的 data!=NULL 守卫(更安全, rdma 调用方传栈 buf 非空, 行为不变, R4) */
    if (len > 0 && data != NULL) memcpy(s->data, data, len);
    __sync_synchronize();
    s->in_use = 1;
    pthread_mutex_unlock(lock);
    return 0;
}

int hccp_pkt_dequeue(pthread_mutex_t *lock, hccp_pkt_slot_t *slots, uint32_t nslots,
                     uint32_t dst_id, hccp_pkt_slot_t *out)
{
    pthread_mutex_lock(lock);
    int pick = -1;
    uint64_t min_seq = (uint64_t)-1;
    for (uint32_t i = 0; i < nslots; i++) {
        hccp_pkt_slot_t *s = &slots[i];
        if (s->in_use && s->dst_id == dst_id && s->seq < min_seq) {
            min_seq = s->seq;
            pick = (int)i;
        }
    }
    if (pick < 0) {
        pthread_mutex_unlock(lock);
        return 0;
    }
    hccp_pkt_slot_t *s = &slots[pick];
    out->dst_id = s->dst_id;
    out->src_id = s->src_id;
    out->byte_len = s->byte_len;
    out->seq = s->seq;
    if (s->byte_len > 0) memcpy(out->data, s->data, s->byte_len);
    s->in_use = 0;
    s->byte_len = 0;   /* 不清 data(残留无害, byte_len=0 + in_use=0) */
    pthread_mutex_unlock(lock);
    return 1;
}

uint32_t hccp_alloc_unique_id(volatile uint32_t *next_id)
{
    return __sync_fetch_and_add(next_id, 1);
}

/* ===================== 块① 固定 VA 缓冲池 (seg_direct_rw Wave2, 上提自 urma.c) =====================
 * 逐行等价旧 urma.c:urma_buf_shm_init/hccp_test_alloc_shm_buf (Wave1 §1.1/§1.2/§1.4)。
 * 池段: KEY=HCCP_SHM_KEY_BUF(0x1234ABD0), 固定 VA=HCCP_BUF_SHM_ADDR(0x600000000000),
 * magic=HCCP_SHM_MAGIC_BUF(0x55524D42), schema = bitmap[HCCP_BUF_SLOTS] + slots[][HCCP_BUF_SIZE]。
 * ★ 固定 VA shmat 是跨进程 memcpy 合法性基石; 禁用 hccp_shm_open (其 shmat(NULL) 丢固定 VA, R2)。
 * 上提到 infra 使 hccp_shm_alloc/free 同时编入 liburma.so/libibverbs.so, 两桩共用池 (各 .so 各持
 * g_buf_pool 指针, 均指向同一共享段)。新增 hccp_shm_free (旧现状无 free, Wave1 N4)。 */
typedef struct {
    uint32_t        magic;        /* HCCP_SHM_MAGIC_BUF */
    pthread_mutex_t lock;         /* PTHREAD_PROCESS_SHARED */
    uint32_t        buf_in_use[HCCP_BUF_SLOTS];
    uint8_t         slots[HCCP_BUF_SLOTS][HCCP_BUF_SIZE];
} hccp_buf_pool_t;

static hccp_buf_pool_t *g_buf_pool = NULL;

void hccp_buf_pool_init(void)
{
    int shmid = shmget(HCCP_SHM_KEY_BUF, 0, 0666);
    if (shmid >= 0) {
        g_buf_pool = (hccp_buf_pool_t *)shmat(shmid, HCCP_BUF_SHM_ADDR, 0);
        if (g_buf_pool != (hccp_buf_pool_t *)-1 && g_buf_pool != NULL) {
            for (int spin = 0; g_buf_pool->magic != HCCP_SHM_MAGIC_BUF && spin < 5000; spin++) {
                usleep(1000);
            }
            return;
        }
        g_buf_pool = NULL;
    }

    shmid = shmget(HCCP_SHM_KEY_BUF, sizeof(hccp_buf_pool_t), IPC_CREAT | IPC_EXCL | 0666);
    if (shmid < 0) {
        shmid = shmget(HCCP_SHM_KEY_BUF, sizeof(hccp_buf_pool_t), 0666);
        if (shmid < 0) return;
        g_buf_pool = (hccp_buf_pool_t *)shmat(shmid, HCCP_BUF_SHM_ADDR, 0);
        if (g_buf_pool == (hccp_buf_pool_t *)-1 || g_buf_pool == NULL) { g_buf_pool = NULL; return; }
        for (int spin = 0; g_buf_pool->magic != HCCP_SHM_MAGIC_BUF && spin < 5000; spin++) {
            usleep(1000);
        }
        return;
    }

    g_buf_pool = (hccp_buf_pool_t *)shmat(shmid, HCCP_BUF_SHM_ADDR, 0);
    if (g_buf_pool == (hccp_buf_pool_t *)-1 || g_buf_pool == NULL) { g_buf_pool = NULL; return; }
    memset(g_buf_pool, 0, sizeof(*g_buf_pool));
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_setpshared(&attr, PTHREAD_PROCESS_SHARED);
    pthread_mutex_init(&g_buf_pool->lock, &attr);
    pthread_mutexattr_destroy(&attr);
    __sync_synchronize();
    g_buf_pool->magic = HCCP_SHM_MAGIC_BUF;
}

void *hccp_shm_alloc(size_t len)
{
    (void)len;   /* 当前定长槽位 HCCP_BUF_SIZE; len 仅留口, ≤4096 取单槽 (零回归, Wave1 §1.4) */
    if (g_buf_pool == NULL) {
        hccp_buf_pool_init();
    }
    if (g_buf_pool == NULL) return NULL;
    pthread_mutex_lock(&g_buf_pool->lock);
    void *ret = NULL;
    for (int i = 0; i < HCCP_BUF_SLOTS; i++) {
        if (!g_buf_pool->buf_in_use[i]) {
            g_buf_pool->buf_in_use[i] = 1;
            memset(g_buf_pool->slots[i], 0, HCCP_BUF_SIZE);
            ret = g_buf_pool->slots[i];
            break;
        }
    }
    pthread_mutex_unlock(&g_buf_pool->lock);
    return ret;
}

void hccp_shm_free(void *va)
{
    if (va == NULL || g_buf_pool == NULL) return;
    /* 按 va 计算 slot idx = (va - &slots[0]) / HCCP_BUF_SIZE; 越界 (非池内 va) → no-op */
    uint8_t *slots0 = &g_buf_pool->slots[0][0];
    uint8_t *p = (uint8_t *)va;
    if (p < slots0) return;
    size_t off = (size_t)(p - slots0);
    if (off % HCCP_BUF_SIZE != 0) return;   /* 非槽位起点 */
    int idx = (int)(off / HCCP_BUF_SIZE);
    if (idx < 0 || idx >= HCCP_BUF_SLOTS) return;
    pthread_mutex_lock(&g_buf_pool->lock);
    if (g_buf_pool->buf_in_use[idx]) {
        g_buf_pool->buf_in_use[idx] = 0;
    }
    pthread_mutex_unlock(&g_buf_pool->lock);
}

const char *hccp_seg_rw_name(hccp_seg_rw_kind_t k)
{
    switch (k) {
    case HCCP_SEG_RW_WRITE: return "WRITE";
    case HCCP_SEG_RW_READ:  return "READ";
    case HCCP_SEG_RW_SEND:
    default:                return "SEND";
    }
}

/* ===================== 段生命周期 API (stage1, 不变) ===================== */

int hccp_shm_purge_stale(key_t key, size_t expected_size, uint32_t magic)
{
    /* 1. 探测段是否存在 (size=0, 不创建)。段不存在 → 幂等返回。 */
    int shmid = shmget(key, 0, 0666);
    if (shmid < 0) {
        return 0;
    }

    /* 2. 取段元信息 (shm_cpid/shm_segsz)。探测失败 → 保守不动。 */
    struct shmid_ds ds;
    if (shmctl(shmid, IPC_STAT, &ds) != 0) {
        return 0;
    }

    /* 3. size 演进/异类段: 期望大小非 0 且与内核记录的 shm_segsz 不符 → 删。
     *    (跨 build 结构体演进, 或异类型段占用同 KEY) */
    if (expected_size != 0 && ds.shm_segsz != expected_size) {
        shmctl(shmid, IPC_RMID, NULL);
        return 1;
    }

    /* 4. 异类段兜底 (magic 校验): 期望 magic 非 0 时, 只读 attach 比首 4 字节。
     *    首字节不符 → 异类段 (如 0x1234ABCF 冲突未消除前的 urma/lite 错占) → 删。
     *    shmat 失败则跳过 magic 校验 (不据此删)。 */
    if (magic != 0) {
        const void *p = shmat(shmid, NULL, SHM_RDONLY);
        if (p != (const void *)-1) {
            /* shmat 返回页对齐地址, uint32_t 读取安全 */
            uint32_t head = *(const uint32_t *)p;
            shmdt(p);
            if (head != magic) {
                shmctl(shmid, IPC_RMID, NULL);
                return 1;
            }
        }
    }

    /* 5. 创建者已死 → 陈旧段。用内核 shm_cpid (权威源, 统一覆盖全 5 段, 含无
     *    creator_pid 字段的 h2d 段)。kill==0 存活保留; 失败且 ESRCH 才判死
     *    (EPERM 等表示进程在但无权限 → 不删)。 */
    int kret = kill(ds.shm_cpid, 0);
    int kerr = errno;
    if (kret != 0 && kerr == ESRCH) {
        shmctl(shmid, IPC_RMID, NULL);
        return 1;
    }

    /* 6. 活段, 保留 */
    return 0;
}

int hccp_shm_destroy(key_t key)
{
    int shmid = shmget(key, 0, 0666);
    if (shmid < 0) {
        return 0;
    }
    return (shmctl(shmid, IPC_RMID, NULL) == 0) ? 1 : 0;
}

void hccp_shm_destroy_all(void)
{
    /* 顺序无关: 各段独立 IPC_RMID。此处所有 host/device 子进程已退出
     * (fixture TearDown waitpid host, host 内 waitpid device, 见 Wave1 §1.2),
     * main 进程可能仍 attach h2d/urma/buf → 标记销毁, main 退出时释放。 */
    hccp_shm_destroy(HCCP_SHM_KEY_H2D);
    hccp_shm_destroy(HCCP_SHM_KEY_RDMA);
    hccp_shm_destroy(HCCP_SHM_KEY_UB);
    hccp_shm_destroy(HCCP_SHM_KEY_BUF);
    hccp_shm_destroy(HCCP_SHM_KEY_LITE);
}

void hccp_shm_purge_all(void)
{
    /* SetUp 预清理: 按 (KEY, expected_size, magic) 配对遍历全 5 段。
     * 净收益在 ibverbs/lite 两段的跨 run stale 清理 (其 dlopen 在 TEST_F 内,
     * SetUp 时尚未被本 run 创建, 若存在必为上次崩溃遗留)。
     * h2d/urma/buf 此时为 main 的活段 (creator=main 存活) → 保留。
     *
     * ★ Wave4 (seg_fix) 🔴-1 修复 (方向 C): buf 盲区 (Wave1 §2.5/§4.4) 已消除——
     *   Environment::SetUp 在本 purge_all 之后显式调 hccp_buf_pool_init() (见 main.cc),
     *   MAIN 进程显式接管 buf 池创建, 不再依赖 liburma 的 urma_shm_ctor constructor 在
     *   main 前跑。purge→init 顺序: 若 buf 段为上次崩溃遗留的 stale 段 (creator 已死),
     *   此处 purge_stale 先删之, 随后 hccp_buf_pool_init 新建干净段, 不复用脏 buf_in_use
     *   位图。本 purge 对 buf 活段仍保留 (size 符 + magic 符 + creator 活)。 */
    hccp_shm_purge_stale(HCCP_SHM_KEY_H2D,  HCCP_SHM_SIZE_H2D,  HCCP_SHM_MAGIC_H2D);
    hccp_shm_purge_stale(HCCP_SHM_KEY_RDMA, HCCP_SHM_SIZE_RDMA, HCCP_SHM_MAGIC_RDMA);
    hccp_shm_purge_stale(HCCP_SHM_KEY_UB,   HCCP_SHM_SIZE_UB,   HCCP_SHM_MAGIC_UB);
    hccp_shm_purge_stale(HCCP_SHM_KEY_BUF,  HCCP_SHM_SIZE_BUF,  HCCP_SHM_MAGIC_BUF);
    hccp_shm_purge_stale(HCCP_SHM_KEY_LITE, HCCP_SHM_SIZE_LITE, HCCP_SHM_MAGIC_LITE);
}
