# A5 AICPU 数据面接口与控制面边界梳理

## 1. 结论口径

本文按 **任务职责** 划分控制面和数据面，不按 host/device 运行位置划分。

- **数据面接口**：仅指 `docs/zh/api_ref/comm_opdev/data_plane_api/cpu-cpu_ts-aicpu_ts/README.md` 中列出的 Hcomm primitive/API。
- **控制面 / 资源面接口**：通信域、thread、channel、notify、buffer、HDC、rank graph、kernel launch、resource init/destroy、DFX、NS recovery、task exception 等资源管理和生命周期相关逻辑。
- **AICPU 执行态 so**：`libccl_kernel.so` 只是运行位置和打包产物，不等于其中所有导出符号都是数据面接口。

因此：

- `RunAicpu*`、`HcclKernelEntrance`、`RunAicpuNotifyWait`、`RunAicpuChannelInit*` 等注册到 `ccl_kernel.json` 的入口，属于 **runtime 可 launch 的 AICPU kernel 入口**；需要按具体职责再判断，不能直接归为数据面。
- `RunAicpuThreadInit`、`RunAicpuChannelInit*`、`RunAicpuIndOpCommInit`、`RunAicpuIndOpChannelInit*` 等负责资源初始化/恢复，归入 **控制面 / 资源面**，即使它们在 AICPU/device 上执行。
- 导出的 C ABI、kernel 参数结构、共同头文件和 `ccl_kernel.json` 注册项是 **运行时兼容边界**，不是数据面接口本身，也不应描述成“数据面耦合点”。

## 2. 数据面接口清单


数据面接口以 API 参考文档为准：

```text
docs/zh/api_ref/comm_opdev/data_plane_api/cpu-cpu_ts-aicpu_ts/README.md
```

当前清单如下。

本地操作：

```text
HcommLocalCopyOnThread
HcommLocalReduceOnThread
HcommThreadNotifyRecordOnThread
HcommThreadNotifyWaitOnThread
HcommAclrtNotifyRecordOnThread
HcommAclrtNotifyWaitOnThread
```

通信操作：

```text
HcommWriteOnThread
HcommWriteNbiOnThread
HcommWriteReduceOnThread
HcommReadOnThread
HcommReadNbiOnThread
HcommReadReduceOnThread
HcommChannelNotifyRecordOnThread
HcommChannelNotifyWaitOnThread
HcommWriteWithNotifyOnThread
HcommWriteWithNotifyNbiOnThread
HcommWriteReduceWithNotifyOnThread
HcommChannelFenceOnThread
HcommFenceOnThread
HcommBatchTransferOnThread
HcommChannelDrainOnThread
```

其他：

```text
HcommBatchModeStart
HcommBatchModeEnd
HcommAcquireComm
HcommReleaseComm
```

说明：

- `HcommAcquireComm` / `HcommReleaseComm` 更像数据面执行上下文切换接口，但因为已归入 `data_plane_api`，本文按数据面接口处理。
- 资源创建、资源销毁、AICPU kernel 入口注册、kernel 参数结构、thread/channel 初始化入口不在上述清单内，均不按数据面接口处理。

## 3. 控制面 / 资源面边界

控制面负责“准备、描述、下发、等待、管理生命周期”。它可以运行在 host，也可以有一部分运行在 AICPU/device 上。

典型职责：

- 创建通信域、rank/topo、算法选择和 op 参数。
- 创建或恢复 Thread、Channel、Notify、Buffer、HDC 等资源。
- 序列化资源描述，传给 AICPU 执行态。
- 生成 `HcclKernelParamLite`、`ThreadMgrAicpuParam`、`HcclChannelUrmaRes`、`HcommChannelRes` 等参数。
- 加载 `ccl_kernel.json` / `libccl_kernel.so`，解析 AICPU kernel 入口。
- 通过 `aclrtLaunchKernelWithHostArgs` / `aclrtLaunchKernelWithConfig` 下发 AICPU kernel。
- 处理资源销毁、DFX/profiling、NS recovery、task exception 等管理任务。

典型控制面 / 资源面接口和入口：

```text
HcclCommInit*
HcclThreadAcquire
HcclThreadExportToCommEngine
HcclChannelAcquire
HcclEngineCtxCreate / HcclEngineCtxGet / HcclEngineCtxCopy
RunAicpuThreadInit
RunAicpuThreadDestroy
RunAicpuThreadSupplementNotify
RunAicpuChannelInitV2
RunAicpuChannelInitV3
RunAicpuChannelDestroyV2
RunAicpuIndOpCommInit
RunAicpuIndOpThreadInit
RunAicpuIndOpChannelInitV2
RunAicpuIndOpChannelUpdateV2
RunAicpuIndOpNotify
RunAicpuDfxOpInfoInitV2
RunAicpuKfcClearOpRes
```

这些入口即使位于 `libccl_kernel.so`，甚至由 AICPU 执行，也因为职责是资源初始化、资源恢复、管理或辅助控制，归入控制面 / 资源面。

## 4. hcomm 当前 AICPU 代码与数据面 so

hcomm 当前仍保留 AICPU 数据面代码。后续即使把数据面单独打包成新的 so，也不能用 so 名称、json/ini 注册项或导出符号来反推“数据面接口”范围。

按本文口径：

```text
单独数据面 so 编译闭包 != 数据面接口集合
```

原因是一个可加载 so 为了让数据面 primitive 真正执行，通常还需要带上执行所依赖的 thread、channel、stream、transport、notify、comm 查找、DFX 或异常处理等内部实现。它们可以位于同一个数据面 so 中，但只要职责是资源创建、资源恢复、kernel launch、生命周期管理或执行态内部辅助，就不按数据面接口处理。

因此：

- 数据面接口只看第 2 节 API 清单。
- `ccl_kernel.json`、`HcclKernelEntrance`、`RunAicpu*` 是 runtime/kernel launch 或资源管理入口，不是数据面接口。
- 数据面 so 中除第 2 节清单外的源码，应按控制面 / 资源面、执行态内部实现或运行时兼容 ABI 分类。

## 5. hcomm AICPU 相关代码重新归类

本节只按 hcomm 当前代码职责归类，不做跨仓对比。目录名和构建目标名不能决定控制面/数据面属性，必须看接口是否属于第 2 节清单，以及代码承担的是“执行数据传输 primitive”还是“准备/恢复/管理资源”。

主要内容归类如下：

| 范围 | 归类 | 说明 |
| --- | --- | --- |
| `src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc` | 数据面 API 实现 | 实现 `HcommLocal*`、`HcommWrite*`、`HcommRead*`、`Hcomm*Notify*`、`HcommBatchTransferOnThread`、`HcommAcquireComm`、`HcommReleaseComm` 等第 2 节清单内接口 |
| `src/base_comm/primitives/api_c_adpt/aicpu_ts_sync_data_c_adpt.*` | 执行态同步辅助 | `HcommThreadSynchronize` 等未列入第 2 节，不按数据面接口处理 |
| `src/base_comm/resources/comm_engine_res` | 控制面 / 资源面 | thread 初始化、恢复、notify 补充、销毁、thread 对象管理 |
| `src/base_comm/resources/endpoints` | 控制面 / 资源面 | endpoint 资源抽象、通信端点创建和管理，不直接执行第 2 节 primitive |
| `src/base_comm/resources/endpoint_pairs` | 控制面 / 资源面 + 数据面依赖的 channel/transport 对象 | 创建 channel、维护 endpoint pair、生成 `ChannelHandle`；其中 transport 对象会被数据面 API 通过 `ChannelHandle` 使用，但创建和生命周期仍是资源面 |
| `src/coll_communicator_mgr/api_c_adpt/resource/*` | 控制面 / 资源面 C API 适配 | `HcclThreadAcquire*`、`HcclChannelGetRemoteMems` 等资源接口 |
| `src/coll_communicator_mgr/api_c_adpt/coll_comm_res_c_adpt.cc` | 控制面 / 资源面 C API 适配 | `HcclChannelAcquire` 解析 channel 描述、创建 channel、返回 `ChannelHandle` |
| `src/coll_communicator_mgr/communicator/device` | 控制面 / 资源面执行态 | AICPU 侧通信域管理、thread/channel/notify 资源挂接 |
| `src/legacy/ascend950/framework/communicator/aicpu` | runtime 入口 + 控制/管理执行态 | `HcclKernelEntrance` 等是 AICPU kernel 入口，不是数据面接口 |
| `src/legacy/ascend950/unified_platform/resource/*/aicpu` | 执行态资源实现 | lite stream、transport、notify、connection 等被数据面 API 间接使用，但本身不是第 2 节 API |

## 6. 数据面 / 控制面边界重新分层

为单独提出 AICPU 数据面代码，不能只看公开 API 清单。公开 API 只能回答“外部怎么调用数据面 primitive”，不能回答“数据面 primitive 编译和运行还依赖哪些内部对象”。本文按三层重新分层：

1. **公开数据面 API 层**：仅第 2 节清单内的 `Hcomm*OnThread`、batch、comm acquire/release 等接口。
2. **公开 API / ABI 值层**：第 2 节接口签名中直接出现的句柄、枚举、描述符、地址、长度、notify 索引、`commId`。这一层是调用契约。
3. **实现共同依赖层**：资源初始化代码创建或恢复，数据面 primitive 运行时通过 handle 转换后继续调用的内部 C++ 对象、方法和辅助类型。这个层面是单独提出 AICPU 数据面代码时真正需要闭包分析的重点。

`ccl_kernel.json`、`HcclKernelEntrance`、`RunAicpu*`、kernel launch 参数结构本身不是数据面 API，也不是公开数据面 API/ABI 值。但其中部分 `RunAicpu*` 资源初始化入口会创建后续数据面 primitive 直接消费的 AICPU 执行态对象，例如：

```text
RunAicpuThreadInit / RunAicpuIndOpThreadInit
  -> 创建 AicpuTsThread
  -> 回填 ThreadHandle
  -> HcommLocal* / HcommWrite* 通过 ThreadHandle 转回 Thread * 后调用

RunAicpuChannelInitV2 / RunAicpuIndOpChannelInitV2
  -> 创建 UbTransportLiteImpl / P2PTransportLiteImpl / RoceTransportLiteImpl
  -> 回填 ChannelHandle
  -> HcommWrite* / HcommRead* / HcommBatchTransfer* 通过 ChannelHandle 转回 transport 后调用
```

所以这些入口仍按控制面 / 资源面职责归类，但它们的 **AICPU 侧对象创建实现** 是数据面实现闭包的一部分。这里的结论不是“`RunAicpu*` 是数据面接口”，而是“部分 `RunAicpu*` 创建了数据面 primitive 后续必须解释和调用的对象”。

### 6.1 公开 API / ABI 值层

公开层交界项如下。这一层只描述接口调用契约，不等价于实现闭包。

| 交界项 | 为什么算公开交界 | 典型生产方 | 典型消费方 |
| --- | --- | --- | --- |
| `ThreadHandle` 句柄值 | 数据面多数 API 的第一个参数；类型只是 `uint64_t`，公开契约是“该值代表当前执行态内有效的 thread 句柄” | `HcclThreadAcquire`、`HcclThreadAcquireWithConfig`、`HcclThreadAcquireWithStream` | `HcommLocalCopyOnThread`、`HcommLocalReduceOnThread`、`HcommThreadNotify*OnThread`、`HcommWrite*OnThread`、`HcommRead*OnThread`、`HcommBatchTransferOnThread`、`HcommChannelFenceOnThread` 等 |
| `ChannelHandle` 句柄值 | 通信类数据面 API 的 channel 参数；类型只是 `uint64_t`，公开契约是“该值代表当前执行态内有效的 channel/transport 句柄” | `HcclChannelAcquire`、`MyRank::CreateChannels`、`HcommCollectiveChannelCreate` / `ChannelProcess::CreateChannelsLoop` | `HcommWrite*OnThread`、`HcommRead*OnThread`、`HcommChannelNotify*OnThread`、`HcommBatchTransferOnThread`、`HcommChannelFenceOnThread`、`HcommChannelDrainOnThread` |
| `HcommDataType` / `HcommReduceOp` | 直接出现在 reduce 类数据面 API 签名中，决定规约语义 | 数据面 API 调用方按算子语义填入；可能来自上层 op/算法参数 | `HcommLocalReduceOnThread`、`HcommWriteReduceOnThread`、`HcommReadReduceOnThread`、`HcommWriteReduceWithNotifyOnThread` |
| `HcommBatchTransferDesc` / `HcommTransferType` | `HcommBatchTransferOnThread` 的数据面参数，描述一批 write/read/reduce/notify 任务 | 数据面 API 调用方构造描述符数组 | `HcommBatchTransferOnThread`，进一步由 A5 UB transport 或 CPU transport 解析 |
| `void *dst/src`、`count/len` | 数据面 API 直接操作的本地/远端地址和长度 | 上层调用方；地址可能来自 buffer 管理、对称内存或 channel 远端内存查询 | local copy/reduce、write/read、batch transfer |
| `notifyIdx` / `remoteNotifyIdx` / `localNotifyIdx` | 数据面 notify API 使用的通知索引；notify 数量和资源由资源面准备 | thread/channel 创建时配置 notify 数量，调用方选择索引 | `HcommThreadNotify*OnThread`、`HcommChannelNotify*OnThread`、`HcommWrite*WithNotifyOnThread`、batch notify 描述 |
| `commId` | 第 2 节把 `HcommAcquireComm` / `HcommReleaseComm` 纳入数据面接口，因此 `commId` 是数据面执行上下文查找键 | 通信域初始化后形成的 comm 标识 | `HcommAcquireComm`、`HcommReleaseComm` |

### 6.2 实现共同依赖层

实现层共同依赖不是看“接口是否公开”，而是看下面条件是否成立：

```text
AICPU 资源初始化代码创建/恢复某对象
  -> 该对象地址被编码为 ThreadHandle / ChannelHandle 等 uint64_t
  -> 数据面 primitive 把该 uint64_t 转回 C++ 对象指针
  -> 数据面 primitive 调用该对象的方法完成 copy/reduce/write/read/notify/fence/batch
```

满足这条链路的代码，就是单独提出 AICPU 数据面代码时必须评审的实现闭包。当前 hcomm 中主要包括：

| 共同依赖项 | 资源初始化侧使用方式 | 数据面 primitive 侧使用方式 | 拆分含义 |
| --- | --- | --- | --- |
| `Thread` / `AicpuTsThread` | `RunAicpuThreadInit` / `RunAicpuIndOpThreadInit` 进入后，根据 uniqueId 创建 `AicpuTsThread`，并把对象地址回填为 `ThreadHandle` | `HcommLocal*`、`HcommThreadNotify*`、`HcommWrite*` 等把 `ThreadHandle` 转为 `Thread *`，调用 `LocalCopy`、`LocalReduce`、`LocalNotifyWait`、`GetStreamLitePtr` | 必须随数据面闭包处理，或抽出稳定内部 ABI；否则 primitive 只有 `uint64_t`，没有可调用对象 |
| `StreamLite` / RTSQ 执行能力 | `AicpuTsThread::Init` / `DeviceInit` 初始化 A5 stream lite、SQ/CQ/RTSQ 相关上下文 | primitive 通过 `Thread::GetStreamLitePtr` 取得 `StreamLite *`，传入 transport 的 `Write`、`Read`、`Post`、`WaitWithTimeout`、`ExecuteBatchTransfer` | `RdmaSqContextLite` 等资源描述不一定是 primitive 直接结构，但恢复出的 `StreamLite` 执行能力是闭包依赖 |
| `LocalNotify` / notify 对象 | thread/channel 初始化创建或恢复 notify，决定 notify id、数量和索引含义 | thread notify primitive 通过 `Thread::GetNotify` 取 notify id；channel notify primitive 通过 transport `Post` / `WaitWithTimeout` 使用 notify index | notify 对象实现和索引语义需要保持一致 |
| `BaseTransportLiteImpl` / `UbTransportLiteImpl` / `P2PTransportLiteImpl` / `RoceTransportLiteImpl` | `RunAicpuChannelInit*` / `RunAicpuIndOpChannelInit*` 解析 host 打包资源，创建 AICPU 侧 transport 对象，并把地址回填为 `ChannelHandle` | `HcommWrite*`、`HcommRead*`、`HcommChannelNotify*`、`HcommBatchTransferOnThread`、`HcommChannelFenceOnThread` 把 `ChannelHandle` 转为 transport 后调用方法 | channel/transport 类定义、实现、对象生命周期和方法语义是数据面闭包核心 |
| `RmaBufferLite` / `Buffer` / `ReduceIn` / `WithNotifyIn` | transport lite 方法定义这些内部入参并解释其中字段 | primitive 构造这些入参后调用 `Write`、`Read`、`WriteReduce`、`WriteWithNotify` 等 | 不是公开 API，但 primitive 与 transport 之间是强编译依赖 |
| dtype/reduce 映射表和 A5 内部枚举 | transport 使用 `Hccl::DataType` / `Hccl::ReduceOp` 执行 reduce | primitive 把 `HcommDataType` / `HcommReduceOp` 映射到 A5 内部枚举 | reduce primitive 闭包需要包含映射和内部枚举定义 |
| batch transfer 解析逻辑 | `UbTransportLiteImpl::ExecuteBatchTransfer` 解析 `HcommBatchTransferDesc` 并生成 transport 操作 | `HcommBatchTransferOnThread` 直接把 desc 数组交给 `ExecuteBatchTransfer` | batch 描述符是公开参数，具体解析和下发是实现共同依赖 |
| `LaunchContext` / batch launch 线程记录 | primitive 调用 `AddThread` 记录当前线程使用过的 `ThreadHandle`，batch/fence/launch 路径再统一处理 | `HcommLocal*`、`HcommWrite*`、`HcommBatchModeStart/End`、`HcommFenceOnThread` 等使用 | 如果数据面 so 独立，launch context 的 thread 记录、dispatch、timeout 策略也要随闭包处理 |

### 6.3 不按实现共同依赖处理的项

以下项不应列为第 2 节数据面 API，也不应直接列为“数据面 primitive 与资源初始化共同持有的实现对象”。它们可能仍是控制面与 AICPU 执行态 ABI，或会间接影响对象创建，但分析口径要分清：

- `ccl_kernel.json`、`framework/device/framework/ccl_kernel.ini`、`HcclKernelEntrance`、`RunAicpu*`：runtime/kernel launch 或资源管理入口，不是数据面 API。只有其中创建 `Thread` / transport 等对象的 AICPU 侧实现，才进入数据面闭包评审。
- `HcclKernelLaunchParam`、`HcclKernelParamLite`、`HcclAicpuCommunicatorLite`、`HcclAicpuOpLite`、`HDCommunicateParams`、`CollAlgOperator`：属于 AICPU kernel/collective 执行 ABI 或内部执行描述，不是第 2 节 Hcomm 数据面 API 的直接参数。
- `ThreadConfig`、`HcclChannelDesc`、`HcommChannelDesc`、`EndpointDesc`、`CommMem`：属于资源创建、建链或查询结构；它们间接决定 `ThreadHandle`、`ChannelHandle`、地址或 notify 数量，但自身不是数据面 primitive 直接消费的实现对象。
- `RdmaSqContextLite` / `RdmaCqContextLite` 这类 RTSQ 资源描述：不是公开数据面参数，也不是 primitive 直接转换的对象；但如果修改会改变 `StreamLite` 初始化和 SQE/RTSQ 下发能力，需要按 `StreamLite` 闭包影响继续评估。

## 7. 共同 ABI 值、实现对象与调用链核对

本节不只统计公开接口，还核对“谁创建对象、谁保存生命周期、谁把 handle 转回对象、谁调用方法”。这才是单独提出 AICPU 数据面代码的依据。

`ThreadHandle` / `ChannelHandle` 都只是 `uint64_t` typedef，不是复杂数据结构；`uint64_t` 本身不能构成真正的实现共同依赖。真正共同依赖的是句柄背后的 AICPU 执行态对象，以及双方对“这个整数就是某类对象地址”的约定：

```text
公开 ABI 值：ThreadHandle / ChannelHandle = uint64_t
实现共同对象：AicpuTsThread / transport lite 对象
关键约定：资源初始化回填对象地址，primitive 原样 reinterpret_cast 回对象指针
```

### 7.1 `ThreadHandle` 与 `Thread` / `AicpuTsThread`

`ThreadHandle` 是公开 ABI 值，不是结构体。`Thread` / `AicpuTsThread` 才是实现层共同依赖对象：AICPU 资源初始化阶段创建 `AicpuTsThread`，把对象地址回填成 `ThreadHandle`；AICPU 数据面 primitive 再把 `ThreadHandle` 转回 `Thread *` 并调用其方法。

这里不能理解为 host 控制面和 AICPU 数据面共同持有同一个 `Thread` 对象。AICPU 场景下，控制面通过 AICPU init kernel 让 AICPU 侧创建 `AicpuTsThread`，再把 AICPU 侧对象地址回填成 `uint64_t`。数据面后续使用的是这个 AICPU 执行态内有效的句柄值。

调用链：

```text
HcclThreadAcquire / HcclThreadAcquireWithConfig / HcclThreadAcquireWithStream
  -> src/coll_communicator_mgr/api_c_adpt/resource/thread_c_adpt.cc
  -> CollComm::GetCommEngineResMgr / hcclComm::GetIndependentOp().GetCommEngineResMgr
  -> HcclThreadAcquireV2 / HcclThreadAcquire / HcclThreadAcquireWithStream
  -> src/base_comm/resources/comm_engine_res/threads/thread.cc
  -> StoreThreadHandles
  -> AicpuLaunchMgr::ThreadKernelLaunchForBase
  -> RunAicpuThreadInit / RunAicpuIndOpThreadInit
  -> AicpuThreadProcess::AicpuThreadInit / AicpuIndopProcess::AicpuIndOpThreadInit
  -> AicpuThreadProcess::InitThreads / CollCommAicpu::InitThreads
  -> std::make_shared<AicpuTsThread>(threadUniqueId)
  -> AicpuTsThread::Init
  -> threadArray[i] = reinterpret_cast<ThreadHandle>(outThreads[i].get())
  -> StoreThreadHandles 将 AICPU 回填的 ThreadHandle 返回给调用方

ThreadHandle
  -> HcommLocalCopyOnThread / HcommLocalReduceOnThread / HcommThreadNotifyWaitOnThread / ...
  -> src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc
  -> AddThread(thread)
  -> reinterpret_cast<Thread *>(thread)
  -> Thread::LocalCopy / Thread::LocalReduce / Thread::LocalNotifyWait / transport 操作
```

典型代码点：

- `HcclThreadAcquire` 用 `ThreadConfig` 构造 thread 资源参数，并通过 `threads` 输出最终 handle。
- `StoreThreadHandles` 在 AICPU engine 下不是直接返回 host `Thread *`，而是启动 AICPU thread init 并接收 AICPU 侧回填的 handle。
- `AicpuThreadProcess::InitThreads` / `CollCommAicpu::InitThreads` 创建 `AicpuTsThread`，把 `outThreads[i].get()` 回填到 `threadArray[i]`。
- `HcommLocalCopyOnThread`、`HcommLocalReduceOnThread`、`HcommThreadNotifyWaitOnThread` 中都先 `AddThread(thread)`，再 `reinterpret_cast<Thread *>(thread)`。

结论：

- 公开边界共同依赖：`ThreadHandle` 的 `uint64_t` 句柄 ABI 和生命周期语义。
- 实现层共同依赖：`Thread` 基类接口、`AicpuTsThread` 具体实现、`Thread::LocalCopy` / `Thread::LocalReduce` / `Thread::LocalNotifyWait` / `GetStreamLitePtr` 等数据面会调用的方法。
- `ThreadConfig` 只影响资源面创建 thread，数据面 API 不接收它，因此它是资源创建输入，不是数据面 API 参数结构。

### 7.2 `ChannelHandle` 与 transport/channel 实现对象

`ChannelHandle` 是公开 ABI 值，不是结构体。`BaseTransportLiteImpl`、`UbTransportLiteImpl`、`P2PTransportLiteImpl`、`RoceTransportLiteImpl` 等才是实现层共同依赖对象：AICPU channel 初始化阶段创建这些对象并把地址回填成 `ChannelHandle`；AICPU 数据面 primitive 再把 `ChannelHandle` 转回对应 transport 对象并调用其方法。

AICPU 场景下，控制面不是把 host `Channel *` 直接交给数据面使用，而是把 channel 资源描述传给 AICPU channel init 入口。AICPU 侧解析资源描述，创建 `UbTransportLiteImpl` / `P2PTransportLiteImpl` / `RoceTransportLiteImpl` 等对象，再把 AICPU 侧对象地址回填成 `ChannelHandle`。

调用链：

```text
HcclChannelAcquire
  -> src/coll_communicator_mgr/api_c_adpt/coll_comm_res_c_adpt.cc
  -> ProcessHcclResPackReq
  -> MyRank::CreateChannels
  -> MyRank::BatchCreateChannels
  -> EndpointPair::CreateChannel
  -> HcommCollectiveChannelCreate
  -> ChannelProcess::CreateChannelsLoop
  -> Channel::CreateChannel
  -> hostChannelHandles[i] = reinterpret_cast<ChannelHandle>(channelPtr.get())
  -> MyRank::CreateChannels 检测 AICPU engine
  -> ChannelProcess::ChannelKernelLaunchForComm
  -> host channel H2DResPack
  -> devicePackBuf / deviceChannelList
  -> RunAicpuIndOpChannelInitV2 / RunAicpuChannelInitV2
  -> AicpuChannelProcess::AicpuChannelInit / CollCommAicpu::AllocChannelResource
  -> AicpuChannelProcess::ParsePackData / CollCommAicpu::ParsePackData
  -> std::make_unique<UbTransportLiteImpl/P2PTransportLiteImpl/RoceTransportLiteImpl>(transpUniqueId)
  -> channelList[index] = reinterpret_cast<ChannelHandle>(transport.get())
  -> deviceChannelList 拷回 host channelHandles
  -> FillChannelD2HMap 记录 device handle -> host handle 映射

ChannelHandle
  -> HcommWriteOnThread / HcommReadOnThread / HcommChannelNotifyWaitOnThread / HcommBatchTransferOnThread / ...
  -> src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc
  -> A5: reinterpret_cast<BaseTransportLiteImpl *>(channel) 或 reinterpret_cast<UbTransportLiteImpl *>(channel)
  -> CPU/非 A5: reinterpret_cast<Transport *>(channel)
  -> Write / Read / Post / WaitWithTimeout / ExecuteBatchTransfer / Fence
```

典型代码点：

- `ChannelProcess::CreateChannelsLoop` 先创建 host channel，并将 host `Channel *` 转成 host handle。
- `ChannelProcess::ChannelKernelLaunchForComm` 将 host channel 的资源描述打包到 device，启动 AICPU channel init。
- `AicpuChannelProcess::ParsePackData` / `CollCommAicpu::ParsePackData` 在 AICPU 侧创建 transport lite 对象，把对象地址回填成 `ChannelHandle`。
- `ChannelKernelLaunchForComm` 将 AICPU 回填的 `deviceChannelList` 拷回给 host 侧 `channelHandles`。
- `HcommWriteOnThread` 在 A5 路径将 `channel` 转为 `BaseTransportLiteImpl *` 后执行 `Write`。
- `HcommBatchTransferOnThread` 在 A5 路径将 `channel` 转为 `UbTransportLiteImpl *` 后执行 `ExecuteBatchTransfer`。

结论：

- 公开边界共同依赖：`ChannelHandle` 的 `uint64_t` 句柄 ABI 和生命周期语义。
- 实现层共同依赖：AICPU transport/channel 对象接口和布局，尤其是 `BaseTransportLiteImpl`、`UbTransportLiteImpl` 及其 `Write` / `Read` / `Post` / `WaitWithTimeout` / `ExecuteBatchTransfer` / `Fence` 等数据面调用的方法。
- `HcclChannelDesc`、`HcommChannelDesc`、`EndpointDesc`、`CommProtocol`、`CommEngine` 是建链输入和资源属性；它们由资源面消费并间接决定 transport 对象如何创建，但不是数据面 API 直接参数结构。

### 7.3 `HcommDataType` / `HcommReduceOp`

这两个枚举直接出现在 reduce 类数据面 API 签名中，因此属于数据面 API 契约。它们不是资源管理结构，但会把上层算子语义传入数据面 primitive。

调用链：

```text
调用方确定 reduce 的 dataType/reduceOp
  -> HcommLocalReduceOnThread(thread, dst, src, count, dataType, reduceOp)
     或 HcommWriteReduceOnThread(thread, channel, dst, src, count, dataType, reduceOp)
     或 HcommReadReduceOnThread(thread, channel, dst, src, count, dataType, reduceOp)
     或 HcommWriteReduceWithNotifyOnThread(...)
  -> src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc
  -> IsSupportReduce / CheckDataTypeAndReduceOp
  -> A5: mapHcommDataTypeToA5 / mapHcommReduceOpToA5
  -> transportLitePtr->WriteReduce / ReadReduce / WriteReduceWithNotify
```

结论：`HcommDataType` / `HcommReduceOp` 是数据面 API 枚举契约。只有当控制/算法层把自身 op 参数映射成这两个枚举再调用 `Hcomm*Reduce*` 时，才形成控制/算法语义到数据面 API 的参数传递。

### 7.4 `HcommBatchTransferDesc` / `HcommTransferType`

`HcommBatchTransferDesc` 是 `HcommBatchTransferOnThread` 的直接入参，因此属于数据面 API 参数结构。它描述的是一次数据面批量传输任务，不是资源创建结构。

调用链：

```text
调用方构造 HcommBatchTransferDesc[]
  -> 每个 desc 通过 HcommTransferType 指定 write/read/reduce/notify 等动作
  -> HcommBatchTransferOnThread(thread, channel, transferDescs, transferDescNum)
  -> src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc
  -> A5: reinterpret_cast<UbTransportLiteImpl *>(channel)
  -> UbTransportLiteImpl::ExecuteBatchTransfer(streamLitePtr, transferDescs, transferDescNum)
  -> ParseData / ParasReduceData
  -> Write / Read / WriteReduce / ReadReduce / Post 等 transport 操作
```

结论：`HcommBatchTransferDesc` / `HcommTransferType` 是数据面 API 内部任务描述。它和 `HcclKernelParamLite`、`CollAlgOperator` 这类 kernel/collective 参数不是同一类边界。

### 7.5 内存地址与 `CommMem`

`CommMem` 本身不是数据面 API 参数。它属于资源查询或对称内存回填结构；数据面 API 最终只接收 `void *dst/src`、`len/count`。

典型资源链：

```text
HcclChannelAcquire
  -> MyRank::CreateChannels
  -> channel 建链并交换远端内存
  -> HcclChannelGetRemoteMems / MyRank::ChannelGetRemoteMems / HcommChannelGetRemoteMems
  -> 返回 CommMem 列表
  -> 上层选择 remoteMems[i].addr / size
  -> HcommWriteOnThread(thread, channel, remoteAddr, localAddr, len)
     或 HcommReadOnThread(thread, channel, localAddr, remoteAddr, len)
```

结论：`CommMem` 是资源查询结构，不是共同数据面结构；真正进入数据面 API 的是从 `CommMem` 中取出的地址和长度。

### 7.6 notify 索引

notify 索引不是结构体，但它是资源面和数据面之间的重要值。资源面在 thread/channel 创建时决定 notify 数量，数据面 API 使用具体索引执行 wait/record。

调用链：

```text
HcclThreadAcquire(... notifyNumPerThread ...)
  -> ThreadConfig.notifyNumPerThread
  -> 创建带 notify 的 ThreadHandle
  -> HcommThreadNotifyRecordOnThread(thread, dstThread, dstNotifyIdx)
     或 HcommThreadNotifyWaitOnThread(thread, notifyIdx, timeout)
  -> Thread::GetNotify(notifyIdx)
  -> Thread::LocalNotifyRecord / Thread::LocalNotifyWait

HcclChannelAcquire(... HcclChannelDesc.notifyNum ...)
  -> 创建带 notify 的 ChannelHandle
  -> HcommChannelNotifyRecordOnThread(thread, channel, remoteNotifyIdx)
     或 HcommChannelNotifyWaitOnThread(thread, channel, localNotifyIdx, timeout)
  -> BaseTransportLiteImpl::Post / WaitWithTimeout
```

结论：`notifyIdx` 是共同契约值；`ThreadConfig`、`HcclChannelDesc` 仍是资源创建输入，不是数据面 API 结构。

### 7.7 共同依赖分类汇总

| 类别 | 项目 | 公开数据面 API/ABI | 实现共同依赖 | 说明 |
| --- | --- | --- | --- | --- |
| 句柄值 | `ThreadHandle` | 是 | 否，句柄值本身不是对象 | API 直接传递的 `uint64_t`；真正的共同依赖是它在 AICPU 执行态内指向 `Thread` / `AicpuTsThread` 的语义 |
| 句柄值 | `ChannelHandle` | 是 | 否，句柄值本身不是对象 | API 直接传递的 `uint64_t`；真正的共同依赖是它在 AICPU 执行态内指向 transport lite 对象的语义 |
| 句柄转换约定 | `reinterpret_cast<Thread *>(thread)` / `reinterpret_cast<BaseTransportLiteImpl *>(channel)` | 否 | 是 | 资源初始化回填对象地址，primitive 原样转回对象指针；这是实现共同依赖的关键约定 |
| Thread 实现对象 | `Thread` / `AicpuTsThread` | 否 | 是 | AICPU 资源初始化创建，数据面 primitive 转回 `Thread *` 后调用 |
| Channel/transport 实现对象 | `BaseTransportLiteImpl` / `UbTransportLiteImpl` / `P2PTransportLiteImpl` / `RoceTransportLiteImpl` | 否 | 是 | AICPU channel 初始化创建，数据面 write/read/notify/batch/fence 调用 |
| 数据面执行上下文 | `StreamLite` / RTSQ 执行能力 | 否 | 是 | `AicpuTsThread` 持有并通过 `GetStreamLitePtr` 暴露给 primitive 和 transport |
| notify 实现对象 | `LocalNotify` / `NotifyLite` 等 notify 实现 | 否 | 是 | thread/channel 初始化创建，数据面 wait/record 使用 notify id/index |
| transport 内部入参 | `RmaBufferLite` / `Buffer` / `ReduceIn` / `WithNotifyIn` | 否 | 是 | primitive 构造后传给 transport lite 方法 |
| 数据面 API 参数结构 | `HcommBatchTransferDesc` / `HcommTransferType` | 是 | 是，作为 primitive 到 transport 的共同输入 | `HcommBatchTransferOnThread` 直接入参，`UbTransportLiteImpl::ExecuteBatchTransfer` 继续解析 |
| 数据面 API 枚举 | `HcommDataType` / `HcommReduceOp` | 是 | 是，作为 primitive 到 transport 的语义输入 | reduce 类 API 入参，数据面映射到 A5 内部 dtype/reduce |
| 数据面辅助状态 | `LaunchContext` / `g_threadLaunchCtx` | 否 | 是 | `AddThread`、batch mode、dispatch、timeout 等 primitive 执行路径依赖 |
| 资源创建输入 | `ThreadConfig` | 否 | 否 | 只影响 thread 创建；数据面 API 不接收，primitive 也不转回该结构 |
| 资源创建输入 | `HcclChannelDesc` / `HcommChannelDesc` / `EndpointDesc` / `CommEngine` / `CommProtocol` | 否 | 间接 | 只用于建链和资源恢复；间接决定 transport 对象，但数据面 API 不直接接收 |
| 资源查询结构 | `CommMem` | 否 | 间接 | 资源接口返回内存描述；数据面 API 最终只使用其中地址和长度 |

### 7.8 对单独提出 AICPU 数据面代码的拆分结论

按实现共同依赖口径，单独提出 AICPU 数据面代码时不能只迁移 `src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc`。至少还要处理下列闭包：

| 闭包 | 为什么必须处理 |
| --- | --- |
| `Thread` / `AicpuTsThread` / `StreamLite` / `LocalNotify` | primitive 会把 `ThreadHandle` 转成 `Thread *`，并继续调用 thread、stream、notify 能力 |
| AICPU channel/transport lite 实现 | primitive 会把 `ChannelHandle` 转成 transport 对象，并调用 write/read/notify/batch/fence 方法 |
| AICPU thread/channel 资源初始化中的对象创建代码 | 这些代码职责仍是控制面 / 资源面，但它们创建数据面后续使用的 AICPU 侧对象并回填 handle；如果不随闭包处理，数据面 primitive 拿不到可解释的对象地址 |
| `LaunchContext` / batch / fence / dispatch 辅助逻辑 | primitive 调用 `AddThread` 记录 thread，batch/fence/launch 路径依赖这些状态和调度函数 |
| transport 内部类型和 batch 解析逻辑 | primitive 与 transport 之间通过 `RmaBufferLite`、`ReduceIn`、`WithNotifyIn`、`ExecuteBatchTransfer` 等内部接口耦合 |
| dtype/reduce 映射和 A5 内部枚举 | reduce primitive 和 transport 方法共同依赖这些类型转换 |

因此，代码拆分时建议按下面规则处理：

```text
公开数据面 API 文件
  + AICPU 执行态对象实现
  + 创建这些执行态对象的 AICPU 资源初始化实现
  + primitive 调用 transport/thread 所需的内部类型、状态和工具
= AICPU 数据面可独立编译闭包
```

保留在 host 控制面的部分应是通信域创建、资源描述准备、host 侧建链调度、kernel launch 调用、DFX/恢复等管理逻辑；但只要某个 AICPU 资源初始化实现会直接构造数据面运行时对象，它就需要随数据面闭包一起评审。

换句话说，拆分边界不应该画在 `RunAicpu*` 函数名上，而应该画在职责和对象流上：

```text
host 资源准备 / launch 调度
  -> 可以留在控制面

AICPU 侧对象创建、保存、恢复、回填 handle
  -> 因为数据面 primitive 后续直接转换和调用，必须纳入数据面闭包评审

Hcomm primitive 对象调用、SQE/RTSQ 生成、transport 执行
  -> 数据面实现闭包核心
```

### 7.9 不直接属于 primitive 共同对象的结构

以下结构可能是 host 与 AICPU 执行态的 ABI，或 collective/kernel 执行内部结构，但按本文严格口径，不是第 2 节 Hcomm 数据面 primitive 直接 `reinterpret_cast` 和调用的共同对象：

```text
HcclKernelLaunchParam
HcclKernelParamLite
HcclAicpuCommunicatorLite
HcclAicpuOpLite
HcclAicpuLocBufLite
HcclDeviceEnvConfigLite
HDCommunicateParams
CollAlgOperator / BaseCollOperator
ThreadConfig
HcclChannelDesc
HcommChannelDesc
EndpointDesc
CommMem
CommEngine / CommProtocol
```

这些结构的修改仍可能影响 AICPU 执行态或资源面兼容性，但不要描述为“数据面接口耦合”。是否影响第 2 节数据面 primitive，需要看它们是否改变了数据面 API 的直接入参、句柄语义、地址语义、notify 索引语义，或是否改变了第 7.7 节列出的实现层共同对象接口。

`RdmaSqContextLite` / `RdmaCqContextLite` 这类 RTSQ 上下文要单独看：它们不是公开数据面 API 参数，也不是 primitive 直接转换的对象；但如果它们的结构或初始化语义改变会影响 `StreamLite` 下发 SQE/RTSQ 的能力，那么影响会通过 `StreamLite` 这个实现共同对象传导到数据面闭包。

## 8. 判断规则

判断一个接口或文件归属时，按以下顺序：

1. 是否出现在 `docs/zh/api_ref/comm_opdev/data_plane_api/cpu-cpu_ts-aicpu_ts/README.md` 中。若是，按数据面接口处理。
2. 是否负责通信域、thread、channel、notify、buffer、HDC、rank graph、kernel launch、资源恢复或销毁。若是，按控制面 / 资源面处理，即使它在 AICPU/device 上执行。
3. 是否是第 2 节数据面 API 的直接参数，或由资源 API 产出后直接传给第 2 节数据面 API。若是，按公开 API / ABI 交界值处理。
4. 是否由 AICPU 资源初始化创建或恢复，并被第 2 节 primitive 通过 handle 转换后继续调用。若是，按实现共同依赖处理，拆分数据面闭包时必须纳入评审。
5. 是否只是 POD 参数、C ABI、头文件、json/ini 注册项或 kernel launch 结构体布局。若是，按运行时兼容边界或执行态 ABI 处理，不称为数据面接口；但如果它创建第 4 点的对象，需要继续按实现共同依赖分析。
6. 是否是 collective 执行态内部算法、instruction、SQE/RTSQ 生成、lite resource 实现。若是，按 AICPU 执行态内部实现处理；只有其调用的 Hcomm primitive API 属于数据面接口。

## 9. 边界原则

- hcomm 当前 AICPU 数据面代码未删除；判断范围时以 hcomm 当前代码为准。
- 数据面会单独打包新的 so，但“单独 so”不等于“so 内所有导出符号都是数据面接口”。
- 数据面接口变更只按第 2 节 API 清单管理；新增数据面 API 应同步更新 API 参考文档。
- 资源管理、导出 ABI、kernel 入口、POD 参数结构变更按控制面/执行态 ABI 兼容问题管理，不描述成数据面耦合。
- 公开 API 交界统计第 6、7 节列出的直接句柄、API 参数、地址、notify 索引和 `commId`。
- 实现共同依赖还需要统计 AICPU 资源初始化会创建、数据面 primitive 会解释和调用的内部对象，例如 `Thread` / `AicpuTsThread`、AICPU transport/channel 实现对象。

## 10. 本次文档校正

- 删除把 `ccl_kernel.json`、`HcclKernelEntrance`、`RunAicpu*` 描述为数据面 / 控制面耦合点的口径。
- 删除跨仓对比表述，仅按 hcomm 当前代码重新梳理。
- 重新核对三层边界：公开数据面 API 只以 API 文档清单为准；公开 API/ABI 值包括 `ThreadHandle`、`ChannelHandle`、`HcommDataType`、`HcommReduceOp`、`HcommBatchTransferDesc` / `HcommTransferType` 以及地址、notify 索引、`commId`；实现共同依赖包括句柄转换约定、`Thread` / `AicpuTsThread`、`StreamLite`、notify 实现、AICPU transport/channel 对象、transport 内部入参、`LaunchContext` 等。
- 明确 `ThreadHandle` / `ChannelHandle` 的 `uint64_t` 本身不是实现共同依赖对象；真正的共同依赖是资源初始化回填对象地址、primitive 再 `reinterpret_cast` 回 `Thread *` / transport 指针的约定，以及这些对象的类定义、方法和生命周期。
- `ThreadConfig`、`HcclChannelDesc`、`HcommChannelDesc`、`EndpointDesc`、`CommMem` 等保留为资源面结构；它们可能间接影响数据面使用的句柄或地址，但自身不是数据面 API 参数结构。
