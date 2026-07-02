# AICPU 控制面与数据面调用交互界面说明

本文结合 HCCL 自定义 AllGather AICPU 用例：

`/mnt/workspace/gitCode/chenma/hccl/hccl/examples/05_custom_ops_allgather/aicpu`

说明 AICPU 控制面和数据面的调用边界、共享 ABI、同步协议，并对照 hcomm 与 asc-comm 迁仓后的代码职责。

## 1. 同一套接口的两种使用形态

HCCL 自定义 AllGather AICPU 用例不是另一套独立接口，它也是基于 hcomm 暴露的资源接口和 Hcomm primitive 数据面接口。与 hcomm/asc-comm 内置 A5 AICPU 的差异，主要是接口使用形态和参数封装层次不同：

| 使用形态 | 控制面 | 数据面 | Kernel 入口参数 | 典型入口 |
| --- | --- | --- | --- | --- |
| 自定义算子直接使用 | HCCL 示例 `op_host` 直接调用 hcomm 资源接口 | HCCL 示例 `op_kernel_aicpu` 直接调用 Hcomm primitive | `OpParam *`，其中携带 `AlgResourceCtx` device buffer 地址 | `HcclLaunchCustomAllGatherAicpuKernel` |
| 内置 A5 集合通信封装使用 | hcomm 内置控制面封装资源和参数 | asc-comm 内置 A5 data plane 实现 kernel 入口和 primitive | `HcclKernelParamLite *` | `HcclKernelEntrance` / `HcclUpdateCommKernelEntrance` |

两者共同点：

- 控制面负责通信域、拓扑、资源申请、参数组织、kernel 加载与下发。
- 数据面运行在 AICPU 侧，消费控制面准备的句柄、内存和参数，并调用 Hcomm primitive 完成数据搬运和同步。
- 控制面与数据面之间不传 C++ 对象生命周期，只传稳定的句柄、POD 字段、device buffer 地址和显式序列化数据。

因此这里的边界不是“两套 ABI”，而是同一套 hcomm 资源/primitive ABI 的两种使用路径：自定义用例把资源准备和 AICPU kernel 编排写在示例里；内置 A5 路径把控制面留在 hcomm，把通用数据面实现迁到 asc-comm。

算子开发时不能简单地“直接调用 asc-comm 已经封装好的 `HcclKernelEntrance`”来替代自定义 AICPU kernel，原因是 `HcclKernelEntrance` 不是通用算子开发 API，而是内置集合通信的 data-plane 运行时入口。它要求控制面传入 hcomm 内部构造的 `HcclKernelParamLite`，并依赖 `CommunicatorImplLite`、binary resource、内置算法名、instruction queue、HDC 参数、DFX/异常恢复等内部状态。自定义算子如果直接填这些内部结构，等于绕过 hcomm 控制面封装，既难以保证 ABI 一致，也无法表达任意自定义数据流。

更准确的分层如下：

| 层级 | 算子开发是否应直接使用 | 说明 |
| --- | --- | --- |
| hcomm 资源接口：`HcclThreadAcquire*`、`HcclChannelAcquire`、`HcclEngineCtx*` | 是 | 给控制面准备 AICPU thread、channel、device ctx、跨 engine 句柄 |
| Hcomm primitive：`HcommLocalCopyOnThread`、`HcommWriteOnThread`、`HcommThreadNotify*`、`HcommBatchMode*` | 是 | 给 AICPU 数据面编排本地拷贝、跨 rank 写、同步和批量下发 |
| 自定义 kernel 入口：`HcclLaunchCustomAllGatherAicpuKernel(OpParam *)` | 是，按业务自定义 | 自定义参数 ABI 和数据流，适合用户扩展算子 |
| 内置 kernel 入口：`HcclKernelEntrance(HcclKernelParamLite *)` | 不建议作为自定义算子入口 | 绑定 hcomm 内置集合通信控制面和 asc-comm 内置 A5 data-plane，不是稳定的用户扩展 API |
| `CommunicatorImplLite::UnfoldOp` / `InsExecutor::ExecuteV82` | 不直接使用 | 根据内置 `algName` 和 binary resource 展开 instruction queue，服务内置 collective |

具体差异：

| 维度 | 自定义算子路径 | 内置 A5 路径 |
| --- | --- | --- |
| 入口 | 自定义 `HcclLaunchCustomAllGatherAicpuKernel(OpParam *)` | 固定 `HcclKernelEntrance(HcclKernelParamLite *)` |
| 参数 ABI | 用户可按业务定义 `OpParam`、`AlgResourceCtx` | 必须由 hcomm 内部构造 `HcclKernelParamLite` |
| 算法表达 | AICPU kernel 里手写 `ExecOp` 数据流 | 通过 `algName + binaryRes + InsQueue` 展开内置算法 |
| 资源准备 | 示例控制面显式申请 thread/channel/ctx 并序列化 | hcomm 内置控制面、preprocessor、communicator 自动填充 |
| 适用范围 | 自定义通信算子、融合逻辑、特殊数据流 | HCCL 已内置 collective 和内部算法模板 |
| 稳定性 | 面向算子开发者的资源/primitive API | 内部 ABI，强依赖 `CommunicatorImplLite`、HDC、DFX、异常恢复等状态 |

所以如果只是标准 AllGather/AllReduce，应该直接调 HCCL 已封装的 collective。

但如果是在开发一个新的 AICPU 自定义算子，直接调用 `HcclKernelEntrance` 不合适，因为需要自己定义参数、数据流、kernel so/json、同步点和资源序列化方式；`HcclKernelEntrance` 只能消费 hcomm 内置控制面按内部协议准备好的 `HcclKernelParamLite`。

## 2. 自定义 AllGather 用例总流程

业务入口：

`testcase/main.cc`

调用：

```cpp
HcclAllGatherCustom(sendBuf, recvBuf, count, HCCL_DATA_TYPE_FP32, hcclComm, stream)
```

控制面实现：

`op_host/allgather.cc`

数据面实现：

`op_kernel_aicpu/aicpu_kernel.cc` 或 `op_kernel_aicpu/aicpu_kernel_asc.aicpu`

主流程：

```text
Host user
  |
  | HcclAllGatherCustom(sendBuf, recvBuf, count, dataType, comm, stream)
  v
op_host/allgather.cc
  |
  | 1. 查询 device 类型、commName、rankId、rankSize
  | 2. 基于用户 stream 申请 CPU_TS thread
  | 3. 申请或复用 AICPU_TS Thread/Channel/EngineCtx
  | 4. 序列化 AlgResourceCtx 到 device ctx
  | 5. Host record notify 给 AICPU 主 thread
  | 6. 加载并下发 AICPU kernel，参数为 OpParam
  | 7. Host wait AICPU 完成通知
  v
op_kernel_aicpu/aicpu_kernel.cc
  |
  | 1. 从 OpParam.resCtxDevice 反序列化 AlgResourceCtx
  | 2. HcommBatchModeStart
  | 3. AICPU 主 thread wait Host 通知
  | 4. ExecOp 编排 AllGather
  | 5. AICPU 主 thread record Host 通知
  | 6. HcommBatchModeEnd
  v
完成
```

## 3. 自定义用例的共享 ABI

共享头：

`inc/common.h`

控制面和数据面共同依赖以下结构。

| 结构 | 方向 | 作用 |
| --- | --- | --- |
| `OpParam` | Host 传给 AICPU kernel | 单次算子的入口参数，包含输入输出地址、count、dataType、rank 信息、host/device 同步 thread、资源上下文 device 地址 |
| `AlgResourceCtx` | Host 序列化到 device buffer，AICPU 反序列化 | AICPU 执行资源集合，包含 CCL buffer、thread 列表、channel 列表、notify 数量 |
| `ChannelInfo` | `AlgResourceCtx` 子结构 | 对端 rank、channel handle、notify 数、远端 CCL buffer 地址 |
| `CommBuffer` | `AlgResourceCtx` 子结构 | device 可访问内存地址和大小 |

`OpParam` 的关键字段：

| 字段 | 设置方 | 消费方 | 说明 |
| --- | --- | --- | --- |
| `tag` | 控制面 | 数据面 | engine ctx key，也是 batch mode tag |
| `inputPtr` / `outputPtr` | 控制面 | 数据面 | 用户输入输出 device 地址 |
| `count` / `dataType` / `opType` | 控制面 | 数据面 | 算子描述 |
| `myRank` / `rankSize` | 控制面 | 数据面 | AllGather 编排需要的 rank 信息 |
| `cpuThread` | 控制面 | 控制面 primitive | host stream 绑定的 CPU_TS thread |
| `aicpuThreadOnCpu` | 控制面 | 控制面 primitive | AICPU 主 thread 导出到 CPU_TS 后的句柄，Host 用它 record AICPU notify |
| `cpuThreadOnAicpu` | 控制面 | 数据面 primitive | CPU_TS thread 导出到 AICPU_TS 后的句柄，AICPU 用它 record Host notify |
| `aicpuRecordCpuIdx` | 控制面 | 控制面、数据面 | Host 通知 AICPU 主 thread 的 notify index |
| `resCtxDevice` / `ctxSize` | 控制面 | 数据面 | 序列化后的 `AlgResourceCtx` device buffer 地址和大小 |

`AlgResourceCtx` 的关键字段：

| 字段 | 设置方 | 消费方 | 说明 |
| --- | --- | --- | --- |
| `cclMem` | 控制面 | 数据面 | 本 rank CCL buffer，AllGather 中作为中转 buffer |
| `threads` | 控制面 | 数据面 | AICPU_TS thread 句柄列表；`threads[0]` 是主 thread |
| `channels` | 控制面 | 数据面 | 到其他 rank 的 AICPU channel 句柄和远端 CCL buffer |
| `notifyNumOnMainThread` | 控制面 | 控制面 | 主 thread notify 数，Host/AICPU 同步时使用最后一个 notify |
| `slaveThreadNum` / `notifyNumPerThread` | 控制面 | 数据面 | 多 thread 数据搬运同步信息 |

注意：`AlgResourceCtx` 内部有 `std::vector`，因此不是直接作为 kernel 参数跨 host/device 使用，而是通过 `Serialize()` 写成连续字节，再通过 `HcclEngineCtxCopy` 拷贝到 device ctx。AICPU 侧从 `resCtxDevice + ctxSize` 还原。

## 4. 自定义用例控制面接口

控制面位于 HCCL 示例 `op_host`，核心职责是准备资源和启动 AICPU kernel。

### 4.1 通信域和拓扑查询

示例代码：

- `op_host/allgather.cc`
- `op_host/utils.cc`

接口：

| 接口 | 来源 | 作用 |
| --- | --- | --- |
| `HcclGetCommName` | HCCL/hcomm 通信域接口 | 获取 comm name，写入 `OpParam.commName` |
| `HcclGetRankId` / `HcclGetRankSize` | HCCL/hcomm 通信域接口 | 获取本 rank 和 rank size |
| `HcclRankGraphGetLinks` | `include/hccl/hccl_rank_graph.h` | 按 src/dst rank 查询链路 |
| `HcclChannelDescInit` | `include/hccl/hccl_res.h` | 初始化 `HcclChannelDesc` |

`FillChannelDesc` 选择 `COMM_PROTOCOL_UBC_CTP`，并把 `CommLink` 中的 local/remote endpoint 信息填入 `HcclChannelDesc`。

### 4.2 Thread 申请和跨引擎导出

示例代码：

- `op_host/allgather.cc`
- `op_host/utils.cc`

接口：

| 接口 | 控制面动作 | 产物 |
| --- | --- | --- |
| `HcclThreadAcquireWithStream(comm, COMM_ENGINE_CPU_TS, stream, 1, &cpuThread)` | 把用户 stream 包装成 CPU_TS thread | `param.cpuThread` |
| `HcclThreadAcquire(comm, COMM_ENGINE_AICPU_TS, threadNum, notifyNum, threads)` | 申请 AICPU 执行 thread | `resCtxHost.threads` |
| `HcclThreadExportToCommEngine(comm, ..., cpuThread, COMM_ENGINE_AICPU_TS, &cpuThreadOnAicpu)` | CPU thread 导出给 AICPU 侧使用 | `param.cpuThreadOnAicpu` |
| `HcclThreadExportToCommEngine(comm, ..., aicpuMainThread, COMM_ENGINE_CPU_TS, &aicpuThreadOnCpu)` | AICPU 主 thread 导出给 Host 侧使用 | `param.aicpuThreadOnCpu` |

交互含义：

- Host 要通知 AICPU：Host 使用 `cpuThread` 调 `HcommThreadNotifyRecordOnThread(cpuThread, aicpuThreadOnCpu, idx)`。
- AICPU 要通知 Host：AICPU 使用 `threads[0]` 调 `HcommThreadNotifyRecordOnThread(threads[0], cpuThreadOnAicpu, 0)`。

### 4.3 Channel 和 CCL buffer 准备

示例代码：

`op_host/utils.cc`

接口：

| 接口 | 控制面动作 | 数据面消费 |
| --- | --- | --- |
| `HcclGetHcclBuffer(comm, &addr, &size)` | 获取本 rank CCL buffer | `resCtx.cclMem` |
| `HcclChannelAcquire(comm, COMM_ENGINE_AICPU_TS, descs, channelNum, channels)` | 创建到远端 rank 的 AICPU channel | `resCtx.channels[i].handle` |
| `HcclChannelGetHcclBuffer(comm, channel, &cclBuf, &cclBufSize)` | 获取对端 CCL buffer 信息 | `resCtx.channels[i].remoteCclMem` |

控制面创建 channel 后，数据面只拿 `ChannelHandle` 和远端 buffer 地址，不再参与拓扑解析。

### 4.4 EngineCtx 资源缓存

示例代码：

`op_host/allgather.cc`

接口：

| 接口 | engine | 用途 |
| --- | --- | --- |
| `HcclEngineCtxGet(comm, tag, COMM_ENGINE_AICPU_TS, &ctx, &size)` | AICPU_TS | 查询 device 侧资源上下文是否已存在 |
| `HcclEngineCtxCreate(comm, tag, COMM_ENGINE_AICPU_TS, size, &ctx)` | AICPU_TS | 创建 device 侧资源上下文 |
| `HcclEngineCtxCopy(comm, COMM_ENGINE_AICPU_TS, tag, seq.data(), size, 0)` | AICPU_TS | 把序列化 `AlgResourceCtx` 拷贝到 device ctx |
| `HcclEngineCtxCreate(comm, tag, COMM_ENGINE_CPU_TS, hostCtxSize, &hostCtx)` | CPU_TS | 缓存 AICPU 主 thread 及 notify 数，供后续复用 |

复用逻辑：

- AICPU_TS ctx 存在：复用 `param.resCtxDevice` 和 `param.ctxSize`。
- CPU_TS ctx 存在：取回 `AicpuMainThreadCache`，重新导出 AICPU 主 thread 给 CPU_TS，刷新 `param.aicpuThreadOnCpu`。
- CPU_TS stream thread 与用户 stream 绑定，每次调用都重新申请，不能随 ctx 复用。

### 4.5 Kernel 加载和下发

示例代码：

- `op_host/load_kernel.cc`
- `op_host/launch_kernel.cc`
- `op_host/launch_kernel_asc.asc`

加载路径：

```text
${ASCEND_HOME_PATH}/opp/vendors/cust/aicpu/config/libcustom_allgather_aicpu_kernel.json
```

json 内容绑定：

| 字段 | 值 |
| --- | --- |
| `kernelSo` | `libcustom_allgather_aicpu_kernel.so` |
| `functionName` | `HcclLaunchCustomAllGatherAicpuKernel` |

ACL 下发流程：

1. `aclrtBinaryLoadFromFile` 加载 json。
2. `aclrtBinaryGetFunction` 获取 `HcclLaunchCustomAllGatherAicpuKernel`。
3. `aclrtKernelArgsAppend(argsHandle, &param, sizeof(OpParam), ...)` 追加 `OpParam`。
4. `aclrtLaunchKernelWithConfig(funcHandle, 1, stream, &cfg, argsHandle, nullptr)` 下发。

ASC 下发流程：

`launch_kernel_asc.asc` 通过 `<<<>>>` 语法调用 `HcclLaunchCustomAllGatherAicpuKernelAsc(&param, sizeof(OpParam))`。

两种下发方式共享同一套控制面资源准备和 host/device notify 协议。

## 5. 自定义用例数据面接口

数据面位于：

- `op_kernel_aicpu/aicpu_kernel.cc`
- `op_kernel_aicpu/exec_op.cc`
- `op_kernel_aicpu/aicpu_kernel_asc.aicpu`

### 5.1 Kernel 入口

C++ 模式入口：

```cpp
extern "C" unsigned int HcclLaunchCustomAllGatherAicpuKernel(OpParam *param)
```

ASC 模式入口：

```cpp
__global__ __aicpu__ uint32_t HcclLaunchCustomAllGatherAicpuKernelAsc(void *args)
```

入口动作：

1. 从 `param->resCtxDevice` 和 `param->ctxSize` 构造 byte vector。
2. `AlgResourceCtx::DeSerialize` 还原 AICPU thread/channel/CCL buffer。
3. `HcommBatchModeStart(param->tag)` 进入 batch 模式。
4. `HcommThreadNotifyWaitOnThread(resCtxDevice.threads[0], param->aicpuRecordCpuIdx, CUSTOM_TIMEOUT)` 等 Host 启动通知。
5. 调 `ExecOp(*param, resCtxDevice)` 编排 AllGather。
6. `HcommThreadNotifyRecordOnThread(resCtxDevice.threads[0], param->cpuThreadOnAicpu, 0)` 通知 Host 完成。
7. `HcommBatchModeEnd(param->tag)` 退出 batch 模式。

### 5.2 AllGather 数据面编排

`ExecOp` 的核心数据面 primitive：

| primitive | 用途 |
| --- | --- |
| `HcommLocalCopyOnThread` | 本 rank input -> CCL buffer；CCL buffer -> output |
| `HcommThreadNotifyRecordOnThread` / `HcommThreadNotifyWaitOnThread` | AICPU 本地 threads 间同步，以及 AICPU/Host 同步 |
| `HcommChannelNotifyRecordOnThread` / `HcommChannelNotifyWaitOnThread` | rank 间数据准备和完成同步 |
| `HcommWriteOnThread` | 把本 rank CCL buffer 写到远端 rank CCL buffer |

AllGather 数据路径：

```text
本 rank input
  -> HcommLocalCopyOnThread
本 rank CCL buffer[myRank slice]
  -> HcommWriteOnThread(channel to remote rank)
远端 rank CCL buffer[myRank slice]
  -> 对端 rank 本地 copy
远端 rank output[myRank slice]
```

同步路径：

```text
Host stream
  --record notify-->
AICPU main thread
  --thread sync before-->
AICPU slave threads
  --channel ACK/DATA notify-->
Remote ranks
  --thread sync after-->
AICPU main thread
  --record notify-->
Host stream
```

## 6. hcomm 仓中的控制面职责

hcomm 是控制面仓，负责资源创建、资源句柄转换、kernel 加载下发和内置 A5 参数填充。

### 6.1 对外资源接口

头文件：

- `include/hccl/hccl_res.h`
- `include/hccl/hccl_rank_graph.h`
- `include/hcomm_primitives.h`
- `pkg_inc/hccl/hccl_res_expt.h`

这里列的是 hcomm 控制面对外资源接口头；asc-comm 数据面迁移后不保留 `include/aicpu/pkg_inc` 目录，数据面只保留被 `libccl_kernel.so` 编译闭包命中的 `include/aicpu/hccl`、`include/aicpu/tsch` 和 `hcomm_*` ABI 头。

实现入口：

| 接口 | hcomm 实现文件 | 控制面职责 |
| --- | --- | --- |
| `HcclThreadAcquire` / `HcclThreadAcquireWithStream` | `src/coll_communicator_mgr/api_c_adpt/resource/thread_c_adpt.cc` | 创建 CPU_TS/AICPU_TS thread |
| `HcclThreadExportToCommEngine` | `src/coll_communicator_mgr/api_c_adpt/resource/thread_c_adpt.cc` | 跨 engine 导出 thread handle |
| `HcclChannelAcquire` | `src/coll_communicator_mgr/api_c_adpt/coll_comm_res_c_adpt.cc` | 创建 channel 并触发底层建链 |
| `HcclChannelGetHcclBuffer` | `src/coll_communicator_mgr/api_c_adpt/resource/channel_c_adpt.cc` | 查询 channel 关联的 CCL buffer |
| `HcclEngineCtxCreate/Get/Copy` | `src/coll_communicator_mgr/api_c_adpt/resource/engine_ctx_c_adpt.cc` | 创建、查询、拷贝 engine ctx |
| `HcclRankGraphGetLinks` | `src/coll_communicator_mgr/api_c_adpt/coll_comm_rank_graph_a_adpt.cc` | 按 rank 查询拓扑链路 |

这些接口是自定义算子控制面和 hcomm 内置控制面都依赖的“资源准备界面”。

### 6.2 内置 A5 AICPU kernel 加载

文件：

`src/legacy/ascend950/framework/communicator/aicpu/launch_device.cc`

职责：

- 从 `${ASCEND_HOME_PATH}/opp/built-in/op_impl/aicpu/config/ccl_kernel.json` 加载内置 AICPU data-plane 描述。
- 通过 `aclrtBinaryLoadFromFile` 得到 `aclrtBinHandle`。
- 通过 `aclrtBinaryGetFunction` 获取 `HcclKernelEntrance` 和 `HcclUpdateCommKernelEntrance` 的 `aclrtFuncHandle`。
- 将 func handle 缓存在 `AicpuBinaryHolder` 中，供后续 launch 使用。

### 6.3 内置 A5 AICPU kernel 参数组织和下发

文件：

`src/legacy/ascend950/framework/device_mode/aicpu_kernel_launcher.cpp`

核心参数：

`HcclKernelLaunchParam`

其中真正传给 AICPU 的是：

`HcclKernelParamLite`

控制面填充内容包括：

| 字段 | 控制面来源 | 数据面用途 |
| --- | --- | --- |
| `binaryResAddr` / `binaryResSize` | AICPU instruction/resource buffer | 数据面恢复算法资源 |
| `comm` | 通信域 lite 参数 | 数据面创建/更新 `CommunicatorImplLite` |
| `op` | 当前 collective op | 数据面算法编排 |
| `algName` | 控制面算法选择结果 | 数据面选择具体算法模板 |
| `opTag` / `tagKey` | op 资源 key | 数据面恢复 op 资源和 topo |
| `kfcControlTransferH2DParams` / `kfcControlTransferD2HParams` | HDC 参数 | host/device 控制消息通道 |
| `envConfig` | 超时、异常等环境配置 | 数据面执行和 DFX |

下发动作：

- 先 `AddPostToUserStream(stream)` 做 Host -> AICPU 启动同步。
- 获取 `HcclKernelEntrance` func handle。
- 调 `HrtAicpuLaunchKernelWithHostArgs(..., &param.kernel, sizeof(HcclKernelParamLite))`。
- 再 `AddWaitToUserStream(stream)` 等 AICPU 完成。

### 6.4 自定义 AICPU kernel 下发辅助接口

文件：

`src/coll_communicator_mgr/resource_mgr/local/my_rank/comm_engine_reses/kernel_launch/hccl_kernel_launch_aicpu.cc`

接口：

`HcclAicpuKernelLaunch`

职责与自定义 allgather 的 `LaunchKernelWithAclrt` 类似：

- 申请 CPU_TS thread。
- 导出 CPU_TS/AICPU_TS thread handle。
- Host record notify 给 AICPU。
- 通过 `aclrtLaunchKernelWithConfig` 下发 kernel。
- AICPU record notify 给 Host。
- Host wait 完成。

区别是 `HcclAicpuKernelLaunch` 还支持 group 模式，把 task 暂存到 `groupScheduleMgr`。

## 7. asc-comm 仓中的数据面职责

asc-comm 是迁移后的 AICPU data-plane 仓，负责独立编译 `libccl_kernel.so` 和 `ccl_kernel.json`，并提供内置 A5 data-plane 入口和 Hcomm primitive AICPU 实现。

### 7.1 内置 A5 data-plane kernel 入口

文件：

`src/aicpu/legacy/ascend950/framework/communicator/aicpu/kernel_entrance.cc`

入口：

```cpp
uint32_t HcclKernelEntrance(void *args)
uint32_t HcclUpdateCommKernelEntrance(void *args)
```

`HcclKernelEntrance` 流程：

1. `args` reinterpret 为 `HcclKernelParamLite *`。
2. 注册 profiling callback，初始化 AICPU 单例和 HAL。
3. 通过 `kernelParam->comm.idIndex` 从 `CommunicatorImplLiteMgr` 获取或创建 `CommunicatorImplLite`。
4. 等待 comm 空闲。
5. 调 `CommunicatorImplLite::LoadWithOpBasedMode(kernelParam)`。
6. 释放 comm 使用状态。

`HcclUpdateCommKernelEntrance` 用于 NS recovery 等场景，主要走 `CommunicatorImplLite::UpdateComm(kernelParam)`。

### 7.2 内置 A5 data-plane op 展开

文件：

`src/aicpu/legacy/ascend950/framework/communicator/aicpu/communicator_impl_lite.cc`

关键流程：

```text
LoadWithOpBasedMode
  -> DevCapability::Init
  -> UnfoldOp
       -> UpdateCommParam
       -> UpdateLocBuffer
       -> UpdateUserStreamId
       -> UpdateRes
       -> UpdateDynamicOpData
       -> UpdateHDCommnicate
       -> RegisterRtsqCallback
       -> GetInsQueue
       -> insExecutor->ExecuteV82
```

这部分相当于内置 data-plane 的 `ExecOp`，但它不是手写 AllGather 流程，而是：

- 根据 `HcclKernelParamLite::op.algOperator` 和 `algName` 生成 instruction queue。
- 按 A5/V82 资源模型构造 SQE/RTSQ。
- 通过 `StreamLite`、`TransportLite`、`NotifyLite`、`RmaBufferLite` 等执行数据面任务。

### 7.3 Hcomm primitive 的 AICPU 实现

文件：

`src/aicpu/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc`

这些实现是自定义 allgather 数据面和内置 data-plane 都会使用的 AICPU 执行 primitive：

| primitive | asc-comm AICPU 实现要点 |
| --- | --- |
| `HcommLocalCopyOnThread` | A5 上调用 `Thread::LocalCopy`；非 A5 走历史 `HcclLocalCopy` |
| `HcommThreadNotifyRecordOnThread` | A5 上取目标 thread 的 notifyId，调用 `Thread::LocalNotifyRecord` |
| `HcommThreadNotifyWaitOnThread` | A5 上取本 thread 的 notifyId，调用 `Thread::LocalNotifyWait` |
| `HcommWriteOnThread` | A5 上把 `ChannelHandle` 转为 `BaseTransportLiteImpl`，构造 `RmaBufferLite` 后调用 `Write` |
| `HcommBatchModeStart` / `HcommBatchModeEnd` | 切换 launch mode，控制任务批量下发或立即下发 |

这些 primitive 的 ABI 头位于：

- hcomm 控制面：`include/hcomm_primitives.h`
- asc-comm 数据面：`include/aicpu/hcomm_primitives.h`

## 8. HCCL/hcomm 中直接调用数据面接口的路径

代码中确实存在直接使用 hcomm 数据面接口的用例和内部路径，不能理解为 HCCL example 与 hcomm/asc-comm 是“两套接口”。

### 8.1 HCCL example

| 路径 | 控制面调用 | 数据面调用 | 说明 |
| --- | --- | --- | --- |
| `/mnt/workspace/gitCode/chenma/hccl/hccl/examples/05_custom_ops_allgather/aicpu` | `HcclThreadAcquireWithStream`、`HcclThreadAcquire`、`HcclThreadExportToCommEngine`、`HcclChannelAcquire`、`HcclEngineCtxCreate/Get/Copy` | `HcommBatchModeStart/End`、`HcommLocalCopyOnThread`、`HcommWriteOnThread`、`HcommThreadNotifyRecordOnThread`、`HcommThreadNotifyWaitOnThread` | 自定义 AllGather AICPU 示例，最完整地展示控制面资源准备和数据面 primitive 交互 |
| `/mnt/workspace/gitCode/chenma/hccl/hccl/examples/04_custom_ops_p2p` | `HcclEngineCtxCreate/Get`、`HcclThreadAcquireWithStream`、`HcclThreadAcquire`、`HcclChannelAcquire` | `HcommBatchModeStart/End`、`HcommLocalCopyOnThread`、`HcommThreadNotifyRecordOnThread`、`HcommThreadNotifyWaitOnThread` | 自定义 Send/Recv AICPU 示例，使用同一套 thread/channel/notify 语义 |
| `/mnt/workspace/gitCode/chenma/hccl/hccl/examples/05_custom_ops_allgather/ccu` | `HcclThreadAcquireWithStream`、`HcclChannelAcquire`、`HcclEngineCtx*` | CCU kernel 侧使用对应 primitive | 不是 AICPU data plane，但资源接口形态与 AICPU example 接近 |

### 8.2 HCCL 内部路径

| 路径 | 调用点 | 说明 |
| --- | --- | --- |
| `/mnt/workspace/gitCode/chenma/hccl/hccl/src/common/hcomm_dlsym` | `hcomm_primitives_dl.*`、`hccl_res_dl.*` | HCCL 对 hcomm primitive 和资源接口做弱符号/dlsym 封装 |
| `/mnt/workspace/gitCode/chenma/hccl/hccl/src/ops/op_common/op_common.cc` | `HcclEngineCtxCreate/Get/Copy`、`HcclThreadAcquire*`、`HcclChannelAcquire` | 通用控制面资源申请入口 |
| `/mnt/workspace/gitCode/chenma/hccl/hccl/src/ops/op_common/template/aicpu/kernel_launch.cc` | `HcommBatchModeStart`、`HcommThreadNotifyRecordOnThread`、`HcommThreadNotifyWaitOnThread` | AICPU kernel launch 和 Host/AICPU notify 同步 |
| `/mnt/workspace/gitCode/chenma/hccl/hccl/src/ops/*/template/aicpu` | `HcommBatchModeStart`、`HcommLocalCopyOnThread`、`HcommWriteOnThread` 等 | AllGather、AllReduce、ReduceScatter、Reduce、Broadcast 等 AICPU 模板直接编排数据面 primitive |
| `/mnt/workspace/gitCode/chenma/hccl/hccl/src/ops/op_common/template/wrapper/alg_data_trans_wrapper.cc` | `HcommLocalCopyOnThread`、`HcommThreadNotify*` | 通用数据搬运 wrapper 直接使用 Hcomm primitive |

这些内部路径说明：HCCL 既有 example，也有正式算子模板在直接调用同一套 Hcomm primitive。区别只是 example 的 `OpParam`/`AlgResourceCtx` 是示例自定义 ABI，内置路径通常有更完整的资源缓存、算法模板和异常处理封装。

### 8.3 hcomm 侧用例和实现

| 路径 | 类型 | 说明 |
| --- | --- | --- |
| `examples/01_communicators/*` | 普通通信域示例 | hcomm 仓现有 example 主要展示通信域初始化和基础运行，不直接调用 `Hcomm*OnThread` 或 AICPU data-plane primitive |
| `docs/zh/comm_op_dev_guide/aicpu_quick_start.md` | 文档用例 | 展示 AICPU 通信算子开发的整体入口和资源使用方式 |
| `docs/zh/comm_op_dev_guide/aicpu_comm_op_dev/create_res.md` | 文档用例 | 说明 thread、channel、engine ctx 等控制面资源创建 |
| `docs/zh/comm_op_dev_guide/aicpu_comm_op_dev/task_sched.md` | 文档用例 | 说明 notify、batch mode、task schedule 等数据面调度语义 |
| `docs/zh/comm_op_dev_guide/aicpu_comm_op_dev/aicpu_code_flow.md` | 文档用例 | 说明 AICPU 控制面到数据面的完整代码流 |
| `src/coll_communicator_mgr/api_c_adpt/resource/*` | 控制面实现 | 实现 `HcclThreadAcquire*`、`HcclEngineCtx*` 等资源接口 |
| `src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc` | 数据面实现来源 | 迁仓前的 AICPU primitive 实现；迁仓后对应实现放在 asc-comm `src/aicpu/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc` |

hcomm 仓本身主要是库、普通通信域 example 和文档，没有发现类似 HCCL `examples/05_custom_ops_allgather/aicpu` 这种可独立编译运行且直接调用 AICPU data-plane primitive 的 example 目录；但它提供并实现了这些接口，HCCL example 和 HCCL 内部算子模板通过这些接口完成控制面/数据面交互。

## 9. 自定义用例和 hcomm/asc-comm 的对应关系

| 自定义 AllGather 用例 | hcomm/asc-comm 内置 A5 | 对应关系 |
| --- | --- | --- |
| `op_host/allgather.cc` | hcomm 控制面 communicator/device mode | 都负责解析 op、准备资源、组织 kernel 参数 |
| `OpParam` | `HcclKernelParamLite` | 都是 Host -> AICPU 的 kernel 参数 ABI |
| `AlgResourceCtx` | `HcclAicpuCommunicatorLite`、binary resource、res mgr 数据 | 都承载 AICPU 执行资源，只是内置路径拆得更细 |
| `LoadAICPUKernel` 加载 custom json | `AicpuBinaryHolder::Load` 加载 `ccl_kernel.json` | 都通过 ACL binary load 获取 AICPU func handle |
| `LaunchKernelWithAclrt` | `AicpuKernelLauncher::AicpuKernelLaunch` / `HcclAicpuKernelLaunch` | 都下发 AICPU kernel 并做 Host/AICPU notify 同步 |
| `op_kernel_aicpu/aicpu_kernel.cc` | asc-comm `kernel_entrance.cc` | 都是 AICPU kernel 入口 |
| `ExecOp` 手写 AllGather | `CommunicatorImplLite::UnfoldOp` + `InsExecutor::ExecuteV82` | 都在 AICPU 侧编排数据搬运任务 |
| `HcommLocalCopyOnThread` / `HcommWriteOnThread` | asc-comm `aicpu_ts_primitives_c_adpt.cc` | 自定义和内置最终都落到同一套 Hcomm primitive ABI |

## 10. 控制面和数据面的界面契约

### 10.1 参数 ABI 契约

- 自定义用例：`OpParam` 的字段顺序、大小、对齐必须在 host 编译和 AICPU 编译侧一致。
- hcomm/asc-comm 内置路径：`HcclKernelParamLite`、`HcclAicpuCommunicatorLite`、`HcclAicpuOpLite` 等共同 ABI 必须在 hcomm 和 asc-comm 保持一致。
- 可变长数据不要直接塞进 C++ 容器跨侧传递，应像 `AlgResourceCtx` 一样显式序列化成连续 buffer，并通过地址和 size 传给 AICPU。

### 10.2 句柄契约

| 句柄 | 创建方 | 消费方 | 约束 |
| --- | --- | --- | --- |
| `ThreadHandle` | 控制面资源接口 | Host primitive、AICPU primitive | 跨 engine 使用前必须通过 `HcclThreadExportToCommEngine` 导出 |
| `ChannelHandle` | 控制面 `HcclChannelAcquire` | AICPU `HcommWriteOnThread` / notify primitive | 必须与目标 engine 匹配，A5 上会解释为 `BaseTransportLiteImpl` |
| `CommMem` / CCL buffer 地址 | 控制面资源接口 | AICPU 数据搬运 | 地址必须是目标执行引擎可访问的 device 地址 |
| `EngineCtx` | 控制面 `HcclEngineCtxCreate` | AICPU 入口 | 生命周期与 comm/tag 绑定，复用时要保证布局兼容 |

### 10.3 同步契约

Host -> AICPU：

```text
HcclThreadAcquireWithStream 获取 CPU_TS thread
HcclThreadExportToCommEngine(AICPU main thread -> CPU_TS)
HcommThreadNotifyRecordOnThread(cpuThread, aicpuThreadOnCpu, idx)
AICPU HcommThreadNotifyWaitOnThread(mainThread, idx, timeout)
```

AICPU -> Host：

```text
HcclThreadExportToCommEngine(cpuThread -> AICPU_TS)
AICPU HcommThreadNotifyRecordOnThread(mainThread, cpuThreadOnAicpu, 0)
Host HcommThreadNotifyWaitOnThread(cpuThread, 0, timeout)
```

Rank 间数据同步：

```text
HcommChannelNotifyRecordOnThread(thread, channel, ACK)
HcommChannelNotifyWaitOnThread(thread, channel, ACK)
HcommWriteOnThread(thread, channel, remoteAddr, localAddr, len)
HcommChannelNotifyRecordOnThread(thread, channel, DATA_SIGNAL)
HcommChannelNotifyWaitOnThread(thread, channel, DATA_SIGNAL)
```

### 10.4 生命周期契约

- 控制面申请 comm 级资源：AICPU threads、channels、AICPU_TS engine ctx，可以随 comm/tag 复用。
- 控制面申请 stream 级资源：CPU_TS thread 与用户 stream 绑定，每次 op 调用需要重新申请。
- 数据面不负责创建通信资源，只消费控制面传入的句柄和地址。
- 内置 hcomm/asc-comm 路径中，hcomm 控制面负责下发 `HcclKernelParamLite`；asc-comm 数据面负责在 `CommunicatorImplLite` 中恢复资源并执行。

## 11. 迁仓后的代码边界

### hcomm 仓保留

| 范围 | 说明 |
| --- | --- |
| HCCL 对外通信域和资源 API | `include/hccl/hccl_res.h`、`include/hccl/hccl_rank_graph.h` |
| 控制面资源申请实现 | `src/coll_communicator_mgr/api_c_adpt/resource/*` |
| A5 AICPU kernel 加载和下发 | `src/legacy/ascend950/framework/communicator/aicpu/launch_device.cc`、`src/legacy/ascend950/framework/device_mode/aicpu_kernel_launcher.cpp` |
| Host/device 同步辅助 | `src/coll_communicator_mgr/resource_mgr/local/my_rank/comm_engine_reses/kernel_launch/hccl_kernel_launch_aicpu.cc` |

### asc-comm 仓迁入

| 范围 | 说明 |
| --- | --- |
| AICPU ABI 头 | `include/aicpu` |
| AICPU data-plane primitive 实现 | `src/aicpu/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc` |
| A5 内置 AICPU kernel 入口 | `src/aicpu/legacy/ascend950/framework/communicator/aicpu/kernel_entrance.cc` |
| A5 communicator lite 和执行编排 | `src/aicpu/legacy/ascend950/framework/communicator/aicpu/communicator_impl_lite.cc` |
| A5 lite resource/stream/transport | `src/aicpu/legacy/ascend950/unified_platform/resource/*/aicpu` |
| 独立构建产物 | `build/aicpu-data-plane/libccl_kernel.so`、`ccl_kernel.json` |

## 12. 开发建议

- 新增自定义 AICPU 算子时，可参考 AllGather 用例：控制面自定义 `OpParam` 和资源序列化格式，数据面只消费 device ctx 和 Hcomm primitive。
- 修改内置 A5 data-plane 时，应优先改 asc-comm 中 `HcclKernelEntrance` 之后的执行路径；hcomm 只调整参数填充、资源准备或 kernel 下发。
- 修改 `ThreadHandle`、`ChannelHandle`、`HcommChannelDesc`、`HcclKernelParamLite` 等共同 ABI 时，必须同时检查 hcomm 和 asc-comm。
- 自定义算子如果复用 `HcommThreadNotify*` 做 Host/AICPU 同步，必须保证 thread 跨 engine 导出方向正确，否则 record/wait 会落到错误 engine 的句柄上。

## 13. 标准 collective 验证建议

如果目标是验证 AICPU data plane 迁移到 asc-comm 后，hcomm 控制面和 asc-comm 数据面是否联通，优先使用标准 HCCL collective 示例，并显式设置 `HCCL_OP_EXPANSION_MODE=AI_CPU`。

### 13.1 当前仓内已有示例

| 仓 | 示例 | 是否覆盖标准 AllGather/AllReduce | 说明 |
| --- | --- | --- | --- |
| HCCL | `/mnt/workspace/gitCode/chenma/hccl/hccl/examples/02_collectives/01_allreduce` | 是，调用 `HcclAllReduce` | README 中说明可设置 `HCCL_OP_EXPANSION_MODE=AI_CPU` 强制走 AI CPU 通信引擎 |
| HCCL | `/mnt/workspace/gitCode/chenma/hccl/hccl/examples/02_collectives/03_allgather` | 是，调用 `HcclAllGather` | README 中说明可设置 `HCCL_OP_EXPANSION_MODE=AI_CPU` 强制走 AI CPU 通信引擎 |
| hcomm | `examples/01_communicators/*` | 否 | 只覆盖通信域初始化和基础运行，不直接调用 AllGather/AllReduce |
| hcomm | `test/st/algorithm/testcase/testcase/testcase_all_reduce.cc` | 部分覆盖 | 存在 `setenv("HCCL_OP_EXPANSION_MODE", "AI_CPU", 1)` 的 AllReduce ST 用例 |
| hcomm | `test/st/algorithm/testcase/testcase/testcase_all_gather.cc` | 未看到显式 AI_CPU 用例 | 有 AllGather 算法用例，但当前检索到的是常规/AIV 路径 |
| asc-comm | `examples/.gitkeep` | 否 | asc-comm 当前只提供 AICPU data-plane 构建产物，没有独立运行 example |

### 13.2 推荐验证路径

1. 编译 asc-comm：

```bash
cd /mnt/workspace/gitCode/chenma/asc-comm/asc-comm
bash build.sh
```

预期产物：

```text
build/aicpu-data-plane/libccl_kernel.so
build/aicpu-data-plane/ccl_kernel.json
```

2. 编译 hcomm，确保控制面库构建成功。

3. 将 asc-comm 产物放到运行时可加载位置。hcomm A5 控制面当前按 `${ASCEND_HOME_PATH}/opp/built-in/op_impl/aicpu/config/ccl_kernel.json` 加载 json，json 再描述 `libccl_kernel.so`，因此验证环境中需要保证：

```text
${ASCEND_HOME_PATH}/opp/built-in/op_impl/aicpu/config/ccl_kernel.json
${ASCEND_HOME_PATH}/opp/built-in/op_impl/aicpu/kernel/libccl_kernel.so
```

这两个文件来自 asc-comm 构建产物，而不是 hcomm 旧数据面残留产物。

4. 运行 HCCL 标准 collective example，并打开 AI CPU 展开模式：

```bash
source /usr/local/Ascend/cann/set_env.sh
export HCCL_OP_EXPANSION_MODE=AI_CPU

cd /mnt/workspace/gitCode/chenma/hccl/hccl/examples/02_collectives/03_allgather
make
make test

cd /mnt/workspace/gitCode/chenma/hccl/hccl/examples/02_collectives/01_allreduce
make
make test
```

5. 验证通过标准：

- AllGather 输出每个 rank 都能看到 `[0 1 2 ... rankSize-1]`。
- AllReduce 输出每个 rank 都一致，且等于所有 rank 输入按位求和。
- 日志中能看到 `HCCL_OP_EXPANSION_MODE=AI_CPU` 生效。
- 日志中能看到 A5 控制面加载 `ccl_kernel.json`、解析 `HcclKernelEntrance`，并下发 `libccl_kernel.so`。

这条路径覆盖的是标准 collective：HCCL public API -> hcomm 控制面 -> `HcclKernelParamLite` -> asc-comm `HcclKernelEntrance` -> AICPU data-plane 执行。它比自定义 AllGather AICPU example 更适合验证迁仓后的内置 A5 data-plane 联通性。
