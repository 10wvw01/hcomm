# Aclgraph介绍

## 阅读路径

```text
§1  ACL Graph 是什么
        │
        ▼
§2  捕获的生命周期
        │
        ▼
§3  任务的更新
        │
        ▼
§4  已知失败模式
        │
        ▼
§5  进阶：多 stream 拓扑
        │
        ▼
附录 A  关键 API 速查表
附录 B  torch_npu 源码对接
```

> ### 简明捕获流程（先看这张图了解全貌）
>
>```mermaid
> sequenceDiagram
>     participant U as User
>     participant C as Runtime
>     participant G as Graph DAG
>     participant R as Device
>     U->>C: aclmdlRICaptureBegin
>     U->>G: 下发业务算子
>     G-->>C: 暂存 (不执行)
>     U->>C: aclmdlRICaptureEnd
>     C->>G: 校验捕获合法
>     Note over R: 重放期 (可多次)
>     U->>G: aclmdlRIExecuteAsync
>     G->>R: 一次性下发整段 DAG
>     R-->>U: 同步完成
> ```
>
> **对照 Eager 模式**：Eager 模式下"1. 捕获" = "1 个算子"="1 次 dispatch 开销"；ACL Graph 把整段流程压缩为 **1 次 capture + N 次 1-syscall replay**。

## 1. ACL Graph 是什么

### 1.1 问题：Eager 模式下的 Host dispatch 瓶颈

PyTorch 框架默认采用 Eager 模式：单算子下发后立即执行。每个算子都要从 Host 侧 Python API 走到 Host 侧 C++ 算子下发，再到 Device 侧算子 kernel 执行——在 Device 侧每次 kernel 执行之前都需要等待 Host 侧的下发逻辑完成。

因此当单个算子计算量过小或 Host 性能不佳时，很容易产生 Device 空闲时间：每个 kernel 执行完后都需要一段时间来等待下一个 kernel 下发完成。

### 1.2 已有解法：CUDA Graph

为优化 Host 调度性能，CUDA 提供了图模式方案，称为 CUDA Graph——一种 Device 调度策略，**省略算子的 Host 调度过程**。PyTorch 官方文档有详细描述。

CUDA Graph 的核心思路是把"一次下发、一次执行"变成"一次下发、多次执行"——把多次重复的 Host 调度开销摊销到一次 capture 过程中。

### 1.3 ACL Graph：NPU 侧的对应方案

ACL Graph 是 CANN ACL runtime 提供的"**捕获—重放**"机制，对应 CUDA Graph 在 NPU 侧的等价物：在两段 `aclmdlRICaptureBegin` / `aclmdlRICaptureEnd` 调用之间，所有在指定 stream 上提交的任务不会被立即执行，而是被暂存为一个**模型运行实例**（`aclmdlRI`）；之后调用 `aclmdlRIExecuteAsync` 可以**多次**整体重放同一批任务。

本文档定位为 ACL Graph 本身的 API 视角——读者如需从 PyTorch 模型层直接启用，可走 torch_npu / torchair 等上层框架（本文不展开）。

### 1.4 适用范围与限制

**适用**：

- 小算子密集推理（DDP/FSDP gradient bucketing、LLM decode 阶段、推荐系统 inference、动态 batch 推理）
- 通信密集训练（HCCL 集合通信在 stream 上重复执行）
- 同一组任务在多轮推理中重复执行的场景

**不适用**：

- 任务拓扑每次都变化的场景
- CPU 同步密集的业务
- 调试原型阶段（捕获不可见会增加调试难度）

## 2. 捕获的生命周期

### 2.1 入门：4 步 API 流程

ACL Graph 的使用有 4 个核心 API，按生命周期顺序为：

| 步骤 | API | 作用 |
| ------ | ----- | ------ |
| 1. 开始捕获 | `aclmdlRICaptureBegin(stream, mode)` | 在指定 stream 上开始捕获（stream 上后续任务不再立即执行） |
| 2. 结束捕获 | `aclmdlRICaptureEnd(stream, &model_ri)` | 结束捕获，产出 `aclmdlRI` 模型实例 |
| 3. 重放 | `aclmdlRIExecuteAsync(model_ri, stream)` | 整体重放已捕获的模型（**可多次**） |
| 4. 销毁 | `aclmdlRIDestroy(model_ri)` | 销毁模型实例，释放 mempool |

`mode` 参数取值：

| 模式 | 行为 | 典型用途 |
| ------ | ------ | --------- |
| `ACL_MODEL_RI_CAPTURE_MODE_GLOBAL` | 任何线程的非法 API 调用都使整个 capture 失败 | 默认；调试期严格捕获 |
| `ACL_MODEL_RI_CAPTURE_MODE_RELAXED` | 仅本线程的同步 API 受限 | 用户显式开启，允许部分 dynamic-shape 算子 |

扩展 API（用于 §3 任务更新）：

| API | 用途 |
| ----- | ------ |
| `aclmdlRICaptureTaskGrpBegin/End` | 任务组（算子子图）边界 |
| `aclmdlRICaptureTaskUpdateBegin/End` | 增量更新任务组 |
| `aclmdlRICaptureThreadExchangeMode(&mode)` | 临时切换当前线程捕获模式（用于 GLOBAL 模式下降级部分操作） |

**最小可用示例**（伪代码）：

```cpp
aclmdlRI model_ri;
aclrtStream stream;

// 1+2. 捕获：Begin → 下发任务 → End
aclmdlRICaptureBegin(stream, ACL_MODEL_RI_CAPTURE_MODE_GLOBAL);
launch_some_ops(stream);  // 任务被记录，不执行
aclmdlRICaptureEnd(stream, &model_ri);

// 3. 重放 N 次
for (int i = 0; i < N; i++) {
    aclmdlRIExecuteAsync(model_ri, stream);
    aclrtSynchronizeStream(stream);
}

// 4. 销毁
aclmdlRIDestroy(model_ri);
```

**详细生命周期（约束、限制、跨流）见 §2.2-2.3。**

### 2.2 准备：capture 之前

两件事：

1. **派发 HCCL watchdog 排空**——`ProcessGroupHCCL` 后台 watchdog 线程会调 `aclrtEventQuery` 检查 collective 完成情况。capture 期间若它调 query，会把"事件查询"也写入捕获上下文。`NPUGraph::capture_begin` 入口的 spin-wait（`raw/torch_npu/csrc/core/npu/NPUGraph.cpp:289-298`）会等到 watchdog 把 pending queries 全部 drain 完才进入 capture。
2. **路由 allocator 到私有池**——capture 期间分配的 tensor 生命周期绑到 `model_ri_` 上，销毁时连同 mempool 一起释放。

### 2.3 捕获中：3 条硬约束

#### 约束 1：必须指定一个"主流"

`aclmdlRICaptureBegin` 和 `aclmdlRICaptureEnd` 必须用**同一个 stream**——这是"主流"（source stream）。

#### 约束 2：跨流捕获必须"加入后回到主流"

要把其他 stream 上的任务也加入 capture，必须用 event/notify 引入，并且**最终必须通过 event/notify 回到主流**。否则 capture_end 时校验报错。

![跨流捕获基本流程（主流 → Stream2/3 → 必须返回主流）](./aclgraph-cross-stream-capture.png)

> 该流程图说明：在主流上调用 `Begin`，在 Stream2/3 上 Record Event 接入，在主流上 Wait Event 把任务拉回主流，最后在主流上调用 `End`。返回主流之后、结束捕获之前，**不能再在 Stream2/3 上下发任务**——否则会因"有未被关联的 task"触发报错。

#### 约束 3：捕获期间 7 条限制

| 类别 | 限制 |
| ------ | ------ |
| 同步查询禁止 | 对 Stream/Event/Device/Context 的查询或同步在捕获期间非法 |
| 内存函数受限 | GLOBAL 模式下 `aclrtMemset`、`aclrtMemcpy`、`aclrtMemcpy2d` 非法；可临时切到 RELAXED 模式绕过 |
| 配置类任务风险 | Profiling/Dump/溢出检测等配置类任务可能不生效或报错 |
| Host 内存申请 | 异步 memcpy 涉及 Host 内存时必须用 `aclrtMallocHost` 申请锁页内存 |
| 默认 Stream 禁止 | 捕获期间对默认 Stream 的操作非法 |
| 资源生命周期 | 任务被捕获后，资源必须保持有效直至 `aclmdlRIDestroy` 后 |
| 模式切换 | GLOBAL 模式下可调 `aclmdlRICaptureThreadExchangeMode` 临时降级 |

#### 同步原语的选择

捕获期需要在 stream 之间建立依赖时，根据语义选原语：

| 场景 | 选 notify | 选 event |
| ------ | ---------- | ---------- |
| 跨 Device 同步 | 推荐 | 也可以，但 notify 设计上更轻量 |
| 同一 Device 多 stream 同步 | 等价于 event | 等价于 notify |
| 需要一对多通知 | 不支持 | 支持 |
| 需要时间戳 | 不支持 | 支持 |
| Wait 后状态 | **自动重置**（一次性） | **不自动重置**（可重用） |

> 设计含义：notify 的"一次性自动重置"特性正好匹配 HCCL 内部"通知从 stream → 等从 stream → 通知依赖方"的有状态机；event 的"多对多可重用"则适合业务/通信语义切换点。

### 2.4 capture 之后：replay 与销毁

`capture_end` 内部完成 `aclmdlRIBuildModel`（即将 DAG 实例化为可执行图对象）。之后任意 stream 上调 `aclmdlRIExecuteAsync(model_ri, stream)` 即可整体重放——CPU 端真正开销只剩一次 syscall，与算子数量无关。

**销毁顺序约束**（与 `ProcessGroupHCCL` 配合时）：

1. `NPUGraph::reset()` 释放 ACL mempool
2. `destroy_process_group()` 走 HCCL watchdog join
3. `HcclCommDestroy` 销毁通信域

颠倒顺序会因 HCCL 端 work 元数据指向已释放 buffer 导致 use-after-free。

## 3. 任务的更新

任务已被捕获、暂存到 `aclmdlRI` 后，若需要更新任务本身或参数信息，CANN 9.0.0 提供两种方式。

### 3.1 原地更新（`AclmdlRICaptureTaskGrpBegin/End` + `AclmdlRICaptureTaskUpdateBegin/End`）

适用场景：**少量任务需要更新**（如 varlen attention 每次 forward 的 seq_len 变化）。

![原地更新任务流程](./aclgraph-inplace-task-update.png)

### 3.2 重新捕获（再产出一份新的 `aclmdlRI`）

适用场景：**大量任务需要更新**（如一个模型有多种不同 Shape 的 input）。

![重新捕获任务流程](./aclgraph-recapture-tasks.png)

### 3.3 选型原则

| 维度 | 原地更新 | 重新捕获 |
| ------ | --------- | ---------- |
| 任务数 | 少量 | 大量 |
| 接口复杂度 | 较复杂（需任务组/更新组） | 简单（重新调 Begin/End） |
| 硬件资源 | 复用同一 `aclmdlRI` | 每种 Shape 维护一份 `aclmdlRI` |
| 主要风险 | 任务组边界不当时机错误 | `aclmdlRI` 数量超出硬件资源限制 |
| 典型场景 | varlen attention、动态 batch | 多 Shape 模型训练 |

并发执行场景是原地更新的**特例**：当需要"先更新任务再执行 capture 模型"时，引入 Update stream + Event Wait 顺序保证，详见 `page_0032` 第 3 张流程图。

![并发执行场景任务更新流程](./aclgraph-concurrent-task-update.png)

## 4. 已知失败模式

按"用户感知到的影响"分类，每类给出触发条件与规避。

### 4.1 启动期失败

| 失败模式 | 触发条件 | 规避 |
| --------- | --------- | ------ |
| `TASK_QUEUE_ENABLE=2` 报错 | 环境变量与 ACL Graph 互斥 | 设为 `0` 或 `1` |
| pin_memory_expandable_segments 报错 | `NPUExpandableHostAllocator` 与图私有池冲突 | 改回 `NPUCachingAllocator` |
| 旧的 CANN 版本不识别 通信kernel下发stream | 通信kernel下发stream 不进入 `model_ri_` | 升级 CANN 到 8.5+ |

### 4.2 捕获期失败

| 失败模式 | 触发条件 | 规避 |
| --------- | --------- | ------ |
| `aclrtEventQuery` 污染 DAG | watchdog / 用户代码在 capture 期间调 query | 依赖 `NPUGraph::capture_begin` 的 spin-wait 排空 |
| `aclrtMemcpy` 在 GLOBAL 模式被拒 | 业务有同步内存函数 | 调 `aclmdlRICaptureThreadExchangeMode` 降级到 RELAXED |
| 跨流任务不返回主流 | 跨流捕获未在主流上 `End` | 严格按 §2.2 约束 2 设计捕获拓扑 |
| 默认 Stream 操作 | `with torch.npu.stream(s_default)` 嵌套在 capture 期间 | 显式切到非默认 stream |

### 4.3 释放期失败

| 失败模式 | 触发条件 | 规避 |
| --------- | --------- | ------ |
| `destroy_process_group` 挂起 | 销毁顺序颠倒（HCCL 通信域先于 `aclmdlRI`） | 严格按 §2.3 三步顺序 |
| UB overflow | graph 一次性驻留所有 intermediate tensor 超出 NPU UB 大小 | 监控 `peak_mempool_bytes`；必要时 graph partition + fallback（参见 issue #102） |
| 显存超限 | 同 `aclmdlRI` 数量过多（重新捕获方式二） | 监控 model 数量；切到原地更新 |

## 5. 进阶：多 stream 拓扑

![[Pasted image multi-streams-inAclgraph.png]]

### 5.1 HCCL 内部的多 stream 拆分

ACL runtime 不感知通信语义——它只接收 stream 上的任务。HCCL 作为 ACL 之上的"通信层"，按"控制面/数据面分离"和"并行流水"的硬件设计原则，把一次 collective 拆分到多条内部 stream。

| Stream | 角色 | 设备 | 设计目的 |
| ------ | ------ | ------ | --------- |
| **计算stream** `@pytorch` | 业务 matmul / bias / relu | NPU device | 与通信流并行，隐藏通信 latency |
| **通信主stream** `@pytorch` | `dist.all_gather(...)` 入口 | NPU device | 业务/通信语义切换点（user 可见 stream） |
| **通信kernel下发stream** `@HCCL_HOST` | HCCL AICPU kernel | **AICPU 协处理器** | 把"通信描述符"从 host 卸载到协处理器，不阻塞 host CPU |
| **通信执行stream** `@HCCL_DEVICE`（主） | 通信 task（Ring/Tree/HalvingDoubling kernel） | NPU device | 真正搬数据的设备 kernel |
| **通信从stream** `@HCCL_DEVICE` | 主从并行场景的另一段通信 task | NPU device | 大集合通信的"主从"分段并行 |

### 5.2 `model_ri_` 实际只包含 3 层

通信执行stream / 通信从stream 的"通信 task 实际搬数据"是**数据面**——若把数据面也固化到 `model_ri_`，会让图对象体积过大且失去"每次 replay 重新选算法"的灵活性。

ACL Graph 在 AICPU 展开方式下采取的设计：

> `model_ri_` 实际只包含 计算stream、通信主stream、通信kernel下发stream（控制面）。通信执行stream / 通信从stream 的通信 task 在 AICPU kernel 执行时被**实时展开**——replay 时，ACL runtime 调 `AclmdlRIExecuteAsync(model_ri, stream)` 触发通信kernel下发stream 的 AICPU kernel，AICPU 再实时展开出 通信执行stream / 通信从stream 的通信 task。

带来的好处：

- 图对象体积大幅缩小（只 capture 控制流）
- 数据面算法可每次 replay 重新决定（Ring/Bruck 切换、拓扑变化适应）
- 跨 NPU 部署时，replay 阶段根据当前实际拓扑选最优算法

### 5.3 RUNTIME 行为标注

ACL runtime 与 HCCL 在捕获期有 4 个协同点：

| # | 行为 | 实现 |
| --- | ------ | ------ |
| 1 | 通信主stream 加入 `model_ri_` | RUNTIME 根据 event 关系自动纳入 |
| 2 | 通信kernel下发stream 加入 `model_ri_` | HCCL 主动拉入（通过 `currentStreamCaptureStatusMayInitCtx` 识别 capture 状态） |
| 3 | 通信执行stream / 通信从stream 不加入 | AICPU 端在 replay 时实时展开 |
| 4 | `capture_end` 移出所有 stream | 一次性从 `model_ri_` 卸载，不会残留 |

## 附录 A 关键 API 速查表

| API | 用途 | 关键参数 |
| ----- | ------ | --------- |
| `aclmdlRICaptureBegin` | 开始捕获 | `stream`, `mode` |
| `aclmdlRICaptureEnd` | 结束捕获 | `stream`, `&model_ri` |
| `aclmdlRIExecuteAsync` | 执行模型 | `model_ri`, `stream` |
| `aclmdlRIDestroy` | 销毁模型 | `model_ri` |
| `aclmdlRICaptureThreadExchangeMode` | 切换线程模式 | `&mode` |
| `aclmdlRICaptureTaskGrpBegin` | 任务组开始 | `stream` |
| `aclmdlRICaptureTaskGrpEnd` | 任务组结束 | `stream` |
| `aclmdlRICaptureTaskUpdateBegin` | 更新组开始 | `stream`, `handle` |
| `aclmdlRICaptureTaskUpdateEnd` | 更新组结束 | `stream` |
| `aclmdlRIDebugJsonPrint` | 导出图谱 JSON | `model_ri`, `path`, `mode` |
| `aclrtEventRecord` | 记录 event | `event`, `stream` |
| `aclrtStreamWaitEvent` | stream 等待 event | `stream`, `event` |
| `aclrtRecordNotify` | 记录 notify | `notify`, `stream` |
| `aclrtWaitAndResetNotify` | 等待并重置 notify | `notify`, `stream`, `timeout` |

## 附录 B torch_npu 源码对接

> 本附录面向内部开发同学，介绍 torch_npu 如何把 ACL Graph 包装成 PyTorch 高级 API。

### B.1 C++ 核心：`c10_npu::NPUGraph`

文件 `raw/torch_npu/csrc/core/npu/NPUGraph.cpp`。关键字段已在 [[Aclgraph设计.md]] §2.1 详述，这里只列出与本文档相关的关键行为：

- `mempool_id_`：私有内存池 id，对应 ACL 的 `aclmdlRICapture*` 期间的 mempool
- `model_ri_`：捕获产出的 `aclmdlRI` 句柄
- `capture_mode_`：`Global` / `ThreadLocal` / `Relaxed`
- `num_pending_event_queries_`：与 HCCL watchdog 的协调信号

`capture_begin` 内部调用链：`AclmdlRICaptureBegin` → spin-wait `num_pending_event_queries_` → `AclmdlRICaptureGetInfo` 拿 `model_ri_`。

`replay` 内部调用：`AclmdlRIExecuteAsync(model_ri_, stream)`。

### B.2 Python 端入口：`torch.npu.graph` / `torch.npu.NPUGraph`

文件 `raw/torch_npu/csrc/npu/Graph.cpp`（PyBind11 绑定）和 `raw/torch_npu/csrc/npu/Graph.h`（声明）。

```python
g = torch.npu.NPUGraph()                              # 创建
with torch.npu.graph(g):                              # 进入捕获
    out = model(static_input)                          # 业务代码
g.replay()                                             # 多次执行
```

### B.3 OpHandler 框架：算子级预处理

文件 `raw/torch_npu/npu/_npugraph_handlers/npugraph_handler.py`。当某算子需要把 `.default` 调用改写为 `.out` 版本以复用预分配 buffer 时，注册对应 `NpuGraphOpHandler` 子类。

`_fa3_graph_handler.py` 是典型实现：每次 replay 前 `update_args` 把变化的 `actual_seq_qlen` / `actual_seq_kvlen` 写回 dispatch record 的 `args[14]/[15]`，实现 varlen attention 的图捕获。

### B.4 集合通信对接：`ProcessGroupHCCL`

文件 `raw/torch_npu/csrc/distributed/ProcessGroupHCCL.cpp`。关键协同点：

- 头部直接 `#include "torch_npu/csrc/core/npu/NPUGraph.h"`（编译期绑定）
- `WorkHCCL::synchronize()` / `wait()` 内调 `c10d::unregister_work(...)`（仅当 `c10d::allow_inflight_collective_as_graph_input()` 开启）——让 in-flight collective 的 work 元数据不阻塞 capture 期的 input tensor 引用

`kWatchdogThreadSleepMillis = 1000`（HCCL 端 watchdog 轮询间隔），`NPUGraph::capture_begin` 内的 spin-wait（10ms 间隔）会等到此值耗尽。
