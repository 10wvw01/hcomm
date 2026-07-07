# 数据面通知/同步 API 问答记录

> 本文档记录关于六大数据面 API 的问答交流，供后续参考。最终成文见 [data_plane_notify_fence_apis.md](data_plane_notify_fence_apis.md)。

---

## Q1: 如何通俗理解 HcommChannelNotifyRecordOnThread？

**问**：用更通俗易懂的方式解释下 HcommChannelNotifyRecordOnThread 是什么作用。

**答**：

打个比方：**快递签收通知**。

想象张三和李四住在两栋楼里，之间有一条快递通道（Channel）。约定：张三把东西放到李四门口后，需要摁门铃通知李四"东西到了"。

`HcommChannelNotifyRecordOnThread` 就是 **"摁门铃"** 这个动作。

**为什么需要它？** 因为 RDMA 写数据是"静默"的——张三通过 RDMA Write 直接把数据写到李四内存里，但李四不知道数据什么时候写完。如果提前去读，可能读到一半的数据，导致错误。

时序：

```
张三（写端）：                          李四（读端）：

  写入数据到李四内存                     一直等着门铃响
         │                                   │
         ▼                                   │
  摁门铃 ─────────── 信号 ──────────►   门铃响了！
  (NotifyRecord)                      (NotifyWait 收到)
                                           │
                                           ▼
                                      安全地去读数据
                                      （数据肯定写完了）
```

底层技术上，它通过网卡发一个 **0 字节的 RDMA Write With Immediate**，携带一个 32 位"暗号"（Notify ID）。对端 NotifyWait 就在 Completion Queue 里翻找，直到暗号对上。

**与 WriteWithNotify 的区别**：

| | WriteWithNotify（一体式） | Write + NotifyRecord（分离式） |
|---|---|---|
| 操作次数 | 1 次 | 2 次 |
| 灵活性 | 低 | 高，可插入其他操作 |
| 适用场景 | 简单写完即通知 | 复杂编排：写A→写B→Fence→通知 |

**一句话**：`HcommChannelNotifyRecordOnThread` 就是通信通道上的"门铃"——告诉对端"你等的东西已经就位了，可以安全读取"。

---

## Q2: CPU RoCE 和 AICPU_TS 有什么区别？

**问**：CPU RoCE 和 AICPU 实现上有什么区别，是不同的通信引擎吗？

**答**：对，**CPU RoCE 和 AICPU_TS 是两个完全不同的通信引擎**。

### 一句话区分

| | CPU RoCE | AICPU_TS |
|---|---|---|
| **谁在干活** | Host 上的 CPU | NPU 上的 AI CPU |
| **调度方式** | 操作系统线程 | TS（Task Scheduler）硬件调度器 |
| **硬件驱动** | ibv_post_send / ibv_poll_cq | Task 描述符下发到 TS 队列 |
| **Channel 类型** | HostCpuRoceChannel | BaseTransportLiteImpl / UbTransportLiteImpl |
| **内存在哪** | Host 内存 | Device 内存（HBM） |

### 具体到 NotifyRecord 的实现区别

**CPU RoCE**：CPU 自己跑代码 → `ibv_post_send(qp, IBV_WR_RDMA_WRITE_WITH_IMM, imm_data=dpuNotifyId)` → 直接操作网卡 QP。thread 参数传 0。

**AICPU_TS**：AI CPU 跑 Kernel → `transportLitePtr->Post(remoteNotifyIdx, *streamLitePtr)` → 写 Task 描述符到 TS 队列 → TS 硬件调度器取走执行。thread 必须有效（通过 `HcclThreadAcquire` 申请）。

### 为什么有两套？

本质上是 **执行位置不同**：

```
Host (x86/ARM):
  CPU RoCE 引擎 → CPU 直接调 verbs 操作 RoCE 网卡
  适用：Host 内存 ↔ Device 内存 (H2D/D2H)
       │ PCIe
       ▼
NPU Device:
  AICPU_TS 引擎 → AI CPU 写 Task 描述符 → TS 调度
  适用：Device 内存间通信 (D2D)，不占计算核
```

---

## Q3: 从 C++ 语法与实现角度详解 HcommChannelNotifyRecordOnThread

**问**：基于 `aicpu_ts_primitives_c_adpt.cc`，从 C++ 语法角度和接口实现角度，详细解释 `HcommChannelNotifyRecordOnThread` 的实现，包括前置知识。

**答**：

### 前置知识

**1. `ThreadHandle` 和 `ChannelHandle` 的本质**

```c
// hcomm_primitives.h:29,37
typedef uint64_t ThreadHandle;
typedef uint64_t ChannelHandle;
```

它们都是 `uint64_t`，**不是指针，而是不透明句柄**。调用方拿到的是一个数字，实现方通过 `reinterpret_cast` 把它还原成真正的对象指针——这是 C 风格 API 对 C++ 多态的典型包装手法。

**2. `thread_local LaunchContext g_threadLaunchCtx`**

```cpp
// aicpu_ts_primitives_c_adpt.cc:32
thread_local LaunchContext g_threadLaunchCtx;
```

`thread_local` 是 C++11 关键字，每个线程有自己独立的 `g_threadLaunchCtx` 实例。这个对象是本线程的"任务上下文"，维护着当前线程上所有待下发的 API 调用状态，支持 Eager 模式和 Batch 模式切换。

**3. `AddThread(thread)` 辅助函数**

```cpp
// aicpu_ts_primitives_c_adpt.cc:48-50
void AddThread(ThreadHandle thread) {
    g_threadLaunchCtx.AddThread(thread);
}
```

把当前线程句柄注册到 `LaunchContext` 中。如果处于 Batch 模式，后续的数据面 API 调用会被缓存而不立即下发；Eager 模式下每次调用立即下发。

**4. `Thread` 抽象类关键接口**

```cpp
// thread.h:69-82
class Thread {
public:
    virtual bool IsDeviceA5() const = 0;          // 判断是不是A5设备
    virtual Stream *GetStream() const = 0;         // 获取旧版Stream (A2/A3)
    virtual void *GetStreamLitePtr() const = 0;    // 获取StreamLite指针 (A5)
};
```

`Thread` 是多态的——A5 设备上是一个具体子类，A2/A3 上是另一个。`IsDeviceA5()` 是运行时类型分发的虚函数，决定走 TransportLite 路径还是旧版 Transport 路径。

**5. `BaseTransportLiteImpl` —— A5 的传输抽象**

```cpp
// base_transport_lite_impl.h:69-73
virtual void Post(u32 index, const StreamLite &stream)
{
    (void)index;
    (void)stream;
}
```

基类给了空实现，真正的实现在子类（如 `UbTransportLiteImpl`）里。`Post` 方法接收一个 Notify 索引和一个 `StreamLite` 引用，在子类里会构造一个 `TransferType::NOTIFY_RECORD` 类型的 Task 描述符写入 TS 调度队列。

**6. `StreamLite` —— A5 设备的轻量级 Stream**

```cpp
// stream_lite.h:19-56
class StreamLite {
public:
    u32 GetId() const;
    u32 GetSqId() const;      // 调度队列ID
    u32 GetCqId() const;      // 完成队列ID
    RtsqBase *GetRtsq() const; // 运行时调度队列
};
```

<MARK>`StreamLite` 封装了 A5 设备上的 SQ（调度队列）和 CQ（完成队列）的硬件资源。每个 Thread 都关联一个 `StreamLite`，所有 Task 描述符都写入这个 Stream 对应的 SQ，TS 硬件从 SQ 中取 Task 执行。</MARK>

---

### 逐行分析

**源码位置**：[aicpu_ts_primitives_c_adpt.cc:832-860](../../../src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc#L832)
```cpp
int32_t HcommChannelNotifyRecordOnThread(ThreadHandle thread, ChannelHandle channel, uint32_t remoteNotifyIdx)
{
    HCCL_INFO("[%s] START. thread[0x%llx], channel[0x%llx], remoteNotifyIdx[%u].", __func__, thread, channel, remoteNotifyIdx);

    AddThread(thread);

    Thread *const threadPtr = reinterpret_cast<Thread *>(thread);
    CHK_PTR_NULL(threadPtr);

    HcclResult ret = HCCL_SUCCESS;
    if (threadPtr->IsDeviceA5()) {
        HCCL_DEBUG("[%s] Running on A5.", __func__);
        auto *const transportLitePtr = reinterpret_cast<Hccl::BaseTransportLiteImpl *>(channel);
        CHK_PTR_NULL(transportLitePtr);
        auto *const streamLitePtr = static_cast<Hccl::StreamLite *>(threadPtr->GetStreamLitePtr());
        CHK_PTR_NULL(streamLitePtr);
        HCCL_INFO("channel streamlite ptr %p.", streamLitePtr);

        EXCEPTION_CATCH(transportLitePtr->Post(remoteNotifyIdx, *streamLitePtr), ret = HCCL_E_INTERNAL);
    } else {
        Stream *stream = GetStream(thread);
        CHK_PTR_NULL(stream);

        ret = HcclRemoteNotifyRecord(stream, reinterpret_cast<void *>(channel), remoteNotifyIdx);
    }
    CHK_PRT_RET(ret != HCCL_SUCCESS, HCCL_ERROR("[%s] FAIL. thread[0x%llx], channel[0x%llx], remoteNotifyIdx[%u].", __func__, thread, channel, remoteNotifyIdx), ret);
    HCCL_INFO("[%s] SUCCESS.", __func__);
    return HCCL_SUCCESS;
}
```
```cpp
int32_t HcommChannelNotifyRecordOnThread(
    ThreadHandle thread, ChannelHandle channel, uint32_t remoteNotifyIdx)
```

**函数签名**：返回 `int32_t`（0 成功，其他失败），三个参数都是值传递。<MARK>`thread` 和 `channel` 表面是 `uint64_t`，实为指针。</MARK>

```cpp
    HCCL_INFO("[%s] START. thread[0x%llx], channel[0x%llx], remoteNotifyIdx[%u].",
        __func__, thread, channel, remoteNotifyIdx);
```

**入口日志**：`__func__` 是 C++11 标准预定义变量，展开为当前函数名。`%llx` 打印 64 位十六进制句柄值，`%u` 打印 32 位无符号索引。

```cpp
    AddThread(thread);
```

**线程注册**：<MARK>将 `thread` 句柄注册到当前线程的 `g_threadLaunchCtx` 中。语义是"后续所有数据面操作，都要下发到这个 thread 对应的硬件队列上"。</MARK>

```cpp
    Thread *const threadPtr = reinterpret_cast<Thread *>(thread);
    CHK_PTR_NULL(threadPtr);
```

**句柄还原 + 空指针检查**：

- `reinterpret_cast<Thread *>(thread)`：将 `uint64_t` 强转为 `Thread *` 指针。这是 C 风格 API 的核心技巧——对外暴露不透明句柄，内部还原为多态对象。
- `Thread *const`：指针本身不可变（顶层 const），但指向的对象可以修改。
- `CHK_PTR_NULL(threadPtr)`：如果还原后的指针是 `nullptr`，打印日志并返回 `HCCL_E_PTR`。

```cpp
    HcclResult ret = HCCL_SUCCESS;
    if (threadPtr->IsDeviceA5()) {
```

**设备类型判断 + 运行时多态分发**：

`IsDeviceA5()` 是 `Thread` 的纯虚函数。这里发生的是 C++ 虚函数调用——根据 `threadPtr` 指向的实际子类类型，调用对应的实现。这就是"策略模式"的手动版本——根据设备类型走不同的代码路径，但没有用 `dynamic_cast`，而是用虚函数查询，避免了 RTTI 开销。

```cpp
        auto *const transportLitePtr =
            reinterpret_cast<Hccl::BaseTransportLiteImpl *>(channel);
        CHK_PTR_NULL(transportLitePtr);
```

**Channel 句柄还原**：A5 设备上，`ChannelHandle` 实际上就是一个 `BaseTransportLiteImpl`（或其子类）的指针。`auto *const` 写法：`auto` 推导类型，`*const` 表示指针不可变。

```cpp
        auto *const streamLitePtr =
            static_cast<Hccl::StreamLite *>(threadPtr->GetStreamLitePtr());
        CHK_PTR_NULL(streamLitePtr);
```

**获取 StreamLite**：`GetStreamLitePtr()` 返回 `void *`。用 `static_cast` 而非 `reinterpret_cast` 转为 `StreamLite *`，因为 `void *` → 具体类型的转换在 C++ 中是良定义的。<MARK>每个 Thread 都绑定了一个硬件 Stream，Stream 里包含 SQ（调度队列），TransportLite 的 `Post` 需要知道把 Task 描述符写到哪个 SQ 里。</MARK>

```cpp
        EXCEPTION_CATCH(
            transportLitePtr->Post(remoteNotifyIdx, *streamLitePtr),
            ret = HCCL_E_INTERNAL);
```

**核心调用 + 异常安全**：整个函数的核心——真正下发 Notify 的地方。

展开 `EXCEPTION_CATCH` 宏：
```cpp
do {
    try {
        transportLitePtr->Post(remoteNotifyIdx, *streamLitePtr);
    } catch (HcclException & e) {
        HCCL_ERROR("exception caught:%s", e.what());
        ret = HCCL_E_INTERNAL;
    } catch (std::exception & e) {
        HCCL_ERROR("exception caught:%s", e.what());
        ret = HCCL_E_INTERNAL;
    } catch (...) {
        ret = HCCL_E_INTERNAL;
    }
} while (0);
```

**三个要点**：
1. `transportLitePtr->Post(remoteNotifyIdx, *streamLitePtr)`：调用虚函数 `Post`，注意 `streamLitePtr` 解引用后传的是 `const StreamLite &` 引用，避免拷贝。
2. **异常安全**：三层 catch 保证 `Post` 内部即使 THROW 异常也不崩溃，优雅捕获并设置错误码。
3. **`Post` 的语义**：<MARK>在子类实现中，构造一个 `TransferType::NOTIFY_RECORD` 类型的 Task 描述符，写入 TS 调度队列，TS 硬件随后取走 Task，向对端发送 Notify 信号。</MARK>

```cpp
    } else {
        Stream *stream = GetStream(thread);
        CHK_PTR_NULL(stream);

        ret = HcclRemoteNotifyRecord(stream,
            reinterpret_cast<void *>(channel), remoteNotifyIdx);
    }
```

**旧版路径（非 A5 设备）**：`GetStream(thread)` 获取旧版 `Stream *`，`HcclRemoteNotifyRecord` 走 DPU Notify 轮询机制。

```cpp
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[%s] FAIL. ...", __func__, ...), ret);
    HCCL_INFO("[%s] SUCCESS.", __func__);
    return HCCL_SUCCESS;
```

**结果检查 + 统一出口**：无论 A5 路径还是旧版路径，最终统一检查 `ret`。失败返回原始错误码，成功返回 0。

---

### 完整调用链总结

```
HcommChannelNotifyRecordOnThread(thread, channel, remoteNotifyIdx)
  │
  ├─ AddThread(thread)
  │   └─ g_threadLaunchCtx.AddThread(thread)     // 注册线程上下文
  │
  ├─ reinterpret_cast<Thread*>(thread)
  │   └─ CHK_PTR_NULL                            // 空指针检查
  │
  ├─ threadPtr->IsDeviceA5() ?                   // 虚函数分发
  │
  │   ├─ [YES, A5 设备]
  │   │   ├─ reinterpret_cast<BaseTransportLiteImpl*>(channel)
  │   │   ├─ threadPtr->GetStreamLitePtr() → static_cast<StreamLite*>
  │   │   └─ transportLitePtr->Post(remoteNotifyIdx, *streamLitePtr)
  │   │       └─ [子类实现] 构造 NOTIFY_RECORD Task 描述符
  │   │           └─ 写入 TS 调度队列 (SQ)
  │   │               └─ TS 硬件取走 → 发送 Notify 到对端
  │   │
  │   └─ [NO, A2/A3 设备]
  │       ├─ GetStream(thread) → Stream*
  │       └─ HcclRemoteNotifyRecord(stream, channel, remoteNotifyIdx)
  │           └─ [旧版 Transport] DPU Notify 轮询机制
  │
  └─ CHK_PRT_RET(ret) → return ret / HCCL_SUCCESS
```

### C++ 语法要点清单

| 语法点 | 出现位置 | 作用 |
|--------|----------|------|
| `thread_local` | 第32行 `g_threadLaunchCtx` | 每线程独立上下文，无锁并发 |
| `reinterpret_cast` | 第838行、844行 | 句柄→指针还原，C API 桥接 C++ 多态 |
| `static_cast` | 第846行 | `void*`→具体类型，比 reinterpret_cast 更安全 |
| `Thread *const` | 第838行 | 顶层 const，指针本身不可变 |
| `auto *const` | 第844行、846行 | 类型推导 + 不可变指针 |
| 虚函数 `IsDeviceA5()` | 第842行 | 运行时多态分发，避免 RTTI 开销 |
| `do { ... } while(0)` | 宏展开 | 宏安全惯用法，适配所有控制流上下文 |
| `UNLIKELY()` | 宏内部 | 编译器分支预测优化 |
| `EXCEPTION_CATCH` | 第850行 | try-catch 三层捕获，不崩溃 |
| `__func__` | 日志中 | C++11 预定义函数名标识符 |
| `%llx` / `%p` | 格式化 | 句柄/指针的十六进制打印 |
| `using namespace hccl;` | 第31行 | 命名空间导入，简化代码书写 |

---

### 补充 A：g_threadLaunchCtx 如何与硬件队列建立联系

**问**：线程注册中"将 thread 注册到 `g_threadLaunchCtx`，语义是后续操作都下发到这个 thread 对应的硬件队列"——`g_threadLaunchCtx` 和硬件队列是怎么联系起来的？

**答**：

`g_threadLaunchCtx` 本身不直接持有硬件队列引用，它只是一个"中间人"——记住当前用哪个 thread，后续操作再从这个 thread 身上取出硬件队列引用。

真正的绑定关系是：

```
Thread 对象 ←──创建时绑定──→ StreamLite ←──内含──→ 硬件 SQ ID + RTSQ 操作接口
```

链路：`AddThread(thread)` → `g_threadLaunchCtx` 记住当前 thread → API 调用时 `threadPtr->GetStreamLitePtr()` 取出 `StreamLite` → `StreamLite` 内含 `sqId` 和 `RtsqBase` 操作接口 → `Post` 内部调用 `rtsq->WriteSqTail(sqId, &desc)` 写入硬件寄存器 → TS 硬件从 SQ 取走 Task。详见 Q4（已合并入此节，不再独立成章）。

---

### 补充 B：NotifyWaitOnThread 对比分析

**问**：基于同样的文件，详解 `HcommChannelNotifyWaitOnThread`，与 NotifyRecord 对比。

**源码位置**：[aicpu_ts_primitives_c_adpt.cc:868-895](../../../src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc#L868)

```cpp
int32_t HcommChannelNotifyWaitOnThread(ThreadHandle thread, ChannelHandle channel,
    uint32_t localNotifyIdx, uint32_t timeOut)
{
    HCCL_INFO("[%s] START. ...", __func__, ...);
    AddThread(thread);
    Thread *const threadPtr = reinterpret_cast<Thread *>(thread);
    CHK_PTR_NULL(threadPtr);

    HcclResult ret = HCCL_SUCCESS;
    if (threadPtr->IsDeviceA5()) {
        auto *const transportLitePtr = reinterpret_cast<Hccl::BaseTransportLiteImpl *>(channel);
        CHK_PTR_NULL(transportLitePtr);
        auto *const streamLitePtr = static_cast<Hccl::StreamLite *>(threadPtr->GetStreamLitePtr());
        CHK_PTR_NULL(streamLitePtr);

        EXCEPTION_CATCH(transportLitePtr->WaitWithTimeout(localNotifyIdx, *streamLitePtr, timeOut),
            ret = HCCL_E_INTERNAL);
    } else {
        Stream *stream = GetStream(thread);
        CHK_PTR_NULL(stream);
        ret = HcclRemoteNotifyWait(stream, reinterpret_cast<void *>(channel), localNotifyIdx, timeOut);
    }
    CHK_PRT_RET(ret != HCCL_SUCCESS, ...);
    return HCCL_SUCCESS;
}
```

**答**：

两函数的结构高度相似——`AddThread`、`reinterpret_cast`、`IsDeviceA5()` 分发、`GetStreamLitePtr()`、`EXCEPTION_CATCH` 包装、`CHK_PRT_RET` 收尾，都是同一模板。下面只讲差异。

**差异1：`localNotifyIdx` vs `remoteNotifyIdx`**

| | NotifyRecord | NotifyWait |
|---|---|---|
| 参数名 | `remoteNotifyIdx` | `localNotifyIdx` |
| 视角 | 发送方：触发**远端**的槽位 | 接收方：等待**本地**的槽位 |
| 比喻 | 摁李四家的门铃 | 等自己家的门铃响 |

Channel 创建时两端各分配 N 个 Notify 槽位。配对使用时数值相同：A 端 `remoteNotifyIdx=0` 触发 B 端 0 号槽位，B 端 `localNotifyIdx=0` 等待自己的 0 号槽位——指向同一个物理槽位，只是命名视角不同。

**差异2：`timeOut` 参数**

NotifyWait 独有的 `uint32_t timeOut`（秒）。AICPU_TS 下 `0` = 永久阻塞，`>0` = 超时秒数。NotifyRecord 没有这个参数因为它异步发射后立即返回，不存在阻塞。

**差异3：核心调用 `WaitWithTimeout` vs `Post`**

这是最大区别：

| | Post | WaitWithTimeout |
|---|---|---|
| 语义 | 异步发射 Notify | 同步阻塞等待 Notify |
| 写入 SQ 后 | 立即返回 | 进入轮询 |
| 返回时机 | Task 提交后 | 收到 Notify 或超时 |
| 函数返回值 | 仅表达提交成功/失败 | 表达等待结果（成功/超时） |

`WaitWithTimeout` 子类实现大致流程：构造 WAIT_NOTIFY Task → 写 SQ → 轮询 CQ / Notify 槽位 → 匹配到信号则成功，超时则返回 `HCCL_E_TIMEOUT`。

**配对使用**：

```
Producer (A端)                             Consumer (B端)
═══════════════                           ═══════════════
HcommWriteOnThread(...)                   HcommChannelNotifyWaitOnThread(
                                               thread, channel,
HcommChannelNotifyRecordOnThread(              localNotifyIdx=0,
    thread, channel,                           timeOut=30);
    remoteNotifyIdx=0)  ── 通知信号 ──►            │
        │                                         ▼
        ▼                                     收到通知！
    立即返回                                  安全读取数据
```

---

## Q5: HcommWriteWithNotifyOnThread 实现分析

**问**：分析 `HcommChannelNotifyWriteWithNotifyOnThread` 的实现，已经是解释过的简略，新内容重点说明。

**源码位置**：[aicpu_ts_primitives_c_adpt.cc:549-594](../../../src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc#L549)

```cpp
int32_t HcommWriteWithNotifyOnThread(ThreadHandle thread, ChannelHandle channel,
    void *dst, const void *src, uint64_t len, uint32_t remoteNotifyIdx)
{
    CHK_PTR_NULL(dst);
    CHK_PTR_NULL(src);
    AddThread(thread);
    Thread *const threadPtr = reinterpret_cast<Thread *>(thread);
    CHK_PTR_NULL(threadPtr);

    HcclResult ret = HCCL_SUCCESS;
    if (threadPtr->IsDeviceA5()) {
        auto *const transportLitePtr = reinterpret_cast<Hccl::BaseTransportLiteImpl *>(channel);
        CHK_PTR_NULL(transportLitePtr);
        auto *const streamLitePtr = static_cast<Hccl::StreamLite *>(threadPtr->GetStreamLitePtr());
        CHK_PTR_NULL(streamLitePtr);

        Hccl::RmaBufferLite locRmaBuf;
        ret = transportLitePtr->BuildLocRmaBufferLite(reinterpret_cast<uintptr_t>(src), len, locRmaBuf);
        CHK_PRT_RET(ret != HCCL_SUCCESS, ...);
        const Hccl::Buffer rmtBuf{reinterpret_cast<uintptr_t>(dst), len};

        Hccl::WithNotifyIn withNotify{Hccl::TransportNotifyType::NORMAL, remoteNotifyIdx};

        EXCEPTION_CATCH(transportLitePtr->WriteWithNotify(locRmaBuf, rmtBuf, withNotify, *streamLitePtr),
            ret = HCCL_E_INTERNAL);
    } else {
        // 旧版路径，略
    }
    CHK_PRT_RET(ret != HCCL_SUCCESS, ...);
    return HCCL_SUCCESS;
}
```

**答**：

框架部分（`AddThread`、`reinterpret_cast`、`IsDeviceA5()` 分发、`GetStreamLitePtr`、`EXCEPTION_CATCH`、`CHK_PRT_RET`）同 Q3，略。以下只讲新内容。

### 新增：数据指针与空检查

```cpp
CHK_PTR_NULL(dst);
CHK_PTR_NULL(src);
```

NotifyRecord 没有这两行，因为它不传数据地址，只传一个 notifyIdx。WriteWithNotify 需要搬移真实数据，必须校验源目地址有效性。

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

### 新增：`WriteWithNotify` —— 数据 + 通知一体化 Task

```cpp
transportLitePtr->WriteWithNotify(locRmaBuf, rmtBuf, withNotify, *streamLitePtr);
```

子类实现大致流程：

```
1. 构造 Task 描述符:
   - 操作类型: WRITE_WITH_NOTIFY
   - 源地址/长度/lkey:  来自 locRmaBuf
   - 目的地址/长度:      来自 rmtBuf
   - 通知类型/索引:      来自 withNotify

2. 写入 TS 调度队列 (SQ)

3. TS 硬件取走 → 执行:
   → 从本地内存读取 len 字节
   → RDMA Write 到远端内存
   → 发送 Notify 信号 (携带 notifyIdx)
```

**与 NotifyRecord::Post 的核心区别**：

| | Post | WriteWithNotify |
|---|---|---|
| Task 类型 | `NOTIFY_RECORD` | `WRITE_WITH_NOTIFY` |
| 数据搬移 | 0 字节 | `len` 字节 |
| 入参 | 1 个 notifyIdx | locRmaBuf + rmtBuf + withNotify |
| 硬件做的事 | 只发信号 | 搬数据 + 发信号 |

### 调用链总结

```
HcommWriteWithNotifyOnThread(thread, channel, dst, src, len, remoteNotifyIdx)
  │
  ├─ CHK_PTR_NULL(dst); CHK_PTR_NULL(src)     ← 新增：数据指针校验
  ├─ AddThread(thread)                         ← 同 NotifyRecord
  │
  ├─ [A5]
  │   ├─ BuildLocRmaBufferLite(src, len, locRmaBuf)   ← 新增！查内存注册表
  │   ├─ Buffer rmtBuf{dst, len}                       ← 新增！构造远端描述符
  │   ├─ WithNotifyIn{NORMAL, remoteNotifyIdx}         ← 新增！打包通知信息
  │   └─ WriteWithNotify(locRmaBuf, rmtBuf, withNotify, *stream)
  │       └─ 构造 WRITE_WITH_NOTIFY Task → SQ
  │       └─ TS 硬件: 搬数据 + 发通知
  │
  └─ CHK_PRT_RET → return
```

### 一体式 vs 分离式

```
WriteWithNotify（一体式）:        Write + NotifyRecord（分离式）:
1 次调用 = 写数据 + 发通知          2 次调用 = 先写后通知
┌──────────────────────┐          ┌───────────┐ ┌──────────┐
│ WriteWithNotify       │          │ Write      │ │ Notify   │
│ Task: WRITE_WITH_NOTIFY│          │ Task:WRITE │ │ Task:    │
│ 硬件: 搬数据 → 发信号   │          │ 硬件:搬数据 │ │ NOTIFY_  │
└──────────────────────┘          └───────────┘ │ RECORD   │
  简洁，高效                                    └──────────┘
                                                灵活，可插入 Fence

```


## Q6: HcommWriteReduceWithNotifyOnThread 实现分析

**问**：分析 `HcommWriteReduceWithNotifyOnThread` 的实现，已经解释过的简略，新内容重点说明。

**源码位置**：[aicpu_ts_primitives_c_adpt.cc:596-643](../../../src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc#L596)

```cpp
int32_t HcommWriteReduceWithNotifyOnThread(ThreadHandle thread, ChannelHandle channel,
    void *dst, const void *src, uint64_t count, HcommDataType dataType,
    HcommReduceOp reduceOp, uint32_t remoteNotifyIdx)
{
    CHK_PTR_NULL(dst);
    CHK_PTR_NULL(src);
    AddThread(thread);
    Thread *const threadPtr = reinterpret_cast<Thread *>(thread);
    CHK_PTR_NULL(threadPtr);

    uint64_t len = count * SIZE_TABLE[dataType];  // 元素数→字节数

    if (threadPtr->IsDeviceA5()) {
        auto *const transportLitePtr = reinterpret_cast<Hccl::BaseTransportLiteImpl *>(channel);
        auto *const streamLitePtr = static_cast<Hccl::StreamLite *>(threadPtr->GetStreamLitePtr());

        Hccl::RmaBufferLite locRmaBuf;
        ret = transportLitePtr->BuildLocRmaBufferLite(reinterpret_cast<uintptr_t>(src), len, locRmaBuf);
        const Hccl::Buffer rmtBuf{reinterpret_cast<uintptr_t>(dst), len};

        ret = CheckDataTypeAndReduceOp(dataType, reduceOp);              // 新增！
        Hccl::ReduceIn reduceIn{mapHcommDataTypeToA5.at(dataType),       // 新增！
                                mapHcommReduceOpToA5.at(reduceOp)};
        Hccl::WithNotifyIn withNotify{Hccl::TransportNotifyType::NORMAL, remoteNotifyIdx};

        transportLitePtr->WriteReduceWithNotify(                         // 新增！
            locRmaBuf, rmtBuf, reduceIn, withNotify, *streamLitePtr);
    } else {
        ret = HCCL_E_NOT_SUPPORT;  // CPU端完全不支持
    }
    CHK_PRT_RET(ret != HCCL_SUCCESS, ...);
    return HCCL_SUCCESS;
}
```

**答**：

框架部分（`CHK_PTR_NULL`、`AddThread`、`reinterpret_cast`、`IsDeviceA5()`、`GetStreamLitePtr`、`BuildLocRmaBufferLite`、`Buffer`、`WithNotifyIn`、`EXCEPTION_CATCH`、`CHK_PRT_RET`）全部同 `WriteWithNotifyOnThread`（Q5），略。以下只讲新增内容。

### 新增1：`count` + `SIZE_TABLE` → `len`

```cpp
uint64_t len = count * SIZE_TABLE[dataType];
```

`WriteWithNotify` 直接传 `len`（字节数），这里传的是 `count`（元素个数）+ `dataType`。`SIZE_TABLE` 是按 `HcommDataType` 枚举值索引的编译期常量数组。例如 `FP32 → 4`，`FP16 → 2`，`INT32 → 4`。

**为什么用 count 而不是 len？** Reduce 操作的单位是元素——"对 1024 个 FP32 做 SUM"，而不是"对 4096 个字节做 SUM"。

### 新增2：`CheckDataTypeAndReduceOp` — 类型+操作校验

```cpp
ret = CheckDataTypeAndReduceOp(dataType, reduceOp);
```

```cpp
// aicpu_ts_primitives_c_adpt.cc:351-364
inline HcclResult CheckDataTypeAndReduceOp(HcommDataType dataType, HcommReduceOp reduceOp)
{
    if (mapHcommDataTypeToA5.find(dataType) == mapHcommDataTypeToA5.end()) {
        return HCCL_E_PARA;  // 类型不在A5支持列表中
    }
    if (mapHcommReduceOpToA5.find(reduceOp) == mapHcommReduceOpToA5.end()) {
        return HCCL_E_PARA;  // 操作不在A5支持列表中
    }
    return HCCL_SUCCESS;
}
```

`WriteWithNotify` 没有这个校验——它不涉及 Reduce，不需要关心数据类型是否支持归约。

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

**与 `WriteWithNotify` 的核心区别**：

| | WriteWithNotify | WriteReduceWithNotify |
|---|---|---|
| Task 类型 | `WRITE_WITH_NOTIFY` | `WRITE_REDUCE_WITH_NOTIFY` |
| 硬件做的事 | 读本地 → 写远端 → 发通知 | 读本地+读远端 → **Reduce** → 写远端 → 发通知 |
| 额外参数 | 无 | `ReduceIn{dataType, reduceOp}` |
| CPU端支持 | 有旧版路径 | 完全不支持 |

### 新增6：CPU 端完全不支持

```cpp
} else {
    ret = HCCL_E_NOT_SUPPORT;  // 连旧版路径都没有
}
```

与 `WriteWithNotify` 不同（它的 else 分支走 `HcclRemoteWriteWithNotify`），`WriteReduceWithNotify` 的非 A5 路径直接返回 `HCCL_E_NOT_SUPPORT`。此接口是 A5 设备专有功能。

### 调用链总结

```
HcommWriteReduceWithNotifyOnThread(thread, channel, dst, src, count,
                                    dataType, reduceOp, remoteNotifyIdx)
  │
  ├─ CHK_PTR_NULL(dst); CHK_PTR_NULL(src)       ← 同 WriteWithNotify
  ├─ AddThread(thread)                            ← 同
  │
  ├─ len = count * SIZE_TABLE[dataType]           ← 新增！元素数→字节数
  │
  ├─ [A5]
  │   ├─ BuildLocRmaBufferLite(src, len, ...)     ← 同
  │   ├─ Buffer rmtBuf{dst, len}                  ← 同
  │   ├─ CheckDataTypeAndReduceOp(type, op)       ← 新增！校验
  │   ├─ ReduceIn{mapType, mapOp}                 ← 新增！归约描述
  │   ├─ WithNotifyIn{NORMAL, idx}                ← 同
  │   └─ WriteReduceWithNotify(...)               ← 新增！三合一
  │       └─ Task: WRITE_REDUCE_WITH_NOTIFY
  │       └─ 硬件: 读本地+读远端→Reduce→写远端→发通知
  │
  │   └─ [非A5] → HCCL_E_NOT_SUPPORT             ← 新增！
  │
  └─ CHK_PRT_RET → return
```

### 三层递进对比

```
WriteOnThread:            写数据
    Task: WRITE
    硬件: 读本地 → 写远端

WriteWithNotifyOnThread:  写数据 + 发通知
    Task: WRITE_WITH_NOTIFY
    硬件: 读本地 → 写远端 → 发通知

WriteReduceWithNotifyOnThread:  写数据 + Reduce + 发通知
    Task: WRITE_REDUCE_WITH_NOTIFY
    硬件: 读本地+读远端 → Reduce → 写远端 → 发通知
```

每往下一层，Task 描述符多一个维度：`Write` 只需地址和长度，`WriteWithNotify` 增加通知索引，`WriteReduceWithNotify` 再增加归约操作描述。

---

## Q7: HcommChannelFenceOnThread 实现分析

**问**：分析 `HcommChannelFenceOnThread` 的实现，已经解释过的简略，新内容重点说明。

**源码位置**：[aicpu_ts_primitives_c_adpt.cc:997-1009](../../../src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc#L997)

```cpp
int32_t HcommChannelFenceOnThread(ThreadHandle thread, ChannelHandle channel)
{
    HCCL_DEBUG("[%s] thread[0x%llx], channel[0x%llx].", __func__, thread, channel);
    Thread *const threadPtr = reinterpret_cast<Thread *>(thread);
    CHK_PTR_NULL(threadPtr);
    if (threadPtr->IsDeviceA5()) {
        auto *const ubTransportLitePtr = reinterpret_cast<Hccl::UbTransportLiteImpl *>(channel);
        CHK_PTR_NULL(ubTransportLitePtr);
        CHK_RET(ubTransportLitePtr->Fence());
    }
    return HCCL_SUCCESS;
}
```

**答**：

整个系列最简洁的接口，只有 13 行，但差异点非常值得分析。

### 结构差异总览

| 特征 | Write/NotifyRecord/NotifyWait | ChannelFence |
|------|------------------------------|-------------|
| `AddThread(thread)` | ✅ 有 | ❌ **没有** |
| `GetStreamLitePtr()` | ✅ 有 | ❌ **没有** |
| 数据指针校验 | ✅ `CHK_PTR_NULL(dst/src)` | ❌ 没有数据 |
| `EXCEPTION_CATCH` | ✅ 有 | ❌ **没有** |
| else 分支 | ✅ 旧版路径 | ❌ **没有，直接穿透** |
| Channel 类型 | `BaseTransportLiteImpl*` | **`UbTransportLiteImpl*`** |
| 日志级别 | `HCCL_INFO` | **`HCCL_DEBUG`** |
| 错误处理 | `CHK_PRT_RET` | **`CHK_RET`** |

> **更正（以代码为准）**：早前此处曾描述 Fence "在 TS 调度队列插入屏障点、阻塞等待前序 Task 完成"。按实际代码，这是错的。`UbTransportLiteImpl::Fence()` **只做 `fence_ = true` 一件事，立即返回，不下发 SQE、不阻塞、不等待**；保序效果延迟到下一个数据操作的 WQE fence 位上兑现。完整分析见 [HcommChannelFenceOnThread 全链路](HcommChannelFenceOnThread_sqe_flow.md)。以下差异点保留，但"等待/阻塞"的措辞按此更正理解。

### 差异1：没有 `AddThread(thread)`

Fence **不写任何 Task/SQE**，也不需要知道 Task 写到哪个 SQ。`AddThread` 是告诉上下文"后续 Task 走这个线程的硬件队列"——Fence 不提交新 Task，自然不需要。

### 差异2：没有 `GetStreamLitePtr()`

`UbTransportLiteImpl::Fence()` 的签名是无参的 `HcclResult Fence()`，只置一个 `fence_` 标志。它不下发 SQE，不需要 Stream。

### 差异3：Channel 类型是 `UbTransportLiteImpl*` 而非 `BaseTransportLiteImpl*`

基类 `BaseTransportLiteImpl` 里**没有 `Fence()` 虚函数**。`Fence()` 是 `UbTransportLiteImpl` 特有的方法，必须 cast 到子类类型才能调用。这也意味着 Fence 是 UB 传输协议专有功能。

### 差异4：else 分支为空 — 非 A5 上是空操作

```cpp
if (threadPtr->IsDeviceA5()) {
    ubTransportLitePtr->Fence();
}
// 没有 else，直接穿透到 return HCCL_SUCCESS
```

非 A5 设备上 Fence 是空操作——不报错，直接返回成功。原因：A2/A3 的旧版 Transport 路径下每次 API 调用是同步的（调 `ibv_post_send` 后确认完成后才返回），不需要显式 Fence。A5 的 TS 调度是异步的——Task 提交后立即返回——所以 Fence 才有存在的必要。

### 差异5：没有 `EXCEPTION_CATCH`

`Fence()` 的实现是纯同步等待——轮询硬件队列状态直到完成或超时——不涉及 Task 描述符构造、不写硬件寄存器。不需要异常保护。

### 差异6：`CHK_RET` vs `CHK_PRT_RET`

```cpp
CHK_RET(ubTransportLitePtr->Fence());  // 失败时直接返回原始错误码
```

`CHK_RET` 失败时不加额外日志，因为 `Fence()` 内部超时/出错时已经有完整的错误日志。

### 差异7：日志用 `HCCL_DEBUG` 而非 `HCCL_INFO`

Fence 是高频调用的低级同步原语，不产生可见副作用，不需要 INFO 级别的可见性。

### 调用链

```
HcommChannelFenceOnThread(thread, channel)
  │
  ├─ reinterpret_cast<Thread*>(thread)
  ├─ CHK_PTR_NULL(threadPtr)
  │
  ├─ IsDeviceA5() ?
  │   ├─ YES → reinterpret_cast<UbTransportLiteImpl*>(channel)
  │   │        ubTransportLitePtr->Fence()
  │   │          └─ fence_ = true; return（只置标志，不下发 SQE、不阻塞）
  │   │             ┊ 效果延迟到下一个数据操作：
  │   │             ┊ SetFenceConfig 取走 fence_ → 设进该操作 WQE 的 fence 位
  │   │
  │   └─ NO  → 直接穿透，return HCCL_SUCCESS（空操作）
  │
  └─ return HCCL_SUCCESS
```

### 与前面接口的本质区别

```
Write/NotifyRecord/NotifyWait:         ChannelFence:
══════════════════════════════        ══════════════
  提交新的 Task 到 SQ                   不提交任何 Task
  AddThread 注册上下文                  不需要线程上下文
  GetStreamLitePtr 定位 SQ             不需要 Stream
  EXCEPTION_CATCH 防崩溃               不需要异常保护
  非A5 有旧版路径                       非A5 空操作穿透
  语义: "做一件事"                      语义: "给下一个操作打 fence 位"
```

> 注：ChannelFence 的"保序"不是它自己去等，而是给紧接着的下一个数据操作的 WQE 打 fence 位，由 UB 网卡执行该 WQE 时保证"等前序 read/atomic 完成"。见 [HcommChannelFenceOnThread 全链路](HcommChannelFenceOnThread_sqe_flow.md)。

> **最后更新**: 2026-07-04