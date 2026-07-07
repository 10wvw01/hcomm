# HcommWriteReduceWithNotifyOnThread —— 从 API 到硬件 SQE 下发全链路

> 本文只讲 `HcommWriteReduceWithNotifyOnThread` 这一个接口（AICPU_TS 场景），一步步追到硬件 SQE 下发。每段代码都附带指向源文件对应位置的链接。
>
> 建议先读 [WriteWithNotify 全链路](HcommWriteWithNotifyOnThread_sqe_flow.md)——本文与之高度同构，只讲多出来的"Reduce"维度，重复部分简写并指向那份文档。

---

## 核心结论先行

`HcommWriteReduceWithNotifyOnThread` = `WriteWithNotify` **再加一个归约（Reduce）维度**：

| 接口 | 硬件做的事 |
|------|-----------|
| `HcommWriteOnThread` | 读本地 → 写远端 |
| `HcommWriteWithNotifyOnThread` | 读本地 → 写远端 → 发通知 |
| **`HcommWriteReduceWithNotifyOnThread`** | 读本地 + **读远端 → 归约（SUM/MAX/MIN...）→ 写回远端** → 发通知 |

两个关键区别，都有代码依据：

1. **只有 UB 支持，RoCE 不支持**。`RoceTransportLiteImpl` 没有 override `WriteReduceWithNotify`，落到基类**空实现**（什么都不做）。RDMA vendor 的 `BuildWriteReduceWqe` 默认返回 `NOT_SUPPORT`。所以本文只有 UB 一条真实路径。
2. **UB 路径 = WriteWithNotify + 每片 WQE 填归约信息**。整体结构和 `WriteWithNotify` 一模一样（分片、尾片融合 notify、一次 doorbell），唯一多的是每片 WQE 前调 `FillCommSqeReduceInfo`，把 reduceOp/dataType 填进 WQE 的 udf 字段，让 UB 网卡在写的时候顺带做归约。

---

## 全景图（UB 路径）

```
HcommWriteReduceWithNotifyOnThread                      [API 入口]
  │  count × SIZE_TABLE[dataType] → len
  │  CheckDataTypeAndReduceOp 校验
  │  ReduceIn{dataType, reduceOp} + WithNotifyIn{notifyIdx}
  ▼
UbTransportLiteImpl::WriteReduceWithNotify   ← 仅 UB
  （RoCE 落基类空实现，no-op）
  │
  ├─① UbConnLite::WriteReduceWithNotify                [构造并写 WQE]
  │     └─ ProcessSlicesWithNotify（按 dataType 对齐分片）
  │           ├─ 前面各片: FillCommSqeReduceInfo + WRITE WQE
  │           └─ 尾片:     FillCommSqeReduceInfo + WRITE_WITH_NOTIFY WQE（数据+归约+通知融合）
  │
  └─② BuildUbDbSendTask → 敲门铃 → ConfigSqTail【触发芯片】
```

和 WriteWithNotify 全景图唯一的差别：每片 WQE 多了 `FillCommSqeReduceInfo`。

---

## 第 0 步：API 入口

**文件**：[aicpu_ts_primitives_c_adpt.cc:596](../../../src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc#L596)

```cpp
int32_t HcommWriteReduceWithNotifyOnThread(ThreadHandle thread, ChannelHandle channel, void *dst,
    const void *src, uint64_t count, HcommDataType dataType, HcommReduceOp reduceOp, uint32_t remoteNotifyIdx)
{
    CHK_PTR_NULL(dst);
    CHK_PTR_NULL(src);
    AddThread(thread);
    Thread *const threadPtr = reinterpret_cast<Thread *>(thread);
    CHK_PTR_NULL(threadPtr);

    uint64_t len = count * SIZE_TABLE[dataType];   // ★元素个数 → 字节数

    if (threadPtr->IsDeviceA5()) {
        auto *const transportLitePtr = reinterpret_cast<Hccl::BaseTransportLiteImpl *>(channel);
        auto *const streamLitePtr = static_cast<Hccl::StreamLite *>(threadPtr->GetStreamLitePtr());

        Hccl::RmaBufferLite locRmaBuf;
        ret = transportLitePtr->BuildLocRmaBufferLite(reinterpret_cast<uintptr_t>(src), len, locRmaBuf);
        const Hccl::Buffer rmtBuf{reinterpret_cast<uintptr_t>(dst), len};

        ret = CheckDataTypeAndReduceOp(dataType, reduceOp);                    // ★校验类型+操作
        Hccl::ReduceIn reduceIn{mapHcommDataTypeToA5.at(dataType),             // ★归约描述符
                                mapHcommReduceOpToA5.at(reduceOp)};
        Hccl::WithNotifyIn withNotify{Hccl::TransportNotifyType::NORMAL, remoteNotifyIdx};

        EXCEPTION_CATCH(transportLitePtr->WriteReduceWithNotify(locRmaBuf, rmtBuf, reduceIn, withNotify, *streamLitePtr),
            ret = HCCL_E_INTERNAL);
    } else {
        ret = HCCL_E_NOT_SUPPORT;   // 非 A5 直接不支持
    }
    // ...
}
```

比 WriteWithNotify 入口多的三样（都是"Reduce"带来的）：

- **`count × SIZE_TABLE[dataType]` → `len`**：入参是元素个数 `count` + 数据类型，Reduce 的单位是元素（"对 1024 个 FP32 求和"），要先换算成字节数 `len`。
- **`CheckDataTypeAndReduceOp`**：校验 dataType/reduceOp 是否被 A5 支持（WriteWithNotify 不涉及归约，无此校验）。
- **`ReduceIn{dataType, reduceOp}`**：把归约的数据类型和操作打包成描述符，传给 `WriteReduceWithNotify`。

### 新增3：两套枚举映射表

```cpp
std::unordered_map<HcommDataType, Hccl::DataType> mapHcommDataTypeToA5 = {
    {HCOMM_DATA_TYPE_INT8,  Hccl::DataType::INT8},
    {HCOMM_DATA_TYPE_FP32,  Hccl::DataType::FP32},
    {HCOMM_DATA_TYPE_BFP16, Hccl::DataType::BFP16},
    // ... 共15种类型
};

std::unordered_map<HcommReduceOp, Hccl::ReduceOp> mapHcommReduceOpToA5 = {
    {HCOMM_REDUCE_SUM,  Hccl::ReduceOp::SUM},
    {HCOMM_REDUCE_MAX,  Hccl::ReduceOp::MAX},
    {HCOMM_REDUCE_MIN,  Hccl::ReduceOp::MIN},
    {HCOMM_REDUCE_PROD, Hccl::ReduceOp::PROD},
};
```

`HcommDataType` / `HcommReduceOp` 是 `hcomm_primitives.h` 中的**对外公开枚举**，`Hccl::DataType` / `Hccl::ReduceOp` 是 A5 传输层的**内部枚举**。两套枚举数值不同，通过 `unordered_map` 转换，让对外 API 和内部实现解耦。

### 新增4：`ReduceIn` — 归约操作描述符

```cpp
Hccl::ReduceIn reduceIn{mapHcommDataTypeToA5.at(dataType), mapHcommReduceOpToA5.at(reduceOp)};
```

`ReduceIn` 把数据类型和归约操作打包成一个描述符，告诉硬件"以什么类型、做什么归约"。对比 `WriteWithNotify` 只需要 `locRmaBuf` + `rmtBuf` + `withNotify`，这里多了 `reduceIn`——"Write"和"WriteReduce"的核心区别就是多出来的这层语义。

### 新增5：`WriteReduceWithNotify` — 三合一 Task

```cpp
transportLitePtr->WriteReduceWithNotify(locRmaBuf, rmtBuf, reduceIn, withNotify, *streamLitePtr);
```

子类实现大致流程：

```
构造 Task 描述符:
  - 操作类型: WRITE_REDUCE_WITH_NOTIFY
  - 源地址/长度/lkey: 来自 locRmaBuf
  - 目的地址/长度:     来自 rmtBuf
  - 归约信息:          来自 reduceIn {dataType, reduceOp}
  - 通知信息:          来自 withNotify {NORMAL, idx}

写入 TS 调度队列

TS 硬件取走 → 执行:
  → 从本地内存读取数据 (src)
  → 从远端内存读取数据 (dst)
  → 执行归约操作 (如 SUM: dst = dst + src)
  → 写回远端内存
  → 发送 Notify 信号
```

> `SIZE_TABLE`、`CheckDataTypeAndReduceOp`、双枚举映射表的细节见 [问答记录 Q6](qa_archive_data_plane_apis.md)。

---

## 分叉：UB 支持，RoCE 是空操作

`transportLitePtr->WriteReduceWithNotify(...)` 是虚函数，按 channel 真实类型分派：

### RoCE 通道 → 基类空实现（no-op）

`RoceTransportLiteImpl` **没有** override `WriteReduceWithNotify`，落到基类：

**文件**：[base_transport_lite_impl.h:129](../../../src/legacy/ascend950/unified_platform/resource/transport/aicpu/base_transport_lite_impl.h#L129)

```cpp
virtual void WriteReduceWithNotify(const RmaBufferLite &loc, const Buffer &rmt, const ReduceIn &reduceIn,
                                   const WithNotifyIn &withNotify, const StreamLite &stream)
{
    (void)loc; (void)rmt; (void)reduceIn; (void)withNotify; (void)stream;   // ★什么都不做
}
```

RoCE 头文件里没有任何 Reduce 相关声明；RDMA vendor 层的 `BuildWriteReduceWqe` 默认也是 `NOT_SUPPORT`（[rdma_vendor_base_ops.h:130](../../../src/legacy/ascend950/unified_platform/resource/connection/aicpu/rdma_vendor_base_ops.h#L130)）。所以 **RoCE 通道调这个接口是空操作**——不报错、也不做归约。真正的实现只有 UB。

### UB 通道 → 真实实现

下面全部是 UB 路径。

---

## 第 1 步（UB）：传输层 WriteReduceWithNotify

**文件**：[ub_transport_lite_impl.cc:929](../../../src/legacy/ascend950/unified_platform/resource/transport/aicpu/ub_transport_lite_impl.cc#L929)

```cpp
void UbTransportLiteImpl::WriteReduceWithNotify(const RmaBufferLite &loc, const Buffer &rmt, const ReduceIn &reduceIn,
                                                const WithNotifyIn &withNotify, const StreamLite &stream)
{
    SqeConfigLite cfg;
    SetFenceConfig(cfg);
    u64 notifyData = 1;

    auto locRmaBufSlicelite = GetRmaBufSlicelite(loc);
    auto rmtRmaBufSlicelite = GetRmtRmaBufSliceLite(rmt);
    auto rmtNotifySliceLite = GetRmtNotifySliceLite(withNotify.index_);
    connVec[0]->WriteReduceWithNotify(reduceIn.dataType, reduceIn.reduceOp,   // ★多传 dataType/reduceOp
                                      locRmaBufSlicelite, rmtRmaBufSlicelite, cfg, stream, connOut,
                                      rmtNotifySliceLite, notifyData);
    BuildUbDbSendTask(stream, connVec[0]->GetUbJettyLiteId(), connOut.pi);    // ② 敲门铃

    // ... 维测旁路（taskType = TASK_WRITE_REDUCE_WITH_NOTIFY），正常跑跳过 ...
}
```

和 `WriteWithNotify`（[WriteWithNotify 文档第 1 步](HcommWriteWithNotifyOnThread_sqe_flow.md)）几乎一样，唯一区别：多把 `reduceIn.dataType` / `reduceIn.reduceOp` 传给连接层。`GetRmaBufSlicelite` / `GetRmtNotifySliceLite` / `SetFenceConfig` 同 WriteWithNotify，不重复。

---

## 第 2 步（UB）：构造带归约的 WQE

### 2.1 UbConnLite::WriteReduceWithNotify —— 每片 WQE 加归约信息

**文件**：[ub_conn_lite.cc:423](../../../src/legacy/ascend950/unified_platform/resource/connection/aicpu/ub_conn_lite.cc#L423)

```cpp
void UbConnLite::WriteReduceWithNotify(DataType dataType, ReduceOp reduceOp, const RmaBufSliceLite &loc,
                                       const RmtRmaBufSliceLite &rmt, const SqeConfigLite &cfg, const StreamLite &stream,
                                       ConnLiteOperationOut &out, const RmtRmaBufSliceLite &notify, u64 notifyData)
{
    ProcessSlicesWithNotify(
        loc, rmt,
        [&](const RmaBufSliceLite &locSlice, const RmtRmaBufSliceLite &rmtSlice, u32 cqeEnable) {  // 前面各片
            UdmaSqeWrite sqe{};
            FillCommSqeReduceInfo(sqe.comm, reduceOp, dataType);      // ★填归约信息
            FillOneSqeWrite(locSlice, rmtSlice, cfg, &sqe, UDMA_OPC_WRITE, cqeEnable);
            ProcessOneWqe(&sqe, UDMA_OPC_WRITE, stream);
        },
        [&](const RmaBufSliceLite &locSlice, const RmtRmaBufSliceLite &rmtSlice) {                 // 尾片
            UdmaSqeWriteWithNotify sqe{};
            FillCommSqeReduceInfo(sqe.comm, reduceOp, dataType);      // ★填归约信息
            ProcessOneWqeWithNotify(locSlice, rmtSlice, cfg, &sqe, notify, notifyData,
                                    WRITE_WITH_NOTIFY_OPCODE, stream);
        },
        dataType);   // ★传 dataType：分片大小按数据类型对齐

    out.pi = pi;
}
```

对比 [WriteWithNotify 的 `UbConnLite::WriteWithNotify`](HcommWriteWithNotifyOnThread_sqe_flow.md)，两处不同：
1. **每片 WQE 组装前多调 `FillCommSqeReduceInfo(sqe.comm, reduceOp, dataType)`** —— 这是"Reduce"的核心。
2. `ProcessSlicesWithNotify` 多传了 `dataType` 参数 —— 分片大小要按数据类型大小对齐（归约不能把一个元素切两半）。

分片对齐逻辑（`ProcessSlicesWithNotify`，[ub_conn_lite.cc:143](../../../src/legacy/ascend950/unified_platform/resource/connection/aicpu/ub_conn_lite.cc#L143)）：

```cpp
u32 sliceSize = UB_DMA_MAX_READ_WEITE_SIZE;
if (dataType != DataType::INVALID) {
    u32 dataTypeSize = DATA_TYPE_SIZE_MAP.at(dataType);
    sliceSize = UB_DMA_MAX_READ_WEITE_SIZE / dataTypeSize * dataTypeSize;   // ★向下取整到数据类型的整数倍
}
```

### 2.2 FillCommSqeReduceInfo —— 把归约信息填进 WQE 的 udf 字段

**文件**：[ub_conn_lite.cc:76](../../../src/legacy/ascend950/unified_platform/resource/connection/aicpu/ub_conn_lite.cc#L76)

```cpp
void UbConnLite::FillCommSqeReduceInfo(UdmaSqeCommon &sqeComm, ReduceOp reduceOp, DataType dataType, u32 udfType) const
{
    sqeComm.inlinedata.udfData.udfType = udfType;   // 0 代表 inline reduce

    if ((g_ubmaDataOpMap.find(reduceOp) != g_ubmaDataOpMap.end()) &&
        (g_ubmaDataTypeMap.find(dataType) != g_ubmaDataTypeMap.end())) {
        sqeComm.inlinedata.udfData.reduceOp   = g_ubmaDataOpMap.at(reduceOp);      // ★归约操作 → UBMA 硬件枚举
        sqeComm.inlinedata.udfData.reduceType = g_ubmaDataTypeMap.at(dataType);    // ★数据类型 → UBMA 硬件枚举
    } else {
        THROW<InvalidParamsException>(...);   // 不支持的组合直接抛异常
    }

    sqeComm.udfFlag = 1;   // ★udf 字段有效标志：网卡看到这个才会做归约
}
```

这就是"Reduce"落到硬件的地方：
- `udfType = 0`：inline reduce（内联归约）。
- `reduceOp` / `reduceType`：再经 `g_ubmaDataOpMap` / `g_ubmaDataTypeMap` 映射成 **UBMA 硬件识别的枚举**（注意：这是第二次枚举映射——API 层 `mapHcommReduceOpToA5` 已把 HCOMM 枚举转成 `Hccl::ReduceOp`，这里再转成 UBMA 硬件枚举）。
- **`udfFlag = 1`**：关键开关。网卡读 WQE 时看到 `udfFlag = 1`，就知道这不是普通写，而是"写的同时做归约"——从对端读出原值、和本地数据按 `reduceOp` 归约、结果写回对端。

对比普通 `WriteWithNotify` 的 `FillCommSqe`（[NotifyRecord 文档 2.2](HcommChannelNotifyRecordOnThread_sqe_flow.md)）：那里 `udfFlag = 0`，网卡只做纯写；这里 `udfFlag = 1` + udfData，网卡做归约写。**同一个 WQE 结构 `UdmaSqeWrite`，靠 udfFlag 区分"写"还是"归约写"。**

### 2.3 写进 UB SQ + 尾片融合 notify

后续 `FillOneSqeWrite` / `ProcessOneWqe`（前片）和 `ProcessOneWqeWithNotify`（尾片，融合 notify，96 字节占 2 wqebb）与 `WriteWithNotify` **完全一样**，见 [WriteWithNotify 文档 2.1/2.2](HcommWriteWithNotifyOnThread_sqe_flow.md)。区别仅在于这些 WQE 的 comm 段已经被 `FillCommSqeReduceInfo` 打上了 udfFlag。

---

## 第 3 步：敲门铃 + 触发芯片

和 `WriteWithNotify` / `NotifyRecord` 的 UB 路径**完全一样**：`BuildUbDbSendTask` → `RtsqA5::UbDbSend` → `BuildA5SqeUbDbSend`（DOORBELL 型 RTS SQE）→ `RefreshInfo` → `LaunchTask` → `ConfigSqTail` → `halSqCqConfig`（写 tail 寄存器，触发芯片）。详见 [NotifyRecord 全链路第 3~4 步](HcommChannelNotifyRecordOnThread_sqe_flow.md)。

---

## 第 4 步：硬件行为（代码之外）

`ConfigSqTail` 之后由硬件/固件完成，本仓看不到，仅据 SQE 字段语义（`udfFlag=1` + udfData）推断：

1. TS/STARS 取走 doorbell SQE，敲 UB jetty 门铃。
2. UB 网卡从 SQ 取 WQE，看到 `udfFlag = 1`：
   - 从本地读数据；
   - 从对端读原值；
   - 按 `reduceOp`（如 SUM）归约：`对端 = 对端 + 本地`；
   - 结果写回对端。
3. 尾片 WQE 完成后，把 notify 值 `1` 写到对端 notify 内存。
4. 对端 `HcommChannelNotifyWaitOnThread` 轮询到 notify 置位 → 得知归约结果已就位。

---

## 与 WriteWithNotify 的差异小结

| 维度 | WriteWithNotify | WriteReduceWithNotify |
|------|-----------------|----------------------|
| 入参 | dst/src/**len** | dst/src/**count + dataType + reduceOp** |
| 换算 | 无 | `len = count × SIZE_TABLE[dataType]` |
| 校验 | 无 | `CheckDataTypeAndReduceOp` |
| 传输层多传 | — | `dataType` / `reduceOp` |
| WQE 差别 | `udfFlag = 0`（纯写） | 每片 `FillCommSqeReduceInfo` → `udfFlag = 1`（归约写） |
| 分片对齐 | 按 `UB_DMA_MAX_READ_WEITE_SIZE` | 额外按 `dataTypeSize` 向下取整对齐 |
| RoCE 支持 | 支持（数据 WQE + 独立 notify WQE） | **不支持**（基类空实现，no-op） |
| 硬件动作 | 读本地 → 写远端 → 通知 | 读本地+读远端 → 归约 → 写回 → 通知 |

一句话：`WriteReduceWithNotify` 就是在 `WriteWithNotify` 的每个 WQE 上打了个"归约开关"（udfFlag=1 + reduceOp/dataType），让网卡把"写"变成"归约写"。其余下发流程原样复用。

---

## 代码可确认 vs 代码之外

**代码里能确认的**（每步都有文件:行号）：

| 阶段 | 动作 | 位置 |
|------|------|------|
| API 分派 | count→len、校验、ReduceIn、虚函数分派 | aicpu_ts_primitives_c_adpt.cc:596 |
| RoCE 分支 | 基类空实现（no-op） | base_transport_lite_impl.h:129 |
| UB 传输层 | 多传 dataType/reduceOp | ub_transport_lite_impl.cc:929 |
| UB 连接层 | 每片加 FillCommSqeReduceInfo | ub_conn_lite.cc:423 |
| 归约信息入 WQE | udfFlag=1 + reduceOp/reduceType 映射 | ub_conn_lite.cc:76 |
| 分片对齐 | 按 dataTypeSize 对齐 | ub_conn_lite.cc:143 |
| 写 UB SQ / 尾片融合 notify | 同 WriteWithNotify | ub_conn_lite.cc:230 |
| 敲门铃+触发 | 同 NotifyRecord | 见 NotifyRecord 文档 |

**代码之外、无法从本仓确认的**：
- `halSqCqConfig` 内部如何写寄存器（外部驱动接口）。
- UB 网卡看到 `udfFlag=1` 后，物理上如何读对端原值、做归约、写回（硬件/固件行为）。

---

> **相关文档**：[WriteWithNotify 全链路](HcommWriteWithNotifyOnThread_sqe_flow.md) | [NotifyRecord 全链路](HcommChannelNotifyRecordOnThread_sqe_flow.md) | [NotifyWait 全链路](HcommChannelNotifyWaitOnThread_sqe_flow.md) | [数据面接口深度解析](data_plane_notify_fence_apis.md) | [问答记录](qa_archive_data_plane_apis.md)
