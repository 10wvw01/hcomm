# HcommWriteWithNotifyOnThread —— 从 API 到硬件 SQE 下发全链路

> 本文只讲 `HcommWriteWithNotifyOnThread` 这一个接口（AICPU_TS 场景），一步步追到硬件 SQE 下发。每段代码都附带指向源文件对应位置的链接。
>
> 建议先读 [NotifyRecord 全链路](HcommChannelNotifyRecordOnThread_sqe_flow.md)——本文大量与之对照，重复的底层步骤会简写并指向那份文档。

---

## 核心结论先行

`HcommWriteWithNotifyOnThread` = **一次操作同时做两件事：写数据 + 发通知**。对比：

| 接口 | 做什么 | 下发的 WQE |
|------|--------|-----------|
| `HcommWriteOnThread` | 只写数据 | 纯 WRITE |
| `HcommChannelNotifyRecordOnThread` | 只发通知 | 一个小写（把通知值写到对端 notify 内存） |
| **`HcommWriteWithNotifyOnThread`** | **写数据 + 发通知** | **数据 WQE + notify（UB 融合成一个，RoCE 拆成两个）** |

UB 和 RoCE 的实现策略不同（后面详述）：
- **UB**：把数据的**最后一片**和 notify **融合成一个 `WRITE_WITH_NOTIFY` WQE**（96 字节，占两个 wqebb），前面的数据片是普通 WRITE。
- **RoCE**：先下发数据 WRITE WQE，再**追加一个独立的 notify WQE**（两个 WQE），最后一个 doorbell。

两者最终都只敲**一次** doorbell，把整批 WQE 一起通知给网卡。

---

## 全景图

```
HcommWriteWithNotifyOnThread                            [API 入口]
  │  channel(uint64_t) → BaseTransportLiteImpl*（虚函数分派）
  │  src/dst/len → RmaBufferLite(本地) + Buffer(远端)
  │  remoteNotifyIdx → WithNotifyIn
  ▼
UbTransportLiteImpl::WriteWithNotify   ← UB 通道
  或
RoceTransportLiteImpl::WriteWithNotify ← RoCE 通道
  │
  ├─① 写数据 WQE + notify WQE 到网卡 SQ                 [构造并写 WQE]
  │     UB:   WriteWithNotify → 前片 WRITE + 尾片 WRITE_WITH_NOTIFY（融合）
  │     RoCE: DoSliceWrite(数据) + NotifyRecord(notify)（两个 WQE）
  │
  └─② 敲门铃 SQE 到 RTS SQ                              [同 NotifyRecord]
        UB:   UbDbSend（DOORBELL 型）
        RoCE: RdmaDbSend（WRITE_VALUE 型）
        └─ RefreshInfo → LaunchTask → ConfigSqTail → halSqCqConfig【触发芯片】
```

结构和 NotifyRecord 完全同构（两个队列：网卡 SQ + RTS SQ），差别只在①里多写了"数据"这一块，以及数据和 notify 怎么组合。

---

## 第 0 步：API 入口

**文件**：[aicpu_ts_primitives_c_adpt.cc:549](../../../src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc#L549)

```cpp
int32_t HcommWriteWithNotifyOnThread(ThreadHandle thread, ChannelHandle channel, void *dst, const void *src,
    uint64_t len, uint32_t remoteNotifyIdx)
{
    CHK_PTR_NULL(dst);
    CHK_PTR_NULL(src);
    AddThread(thread);
    Thread *const threadPtr = reinterpret_cast<Thread *>(thread);
    CHK_PTR_NULL(threadPtr);

    if (threadPtr->IsDeviceA5()) {
        auto *const transportLitePtr = reinterpret_cast<Hccl::BaseTransportLiteImpl *>(channel);
        auto *const streamLitePtr = static_cast<Hccl::StreamLite *>(threadPtr->GetStreamLitePtr());

        Hccl::RmaBufferLite locRmaBuf;
        ret = transportLitePtr->BuildLocRmaBufferLite(reinterpret_cast<uintptr_t>(src), len, locRmaBuf);  // 本地描述符
        const Hccl::Buffer rmtBuf{reinterpret_cast<uintptr_t>(dst), len};                                 // 远端描述符
        Hccl::WithNotifyIn withNotify{Hccl::TransportNotifyType::NORMAL, remoteNotifyIdx};                // 通知信息
        EXCEPTION_CATCH(transportLitePtr->WriteWithNotify(locRmaBuf, rmtBuf, withNotify, *streamLitePtr),
            ret = HCCL_E_INTERNAL);
    }
    // ...
}
```

和 NotifyRecord 的入口差异：
- 多了 `dst/src/len`（真实数据地址和长度）和 `CHK_PTR_NULL(dst/src)` 校验。
- `BuildLocRmaBufferLite`：把本地 `src` 地址查内存注册表，构建成带访问凭证的 `RmaBufferLite`（本地描述符）。
- `Buffer rmtBuf{dst, len}`：远端数据内存描述符。
- `WithNotifyIn{NORMAL, remoteNotifyIdx}`：把通知类型和对端 notify 索引打包。
- 调用 `WriteWithNotify`，把这三样一起传下去。

> `BuildLocRmaBufferLite` / `Buffer` / `WithNotifyIn` 的细节见 [数据面接口深度解析 Q5](qa_archive_data_plane_apis.md)，此处不展开。

### 新增：`RmaBufferLite` —— 本地 RMA 缓冲区描述符

```cpp
class RmaBufferLite {
    u64 addr_{0};       // 起始地址
    u64 size_{0};       // 大小
    u32 lkey_{0};       // 本地访问密钥
    u32 tokenId_{0};    // 令牌 ID（非 lkey 协议用）
    u32 tokenValue_{0}; // 令牌值
};
```

`RmaBufferLite` 不是真实内存块，而是一个**描述符**，告诉硬件"从哪读数据、读多长、用什么密钥访问"。它封装了 A5 设备上 RMA（Remote Memory Access）操作所需的全部本地信息。NotifyRecord 不需要它，因为它发的是 0 字节空消息；WriteWithNotify 需要搬移真实数据。

### 新增：`BuildLocRmaBufferLite` —— 原始指针 → RMA 描述符

```cpp
ret = transportLitePtr->BuildLocRmaBufferLite(
    reinterpret_cast<uintptr_t>(src), len, locRmaBuf);
```

`src` 是 `const void *`，先 `reinterpret_cast` 转成 `uintptr_t`（C++ 中指针转整数的安全方式），然后 `BuildLocRmaBufferLite` 根据地址和长度查内存注册表，填充 `locRmaBuf` 的 `addr_`、`size_`、`lkey_` 等字段。如果地址不在已注册的内存范围内，返回错误。

### 新增：`Hccl::Buffer` —— 远端缓冲区描述符

```cpp
class Buffer {
    uintptr_t   addr_{0};
    std::size_t size_{0};
    HcclMemType memType_{HCCL_MEM_TYPE_DEVICE};
};
```

```cpp
const Hccl::Buffer rmtBuf{reinterpret_cast<uintptr_t>(dst), len};
```

`Buffer` 是**远端**内存的描述符，与 `RmaBufferLite`（本地）形成对称：

| | RmaBufferLite（本地） | Buffer（远端） |
|---|---|---|
| 谁的内存 | 本端 | 对端 |
| 需要 lkey 吗 | ✅（本地访问密钥） | ❌（远端 rkey 由 Channel 管理） |
| 创建方式 | `BuildLocRmaBufferLite`（查表） | 直接用 `{addr, len}` 构造 |

### 新增：`WithNotifyIn` —— 通知信息封装

```cpp
struct WithNotifyIn {
    TransportNotifyType notifyType_{NORMAL};
    u32 index_{0};        // Notify 索引
    u32 userData_{0};     // 用户自定义数据
};
```

```cpp
Hccl::WithNotifyIn withNotify{Hccl::TransportNotifyType::NORMAL, remoteNotifyIdx};
```

把通知类型和远端索引包装成结构体。NotifyRecord 直接传 `remoteNotifyIdx`，这里多一层封装——因为 WriteWithNotify 同时做"写数据 + 发通知"，参数更复杂。
---

## 第 1 步（UB 路径）：传输层 WriteWithNotify

**文件**：[ub_transport_lite_impl.cc:893](../../../src/legacy/ascend950/unified_platform/resource/transport/aicpu/ub_transport_lite_impl.cc#L893)

```cpp
void UbTransportLiteImpl::WriteWithNotify(const RmaBufferLite &loc, const Buffer &rmt,
                                          const WithNotifyIn &withNotify, const StreamLite &stream)
{
    SqeConfigLite cfg;
    SetFenceConfig(cfg);
    u64 notifyData = 1;                                    // ★通知值，固定 1

    auto locRmaBufSlicelite = GetRmaBufSlicelite(loc);      // 本地数据切片
    auto rmtRmaBufSlicelite = GetRmtRmaBufSliceLite(rmt);   // 远端数据切片
    auto rmtNotifySliceLite = GetRmtNotifySliceLite(withNotify.index_);  // 对端 notify 内存
    connVec[0]->WriteWithNotify(locRmaBufSlicelite, rmtRmaBufSlicelite, cfg, connOut,
                                rmtNotifySliceLite, stream, notifyData);  // ① 写数据+notify WQE
    BuildUbDbSendTask(stream, connVec[0]->GetUbJettyLiteId(), connOut.pi); // ② 敲门铃

    // ... 维测旁路（IsReportTask/AddTaskCallback），正常跑跳过 ...
}
```

比 NotifyRecord 的 `Post` 多了：
- `SetFenceConfig(cfg)`：如果上一次操作设了 fence 标志，这里配保序（`UB_FENCE_ENABLED`/`STRONG_ORDER`），用完清掉。
- 三个切片：本地数据、远端数据、对端 notify——因为要同时描述"数据写哪"和"通知发哪"。

**文件**：[ub_transport_lite_impl.cc（SetFenceConfig）](../../../src/legacy/ascend950/unified_platform/resource/transport/aicpu/ub_transport_lite_impl.cc)

```cpp
void UbTransportLiteImpl::SetFenceConfig(SqeConfigLite &cfg)
{
    if (fence_) {
        cfg.fence = UB_FENCE_ENABLED;    // 使能保序：等前面的操作完成才执行本次
        cfg.placeOdr  = UB_STRONG_ORDER;
        cfg.compOrder = UB_COMPLETION;
    }
    fence_ = false;
}
```

---

## 第 2 步（UB 路径）：构造数据 WQE + 融合 notify 的 WQE

### 2.1 UbConnLite::WriteWithNotify —— 分片，尾片带 notify

**文件**：[ub_conn_lite.cc:401](../../../src/legacy/ascend950/unified_platform/resource/connection/aicpu/ub_conn_lite.cc#L401)

```cpp
void UbConnLite::WriteWithNotify(const RmaBufSliceLite &loc, const RmtRmaBufSliceLite &rmt, const SqeConfigLite &cfg,
                                 ConnLiteOperationOut &out, const RmtRmaBufSliceLite &notify, const StreamLite &stream,
                                 u64 notifyData)
{
    ProcessSlicesWithNotify(
        loc, rmt,
        [&](const RmaBufSliceLite &locSlice, const RmtRmaBufSliceLite &rmtSlice, u32 cqeEnable) {   // 前面各片
            UdmaSqeWrite sqe{};
            FillOneSqeWrite(locSlice, rmtSlice, cfg, &sqe, UDMA_OPC_WRITE, cqeEnable);
            ProcessOneWqe(&sqe, UDMA_OPC_WRITE, stream);         // 普通 WRITE WQE
        },
        [&](const RmaBufSliceLite &locSlice, const RmtRmaBufSliceLite &rmtSlice) {                  // 最后一片
            UdmaSqeWriteWithNotify sqe{};
            ProcessOneWqeWithNotify(locSlice, rmtSlice, cfg, &sqe, notify, notifyData,
                                    WRITE_WITH_NOTIFY_OPCODE, stream);   // ★WRITE_WITH_NOTIFY WQE
        });
    out.pi = pi;
}
```

`ProcessSlicesWithNotify` 把数据按 `UB_DMA_MAX_READ_WEITE_SIZE` 切片：**前面每片下普通 WRITE WQE，最后一片下 WRITE_WITH_NOTIFY WQE**（数据+通知融合）。

**文件**：[ub_conn_lite.cc:143](../../../src/legacy/ascend950/unified_platform/resource/connection/aicpu/ub_conn_lite.cc#L143)

```cpp
void UbConnLite::ProcessSlicesWithNotify(..., processOneSlice, processOneSliceWithNotify, ...)
{
    u32 sliceNum = locBufSize / sliceSize;      // 切成 sliceNum 片
    // ...
    for (u32 sliceIdx = 0; sliceIdx < sliceNum; sliceIdx++) {
        // 前面每片：普通 WRITE，不产生 cqe
        processOneSlice(locSlice, rmtSlice, 0);
    }
    if (lastSliceSize > 0) {
        // 最后一片：带 notify
        processOneSliceWithNotify(lastLocSlice, lastRmtSlice);
    }
}
```

**设计意图**：notify 挂在最后一片数据上，硬件保证同一条连接上按序执行——当带 notify 的尾片 WQE 完成时，前面的数据 WQE 必然已完成，所以对端收到 notify 时，全部数据都到了。这就是"写完即通知"的语义保证。

### 2.2 ProcessOneWqeWithNotify —— 组装 96 字节的融合 WQE

**文件**：[ub_conn_lite.cc:230](../../../src/legacy/ascend950/unified_platform/resource/connection/aicpu/ub_conn_lite.cc#L230)

```cpp
void UbConnLite::ProcessOneWqeWithNotify(const RmaBufSliceLite &loc, const RmtRmaBufSliceLite &rmt,
                                         const SqeConfigLite &cfg, UdmaSqeWriteWithNotify *sqe,
                                         const RmtRmaBufSliceLite &notify, u64 notifyData, u32 opCode,
                                         const StreamLite &stream)
{
    u32 sqOffset = pi % sqDepth_;
    pi = pi + PI_NUM_TWO;                          // ★占 2 个 pi（WQE 是 96 字节，占两个 wqebb）

    sqe->comm.inlineEn = 0;
    FillCommSqe(&(sqe->comm), rmt, cfg, WRITE_WITH_NOTIFY_OPCODE);  // 填数据部分：写到对端 rmtAddr
    FillNotifySqe(&(sqe->notify), notify, notifyData);              // ★填 notify 部分：notify 地址 + 值 1
    FillLocalSgeSqe(&(sqe->localU.sge), loc);                       // 填本地数据源地址

    u8 *va = reinterpret_cast<u8 *>((sqVa_) + sqOffset * SQE_SIZE_64);
    // 带 notify 的 wqe 是 96 字节，占两个 wqebb，实际占 128 字节
    MemorySetAndCopy(va, SQE_SIZE_128, sqe);       // ★写进 UB jetty 的 SQ 内存
}
```

关键点：
- 一个 `UdmaSqeWriteWithNotify` 同时含**数据段**（`FillCommSqe` + `FillLocalSgeSqe`）和 **notify 段**（`FillNotifySqe`），是"数据+通知"合体的 WQE。
- `FillNotifySqe` 把对端 notify 内存地址、token、通知值 1 填进 WQE 的 notify 段（见 [NotifyRecord 文档 2.2](HcommChannelNotifyRecordOnThread_sqe_flow.md)，`FillCommSqe` 同款）。
- 这个 WQE 96 字节，占**两个** wqebb，所以 `pi += 2`。
- 最后 `MemorySetAndCopy` 把 WQE 拷进 UB jetty 的 SQ 内存 `sqVa_`（对应 NotifyRecord 里的 `ProcessOneWqe` 写 `sqVa_`）。

到这里 UB 侧的数据 WQE + 融合 notify WQE 都在网卡 SQ 里了。

## 第 1~2 步（RoCE 路径）：写数据 WQE + 独立 notify WQE

### RoCE 第 1 步：传输层 WriteWithNotify

**文件**：[roce_transport_lite_impl.cc:309](../../../src/legacy/ascend950/unified_platform/resource/transport/aicpu/roce_transport_lite_impl.cc#L309)

```cpp
void RoceTransportLiteImpl::WriteWithNotify(const RmaBufferLite &loc, const Buffer &rmt,
                                            const WithNotifyIn &withNotify, const StreamLite &stream)
{
    u64 dbAddr = 0;
    u64 dbValue = 0;
    u32 notifyIdx = withNotify.index_;

    connVec_[0]->WriteWithNotify(
        GetRmaBufSlicelite(loc), GetRmtRmaBufSliceLite(rmt),           // 数据：本地→远端
        GetNotifySlicelite(notifyIdx), GetRmtNotifySliceLite(notifyIdx), // notify：本地值→对端notify
        dbAddr, dbValue);                                              // ① 写数据+notify WQE
    BuildRdmaDbSendTask(stream, dbAddr, dbValue);                      // ② 敲门铃
}
```

比 RoCE 的 `Post` 多传了数据的本地/远端切片（`GetRmaBufSlicelite(loc)` / `GetRmtRmaBufSliceLite(rmt)`）。

### RoCE 第 2 步：RdmaConnLiteV2::WriteWithNotify —— 数据 WQE + notify WQE

**文件**：[rdma_conn_lite_v2.cc:125](../../../src/legacy/ascend950/unified_platform/resource/connection/aicpu/rdma_conn_lite_v2.cc#L125)

```cpp
void RdmaConnLiteV2::WriteWithNotify(
    const RmaBufSliceLite &loc, const RmtRmaBufSliceLite &rmt,
    const RmaBufSliceLite &locNotify, const RmtRmaBufSliceLite &notify, u64 &dbAddr, u64 &dbValue)
{
    DoSliceWrite(loc, rmt);                          // ① 数据：按 RDMA_DMA_MAX_SIZE 分片写 WQE
    rdmaOps_->NotifyRecord(locNotify, notify);       // ② 追加一个独立的 notify WQE
    rdmaOps_->BuildDoorbell(dbAddr, dbValue);        // ③ 构造 doorbell
}
```

**这是 UB 和 RoCE 的核心差异**：
- UB：数据尾片和 notify **融合**成一个 `WRITE_WITH_NOTIFY` WQE。
- RoCE：数据 WQE（`DoSliceWrite`）和 notify WQE（`NotifyRecord`）**分开**，是两条独立的 WQE。

`DoSliceWrite` 见 [NotifyRecord 文档 RoCE 第 2.2 步](HcommChannelNotifyRecordOnThread_sqe_flow.md)（同款分片写）。`NotifyRecord` 追加的 notify WQE：

**文件**：[rdma_vendor_1825_ops.h:202](../../../src/legacy/ascend950/unified_platform/resource/connection/aicpu/rdma_vendor_1825_ops.h#L202)

```cpp
HcclResult BuildNotifyWqe(const RmaBufSliceLite &locNotify, const RmtRmaBufSliceLite &notify) override
{
    Roce3WqeEntry wqe{};
    CHK_RET(FillCommonWqe(locNotify, notify, &wqe, ROCE3_OPCODE::ROCE_OPCODE_RDMA_WRITE));  // 也是 RDMA_WRITE
    CHK_RET(CommitWqe(&wqe, sizeof(Roce3WqeEntry)));   // 写进 QP SQ
    return HCCL_SUCCESS;
}
```

注意 RoCE 的 notify 本质也是一次 `RDMA_WRITE`——把本地 notify 值缓冲写到对端 notify 内存。数据 WQE 和 notify WQE 都通过 `CommitWqe` 写进 QP 的 SQ 内存（`sqContext_->sqVa`），靠 QP 的按序执行保证"数据先到、notify 后到"。

`BuildDoorbell` 见 [NotifyRecord 文档 RoCE 2.6](HcommChannelNotifyRecordOnThread_sqe_flow.md)。

---

## 第 3 步：敲门铃 + 触发芯片

这一步 UB / RoCE 各自和它们在 NotifyRecord 里**完全一样**，此处只列，不重复展开：

| | UB | RoCE |
|---|---|---|
| 敲门铃 | `BuildUbDbSendTask` → `RtsqA5::UbDbSend` → `BuildA5SqeUbDbSend`（DOORBELL 型 RTS SQE，带 jettyId/pi） | `BuildRdmaDbSendTask` → `RtsqA5::RdmaDbSend` → `BuildA5SqeRdmaDbSend`（WRITE_VALUE 型 RTS SQE，把 dbValue 写到 QP 门铃寄存器 dbAddr） |
| 下发 RTS SQ | `RefreshInfo` → `LaunchTask` → `CopyLocBufToSq` → `ConfigSqTail` → `halSqCqConfig`（写 tail 寄存器，触发芯片） | 同左，共用 `RtsqA5` |

详见 [NotifyRecord 全链路第 3~4 步](HcommChannelNotifyRecordOnThread_sqe_flow.md)。

---

## 第 4 步：硬件行为（代码之外）

`ConfigSqTail` 之后由硬件/固件完成，本仓看不到，仅据 SQE 字段语义推断：

1. TS/STARS 硬件取走 doorbell SQE，敲对应 UB jetty / RoCE QP 的门铃。
2. 网卡从网卡 SQ 依次取 WQE 执行：
   - 先执行数据 WRITE WQE → 把 `src` 的数据 RDMA 写到对端 `dst`；
   - 再执行 notify WQE（UB 是尾片融合的、RoCE 是独立的）→ 把值 `1` 写到对端 notify 内存。
3. 按序保证：对端 notify 内存被置位时，数据已全部到达。
4. 对端的 `HcommChannelNotifyWaitOnThread` 轮询到 notify 置位 → 得知"数据已就位，可安全读取"。

---

## UB vs RoCE 对照（WriteWithNotify）

| 阶段 | UB (`UbTransportLiteImpl`) | RoCE (`RoceTransportLiteImpl`) |
|------|---------------------------|-------------------------------|
| 数据+notify 组织 | 尾片融合成一个 `WRITE_WITH_NOTIFY` WQE | 数据 WQE + 独立 notify WQE（两条） |
| 数据 WQE 结构 | `UdmaSqeWrite`（前片）/ `UdmaSqeWriteWithNotify`（尾片，96字节占2 wqebb） | `Roce3WqeEntry`（opcode=RDMA_WRITE） |
| notify 实现 | 融合在尾片 WQE 的 notify 段（`FillNotifySqe`） | 独立 RDMA_WRITE WQE（`BuildNotifyWqe`） |
| 内存凭证 | token | lkey / rkey |
| WQE 落地 | `ProcessOneWqe(With Notify)` → `sqVa_` | `CommitWqe` → `sqContext_->sqVa` |
| doorbell / RTS SQE | UBDMA-DOORBELL 型 | WRITE_VALUE 型 |
| RTS SQ 下发 | `RtsqA5` 共用 | 同左 |

---

## 与 NotifyRecord 的关系

`WriteWithNotify` 可以理解为 **`Write` + `NotifyRecord` 的融合**：

```
HcommWriteOnThread:                只写数据
    网卡SQ: [数据WQE]  → doorbell

HcommChannelNotifyRecordOnThread:  只发通知
    网卡SQ: [notify WQE] → doorbell

HcommWriteWithNotifyOnThread:      写数据 + 发通知（一次调用、一次 doorbell）
    UB:   网卡SQ: [数据WQE...][尾片=数据+notify融合WQE] → doorbell
    RoCE: 网卡SQ: [数据WQE...][独立notify WQE]          → doorbell
```

好处：一次 API 调用、一次 doorbell 就完成"写完即通知"，比分开调 `Write` + `NotifyRecord` 少一次下发开销，且天然保证 notify 在数据之后（同连接按序）。

---

## 代码可确认 vs 代码之外

**代码里能确认的**（每步都有文件:行号）：

| 阶段 | 动作 | 位置 |
|------|------|------|
| API 分派 | channel → WriteWithNotify（虚函数）+ 构建 loc/rmt/notify 描述符 | aicpu_ts_primitives_c_adpt.cc:549 |
| UB 传输层 | 分片，尾片融合 notify | ub_transport_lite_impl.cc:893 |
| UB 融合 WQE | `WRITE_WITH_NOTIFY` WQE，96字节占2 wqebb | ub_conn_lite.cc:401, :230, :143 |
| RoCE 传输层 | 数据 WQE + 独立 notify WQE | roce_transport_lite_impl.cc:309 |
| RoCE 组合 | DoSliceWrite + NotifyRecord + BuildDoorbell | rdma_conn_lite_v2.cc:125 |
| RoCE notify WQE | RDMA_WRITE 型 | rdma_vendor_1825_ops.h:202 |
| 写网卡 SQ | UB→sqVa_ / RoCE→sqContext_->sqVa | ub_conn_lite.cc:230 / rdma_vendor_base_ops.h:141 |
| 敲门铃+触发 | 同 NotifyRecord（UbDbSend / RdmaDbSend → ConfigSqTail） | 见 NotifyRecord 文档 |

**代码之外、无法从本仓确认的**（与 NotifyRecord 同）：
- `halSqCqConfig` 内部如何写寄存器（外部驱动接口）。
- TS/STARS 硬件敲门铃、网卡取 WQE 执行 RDMA 写和 notify 的物理行为（硬件/固件）。

---

> **相关文档**：[NotifyRecord 全链路](HcommChannelNotifyRecordOnThread_sqe_flow.md) | [NotifyWait 全链路](HcommChannelNotifyWaitOnThread_sqe_flow.md) | [数据面接口深度解析](data_plane_notify_fence_apis.md) | [问答记录](qa_archive_data_plane_apis.md)
