# HcommChannelNotifyRecordOnThread —— 从 API 到硬件 SQE 下发全链路

> 本文只讲 `HcommChannelNotifyRecordOnThread` 这一个接口（AICPU_TS + UB 通道场景），一步步追到硬件 SQE 下发。每段代码都附带指向源文件对应位置的链接。
>
> **范围说明**：本文分析的是 UB 通道（`channel` 指向 `UbTransportLiteImpl` 对象）的路径。若通道是 RoCE / P2P 协议建的，会分派到 `RoceTransportLiteImpl` / `P2PTransportLiteImpl`，硬件动作不同，不在本文范围。

---

## 全景图

```
HcommChannelNotifyRecordOnThread                        [API 入口]
  │  channel(uint64_t) → UbTransportLiteImpl*（虚函数分派）
  ▼
UbTransportLiteImpl::Post                               [传输层]
  │
  ├─① UbConnLite::InlineWrite                           [构造并写 UB WQE]
  │     └─ FillCommSqe          填 UB WQE 字段（opcode/对端地址/token）
  │     └─ memcpy inlineData    把通知值 1 塞进 WQE
  │     └─ ProcessOneWqe        memcpy WQE 到 UB jetty SQ 内存(sqVa_)
  │
  └─② RtsqA5::UbDbSend                                  [构造并下发 RTS 敲门铃任务]
        └─ BuildA5SqeUbDbSend   构造 doorbell 模式 RTS SQE（带 jettyId/pi）
        └─ RefreshInfo → LaunchTask
              └─ CopyLocBufToSq  memcpy RTS SQE 到 RTS SQ 内存(sqBaseAddr_)
              └─ ConfigSqTail → halSqCqConfig  写 SQ tail 寄存器【触发芯片】
```

关键认知：**这里有两个不同的队列**。
- **UB jetty 的 SQ**（`sqVa_`）：装真正的 RDMA 写描述符（UB WQE），由 UB 网卡消费。
- **RTS 的 SQ**（`sqBaseAddr_`）：装"敲门铃"任务（RTS SQE），由 TS/STARS 硬件调度器消费。

`Post` 先往 UB SQ 写 WQE，再往 RTS SQ 写一个 doorbell 任务去通知硬件"UB SQ 里有新 WQE 了"。

---

## 第 0 步：API 入口

**文件**：[aicpu_ts_primitives_c_adpt.cc:832](../../../src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc#L832)

```cpp
int32_t HcommChannelNotifyRecordOnThread(ThreadHandle thread, ChannelHandle channel, uint32_t remoteNotifyIdx)
{
    AddThread(thread);
    Thread *const threadPtr = reinterpret_cast<Thread *>(thread);
    CHK_PTR_NULL(threadPtr);

    if (threadPtr->IsDeviceA5()) {
        auto *const transportLitePtr = reinterpret_cast<Hccl::BaseTransportLiteImpl *>(channel);
        auto *const streamLitePtr = static_cast<Hccl::StreamLite *>(threadPtr->GetStreamLitePtr());
        EXCEPTION_CATCH(transportLitePtr->Post(remoteNotifyIdx, *streamLitePtr), ret = HCCL_E_INTERNAL);
    }
    // ...
}
```

- `channel` 是 `uint64_t`，本质是建链时创建的 `UbTransportLiteImpl` 对象的地址。
- cast 成基类 `BaseTransportLiteImpl*`，调用虚函数 `Post`，运行时按对象真实类型分派到 `UbTransportLiteImpl::Post`。
- `remoteNotifyIdx` 作为 `index` 传下去。

---

## 第 1 步：传输层 Post

**文件**：[ub_transport_lite_impl.cc:341](../../../src/legacy/ascend950/unified_platform/resource/transport/aicpu/ub_transport_lite_impl.cc#L341)

```cpp
void UbTransportLiteImpl::Post(u32 index, const StreamLite &stream)
{
    SqeConfigLite cfg;
    u32 inlineData = 1;                                   // ★通知值，固定写 1

    auto rmtBuffSliceLite = GetRmtNotifySliceLite(index); // 查对端第 index 个 notify 内存
    connVec[0]->InlineWrite(reinterpret_cast<u8 *>(&inlineData), UB_INLINE_WRITE_SIZE,
                            rmtBuffSliceLite, cfg, stream, connOut);   // ① 写 UB WQE
    BuildUbDbSendTask(stream, connVec[0]->GetUbJettyLiteId(), connOut.pi);  // ② 敲门铃
}
```

`GetRmtNotifySliceLite(index)` 查出对端 notify 内存的地址、token、notifyId：

**文件**：[ub_transport_lite_impl.cc:253](../../../src/legacy/ascend950/unified_platform/resource/transport/aicpu/ub_transport_lite_impl.cc#L253)

```cpp
RmtRmaBufSliceLite UbTransportLiteImpl::GetRmtNotifySliceLite(u32 index)
{
    RmtUbBufLite &lite = rmtNotifyVec[index];             // index = remoteNotifyIdx
    return RmtRmaBufSliceLite(lite.addr, lite.size, 0, lite.tokenId, lite.tokenValue, lite.notifyId);
}
```

这就是"门铃在对端的哪个位置"——`rmtNotifyVec` 是建链时从对端交换过来的 notify 内存表。

---

## 第 2 步（①路径）：构造并写 UB WQE

这一步就是你问的"构造并写 UB WQE 具体干什么"。它分三小步：**填 WQE 字段 → 塞入通知值 → 把 WQE 拷进 UB SQ 内存**。

### 2.1 InlineWrite：组装一个 UB 写描述符

**文件**：[ub_conn_lite.cc:332](../../../src/legacy/ascend950/unified_platform/resource/connection/aicpu/ub_conn_lite.cc#L332)

```cpp
void UbConnLite::InlineWrite(const u8 *data, u16 size, const RmtRmaBufSliceLite &rmt, const SqeConfigLite &cfg,
                             const StreamLite &stream, ConnLiteOperationOut &out)
{
    // 构造sqe
    UdmaSqeWrite sqe{};                                   // ★UB 网卡的 WQE 结构体
    sqe.comm.inlineEn     = 1;                            // inline 模式：数据直接放在 WQE 里
    sqe.comm.inlineMsgLen = size;
    FillCommSqe(&(sqe.comm), rmt, cfg, UdmaSqOpcode::UDMA_OPC_WRITE);   // 填公共字段
    memcpy_sp(sqe.u.inlineData.data, SQE_INLINE_DATA_SIZE, data, size); // ★把 data(=1) 拷进 WQE

    ProcessOneWqe(&sqe, UdmaSqOpcode::UDMA_OPC_WRITE, stream);          // 写到 UB SQ

    out.pi = pi;                                          // 返回 UB SQ 的新生产者索引
}
```

要点：
- `UdmaSqeWrite` 是 UB 网卡能识别的**硬件 WQE 结构**。
- `inlineEn = 1` 表示 inline 模式——要写的数据（`inlineData = 1`）**直接嵌在 WQE 里**，不用额外的数据缓冲区。因为通知只是写一个 4 字节的值 `1`，够小，适合 inline。
- `out.pi` 是这条 WQE 写进 UB SQ 后的新生产者索引，稍后敲门铃要用它告诉网卡"新 WQE 到 pi 位置了"。

### 2.2 FillCommSqe：填 WQE 的公共字段

**文件**：[ub_conn_lite.cc:41](../../../src/legacy/ascend950/unified_platform/resource/connection/aicpu/ub_conn_lite.cc#L41)

```cpp
void UbConnLite::FillCommSqe(UdmaSqeCommon *sqe, const RmtRmaBufSliceLite &rmt, const SqeConfigLite &cfg, u32 opCode,
                             u32 cqeEnable)
{
    sqe->opcode    = opCode;                    // UDMA_OPC_WRITE：这是一个"写"操作
    sqe->tpn       = tpn_;                       // 传输通道号
    sqe->se        = 1;                          // solicited event
    sqe->rmtJettyType = 1;                       // 对端类型 = JETTY
    memcpy_sp(sqe->rmtEid, ..., rmtEid_.raw, RAW_SIZE);  // 对端 EID（网络标识）
    sqe->sgeNum        = 1;
    sqe->rmtObjId      = rmt.GetTokenId();        // ★对端内存的 token id
    sqe->tokenEn       = 1;
    sqe->rmtTokenValue = rmt.GetTokenValue();     // ★对端内存的 token value（访问凭证）
    sqe->rmtAddrLow    = rmt.GetAddr() & ADDR_BIT_LOW;    // ★对端 notify 内存地址（低位）
    sqe->rmtAddrHigh   = rmt.GetAddr() >> ADDR_BIT_OFFSET; // ★对端 notify 内存地址（高位）
}
```

这一步把「写到对端哪里、用什么凭证」填进 WQE：
- `opcode = WRITE`：告诉网卡这是远程写。
- `rmtAddrLow/High`：对端 notify 内存的物理地址（来自 2.1 的 `rmt`，即 `GetRmtNotifySliceLite` 查出来的）。
- `rmtObjId / rmtTokenValue`：UB 的内存访问凭证（类似 RDMA 的 rkey），网卡凭这个才能写对端内存。
- `rmtEid`：对端的网络标识，网卡凭这个把包送到对端节点。

**小结「构造 UB WQE」= 填一张远程写工单**：写什么值（inlineData=1）、写到哪（rmtAddr）、写去谁那（rmtEid）、凭什么写（token）。

### 2.3 ProcessOneWqe：把 WQE 拷进 UB jetty 的 SQ 内存

**文件**：[ub_conn_lite.cc:205](../../../src/legacy/ascend950/unified_platform/resource/connection/aicpu/ub_conn_lite.cc#L205)

```cpp
void UbConnLite::ProcessOneWqe(UdmaSqeWrite *sqe, UdmaSqOpcode opCode, const StreamLite &stream)
{
    u32 sqOffset = pi % sqDepth_;                // 环形队列：pi 对深度取模得到槽位
    pi = pi + 1;                                 // ★UB SQ 生产者索引 +1

    u8 *va = reinterpret_cast<u8 *>(sqVa_ + sqOffset * SQE_SIZE_64);  // 该槽位在 UB SQ 的地址
    memcpy_sp(va, SQE_SIZE_64, sqe, SQE_SIZE_64);  // ★把 WQE 写进 UB jetty 的 SQ 内存
}
```

到这里，**UB WQE 已经躺在 UB 网卡的 SQ 内存（`sqVa_`）里了**。但网卡此刻还不知道有新活——它不会主动扫描 SQ，必须等 doorbell。所以进入②路径。

---

## 第 3 步（②路径）：构造并下发 RTS 敲门铃任务

### 3.1 BuildUbDbSendTask → UbDbSend

**文件**：[ub_transport_lite_impl.cc:234](../../../src/legacy/ascend950/unified_platform/resource/transport/aicpu/ub_transport_lite_impl.cc#L234)

```cpp
void UbTransportLiteImpl::BuildUbDbSendTask(const StreamLite &stream, const UbJettyLiteId &jettyLiteId, u32 pi)
{
    stream.GetRtsq()->UbDbSend(jettyLiteId, pi);   // pi 就是 2.3 里 UB SQ 的新 tail
}
```

**文件**：[rtsq_a5.cc](../../../src/legacy/ascend950/unified_platform/resource/stream/aicpu/rtsq_a5.cc)（`RtsqA5::UbDbSend`）

```cpp
void RtsqA5::UbDbSend(const UbJettyLiteId &jettyLiteId, u16 piValue)
{
    BuildA5SqeUbDbSend(streamId_, taskId_, jettyLiteId, piValue, GetCurrSqeBuffer());
    RefreshInfo();
}
```

### 3.2 BuildA5SqeUbDbSend：构造一个 doorbell 模式的 RTS SQE

**文件**：[sqe_build_a5.h:175](../../../src/legacy/ascend950/unified_platform/resource/stream/aicpu/sqe_build_a5.h#L175)

```cpp
inline void BuildA5SqeUbDbSend(u32 streamId, u32 taskId, const UbJettyLiteId &jettyLiteId, u16 piValue, uint8_t * const sqeIn)
{
    Rt91095StarsUbdmaDBmodeSqe *sqe = (Rt91095StarsUbdmaDBmodeSqe *)sqeIn;  // ★RTS 的 SQE 结构
    SetSqeHeaderTaskFields(sqe, taskId);
    sqe->header.type = RT_91095_SQE_TYPE_UBDMA;
    sqe->mode        = RT_91095_SQE_DOORBELL_MODE;   // ★doorbell 模式
    sqe->doorbellNum = 1U;
    sqe->jettyId1    = jettyLiteId.GetJettyId();      // ★敲哪个 UB jetty 的门铃
    sqe->funcId1     = jettyLiteId.GetFuncId();
    sqe->piValue1    = piValue;                       // ★告诉网卡新 WQE 到 pi 位置
    sqe->dieId1      = jettyLiteId.GetDieId();
}
```

注意 `GetCurrSqeBuffer()` 返回的是**本地缓冲 `locBuf`**，不是硬件：

**文件**：[rtsq_a5.cc:214](../../../src/legacy/ascend950/unified_platform/resource/stream/aicpu/rtsq_a5.cc#L214)

```cpp
u8 *RtsqA5::GetCurrSqeBuffer()
{
    return locBuf + pendingSqeCnt * RTSQ_SQE_SIZE;   // 本地缓冲区里下一个空位
}
```

所以 RTS SQE 先攒在 `locBuf`，还没进硬件。

### 3.3 RefreshInfo：决定立即下发还是攒批

**文件**：[rtsq_a5.cc:219](../../../src/legacy/ascend950/unified_platform/resource/stream/aicpu/rtsq_a5.cc#L219)

```cpp
void RtsqA5::RefreshInfo()
{
    SetTaskIdBySqeId();
    pendingSqeCnt++;

    if (launchFlag_ && !IsBatchLaunchMode()) {   // eager 模式：立即下发
        LaunchTask();
        return;
    }
    if (pendingSqeCnt != PER_LAUNCH_SQE_CNT) {    // batch 模式：攒够 128 个才下发
        return;
    }
    LaunchTask();
}
```

---

## 第 4 步：真正写进 RTS SQ 并触发芯片

### 4.1 LaunchTask

**文件**：[rtsq_a5.cc:163](../../../src/legacy/ascend950/unified_platform/resource/stream/aicpu/rtsq_a5.cc#L163)（函数注释原文："向芯片RTSQ VA中写入 SQE，并触发芯片执行"）

```cpp
void RtsqA5::LaunchTask()
{
    if (pendingSqeCnt == 0) return;
    MakeSureAvailableSpace();                     // 确保 RTS SQ 有空间

    CopyLocBufToSq();                             // ① locBuf → RTS SQ 内存

    u32 newTail = (sqTail_ + pendingSqeCnt) % sqDepth_;
    ConfigSqTail(newTail);                        // ② 更新 tail 寄存器【触发芯片】
    sqTail_ = newTail;
    pendingSqeCnt = 0;
}
```

### 4.2 CopyLocBufToSq：把 RTS SQE 拷进 RTS SQ 内存

**文件**：[rtsq_a5.cc:123](../../../src/legacy/ascend950/unified_platform/resource/stream/aicpu/rtsq_a5.cc#L123)

```cpp
void RtsqA5::CopyLocBufToSq()
{
    u8 *sqCurrAddr = reinterpret_cast<u8 *>(sqBaseAddr_) + sqTail_ * RTSQ_SQE_SIZE;  // RTS SQ 里的地址
    // ...（处理环形回绕）...
    memcpy_sp(sqCurrAddr, pendingSqeCnt * AC_SQE_SIZE, locBuf, pendingSqeCnt * RTSQ_SQE_SIZE);  // ★拷进 RTS SQ
}
```

### 4.3 ConfigSqTail → halSqCqConfig：写寄存器触发硬件

**文件**：[rtsq_base.cc:131](../../../src/legacy/ascend950/unified_platform/resource/stream/aicpu/rtsq_base.cc#L131)

```cpp
void RtsqBase::ConfigSqTail(u32 value)
{
    ConfigSqStatusByType(drvSqCqPropType_t::DRV_SQCQ_PROP_SQ_TAIL, value);
}
```

**文件**：[rtsq_base.cc:113](../../../src/legacy/ascend950/unified_platform/resource/stream/aicpu/rtsq_base.cc#L113)

```cpp
void RtsqBase::ConfigSqStatusByType(drvSqCqPropType_t givenType, u32 value) const
{
    halSqCqConfigInfo configInfo;
    configInfo.sqId     = sqId_;
    configInfo.prop     = givenType;              // DRV_SQCQ_PROP_SQ_TAIL
    configInfo.value[0] = value;                  // 新 tail 值

    drvError_t ret = halSqCqConfig(localDevId_, &configInfo);  // ★调驱动 HAL，写 SQ tail 寄存器
    // ...
}
```

`halSqCqConfig` 是驱动/HAL 接口，写 RTS SQ 的 tail 寄存器。**tail 一更新，TS/STARS 硬件就知道队列里有新任务，开始执行。** 这是软件能做的最后一步。

---

## 第 5 步（硬件行为，代码之外）

`ConfigSqTail` 之后的动作由硬件/固件完成，本仓代码看不到，仅根据 SQE 字段语义（`DOORBELL_MODE`、`jettyId`、`piValue`）推断：

1. TS/STARS 硬件从 RTS SQ 取走这个 doorbell SQE。
2. 按 `jettyId1` + `piValue1` 敲对应 UB jetty 的门铃——告诉 UB 网卡"你的 SQ 在 pi 位置有新 WQE"。
3. UB 网卡从 UB SQ（`sqVa_`）的 pi 位置取出第 2 步写好的 WQE，执行 inline write。
4. 把值 `1` 写到对端 notify 内存（`rmtAddr`）——"门铃摁响"。
5. 对端的 `HcommChannelNotifyWaitOnThread` 轮询到该 notify 内存被置位，得知信号到达。

---

## 代码可确认 vs 代码之外

**代码里能确认的**（每步都有文件:行号）：

| 阶段 | 动作 | 位置 |
|------|------|------|
| API 分派 | channel → UbTransportLiteImpl::Post（虚函数） | aicpu_ts_primitives_c_adpt.cc:832 |
| 构造 UB WQE | 填 opcode/对端地址/token + 塞通知值 1 | ub_conn_lite.cc:332, :41 |
| 写 UB SQ | memcpy WQE 到 sqVa_ | ub_conn_lite.cc:205 |
| 构造 RTS SQE | doorbell 模式，带 jettyId/pi | sqe_build_a5.h:175 |
| 写 RTS SQ | memcpy RTS SQE 到 sqBaseAddr_ | rtsq_a5.cc:123 |
| 触发芯片 | ConfigSqTail → halSqCqConfig 写 tail 寄存器 | rtsq_base.cc:131, :113 |

**代码之外、无法从本仓确认的**：
- `halSqCqConfig` 内部如何写寄存器（外部驱动接口，本仓只调用）。
- TS/STARS 硬件取走 doorbell SQE 后，物理上如何敲 UB jetty 门铃、UB 网卡如何取 WQE 执行（硬件/固件行为）。

这两部分属于驱动仓和硬件手册范畴，不在本份代码内。

---

# 附：RoCE 通道路径（channel 指向 RoceTransportLiteImpl）

> 前面讲的是 UB 通道。如果 channel 是用 RoCE 协议（`COMM_PROTOCOL_ROCE`）建的，第 0 步同样的 `transportLitePtr->Post(...)` 虚函数会分派到 `RoceTransportLiteImpl::Post`，走 RDMA/RoCE 硬件。第 0 步（API 入口、虚函数分派）完全一样，从第 1 步开始分叉。

## RoCE 全景图

```
UbTransportLiteImpl::Post   ← 若是 UB 通道（前文）
RoceTransportLiteImpl::Post ← 若是 RoCE 通道（本节）
  │
  ├─① connVec_[0]->Write(本地notify值 → 对端notify内存)   [构造并写 RDMA WQE]
  │     └─ RdmaConnLiteV2::Write
  │           └─ DoSliceWrite       按 RDMA_DMA_MAX_SIZE 分片
  │           └─ RdmaBaseOps::Write
  │                 └─ BuildWriteWqe   组装 Roce3WqeEntry（opcode=RDMA_WRITE）
  │                 └─ CommitWqe       memcpy WQE 到 QP SQ 内存(sqVa)
  │                 └─ UpdateSqPI      把 PI 写到 headAddr
  │           └─ BuildDoorbell      组装 Roce3DbEntry，返回 dbAddr(QP门铃寄存器VA)+dbValue
  │
  └─② BuildRdmaDbSendTask → RtsqA5::RdmaDbSend        [构造并下发 RTS 敲门铃任务]
        └─ BuildA5SqeRdmaDbSend   构造 WRITE_VALUE 模式 RTS SQE（把 dbValue 写到 dbAddr）
        └─ RefreshInfo → LaunchTask → ConfigSqTail → halSqCqConfig  写 tail 寄存器【触发芯片】
```

与 UB 一样有**两个队列**：RDMA QP 的 SQ（`sqVa`，装 RDMA WQE，QP/网卡消费）和 RTS 的 SQ（装敲门铃任务，TS 硬件消费）。差异主要在 WQE 结构、doorbell 形式。

## RoCE 第 1 步：传输层 Post

**文件**：[roce_transport_lite_impl.cc:324](../../../src/legacy/ascend950/unified_platform/resource/transport/aicpu/roce_transport_lite_impl.cc#L324)

```cpp
void RoceTransportLiteImpl::Post(u32 index, const StreamLite &stream)
{
    u64 dbAddr = 0;
    u64 dbValue = 0;

    // Post Wqe && return dbValue
    connVec_[0]->Write(
        GetNotifySlicelite(index), GetRmtNotifySliceLite(index), dbAddr, dbValue);  // ① 写 RDMA WQE

    // Ring Doorbell
    BuildRdmaDbSendTask(stream, dbAddr, dbValue);   // ② 敲门铃
}
```

与 UB 的 `Post` 相比：
- UB 用 `InlineWrite`（inline 模式，通知值嵌在 WQE 里）；RoCE 用 `Write`，把**本地 notify 值缓冲**写到**对端 notify 内存**。
- `connVec_` 是 `RdmaConnLiteV2`（RDMA 连接，带 QP）。
- `dbAddr` / `dbValue` 是输出参数——`Write` 内部构造好 doorbell 后填回来，供②使用。

本地和对端的 notify 内存：

**文件**：[roce_transport_lite_impl.cc:197](../../../src/legacy/ascend950/unified_platform/resource/transport/aicpu/roce_transport_lite_impl.cc#L197)

```cpp
RmaBufSliceLite RoceTransportLiteImpl::GetNotifySlicelite(u32 index) const
{
    return RmaBufSliceLite(notifyValueBuffer_->GetAddr(), notifyValueBuffer_->GetSize(),
                           notifyValueBuffer_->GetLkey(), 0);   // 本地：存放通知值的 buffer（带 lkey）
}

RmtRmaBufSliceLite RoceTransportLiteImpl::GetRmtNotifySliceLite(u32 index) const
{
    auto &lite = remoteNotifies_[index];                        // 对端第 index 个 notify 内存
    return RmtRmaBufSliceLite(lite.GetAddr(), lite.GetSize(), lite.GetRkey(), 0, 0, UINT32_MAX);  // 带 rkey
}
```

注意 RoCE 用的是 **lkey/rkey**（RDMA 的内存访问凭证），UB 用的是 **token**——这是两套协议的差异。

## RoCE 第 2 步（①路径）：构造并写 RDMA WQE

### 2.1 RdmaConnLiteV2::Write：分片写 + 构造 doorbell

**文件**：[rdma_conn_lite_v2.cc](../../../src/legacy/ascend950/unified_platform/resource/connection/aicpu/rdma_conn_lite_v2.cc)（`RdmaConnLiteV2::Write`）

```cpp
void RdmaConnLiteV2::Write(const RmaBufSliceLite &loc, const RmtRmaBufSliceLite &rmt, u64 &dbAddr, u64 &dbValue)
{
    DoSliceWrite(loc, rmt);                    // 分片写 WQE
    rdmaOps_->BuildDoorbell(dbAddr, dbValue);  // 构造 doorbell，填回 dbAddr/dbValue
}
```

### 2.2 DoSliceWrite：按 RDMA_DMA_MAX_SIZE 分片，逐片写 WQE

**文件**：[rdma_conn_lite_v2.cc](../../../src/legacy/ascend950/unified_platform/resource/connection/aicpu/rdma_conn_lite_v2.cc)（`RdmaConnLiteV2::DoSliceWrite`）

```cpp
void RdmaConnLiteV2::DoSliceWrite(const RmaBufSliceLite &loc, const RmtRmaBufSliceLite &rmt)
{
    const u64 len = loc.GetSize();
    const u32 totalSlices = ...;   // len 按 RDMA_DMA_MAX_SIZE 切片
    for (u32 sliceIdx = 0; sliceIdx < totalSlices; sliceIdx++) {
        // 每片算出 localAddr/remoteAddr/sliceSize
        RmaBufSliceLite    locSlice(localAddr, sliceSize, loc.GetLkey(), 0);
        RmtRmaBufSliceLite rmtSlice(remoteAddr, sliceSize, rmt.GetRkey(), 0, 0, UINT32_MAX);
        rdmaOps_->Write(locSlice, rmtSlice);   // 每片下一个 WQE
    }
}
```

notify 数据很小（一个通知值），通常只有 1 片。UB 是 inline（数据嵌 WQE），RoCE 是把 notify 值缓冲区按 RDMA Write 从本地搬到对端。

### 2.3 RdmaBaseOps::Write：等空位 → 组装 WQE → 更新 PI

**文件**：[rdma_vendor_base_ops.h:53](../../../src/legacy/ascend950/unified_platform/resource/connection/aicpu/rdma_vendor_base_ops.h#L53)

```cpp
HcclResult Write(const RmaBufSliceLite &loc, const RmtRmaBufSliceLite &rmt)
{
    CHK_RET(WaitSqFree(1));           // 确认 QP SQ 有空位
    CHK_RET(BuildWriteWqe(loc, rmt)); // vendor 组装 WQE 并写入 SQ
    CHK_RET(UpdateSqPI());            // 更新 SQ 的 PI
    return HCCL_SUCCESS;
}
```

### 2.4 BuildWriteWqe：组装 RoCE 硬件 WQE（opcode = RDMA_WRITE）

**文件**：[rdma_vendor_1825_ops.h:193](../../../src/legacy/ascend950/unified_platform/resource/connection/aicpu/rdma_vendor_1825_ops.h#L193)

```cpp
HcclResult BuildWriteWqe(const RmaBufSliceLite &loc, const RmtRmaBufSliceLite &rmt) override
{
    Roce3WqeEntry wqe{};   // ★RoCE 网卡的 WQE 结构（Ctrl Seg + Task Seg）
    CHK_RET(FillCommonWqe(loc, rmt, &wqe, ROCE3_OPCODE::ROCE_OPCODE_RDMA_WRITE));  // opcode=RDMA_WRITE
    CHK_RET(CommitWqe(&wqe, sizeof(Roce3WqeEntry)));   // 写入 SQ
    return HCCL_SUCCESS;
}
```

`FillCommonWqe`（同文件）填 WQE 的 Ctrl Seg / Task Seg：owner 位、opcode、数据长度、本地/对端地址、lkey/rkey 等。这是 UB `FillCommSqe` 的 RoCE 对应物，只是 WQE 结构不同（`Roce3WqeEntry` vs `UdmaSqeWrite`）。

### 2.5 CommitWqe：把 WQE memcpy 到 QP 的 SQ 内存

**文件**：[rdma_vendor_base_ops.h:141](../../../src/legacy/ascend950/unified_platform/resource/connection/aicpu/rdma_vendor_base_ops.h#L141)

```cpp
HcclResult CommitWqe(const void *wqe, uint32_t wqeSize)
{
    uint32_t sqPIMask = sqContext_->depth - 1;
    u8 *va = reinterpret_cast<u8 *>(sqContext_->sqVa + (sqHead_ & sqPIMask) * wqeSize);  // QP SQ 里的槽位
    memcpy_s(va, wqeSize, wqe, wqeSize);   // ★把 RDMA WQE 写进 QP 的 SQ 内存
    sqHead_ = sqHead_ + 1;                 // PI +1
    return HCCL_SUCCESS;
}
```

到这里 RDMA WQE 已在 QP 的 SQ 内存（`sqContext_->sqVa`）里了——对应 UB 的 `ProcessOneWqe` 写 `sqVa_`。

### 2.6 UpdateSqPI + BuildDoorbell

**文件**：[rdma_vendor_base_ops.h](../../../src/legacy/ascend950/unified_platform/resource/connection/aicpu/rdma_vendor_base_ops.h)（`UpdateSqPI`）

```cpp
HcclResult UpdateSqPI() {
    memcpy_s(reinterpret_cast<void *>(sqContext_->headAddr), sizeof(uint32_t), &sqHead_, sizeof(uint32_t));  // PI 写到 headAddr
    return HCCL_SUCCESS;
}
```

**文件**：[rdma_vendor_1825_ops.h:167](../../../src/legacy/ascend950/unified_platform/resource/connection/aicpu/rdma_vendor_1825_ops.h#L167)

```cpp
HcclResult BuildDoorbell(u64 &dbAddr, u64 &dbValue) override
{
    Roce3DbEntry dbEntry;
    dbEntry.dw0.bs.qpn = sqContext_->qpn;   // 哪个 QP
    dbEntry.dw0.bs.pi  = ((sqHead_ >> 8) & 0xff);
    dbEntry.dw0.bs.type = ROCE_SQ_DOORBELL_TYPE;
    // ...
    dbAddr  = sqContext_->dbVa;              // ★QP 的门铃寄存器虚拟地址
    dbValue = dbEntry.dw0.db_value;          // ★门铃值（含 qpn/pi）
    return HCCL_SUCCESS;
}
```

**关键差异**：UB 的 doorbell 信息是 jettyId+pi，通过 UBDMA doorbell 模式的 RTS SQE 下发；RoCE 的 doorbell 是"往 `dbVa`（QP 门铃寄存器地址）写一个 `dbValue`"——所以下一步的 RTS SQE 是 **WRITE_VALUE 型**。

## RoCE 第 3 步（②路径）：构造并下发 RTS 敲门铃任务

### 3.1 BuildRdmaDbSendTask → RtsqA5::RdmaDbSend

**文件**：[roce_transport_lite_impl.cc:344](../../../src/legacy/ascend950/unified_platform/resource/transport/aicpu/roce_transport_lite_impl.cc#L344)

```cpp
void RoceTransportLiteImpl::BuildRdmaDbSendTask(const StreamLite &stream, u64 remoteAddr, u64 dbValue) const
{
    stream.GetRtsq()->RdmaDbSend(remoteAddr, dbValue);   // remoteAddr = dbAddr(QP门铃寄存器VA)
}
```

**文件**：[rtsq_a5.cc:368](../../../src/legacy/ascend950/unified_platform/resource/stream/aicpu/rtsq_a5.cc#L368)

```cpp
void RtsqA5::RdmaDbSend(const uint64_t &dbAddr, const uint64_t &dbValue)
{
    BuildA5SqeRdmaDbSend(streamId_, taskId_, dbAddr, dbValue, GetCurrSqeBuffer());  // 构造 RTS SQE 到本地缓冲
    RefreshInfo();
}
```

### 3.2 BuildA5SqeRdmaDbSend：构造 WRITE_VALUE 型 RTS SQE

**文件**：[sqe_build_a5.cc:159](../../../src/legacy/ascend950/unified_platform/resource/stream/aicpu/sqe_build_a5.cc#L159)

```cpp
void BuildA5SqeRdmaDbSend(u32 streamId, u32 taskId, u64 dbAddr, u64 dbValue, uint8_t * const sqeIn)
{
    Rt91095StarsWriteValueSqe *sqe = reinterpret_cast<Rt91095StarsWriteValueSqe *>(sqeIn);
    SetSqeHeaderTaskFields(sqe, taskId);
    sqe->header.type   = RT_91095_SQE_TYPE_WRITE_VALUE;    // ★WRITE_VALUE 型（不是 UB 的 DOORBELL 型）
    sqe->writeAddrLow  = dbAddr & MASK_32_BIT;             // 写到哪：QP 门铃寄存器地址
    sqe->writeAddrHigh = (dbAddr >> UINT32_BIT_NUM) & MASK_17_BIT;
    sqe->awsize        = RT_STARS_WRITE_VALUE_SIZE_TYPE_64BIT;
    sqe->writeValuePart[0] = dbValue & MASK_32_BIT;        // 写什么值：门铃值（低 32 位）
    sqe->writeValuePart[1] = (dbValue >> UINT32_BIT_NUM) & MASK_32_BIT;  // 高 32 位
}
```

这个 RTS SQE 的语义就是"把 `dbValue` 写到地址 `dbAddr`"——`dbAddr` 是 QP 的门铃寄存器，写进去就等于敲响了 QP 的门铃。

## RoCE 第 4 步：写进 RTS SQ 并触发芯片

这一步和 UB **完全一样**（共用 `RtsqA5` 的下发逻辑）：`RefreshInfo` → `LaunchTask` → `CopyLocBufToSq`（RTS SQE 拷进 RTS SQ）→ `ConfigSqTail` → `halSqCqConfig`（写 tail 寄存器，触发芯片）。见前文第 4 步，此处不重复。

## RoCE vs UB 对照表

| 阶段 | UB (`UbTransportLiteImpl`) | RoCE (`RoceTransportLiteImpl`) |
|------|---------------------------|-------------------------------|
| 连接对象 | UB Jetty (`UbConnLite`) | RDMA QP (`RdmaConnLiteV2`) |
| 内存凭证 | token（tokenId+tokenValue） | lkey / rkey |
| 通知写方式 | InlineWrite（值嵌 WQE） | Write（notify 值缓冲 → 对端，可能分片） |
| WQE 结构 | `UdmaSqeWrite` | `Roce3WqeEntry`（opcode=RDMA_WRITE） |
| WQE 落地 | `ProcessOneWqe` → `sqVa_` | `CommitWqe` → `sqContext_->sqVa` + `UpdateSqPI` |
| doorbell 信息 | jettyId + pi | 往 `dbVa`(QP门铃寄存器) 写 `dbValue` |
| RTS SQE 类型 | `RT_91095_SQE_TYPE_UBDMA` + DOORBELL_MODE | `RT_91095_SQE_TYPE_WRITE_VALUE` |
| RTS SQ 下发 | `RtsqA5` 共用（LaunchTask→ConfigSqTail） | 同左，完全一样 |

## RoCE 路径代码可确认 vs 代码之外

**代码里能确认的**：

| 阶段 | 动作 | 位置 |
|------|------|------|
| API 分派 | channel → RoceTransportLiteImpl::Post（虚函数） | aicpu_ts_primitives_c_adpt.cc:832 |
| 传输层 Post | Write(本地notify→对端notify) + 敲门铃 | roce_transport_lite_impl.cc:324 |
| 分片写 | 按 RDMA_DMA_MAX_SIZE 切片 | rdma_conn_lite_v2.cc（DoSliceWrite） |
| 组装 WQE | Roce3WqeEntry，opcode=RDMA_WRITE | rdma_vendor_1825_ops.h:193 |
| 写 QP SQ | memcpy WQE 到 sqContext_->sqVa + UpdateSqPI | rdma_vendor_base_ops.h:141 |
| 构造 doorbell | Roce3DbEntry，dbAddr=dbVa | rdma_vendor_1825_ops.h:167 |
| 构造 RTS SQE | WRITE_VALUE 型，写 dbValue 到 dbAddr | sqe_build_a5.cc:159 |
| 触发芯片 | ConfigSqTail → halSqCqConfig | rtsq_base.cc:131（与 UB 共用） |

**代码之外、无法从本仓确认的**（与 UB 同）：
- `halSqCqConfig` 内部如何写寄存器（外部驱动接口）。
- TS/STARS 硬件取走 WRITE_VALUE SQE 后如何写 QP 门铃寄存器、RoCE 网卡如何取 WQE 执行 RDMA 写（硬件/固件行为）。

---

> **相关文档**：[数据面接口深度解析](data_plane_notify_fence_apis.md) | [问答记录](qa_archive_data_plane_apis.md)

