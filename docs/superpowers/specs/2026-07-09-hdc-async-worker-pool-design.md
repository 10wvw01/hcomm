# HDC 异步 Session Worker Pool 划分设计

**日期**: 2026-07-09
**分支**: async-9.1.0
**状态**: 已批准，待实现

## 1. 概述

device 侧异步 HDC session 当前只有 1 个 worker 线程处理所有 opcode。当多个 socket 同时发送数据、建链、资源管理等任务并发时，单 worker 处理不过来。

本设计将异步 HDC session 的单一 worker 线程池按 opcode 类型划分为 **Socket 队列** 和 **UB/RDMA 队列**，每类各 1 个 worker，实现消息并行处理。同时为 opSec 限流结构体加锁，保证多 worker 下的线程安全。

## 2. 背景与问题

### 2.1 当前架构

device 侧异步 HDC session 消息处理链路：

```
RaAsyncPthread (1个接收线程)
  → RaHdcAsyncRecvPkt (阻塞接收)
  → RaAsyncHandlePkt
    → RaHdcPoolAddTask (加入线程池)

RaHdcThreadPool (1个worker, RA_POOL_THREAD_NUM=1)
  → RaHdcWorkerThread (cond_wait 等任务)
    → RaHdcHandleSendPkt
      → RaHandle (分发handler)     ← 可并行部分
      → RaHdcAsyncSendPkt (回传)   ← 串行(sendMutex)
```

### 2.2 问题

- **单 worker 瓶颈**: 所有 19 个异步 opcode（SOCKET_OP + RDMA_OP + OTHERS）都通过 1 个 worker 串行处理
- **单队列竞争**: 所有类型消息在同一个 `taskQueue` 中排队，互相阻塞
- 建链阶段 memorize 查询、状态机 send/recv、QP 创建全竞争同一个 worker

### 2.3 异步 HDC session 的 19 个 opcode

通过 `RaHdcSendMsgAsync` 发送的 opcode（`gRaAsyncOpHandle[]` 定义）：

| opModule | opcode | 数量 |
|----------|--------|:---:|
| SOCKET_OP | SOCKET_SEND, SOCKET_RECV, SOCKET_LISTEN_START/STOP, SOCKET_CONN, GET_SOCKET_MEMORIZE, SOCKET_CLOSE | 7 |
| RDMA_OP | GET_EID_BY_IP, LMEM_REG/UNREG, CTX_QP_CREATE/DESTROY/IMPORT/UNIMPORT, GET_TP_INFO_LIST/ATTR, SET_TP_ATTR, CTX_QP_DESTROY_BATCH | 11 |
| OTHERS | HDC_SESSION_CLOSE | 1 |

### 2.4 同步 vs 异步 HDC session

device 侧有两条独立的 HDC session（物理通道），通过不同 session 区分同步/异步消息：

| | 同步 HDC session | 异步 HDC session |
|---|:---:|:---:|
| 结构体 | `gHdcServer[chipId]` | `gHdcAsync[chipId]` |
| 接收线程 | `RaPthread` (hccp_ra) | `RaAsyncPthread` (hccp_ra_async) |
| 处理方式 | 接收线程直接处理 | 线程池 worker 处理 |
| 有 worker? | 否 | 是（当前 1 个） |
| 回传方式 | `RaSendPkt` (同步) | `RaHdcAsyncSendPkt` (异步) |
| host 侧行为 | 阻塞等待回传 | 立即返回，轮询 reqHandle |

**队列划分只影响异步 HDC session 的线程池**。同步 HDC session 不走线程池，不受影响。

## 3. 设计方案

### 3.1 方式B：新增独立分类函数，不改表结构

device 侧 `RaOpHandle` 结构（ra_adp.h:47）没有 `opModule` 字段，`gRaOpHandle[]` 表有 100+ 行。方式B 不碰表结构，新增独立分类函数 `RaGetQueueType(opcode)` 按 opcode 判断队列类型。

选择方式B 而非方式A（扩展表结构）的理由：
- 改动量小：不碰 100+ 行的 `gRaOpHandle[]` 表
- 效率高：switch 是 O(1)，不需要遍历表
- 影响面小：只涉及 `ra_adp_async.h` 和 `ra_adp_async.c` 两个文件

### 3.2 队列划分：Socket / UB-RDMA

按 `opModule` 划分为两类队列：

| 队列 | opModule | opcode | 特征 |
|------|:---:|--------|------|
| Socket 队列 | SOCKET_OP | SOCKET_SEND, SOCKET_RECV, SOCKET_CLOSE, LISTEN_START/STOP, CONN, GET_SOCKET_MEMORIZE | TCP socket 操作 |
| UB/RDMA 队列 | RDMA_OP + OTHERS | CTX_QP_CREATE/DESTROY/IMPORT, LMEM_REG/UNREG, GET_TP_INFO/ATTR, GET_EID_BY_IP, SESSION_CLOSE | 本地硬件操作/查表 |

### 3.3 可扩展控制方案

#### 3.3.1 队列类型枚举

```c
// ra_adp_async.h

enum RaQueueType {
    RA_QUEUE_SOCKET = 0,   // Socket 队列
    RA_QUEUE_RDMA = 1,     // UB/RDMA 队列
    RA_QUEUE_TYPE_NUM,     // 自动 = 2，新增类型时自动增长
};
```

#### 3.3.2 worker 数目宏

```c
// ra_adp_async.h

#define RA_WORKER_NUM_PER_POOL 1U  // 每个 pool 的 worker 数，所有 pool 统一
```

- pool 数 = `RA_QUEUE_TYPE_NUM`（随枚举自动增长）
- 总 worker 数 = `RA_QUEUE_TYPE_NUM * RA_WORKER_NUM_PER_POOL`（自动计算）

#### 3.3.3 结构体设计

```c
// ra_adp_async.h

struct RaHdcAsyncInfo {
    HDC_SESSION hdcSession;
    pthread_mutex_t sendMutex;
    struct RaHdcOpSec opSec;                           // 保持单一 opSec（加锁保护）
    struct RaHdcThreadPool *pools[RA_QUEUE_TYPE_NUM];   // pool 数组，随枚举自动扩展
};
```

#### 3.3.4 未来扩展指南

新增队列类型（如 DATA_OP）只需 **2 处改动**，其余代码零改动：

```c
// 改动1：枚举加一项
enum RaQueueType {
    RA_QUEUE_SOCKET = 0,
    RA_QUEUE_DATA = 1,      // 新增
    RA_QUEUE_RDMA = 2,
    RA_QUEUE_TYPE_NUM,      // 自动 = 3
};

// 改动2：分类函数加 case
STATIC enum RaQueueType RaGetQueueType(unsigned int opcode)
{
    switch (opcode) {
        case RA_RS_SOCKET_SEND:     // 从 SOCKET 移到 DATA
        case RA_RS_SOCKET_RECV:
        case RA_RS_SOCKET_CLOSE:
            return RA_QUEUE_DATA;
        case RA_RS_SOCKET_LISTEN_START:
        // ...
            return RA_QUEUE_SOCKET;
        default:
            return RA_QUEUE_RDMA;
    }
}

// 以下代码零改动：
// - pools[RA_QUEUE_TYPE_NUM] 自动变 3 元素数组
// - 循环创建/销毁 pool 自动适应
// - RaAsyncHandlePkt 的 pools[queueType] 自动适应
// - opSec 加锁不变
```

### 3.4 分类函数

```c
// ra_adp_async.c

STATIC enum RaQueueType RaGetQueueType(unsigned int opcode)
{
    switch (opcode) {
        case RA_RS_SOCKET_SEND:
        case RA_RS_SOCKET_RECV:
        case RA_RS_SOCKET_LISTEN_START:
        case RA_RS_SOCKET_LISTEN_STOP:
        case RA_RS_SOCKET_CONN:
        case RA_RS_GET_SOCKET_MEMORIZE:
        case RA_RS_SOCKET_CLOSE:
            return RA_QUEUE_SOCKET;
        default:
            return RA_QUEUE_RDMA;
    }
}
```

### 3.5 分发逻辑

```c
// ra_adp_async.c — RaAsyncHandlePkt

STATIC void RaAsyncHandlePkt(unsigned int chipId, void *recvBuf, unsigned int recvLen)
{
    struct MsgHead *recvMsgHead = (struct MsgHead *)recvBuf;
    if (recvMsgHead->opcode == RA_RS_HDC_SESSION_CLOSE) {
        (void)RaHdcHandleSendPkt(chipId, recvBuf, recvLen);
        // ... close session 逻辑（保持不变）
        return;
    }

    enum RaQueueType queueType = RaGetQueueType(recvMsgHead->opcode);
    RaHdcPoolAddTask(gHdcAsync[chipId].pools[queueType], RaHdcHandleSendPkt,
                     chipId, recvBuf, recvLen);
}
```

### 3.6 创建/销毁 pool

```c
// ra_adp_async.c — RaRsAsyncHdcSessionConnect (创建)
unsigned int i;
for (i = 0; i < RA_QUEUE_TYPE_NUM; i++) {
    gHdcAsync[phyId].pools[i] = RaHdcPoolCreate(asyncData->txData.queueSize,
                                                 RA_WORKER_NUM_PER_POOL);
    if (gHdcAsync[phyId].pools[i] == NULL) {
        hccp_err("ra_hdc_pool_create failed, queueType:%u, phyId:%u", i, phyId);
        goto create_pool_err;
    }
}
// ... 成功继续
return 0;

create_pool_err:
    for (unsigned int j = 0; j < i; j++) {
        RaHdcPoolDestroy(gHdcAsync[phyId].pools[j]);
        gHdcAsync[phyId].pools[j] = NULL;
    }
    *opResult = -ESYSFUNC;
    return 0;

// ra_adp_async.c — RaRsAsyncHdcSessionClose (销毁)
for (unsigned int i = 0; i < RA_QUEUE_TYPE_NUM; i++) {
    RaHdcPoolDestroy(gHdcAsync[phyId].pools[i]);
    gHdcAsync[phyId].pools[i] = NULL;
}
```

### 3.7 threadNum 参数处理

当前 host 侧下发 `RA_POOL_THREAD_NUM = 1`（ra_hdc_async.c:285），device 侧用它创建 pool。改为 `RA_WORKER_NUM_PER_POOL` 后：
- device 侧不再用 host 下发的 `threadNum`，用自己的宏
- host 侧 `RA_POOL_THREAD_NUM` 保留（兼容性，参数检查仍通过）
- `MAX_POOL_THREAD_NUM = 2` 限制仍满足（`RA_WORKER_NUM_PER_POOL = 1`）

## 4. opSec 加锁设计

### 4.1 opSec 的作用

opSec 是 token bucket 限流 + 日志抑制机制（ra_adp.c:1476-1527 `RaGetOpRight`）：

- **限流**: `TOKEN_RATE = 400` tokens/ms，`BUCKET_DEPTH = 2048`，每条消息消耗 1 token，耗尽则拒绝
- **日志抑制**: `lastOpcode`/`lastOpcodeCnt` 记录上次 opcode，高频重复时跳过日志

opSec 有两份（per-chipId）：
- 同步 session: `gHdcServer[chipId].opSec`（`isAsyncOp = false`）
- 异步 session: `gHdcAsync[chipId].opSec`（`isAsyncOp = true`）

队列划分只影响异步 session 的 opSec——两个 worker 共享同一份。

### 4.2 加锁方案

在 `RaHdcOpSec` 结构体新增 `pthread_mutex_t mutex`，在 `RaGetOpRight` 中加锁保护 `tokenNum`/`tLast`/`lastOpcode`/`lastOpcodeCnt`。

#### 4.2.1 结构体改动

```c
// ra_adp_async.h — RaHdcOpSec 新增 mutex

struct RaHdcOpSec {
    pthread_mutex_t mutex;  /* ONLY locked/unlocked in RaGetOpRight().
                               NEVER extend to handler or RaHdcAsyncSendPkt. */
    struct timeval tLast;
    unsigned long long tokenNum;
    unsigned int cfgOpNum;
    bool isAsyncOp;
    unsigned int lastOpcode;
    unsigned int lastOpcodeCnt;
};
```

#### 4.2.2 初始化/销毁

```c
// ra_adp.c — RaHdcInitOpSec (line 1912)
void RaHdcInitOpSec(struct RaHdcOpSec *opSec, unsigned long long tokenNum, bool isAsyncOp)
{
    pthread_mutex_init(&opSec->mutex, NULL);
    opSec->tokenNum = tokenNum;
    opSec->cfgOpNum = 0;
    opSec->tLast.tv_sec = 0;
    opSec->tLast.tv_usec = 0;
    opSec->isAsyncOp = isAsyncOp;
}

// ra_adp_async.c — RaHwAsyncDeinit (line 196) 补 destroy（异步 session）
void RaHwAsyncDeinit(void)
{
    pthread_mutex_destroy(&gHdcAsync[gHdcAsyncInitPara.chipId].opSec.mutex);
    pthread_mutex_destroy(&gHdcAsync[gHdcAsyncInitPara.chipId].sendMutex);
    pthread_mutex_destroy(&gHdcAsyncInitPara.mutex);
}

// ra_adp.c — RaHwHdcDeinit (line 2079) 补 destroy（同步 session）
STATIC void RaHwHdcDeinit(void)
{
    // ... 原有逻辑不变 ...
    pthread_mutex_destroy(&gHdcServer[chipId].opSec.mutex);  // 新增
    pthread_mutex_destroy(&gHdcInitPara.mutex);
}
```

**注意**: `RaHdcInitOpSec` 和 `RaGetOpRight` 是同步/异步 session 共用的函数。加了 mutex 后，两个 session 的 opSec 都会初始化 mutex 和加锁。同步 session 是单线程（`RaPthread`），加锁无竞争，开销可忽略（约 10-20ns）。两个 session 的 mutex destroy 分别在各自的 deinit 路径中：异步 session 在 `RaHwAsyncDeinit`，同步 session 在 `RaHwHdcDeinit`。

#### 4.2.3 RaGetOpRight 加锁

```c
// ra_adp.c — RaGetOpRight (line 1476)

/*
 * Token bucket 限流 + 日志抑制。
 * opSec->mutex 的 lock/unlock 严格限于本函数内部。
 * 绝不可扩展到 handler（gRaOpHandle[].opHandle）或 RaHdcAsyncSendPkt，
 * 否则会与 connMutex/sendMutex 形成嵌套，引入死锁风险。
 */
STATIC void RaGetOpRight(struct RaHdcOpSec *opSec, unsigned int opcode,
                          unsigned int asyncReqId, int *right)
{
    long timeInterval = 0;
    struct timeval tCur;
    int exeRight;
    int ret;

    // gettimeofday 移到锁外（减少持锁时长）
    ret = gettimeofday(&tCur, NULL);
    if (ret) {
        *right = OP_RIGHT_QUERY_ERR;
        hccp_err("ra gettimeofday failed ret[%d].", ret);
        return;  // 锁前 return，不需要解锁
    }

    pthread_mutex_lock(&opSec->mutex);

    RaTimeInterval(&tCur, &opSec->tLast, &timeInterval);
    opSec->tLast = (timeInterval < 0) ? tCur : opSec->tLast;
    timeInterval = (timeInterval < 0) ? 0 : timeInterval;
    opSec->tLast = (timeInterval == 0) ? opSec->tLast : tCur;
    opSec->tokenNum += timeInterval * TOKEN_RATE;

    if (opSec->tokenNum == 0) {
        *right = HAVE_NOT_OP_RIGHT;
        hccp_err("ra handle have not op right. opcode[%u].", opcode);
        goto cleanup;
    }

    exeRight = HAVE_OP_RIGHT;
    opSec->tokenNum = opSec->tokenNum - 1;
    opSec->tokenNum = (opSec->tokenNum > BUCKET_DEPTH) ? BUCKET_DEPTH : opSec->tokenNum;

    if (RaIsOpcodeLogSuppressed(opSec->lastOpcode) && opSec->lastOpcode != opcode) {
        hccp_dbg("lastOpcode[%u], exeRight[%d], tokenNum[%llu], cfgOpNum[%u], lastOpcodeCnt[%u]",
            opSec->lastOpcode, exeRight, opSec->tokenNum, opSec->cfgOpNum, opSec->lastOpcodeCnt);
    } else if (RaIsOpcodeLogSuppressed(opcode)) {
        goto out;
    }

    if (opSec->isAsyncOp) {
        hccp_dbg("opcode[%u], reqId[%u], exeRight[%d], tokenNum[%llu], cfgOpNum[%u]",
            opcode, asyncReqId, exeRight, opSec->tokenNum, opSec->cfgOpNum);
    } else {
        hccp_dbg("opcode[%u], exeRight[%d], tokenNum[%llu], cfgOpNum[%u]",
            opcode, exeRight, opSec->tokenNum, opSec->cfgOpNum);
    }

out:
    opSec->lastOpcodeCnt = (opcode == opSec->lastOpcode) ? (opSec->lastOpcodeCnt + 1) :
        (RaIsOpcodeLogSuppressed(opcode) ? 1 : 0);
    opSec->lastOpcode = opcode;
    *right = exeRight;

cleanup:
    pthread_mutex_unlock(&opSec->mutex);
    return;
}
```

## 5. 线程安全分析

### 5.1 opSec 锁嵌套/死锁分析（subagent 确认）

**结论: 不存在死锁风险**（前提: opSec->mutex 锁范围严格限于 `RaGetOpRight` 函数内部）

锁获取顺序图:

```
worker 线程:  poolMutex(取task,已释放) → [opSec->mutex(RaGetOpRight内,释放)] → connMutex(handler内) → sendMutex(RaHdcAsyncSendPkt)
建链线程:     connMutex(锁外调SignalIfDone) → ctx->mutex → callback → sendMutex(RaHdcAsyncSendPkt)
                                    ↑ opSec->mutex 不出现在建链线程，无交叉
```

关键发现:
- `RaGetOpRight` 是 STATIC 函数，唯一调用点 = `RaHandle:1714`
- opSec->mutex 在 `RaGetOpRight` 内获取释放，与 handler 的 connMutex 和 `RaHdcAsyncSendPkt` 的 sendMutex 不嵌套
- rdma_service 层不回调 `RaHandle`/`RaGetOpRight`，不存在反向获取
- 唯一嵌套: opSec->mutex → 日志库锁（单向安全）

### 5.2 opSec->mutex 范围保证

| 保证层面 | 机制 | 强度 |
|---------|------|:---:|
| 结构保证 | `RaGetOpRight` 独立函数，lock/unlock 在函数内，`RaHandle` 中 `RaGetOpRight` 和 handler 顺序执行不嵌套 | 强 |
| STATIC 约束 | `RaGetOpRight` 是 STATIC，唯一调用点 `RaHandle` | 中 |
| 注释约束 | 结构体 + 函数头注释明确锁范围 | 弱 |
| grep 验证 | review 时确认 lock/unlock 只在 `RaGetOpRight` | 弱 |

**风险红线**: 绝不可将 opSec->mutex 扩展到包裹 handler（`gRaOpHandle[].opHandle`）或 `RaHdcAsyncSendPkt`。

### 5.3 其他多线程竞争变量（subagent 确认）

**结论: 除 opSec 外，没有其他需要加锁的全局变量/结构体**

| 分类 | 变量/结构体 | 说明 |
|------|-----------|------|
| 只读（安全） | `gRaOpHandle[]`, `gSocketOps`, `gRaRsCtxOps` | 初始化后不变，2 worker 同时遍历安全 |
| 已有锁保护（安全） | `sendMutex`, `connMutex`, `poolMutex`, `ctx->mutex`, `connectTrigSem` | 均有对应 mutex/信号量保护 |
| 线程私有（安全） | `gRsCb`(`__thread`), `RsHdcSocketSend` 的 buf(`static __thread`) | 每线程独立副本 |
| 需要加锁 | `opSec`(`tokenNum`/`lastOpcode`等) | 本次加锁 |

两个潜在隐患（当前安全，非本次引入）:
1. `gRsCb->connCb.scopeId`: IPv6 无锁写，但 Socket 类单 worker 串行，实际安全
2. `gRsCb->memorizeSendCallback`: init 阶段无锁写，靠时序保证

## 6. pool/worker 职责划分

保持当前架构不变:

| 组件 | 职责 | 说明 |
|------|------|------|
| pool | 任务收集（`RaHdcPoolAddTask`）+ 任务分发（`RaHdcWorkerThread` 取 task） | pool 内部有 `poolMutex` + `condition` 保护 |
| worker | 执行 task（`RaHdcHandleSendPkt` = `RaHandle` 处理 + `RaHdcAsyncSendPkt` 回传）+ free recvBuf | worker 既干活又回传结果 |

`sendMutex` 已有锁保护，两个 worker 串行回传但持锁时间短（HDC send 快）。

## 7. 完整改动清单

### 7.1 涉及文件（仅 2 个）

| # | 文件 | 改动内容 | 决策 |
|:---:|------|---------|:---:|
| 1 | `ra_adp_async.h` | 新增 `enum RaQueueType` + `RA_WORKER_NUM_PER_POOL` 宏 | 决策5 |
| 2 | `ra_adp_async.h` | `RaHdcAsyncInfo.pool` → `pools[RA_QUEUE_TYPE_NUM]` | 决策5 |
| 3 | `ra_adp_async.h` | `RaHdcOpSec` 新增 `pthread_mutex_t mutex` | 决策1 |
| 4 | `ra_adp_async.c` | 新增 `RaGetQueueType` 分类函数 | 决策5 |
| 5 | `ra_adp_async.c` | `RaAsyncHandlePkt` 用 `pools[queueType]` 分发 | 决策5 |
| 6 | `ra_adp_async.c` | `RaRsAsyncHdcSessionConnect` 循环创建 pool，用 `RA_WORKER_NUM_PER_POOL` | 决策5 |
| 7 | `ra_adp_async.c` | `RaRsAsyncHdcSessionClose` 循环销毁 pool | 决策5 |
| 8 | `ra_adp_async.c` | `RaHwAsyncDeinit` 补 `pthread_mutex_destroy(&opSec.mutex)`（异步 session） | 决策1 |
| 9 | `ra_adp.c` | `RaHdcInitOpSec` 补 `pthread_mutex_init(&opSec->mutex)` | 决策1 |
| 10 | `ra_adp.c` | `RaGetOpRight` 加锁（`goto cleanup` 统一释放，`gettimeofday` 移锁外） | 决策1 |
| 11 | `ra_adp.c` | `RaHwHdcDeinit` 补 `pthread_mutex_destroy(&gHdcServer[chipId].opSec.mutex)`（同步 session） | 决策1 |

### 7.2 不碰的文件

| 文件 | 原因 |
|------|------|
| `ra_adp.h` / `RaOpHandle` 结构 | 方式B 不改表结构 |
| `ra_adp.c` / `gRaOpHandle[]`（100+ 行） | 方式B 不改表 |
| `ra_adp_pool.c` / `ra_adp_pool.h` | 线程池实现不变，复用现有 pool |
| `ra_rs_comm.h` / `RA_POOL_THREAD_NUM` | 用 `RA_WORKER_NUM_PER_POOL` 代替，host 侧参数保留兼容 |

### 7.3 资源开销

| | 改前 | 改后 |
|---|:---:|:---:|
| pool 数 | 1 | 2（`RA_QUEUE_TYPE_NUM`） |
| worker 数 | 1 | 2（`RA_QUEUE_TYPE_NUM * RA_WORKER_NUM_PER_POOL`） |
| 接收线程 | 1（`RaAsyncPthread`） | 1（不变） |
| 新增 mutex | 0 | 1（`opSec.mutex`） |
| 总线程数 | 2（接收+worker） | 3（接收+2 worker） |

### 7.4 完整文件路径

| 文件 | 完整路径 |
|------|---------|
| ra_adp_async.h | `src/base_comm/resources/hccp/rdma_agent/adapter/async/ra_adp_async.h` |
| ra_adp_async.c | `src/base_comm/resources/hccp/rdma_agent/adapter/async/ra_adp_async.c` |
| ra_adp.c | `src/base_comm/resources/hccp/rdma_agent/adapter/ra_adp.c` |
| ra_adp.h | `src/base_comm/resources/hccp/rdma_agent/adapter/ra_adp.h` |

## 8. 架构总览

```
┌─────────────── Device 侧异步 HDC session ──────────────────┐
│                                                             │
│  RaAsyncPthread (1个接收线程)                                │
│    → RaHdcAsyncRecvPkt (阻塞接收)                            │
│    → RaAsyncHandlePkt                                        │
│      → RaGetQueueType(opcode)  ← 分类函数(方式B)              │
│      ├─ SOCKET_OP → pools[RA_QUEUE_SOCKET]                   │
│      └─ RDMA_OP   → pools[RA_QUEUE_RDMA]                    │
│                                                               │
│  pools[RA_QUEUE_SOCKET] (1 worker)     pools[RA_QUEUE_RDMA] (1 worker)
│    └─ worker:                        └─ worker:               │
│         RaHdcHandleSendPkt                RaHdcHandleSendPkt  │
│           → RaHandle                        → RaHandle        │
│             → RaGetOpRight [opSec.mutex]     → RaGetOpRight   │
│             → handler (connMutex)           → handler         │
│           → RaHdcAsyncSendPkt [sendMutex]   → RaHdcAsyncSendPkt│
│                                                               │
└─────────────────────────────────────────────────────────────┘
```

## 9. 构建验证

```bash
source /home/zhq/cann_tool/cann/set_env.sh
cd /home/zhq/code/learn/hcomm && bash build.sh
```

## 10. 决策记录

| 决策 | 内容 | 理由 |
|------|------|------|
| 决策1 | opSec 加锁方案1（mutex 保护 RaGetOpRight） | 保持 opSec 语义不变，锁开销可忽略 |
| 决策2 | subagent 确认锁嵌套/死锁安全 | opSec->mutex 限于 RaGetOpRight 内，不与 connMutex/sendMutex 嵌套 |
| 决策3 | subagent 确认无其他竞争变量 | 除 opSec 外所有共享点已有锁保护或只读 |
| 决策4 | pool/worker 保持当前架构 | worker 既干活又回传，sendMutex 已有锁保护 |
| 决策5 | 宏/变量控制方案（enum + RA_WORKER_NUM_PER_POOL） | 新增队列类型只需 2 处改动，其余代码零改动 |
