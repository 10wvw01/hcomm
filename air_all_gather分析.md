# `aiv_all_gather_##type` 核函数设计还原（hcomm 9.0.0）

> **分析对象**：`extern "C" __global__ __aicore__ void aiv_all_gather_##type(KERNEL_ARGS_DEF)`  
> **源码分支**：`9.0.0`  
> **源码快照**：`489a83f72b8abfb4beecf63c0ffb77ffd7f2d632`  
> **分析边界**：仅依据 `src/` 下生产代码重新阅读和还原；未使用 `test/` 下代码作为结论依据。  
> **文档目标**：说明该入口核函数如何选择实现，以及各实现如何完成数据搬运、跨卡可见性同步、分块流水和结束同步。

---

## 1. 核心结论

`aiv_all_gather_##type` 本身不是单一算法主体，而是一个 **AIV AllGather 设备核分发入口**。它根据：

- `isOpBase`：单算子模式或图模式；
- `aivRdmaStep`：是否处于 AIV-RDMA 路径；
- `len * sizeof(type)`：单 rank 输入数据量；
- `devType`：910B 或 910_93；

选择不同的实际实现。

从所有分支的生产源码看，其共同设计不是“每个 rank 沿环逐跳转发”，而是：

1. Host/执行器预先把每个 rank 的 CCL 输入、CCL 输出窗口地址传给核函数；
2. 这些窗口可以按 rank 索引访问；
3. 本 rank 先把输入发布到本地 CCL 可见窗口，或由图/RDMA 前序阶段保证数据已经就绪；
4. 每个 AIV block 负责一个目标 rank，或目标 rank 的一个数据分片；
5. block 等待目标数据就绪后，直接从目标 rank 的 CCL 窗口 **pull** 数据；
6. 使用 `GM -> UB -> GM` 的 `DataCopy` 流水写入本 rank 最终 `output` 对应槽位；
7. 通过位于 `GM_OUT[]`/部分 CCL 区域内的 32B flag、原子累加 flag、`tag` 和 ping-pong 偏移完成同步与代际隔离。

因此，单机 910B AIV AllGather 可以概括为：

> **基于全互联可寻址 CCL 窗口的 pull 型 AllGather；数据搬运由 AIV 核使用 MTE2/MTE3 经 UB 中转，控制同步由 GM flag 轮询、写标志和原子计数完成。**

---

## 2. 生产源码调用链

| 层次 | 关键文件 | 关键职责 |
|---|---|---|
| 算法选择 | `src/algorithm/impl/operator/all_gather_operator.cc` | 910B 下根据 AIV 配置、拓扑、数据量、工作流模式选择 AIV executor；OP_BASE 小数据阈值与核内 700 KiB 阈值一致 |
| 小包 block 配置 | `src/algorithm/impl/coll_executor/coll_all_gather/coll_all_gather_mesh_aiv_smallcount_executor.cc` | `CalNumBlocks` 在 910B OP_BASE 下设置 `numBlocks = rankSize` |
| 大包 block 配置 | `src/algorithm/impl/coll_executor/coll_all_gather/coll_all_gather_mesh_aiv_executor.cc` | `CalNumBlocks` 在 910B OP_BASE 下设置 `numBlocks = rankSize + 1` |
| Kernel 注册/下发 | `src/algorithm/impl/hccl_aiv.cc` | 将 AllGather 数据类型映射到 `aiv_all_gather_*`，组装 `AivKernelArgs`，用 `aclrtLaunchKernelWithHostArgs` 下发 `numBlocks` |
| Kernel 入口 | `src/algorithm/base/alg_aiv_template/aiv_communication.h` | 宏展开出各数据类型入口，并按模式、RDMA、数据量、设备类型分发 |
| 公共搬运与同步 | `src/algorithm/base/alg_aiv_template/aiv_communication_base.h` | 地址数组、UB queue、GM↔UB↔GM 拷贝、flag 地址计算、1→N/N→1 同步、计数器 |
| 基础同步原语 | `src/algorithm/base/alg_aiv_template/aiv_interface/sync_interface.h` | `SetSignalValue`、`WaitSignalValue`、原子加、MTE/Scalar 硬事件同步 |
| OP_BASE 小数据 | `aiv_all_gather_910b_smalldata.h` | 一次发布，其他 rank 等待后整片拉取 |
| OP_BASE 大数据 | `aiv_all_gather_910b_bigdata.h` | 双缓冲、分批发布进度、边生产边拉取、尾部汇聚 |
| 910B 图模式 | `aiv_all_gather_910b_graph.h` | 双向 ACK 后拉取，双向 DataSignal 后结束 |
| 910_93 图模式 | `aiv_all_gather_91093_smalldata.h` | 多 block 分片；小路径单向发布，大路径双阶段握手 |
| OP_BASE RDMA 汇聚 | `aiv_all_gather_910B_rdma.h` | 等待跨片数据就绪，按 server/rank 从 CCL 窗口组装最终输出 |
| 图模式 RDMA 汇聚 | `aiv_all_gather_910B_rdma_graph.h` | 两阶段全局 flag，读取前序阶段放入 `GM_OUT` 的跨 server 数据 |

---

## 3. 整体架构

```mermaid
flowchart TB
    subgraph Host["Host / HCCL 算法层"]
        SEL["AllGatherOperator\n选择 AIV executor"]
        ARG["组装 AivKernelArgs\nbuffersIn/out、rank、len、tag、numBlocks..."]
        LAUNCH["aclrtLaunchKernelWithHostArgs"]
        SEL --> ARG --> LAUNCH
    end

    subgraph AIV["AIV Kernel：aiv_all_gather_<type>"]
        DISP{"入口分发\nisOpBase / RDMA / size / devType"}
        IMPL["Small / Big / Graph /\n910_93 / RDMA 实现"]
        BASE["AivCommBase\n地址、UB queue、flag 原语"]
        DISP --> IMPL
        IMPL --> BASE
    end

    subgraph RankR["本 rank 设备内"]
        INPUT["用户 input"]
        UB["UB queue\nMTE2: GM→UB\nMTE3: UB→GM"]
        OUTPUT["用户 output\n按 source rank 排列"]
        FLAGR["本 rank GM_OUT\n同步 flag / 聚合计数"]
        INPUT --> UB --> OUTPUT
    end

    subgraph PeerWindows["跨 rank 可寻址 CCL 窗口"]
        P0["GM_IN[0] / GM_OUT[0]"]
        P1["GM_IN[1] / GM_OUT[1]"]
        PN["GM_IN[N-1] / GM_OUT[N-1]"]
    end

    LAUNCH --> DISP
    BASE --> UB
    BASE --> FLAGR
    P0 --> UB
    P1 --> UB
    PN --> UB
    FLAGR <--> P0
    FLAGR <--> P1
    FLAGR <--> PN
```

### 架构图讲解

1. **Host 层决定使用哪一类 AIV executor**，并把所有 rank 的 CCL 窗口地址、当前 rank、数据长度、tag、block 数等作为核参数下发。
2. Kernel 入口只做分发，真正算法位于各 `aiv_all_gather_*` 模板中。
3. `GM_IN[i]` 和 `GM_OUT[i]` 是按 rank 建立的地址表。AIV block 可以用目标 rank 作为索引访问对应 CCL 窗口。
4. `CpGM2GM` 名字看似 GM 直拷，源码实现实际是 **GM→UB→GM**：
   - 输入侧 `DataCopyGM2UB` 使用 MTE2；
   - 输出侧 `DataCopyUB2GM` 使用 MTE3；
   - UB queue 提供单缓冲或双缓冲流水。
5. 数据面和控制面共用设备可访问的 GM：
   - 大块数据放在 CCL 数据窗口；
   - 同步状态放在 `GM_OUT` 的专用 flag 区，或特定 RDMA 图路径的 CCL 内嵌 flag 位置。
6. 每个本地 block 通常对应一个目标 rank；A3 路径进一步把一个目标 rank 的数据拆给多个 block。

---

## 4. Kernel 入口分发流程

```mermaid
flowchart TD
    START["aiv_all_gather_<type>(KERNEL_ARGS_DEF)"] --> OPBASE{"isOpBase?"}

    OPBASE -- "是" --> RDMA1{"aivRdmaStep >= 0?"}
    RDMA1 -- "是" --> R1["aiv_all_gather_910b_rdma"]
    RDMA1 -- "否" --> SIZE{"len*sizeof(T) > 700 KiB?"}
    SIZE -- "是" --> BIG["aiv_all_gather_910b_bigdata"]
    SIZE -- "否" --> SMALL["aiv_all_gather_910b_smalldata"]

    OPBASE -- "否" --> RDMA2{"aivRdmaStep >= 0?"}
    RDMA2 -- "是" --> R2["aiv_all_gather_910b_rdma_graph"]
    RDMA2 -- "否" --> DEV{"devType == 910B?"}
    DEV -- "是" --> GRAPH["aiv_all_gather_910b_bigdata_graph"]
    DEV -- "否" --> A3["aiv_all_gather_91093_smalldata\n内部再以 760 KiB 分流"]
```

### 流程图讲解

- **OP_BASE + 非 RDMA** 才按 700 KiB 分成 910B 小数据和大数据实现。
- **图模式 910B** 不按 700 KiB 再拆，统一进入 `bigdata_graph` 实现。
- **910_93 图模式** 进入同一个入口后，在实现内部以 760 KiB 再选择 `ProcessSmall` 或 `ProcessBig`。
- `aivRdmaStep >= 0` 表示当前调用属于 AIV-RDMA 编排路径；AllGather 核内此处主要负责等待前序数据可见并组装最终输出。
- 支持的数据类型由 `AIV_COPY_DATA_TYPE_DEF` 展开，包括 FP16、FP32、BF16、有符号/无符号 8/16/32 位整数。

---

## 5. 参数与数据布局

### 5.1 关键参数

`KERNEL_ARGS_DEF` 中与 AllGather 直接相关的参数如下：

| 参数 | 含义 |
|---|---|
| `buffIn0...buffIn15` | 各 rank 的 CCL input 窗口，初始化为 `GM_IN[]` |
| `buffOut0...buffOut15` | 各 rank 的 CCL output/控制窗口，初始化为 `GM_OUT[]` |
| `input` | 本 rank 用户输入 |
| `output` | 本 rank 用户输出 |
| `rank / rankSize` | 当前 rank 和通信域 rank 数 |
| `len` | 每个 rank 输入元素个数 |
| `tag` | 本次调用代际号，也是绝大多数 flag 的期望值 |
| `numBlocks` | **当前一张 NPU 上**实际启动的 AIV block 数，不是整个通信域所有卡的 block 总数 |
| `isOpBase` | 单算子模式或图模式 |
| `bufferSize` | 大数据 OP_BASE 每轮可用 CCL 缓冲容量 |
| `aivRdmaStep` | RDMA 编排步骤；非负表示走 RDMA 分支 |
| `serverNum` | RDMA 汇聚时 server 数 |
| `devType` | 910B / 910_93 分流 |
| counter 参数 | 可选的核开始/结束计数，用于 profiling/观测 |

### 5.2 输出布局

所有实现最终遵循 AllGather 语义：

```text
output =
[ rank 0 的 len 个元素 ]
[ rank 1 的 len 个元素 ]
...
[ rank (rankSize-1) 的 len 个元素 ]
```

一般写地址为：

```cpp
outputGM + targetRank * len + sliceOffset
```

RDMA 多 server 路径扩展为：

```text
output[(serverIndex * localRankSize + localRankIndex) * len]
```

### 5.3 CCL 数据区与控制区

- `GM_IN[targetRank]`：通常作为目标 rank 可被其他 rank 读取的数据发布窗口。
- `GM_OUT[targetRank]`：多数非 RDMA 路径把同步 flag 放在该窗口的保留区域。
- 小数据 OP_BASE 使用 `tag` 奇偶选择 0 或 16 MiB 数据偏移，形成 ping-pong 数据区。
- flag 槽通常按 32B 对齐；原子聚合槽按 512B 间隔，减少不同同步角色之间的地址冲突并满足原子/缓存行为约束。

---

## 6. 底层数据搬运机制

### 6.1 `CpGM2GM` 不是直接 GM 指令

公共实现的核心逻辑可抽象为：

```cpp
while (count > 0) {
    curCount = min(count, maxCountPerLoop);

    LocalTensor<T> ub = inOutQue.AllocTensor<T>();
    DataCopyGM2UB(ub, inputGM + offset, curCount);   // MTE2
    inOutQue.EnQue(ub);

    LocalTensor<T> ready = inOutQue.DeQue<T>();
    DataCopyUB2GM(outputGM + offset, ready, curCount); // MTE3
    inOutQue.FreeTensor(ready);

    offset += curCount;
    count  -= curCount;
}
```

因此数据路径为：

```text
源 GM（可以是本地用户内存或对端 CCL GM）
    └─ MTE2 / DataCopy ─> UB LocalTensor
                            └─ MTE3 / DataCopy ─> 目的 GM
```

### 6.2 对齐处理

- 字节数为 32B 整数倍：直接 `DataCopy`。
- 非 32B 对齐：
  - GM→UB 使用带填充参数的 `DataCopyPad`；
  - UB→GM 使用扩展参数的 `DataCopyPad`；
  - 从而避免尾块越界并保持 DMA 接口的对齐要求。

### 6.3 单缓冲与双缓冲

| 模式 | UB 配置 | 单批最大数据量 | 用途 |
|---|---:|---:|---|
| 单缓冲 | 1 × `UB_MAX_DATA_SIZE` | 190 KiB | 小数据、普通图路径 |
| 双缓冲 | 2 × `UB_DB_DATA_BATCH_SIZE` | 95 KiB/批 | 大数据流式发布与拉取 |

大数据实现通过 queue 的 Alloc/EnQue/DeQue/Free 模型，让后续批次的 MTE2 读取与前一批次的 MTE3 写出具备流水重叠条件。

### 6.4 搬运引擎结论

从该分支源码可直接确认：

- AllGather 的本地/跨卡可寻址 GM 数据搬运调用的是 AscendC `DataCopy`/`DataCopyPad`；
- 代码通过 `HardEvent::MTE2_S`、`HardEvent::S_MTE3` 和 `PIPE_MTE3` 明确区分 MTE2/MTE3 时序；
- 未在这些 AllGather 实现中看到 SDMA API 调用；
- 因而在源码可见层面，数据搬运引擎是 **AIV 的 MTE2 + MTE3，经 UB 中转**。

对于 HCCS/PCIe/RDMA 链路内部更低层的硬件事务实现，当前核模板没有进一步展开，本文不把编译器或硬件内部行为推断为源码事实。

---

## 7. 同步机制

### 7.1 基础 flag 操作

| 原语 | 源码动作 | 语义 |
|---|---|---|
| `SetSignalValue` | Scalar 写 UB flag；`S_MTE3`；UB→GM `DataCopy` | 发布一个精确 tag |
| `WaitSignalValue` | 循环 GM→UB `DataCopy`；`MTE2_S`；比较首元素 | 等待 flag 等于期望 tag |
| `AddSignalValue` | UB 填值；开启 `SetAtomicAdd<int32_t>`；写 GM | 多个 block/rank 向同一完成计数聚合 |
| `Record / Wait` | 按发送 rank、通知类型计算 flag 地址 | 点对点双边握手 |
| `Record1vN / WaitNv1` | 一个发布者设置共享 flag，多个消费者轮询 | 1→N 数据就绪广播 |
| `RecordNv1 / Wait1vN` | 多个消费者原子累加，发布者等待总和 | N→1 完成汇聚 |
| `CountRecord / CountWait` | flag 值编码 `tag + 已准备批次数` | 大数据生产进度发布 |

### 7.2 内存顺序

同步正确性依赖以下“先数据、后 flag；先看到 flag、后读数据”的顺序：

```text
生产者：
MTE3 完成数据写入
  -> S_MTE3 / PIPE_ALL 屏障
  -> 写 GM flag

消费者：
轮询读取 GM flag
  -> MTE2_S 确认 flag 已到 Scalar
  -> 读取目标 GM 数据
```

这相当于设备侧的 release/acquire 协议：

- 发布 flag 前，确保对应数据的 MTE3 已完成；
- 消费者确认 flag 后，才发起目标数据的 MTE2；
- 结束阶段再通过双边握手或原子汇聚，保证生产者不会在消费者尚未完成时复用缓冲区。

### 7.3 `tag` 与 ping-pong

- `tag` 是同步代际号，避免本次调用误识别上一次残留 flag。
- 小数据 OP_BASE 同时用 `tag % 2` 在两个相隔 16 MiB 的数据区之间切换。
- 大数据路径将外层 tag 左移 15 位，并按每轮批次数增加，给同一次大消息的多轮 CCL 缓冲复用分配不重叠的进度空间。
- 首次 `tag == 1` 时，`AivCommBase::Init` 执行 `ClearSyncBuf()`：
  1. rank 间 barrier；
  2. 清空本 rank flag 区；
  3. 再次 rank 间 barrier；
  4. block 间同步；
  从而建立干净的初始状态。

---

## 8. OP_BASE 小数据路径

对应：`aiv_all_gather_910b_smalldata<T>`，阈值不超过 700 KiB。

### 8.1 核心流程

- `blockIdx == rank` 的本地发布 block：
  1. 用户 `input` → 本 rank `GM_IN[rank] + pingpongOffset`；
  2. `PIPE_ALL`；
  3. `Record1vN(DataSignal)` 发布数据就绪；
  4. 本 rank CCL 数据 → 自己的 `output[rank]`。
- `blockIdx != rank` 的拉取 block：
  1. 等待 `GM_IN[blockIdx]` 对应 rank 的 `DataSignal`；
  2. `PIPE_ALL`；
  3. 对端 CCL 数据 → `output[blockIdx]`。

### 8.2 时序图

```mermaid
sequenceDiagram
    participant PR as Rank r 发布 block
    participant CR as Rank r 的 CCL IN
    participant F as Rank r 的就绪 flag
    participant CP as Rank p 上负责 r 的 block
    participant OP as Rank p output[r]

    PR->>CR: CpGM2GM(input, CCL_IN_r)
    Note over PR,CR: GM→UB(MTE2)→GM(MTE3)
    PR->>PR: PIPE_ALL
    PR->>F: Record1vN(tag, DataSignal)
    PR->>PR: 拷贝本 rank 槽位

    loop 直到 flag == tag
        CP->>F: WaitNv1 / GM→UB 轮询
    end
    CP->>CP: PIPE_ALL
    CP->>CR: CpGM2GM(CCL_IN_r, output[r])
    CR-->>OP: 拉取整片数据
```

### 时序图讲解

- 发布者只需把数据写入自己的共享 CCL 窗口一次。
- 所有其他 rank 独立轮询该发布者的共享就绪 flag。
- 一旦可见，每个消费者直接拉取，不需要发布者逐个发送。
- 该路径没有显式尾部 N→1 ACK；它依靠调用代际和双数据区 ping-pong 避免紧邻调用覆盖同一数据区。是否能够安全复用还依赖上层对 kernel 完成和下一次调用的顺序约束。

### 8.3 小包启动多少个 block

执行器 `CollAllGatherMeshAivSmallCountExecutor::CalNumBlocks` 在 910B OP_BASE 下设置：

```cpp
numBlocks = rankSize;
```

因此，设通信域大小为 `N = rankSize`：

- **每张 NPU 启动 N 个 block**；
- 单机 8 rank 时，**每张卡启动 8 个 block**；
- 8 张卡各自启动一次 kernel，所以全机同时存在 8 × 8 = 64 个 block 实例，但核参数中的 `numBlocks` 仍然是每卡的 8，而不是 64。

每个 block 的含义是“负责一个 source rank 的完整数据片”：

| 当前卡上的 block | `target/source rank` | 职责 |
|---|---:|---|
| `blockIdx = i, i != rank` | rank i | 等待 rank i 发布数据，然后把 `GM_IN[i]` 整片拉到本卡 `output[i]` |
| `blockIdx = rank` | 本 rank | 把本卡 input 发布到 `GM_IN[rank]`，通知其他卡，同时完成本地 `output[rank]` |

这里的 block 没有继续把一个 source rank 的消息拆成多个空间分片；单个 block 内部会按 UB 容量循环多次 `DataCopy`，但逻辑归属仍然是同一个 source rank。

---

## 9. OP_BASE 大数据路径

对应：`aiv_all_gather_910b_bigdata<T>`。

### 9.1 为什么不能一次发布后再整片拉取

大消息若先全部写入 CCL，再通知所有消费者，会形成：

- 发布阶段和拉取阶段串行；
- CCL 缓冲容量限制；
- 首批数据已经可用，但消费者仍空等；
- 大块数据在多个 rank 同时拉取时突发带宽压力大。

大数据路径因此采用 **生产进度 flag + 双缓冲分批拉取**。

### 9.2 生产者

`CpGM2GMWithFlagWrap`：

1. 以 95 KiB 为一个 UB 批次；
2. input → UB → 本 rank CCL；
3. 每完成 8 批，或到达尾批：
   - `MTE3_S`；
   - 发布 `tag + preparedBatchCount`；
4. 消费者可以只拉取新增的批次，无需等整片完成。

### 9.3 消费者

`MemcpyWithFlagWrap`：

1. `CountWait(targetRank, targetRank)` 读取目标 rank 的进度；
2. `preparedBatchCount = flag - tag`；
3. 若进度领先于本地 `processedBatchCount`，只拷贝差值范围；
4. 循环直到整片完成；
5. 与目标 rank 做 `DataSignal` 双向握手；
6. `RecordNv1(tag, localRank)` 向本地发布 block 的完成计数原子加 `tag`。

### 9.4 尾部完成

本地发布 block 等待：

```cpp
Wait1vN((rankSize - 1) * tag, intraRank, true);
```

只有本 rank 上负责所有远端目标的消费者 block 都完成并累加后，发布 block 才退出并清零聚合 flag。

### 9.5 大数据时序图

```mermaid
sequenceDiagram
    participant P as 本 rank 发布 block
    participant CCL as 本 rank CCL_IN
    participant PF as 批次进度 flag
    participant R as 对端拉取 block
    participant OUT as 对端 output[本 rank]
    participant DONE as 本地完成聚合 flag

    loop 每个 95 KiB 批次
        P->>CCL: input 批次 GM→UB→GM
        alt 每 8 批或尾批
            P->>P: MTE3_S
            P->>PF: 写 tag + preparedBatchCount
        end

        loop 对端轮询
            R->>PF: CountWait()
        end
        R->>CCL: 拉取新准备的批次
        CCL-->>OUT: 写入对应范围
    end

    R->>R: 与目标 rank 双向 DataSignal
    R->>DONE: RecordNv1(tag)，原子累加
    P->>DONE: Wait1vN((N-1)*tag)
    DONE-->>P: 所有本地远端拉取任务完成
```

### 时序图讲解

- 生产和消费按批次重叠，不必等整个消息写完。
- flag 值既包含调用代际 `tag`，又包含已发布批次数。
- `MTE3_S` 保证“进度先不超过真实落盘数据”。
- 双向 `DataSignal` 保证一对 rank 对彼此的数据读取都已结束。
- N→1 原子完成计数保证本 rank 的共享 CCL 数据不会在本地所有远端任务未完成时结束生命周期。

### 9.6 大包启动多少个 block

执行器 `CollAllGatherMeshAivExecutor::CalNumBlocks` 在 910B OP_BASE 下明确执行：

```cpp
numBlocks = rankSize;
numBlocks += 1;
```

因此，设 `N = rankSize`：

- **每张 NPU 启动 N + 1 个 block**；
- 单机 8 rank 时，**每张卡启动 9 个 block**；
- 全机 8 张卡合计是 8 × 9 = 72 个 block 实例。

大包中的 block 分工如下：

| block 范围 | 数量 | 职责 |
|---|---:|---|
| `blockIdx = 0 ... N-1` | N 个 | 每个 block 与一个 `targetRank = blockIdx` 对应 |
| 其中 `blockIdx == rank` | 1 个 | 本 rank 的发布/生产 block：把 input 分批写到本地 CCL，发布进度，并等待本卡其余远端拉取 block 全部完成 |
| 其中 `blockIdx != rank` | N-1 个 | 远端拉取 block：持续读取目标 rank 的进度，把新增批次拉到 `output[targetRank]`，最后做握手和完成计数 |
| `blockIdx = N` | 1 个 | 额外的本地拷贝 block：专门执行 `input → output[rank]` |

这一个额外 block 是大包和小包 block 设计的关键差异：

- 小包中，`blockIdx == rank` 同时承担“发布本地数据”和“写本地 output 槽位”；
- 大包中，发布 block 要持续执行分批发布、进度更新和结束等待；
- 因此 executor 多启动一个 block，把本地 `input → output[rank]` 独立出来，使本地拷贝可以与远端通信及本地 CCL 发布并行。

`ProcessProxy` 也与此配置对应：

```cpp
if (numBlocks_ == rankSize_) {
    ProcessSingleRanksizeCore(...);
} else {
    Process(...);
}
```

910B OP_BASE 大包实际传入 `rankSize + 1`，所以进入 `Process`。在 `Process` 中只有 `blockIdx >= rankSize` 才执行本地拷贝；由于 executor 精确只增加 1，因此实际只有 `blockIdx == rankSize` 这一个额外 block，不存在多个额外 block 重复写本地槽位的问题。

### 9.7 8 rank 下的直观映射

以当前卡为 rank 3 为例。

#### 小包：8 个 block

```text
block 0  拉 rank 0 → output[0]
block 1  拉 rank 1 → output[1]
block 2  拉 rank 2 → output[2]
block 3  发布本卡 input 到 CCL，并写 output[3]
block 4  拉 rank 4 → output[4]
block 5  拉 rank 5 → output[5]
block 6  拉 rank 6 → output[6]
block 7  拉 rank 7 → output[7]
```

#### 大包：9 个 block

```text
block 0  流式拉 rank 0 → output[0]
block 1  流式拉 rank 1 → output[1]
block 2  流式拉 rank 2 → output[2]
block 3  分批发布本卡 input 到 CCL，并等待完成聚合
block 4  流式拉 rank 4 → output[4]
block 5  流式拉 rank 5 → output[5]
block 6  流式拉 rank 6 → output[6]
block 7  流式拉 rank 7 → output[7]
block 8  本卡 input → output[3]
```

### 9.8 block 与“数据批次”的区别

不要把 block 数和 95 KiB/190 KiB 的搬运批次混为一谈：

- **block** 是 kernel 启动时分配的并行执行实例，主要按 source/target rank 分工；
- **批次** 是一个 block 内部因为 UB 容量有限而进行的循环搬运粒度；
- 小包每个 source rank 仍由一个 block 负责，但 `CpGM2GM` 可能按最多 190 KiB 多轮搬运；
- 大包每个 source rank 仍主要由一个 block 负责，但使用 95 KiB 双缓冲批次，并每 8 批约 760 KiB 发布一次进度。

---

## 10. 910B 图模式路径

对应：`aiv_all_gather_910b_bigdata_graph<T>`。

图模式假定数据准备与 kernel 调度由图编排保证，核内直接以 `GM_IN[targetRank]` 为目标数据源。

每个 `blockIdx` 对应一个 `targetRank`：

- 自身目标：`input` → `output[rank]`；
- 远端目标：
  1. `Record(ACK)`；
  2. `Wait(ACK)`；
  3. 拉取 `GM_IN[targetRank]` → `output[targetRank]`；
  4. `Record(DataSignal)`；
  5. `Wait(DataSignal)`。

910B 非 OP_BASE 图模式的 executor 不增加额外 block，通常使用 `rankSize` 个 block：本 rank 对应 block 直接完成本地 output，其他 block 分别负责一个远端 source rank。

```mermaid
sequenceDiagram
    participant A as Rank A / target B block
    participant B as Rank B / target A block
    participant BA as B 的 CCL_IN
    participant OA as A output[B]

    A->>B: Record ACK(tag)
    B->>A: Record ACK(tag)
    A->>A: Wait ACK(tag)
    B->>B: Wait ACK(tag)

    A->>BA: pull B 数据
    BA-->>OA: GM→UB→GM

    A->>B: Record DataSignal(tag)
    B->>A: Record DataSignal(tag)
    A->>A: Wait DataSignal(tag)
    B->>B: Wait DataSignal(tag)
```

### 时序图讲解

- 首轮 ACK 是双边“双方都已进入、数据源可读”的 rendezvous。
- 中间阶段每一侧拉取对方数据。
- 尾轮 DataSignal 是双边“双方都已完成读取”的 rendezvous。
- 相比 OP_BASE 小数据路径，它用完整的前后双向握手换取图模式下更明确的生命周期边界。

---

## 11. 910_93 路径

对应：`aiv_all_gather_91093_smalldata<T>`，名称虽为 `smalldata`，内部仍按 760 KiB 分两条路径。

### 11.1 多 block 分片

```cpp
blockNumPerGroup = numBlocks / rankSize;
blockIdxInGroup  = blockIdx % blockNumPerGroup;
dstRank          = blockIdx / blockNumPerGroup;
```

因此一个目标 rank 可由多个 block 并行搬运。每个 block：

1. 按 32B 对齐计算 `avgLengthPerSlice`；
2. 得到自己的 `blockOffset` 和实际 `count`；
3. 只处理该分片。

在 910_93 非 OP_BASE 模式下，executor 优先选择：

```text
numBlocks = rankSize × 4
```

若该值超过 `MAX_NUM_BLOCKS = 48`，则改为：

```text
numBlocks = rankSize × 3
```

如果可用 AIV 核数量更少，还会向下调整为不超过可用核数的最大 `rankSize` 整数倍。以 8 rank 为例，优先启动 32 个 block，即每个目标 rank 对应 4 个分片 block。

### 11.2 不超过 760 KiB

- owner block：本地 input 分片 → 本 rank CCL 分片；
- `S_MTE3` 后写入对应 block 的 tag flag；
- 远端 block 轮询该 flag，随后拉取相同分片；
- owner 同时把本地分片写入自己的 output。

这是“每分片单向发布”的并行版本。

### 11.3 大于 760 KiB

对每个远端目标采用两阶段双边 flag：

1. 双方写/等第一组 flag；
2. 拉取目标 CCL 分片；
3. 双方写/等第二组 flag。

这与 910B 图模式的前后 rendezvous 思路一致，但粒度细化到每个目标 rank 的每个 block 分片。

---

## 12. AIV-RDMA 分支的职责边界

### 12.1 OP_BASE RDMA

`aiv_all_gather_910b_rdma<T>` 的核内动作是：

1. 只让 `blockIdx < rankSize` 的 block 工作；
2. 本 rank 对应 block 发布“该本地 rank 片已经可以跨片读取”；
3. 其他 block 等待各自目标 rank 就绪；
4. 对每个 `serverIndex`：
   - 从 `GM_IN[blockIdx] + serverIndex * len` 读取；
   - 写入 `output[(serverIndex * rankSize + blockIdx) * len]`；
5. 所有拉取完成后做 N→1 尾同步。

### 12.2 图模式 RDMA

`aiv_all_gather_910b_rdma_graph<T>`：

1. block 0 在本 rank CCL 区写第一阶段 tag；
2. 所有 block 等待各目标 rank 第一阶段 tag；
3. 从目标 `GM_OUT` 的跨 server 布局拉取数据到最终 output；
4. block 0 写第二阶段 tag；
5. 所有 block 等待各目标 rank 第二阶段 tag。

### 12.3 “RDMA”不等于本核直接发 WQE

`AivCommBase` 中确实存在 `AIVRDMAPostSend`，包含 WQE、SGE、doorbell 的设备侧构造逻辑；但是上述 AllGather RDMA 两个实现均未调用它。

因此根据当前核源码能确认的是：

- 此 AllGather kernel 负责 **RDMA 前序数据到达后的可见性同步和最终本地汇聚**；
- 跨 server 的 RDMA 写入由 executor/其他步骤完成，或由同一编排的其他 kernel 阶段完成；
- 不能把 `aiv_all_gather_910b_rdma` 本身描述成“逐包构造并提交 RDMA WQE”的 kernel。

---

## 13. 通用执行流程图

```mermaid
flowchart TD
    A["Kernel 启动"] --> B["AivCommBase::Init\n建立 GM_IN/GM_OUT 地址表\n初始化 UB queue 和 flag tensor"]
    B --> C{"tag == 1?"}
    C -- "是" --> D["Barrier → 清 flag → Barrier → block sync"]
    C -- "否" --> E["继续"]
    D --> E
    E --> F["可选 HeadCounter"]
    F --> G["入口选择实际 AllGather 实现"]

    G --> H{"数据源是否已由前序阶段就绪?"}
    H -- "否，OP_BASE 发布路径" --> I["input → 本地 CCL\nMTE2 + MTE3"]
    I --> J["屏障后发布就绪/进度 flag"]
    H -- "是，Graph/RDMA 汇聚路径" --> K["等待前序就绪 flag"]
    J --> L["每个 block 确定 targetRank / slice"]
    K --> L

    L --> M["等待目标数据可见"]
    M --> N["目标 CCL → UB → output[target]\nMTE2 + MTE3"]
    N --> O{"是否大数据仍有新批次?"}
    O -- "是" --> M
    O -- "否" --> P["点对点尾握手或 N→1 完成汇聚"]
    P --> Q["可选 TailCounter"]
    Q --> R["Kernel 结束"]
```

### 流程图讲解

- 初始化阶段不仅设置地址，还建立 UB queue、同步 tensor 和可选双缓冲。
- OP_BASE 路径通常先由本核把用户 input 发布到 CCL；图/RDMA 路径可能直接消费前序阶段准备好的 CCL 数据。
- 所有路径最终都把工作映射为“目标 rank/分片”，然后等待、拉取、写最终槽位。
- 小数据只进行一次数据就绪检查；大数据在“检查进度—拉取新增批次”之间循环。
- 尾同步的强度因路径而异：
  - 小 OP_BASE：主要依赖 ping-pong 和上层 kernel 顺序；
  - 大 OP_BASE：双向完成 + N→1 聚合；
  - 图路径：前后双向 rendezvous；
  - RDMA：前序就绪 + 汇聚完成 barrier。

---

## 14. 正确性不变量

### 14.1 槽位唯一性

每个 block 只写：

```text
output[targetRank * len + 本 block 分片范围]
```

不同 target rank 或不同 slice 的写区间不重叠，因此数据写入不需要原子操作。大包额外 block 仅写 `output[rank]`，而第一组 N 个 block 中的本 rank 发布 block不再写本地 output，因此也不存在写冲突。

### 14.2 数据先于就绪 flag

任何表示“数据可读”的 flag 必须在对应 MTE3 写入完成后发布。源码通过：

- `pipe_barrier(PIPE_ALL)`；
- `PipeBarrier<PIPE_ALL>`；
- `SyncFunc<HardEvent::MTE3_S>()`；

建立该顺序。

### 14.3 消费者先确认 flag 再读数据

`WaitSignalValue` 每次轮询都在 GM→UB 后执行 `MTE2_S`，Scalar 读取到期望 tag 后才进入数据拷贝。

### 14.4 缓冲复用必须晚于读取完成

- 大数据路径使用双边 DataSignal 和 N→1 聚合；
- 图模式使用尾部双边 DataSignal；
- RDMA 汇聚使用完成计数/第二阶段 tag；
- 小 OP_BASE 依赖 tag 奇偶 ping-pong 与上层串行调用边界。

### 14.5 调用代际隔离

同步判断不是简单等待非零，而是等待精确 `tag`，大数据进度则等待 `tag + batchCount`，避免把旧调用状态识别为当前状态。

---

## 15. 性能设计意图

### 15.1 Pull 而不是逐对端 push

发布者只写一次共享 CCL 数据，消费者并行读取：

- 减少发布者端串行循环；
- 每个目标 rank 的读取由独立 block 承担；
- 适合单机 HCCS/对称可寻址窗口的高并发读。

### 15.2 按 target rank 并行

rankSize 个 block 即可让所有来源并行；A3 进一步通过 `numBlocks/rankSize` 把单来源拆成多个数据分片，提高大消息并行度。

### 15.3 大数据额外本地拷贝 block

910B OP_BASE 大包使用 `rankSize + 1` 个 block。额外 block 将本地 output 拷贝从发布 block 中拆出，使以下三类工作具备并行条件：

1. 本地 input 分批发布到 CCL；
2. N-1 个远端 source rank 的流式拉取；
3. 本地 input 写入 `output[rank]`。

### 15.4 大数据的流式可见性

进度 flag 每 8 个 95 KiB 批次发布一次：

- 发布太频繁会增加 flag 写和轮询开销；
- 发布太稀疏会降低生产/消费重叠；
- 当前选择相当于约每 760 KiB 发布一次进度，尾批强制发布。

### 15.5 双缓冲

双缓冲允许：

- 一个 UB buffer 执行 MTE3 写出；
- 另一个 UB buffer 为后续 MTE2 读入准备；
- 减少同一 buffer 的严格串行依赖。

### 15.6 控制 flag 与数据分离

同步 flag 放在固定偏移的控制区，数据放在 CCL 数据区：

- 避免轮询读取大数据；
- 32B/512B 粒度降低相邻 flag 干扰；
- 多种同步语义通过独立 offset 区分。

### 15.7 可能的性能瓶颈

1. 所有 rank 同时 pull 同一发布者时，发布者侧 HCCS/内存读带宽可能形成热点。
2. flag 轮询是忙等，数据未就绪时间过长会占用 MTE2/Scalar 调度。
3. `CpGM2GM` 必须经过 UB，实际字节流包含 GM→UB 和 UB→GM 两段搬运。
4. 大数据成对握手和原子聚合增加控制开销，但换取缓冲安全复用。
5. `numBlocks` 的选择决定并发度；过少无法占满链路，过多会增加 UB/flag/调度竞争。

---

## 16. 简化伪代码

### 16.1 入口

```cpp
if (isOpBase) {
    if (aivRdmaStep >= 0)
        rdma_assemble();
    else if (bytes > 700_KiB)
        opbase_big_streaming_pull();
    else
        opbase_small_publish_then_pull();
} else {
    if (aivRdmaStep >= 0)
        rdma_graph_assemble();
    else if (devType == 910B)
        graph_pairwise_pull();
    else
        a3_multiblock_pull();
}
```

### 16.2 小数据

```cpp
// numBlocks = rankSize
target = blockIdx;

if (target == rank) {
    copy(input, CCL_IN[rank] + pingpong(tag));
    release_barrier();
    publish_ready_to_all(tag);
    copy(CCL_IN[rank], output[rank]);
} else {
    wait_ready_from(target, tag);
    acquire_barrier();
    copy(CCL_IN[target] + pingpong(tag), output[target]);
}
```

### 16.3 大数据

```cpp
// numBlocks = rankSize + 1
if (blockIdx == rank) {
    for each 95KiB batch:
        copy(input_batch, local_CCL_batch);
        every 8 batches or tail:
            release_barrier();
            publish(tag + preparedBatchCount);

    wait(sum_of_local_consumer_completion == (rankSize - 1) * tag);
} else if (blockIdx < rankSize) {
    target = blockIdx;
    while (processed < totalBatches) {
        prepared = poll(target_progress) - tag;
        if (prepared > processed)
            copy(newly_prepared_range, output[target]);
    }

    pairwise_done_handshake(target, tag);
    atomic_add(local_completion, tag);
} else {
    // 唯一的额外 block：blockIdx == rankSize
    copy(input, output[rank]);
}
```

---

## 17. 设计还原结论

`aiv_all_gather_##type` 的设计可以归纳为四层：

1. **入口选择层**：按工作流、RDMA、数据量、设备类型选择专用模板。
2. **地址/并发层**：Host 传入所有 rank 的 CCL 窗口；block 按目标 rank 或分片并行。
3. **数据层**：以 `DataCopy` 完成 `GM→UB→GM`，小数据单次发布，大数据双缓冲分批流水。
4. **控制层**：以 GM flag、精确 tag、MTE/Scalar 硬事件、点对点握手和原子聚合保证可见性及缓冲生命周期。

对单机 8 卡 910B 全 HCCS 场景：

```text
小包：每卡 8 个 block
  - 1 个 block 对应 1 个 source rank
  - 本 rank 对应 block兼做发布和本地 output 拷贝

大包：每卡 9 个 block
  - 前 8 个 block仍然按 source rank 分工
  - 本 rank 对应 block专门做流式发布和完成等待
  - 额外第 9 个 block专门写本地 output 槽位
```

小消息追求低控制开销；大消息通过进度发布、双缓冲和额外本地拷贝 block 实现生产—消费—本地写出的重叠；图模式用双边 rendezvous 明确数据生命周期；RDMA 分支则把本核定位为跨 server 数据完成后的本地汇聚阶段。

---

## 18. 依据的生产源码

以下均为 `9.0.0` 分支生产代码，分析未以测试代码为依据：

- [`src/algorithm/impl/coll_executor/coll_all_gather/coll_all_gather_mesh_aiv_smallcount_executor.cc`](src/algorithm/impl/coll_executor/coll_all_gather/coll_all_gather_mesh_aiv_smallcount_executor.cc)
- [`src/algorithm/impl/coll_executor/coll_all_gather/coll_all_gather_mesh_aiv_executor.cc`](src/algorithm/impl/coll_executor/coll_all_gather/coll_all_gather_mesh_aiv_executor.cc)
- [`src/algorithm/base/alg_aiv_template/aiv_communication.h`](src/algorithm/base/alg_aiv_template/aiv_communication.h)
- [`src/algorithm/base/alg_aiv_template/aiv_communication_base.h`](src/algorithm/base/alg_aiv_template/aiv_communication_base.h)
- [`src/algorithm/base/alg_aiv_template/aiv_interface/sync_interface.h`](src/algorithm/base/alg_aiv_template/aiv_interface/sync_interface.h)
- [`src/algorithm/base/alg_aiv_template/aiv_all_gather_910b_smalldata.h`](src/algorithm/base/alg_aiv_template/aiv_all_gather_910b_smalldata.h)
- [`src/algorithm/base/alg_aiv_template/aiv_all_gather_910b_bigdata.h`](src/algorithm/base/alg_aiv_template/aiv_all_gather_910b_bigdata.h)
- [`src/algorithm/base/alg_aiv_template/aiv_all_gather_910b_graph.h`](src/algorithm/base/alg_aiv_template/aiv_all_gather_910b_graph.h)
- [`src/algorithm/base/alg_aiv_template/aiv_all_gather_91093_smalldata.h`](src/algorithm/base/alg_aiv_template/aiv_all_gather_91093_smalldata.h)
- [`src/algorithm/base/alg_aiv_template/aiv_all_gather_910B_rdma.h`](src/algorithm/base/alg_aiv_template/aiv_all_gather_910B_rdma.h)
- [`src/algorithm/base/alg_aiv_template/aiv_all_gather_910B_rdma_graph.h`](src/algorithm/base/alg_aiv_template/aiv_all_gather_910B_rdma_graph.h)
- [`src/algorithm/impl/hccl_aiv.cc`](src/algorithm/impl/hccl_aiv.cc)
- [`src/algorithm/impl/operator/all_gather_operator.cc`](src/algorithm/impl/operator/all_gather_operator.cc)

---

## 19. 910B 单机 8 卡全 HCCS：单 rank 256 MiB 大包逐层流转

本章只分析如下确定场景：

- 硬件：Ascend 910B，单机 8 卡，卡间全 HCCS 互联；
- 通信域：`rankSize = 8`；
- 工作流：`HCCL_WORKFLOW_MODE_OP_BASE`；
- 单 rank 输入数据量：`256 MiB = 268,435,456 bytes`；
- AIV 模式已启用，数据类型属于 `IsSupportAIVCopy` 支持范围；
- 单机路径，`aivRdmaStep = -1`，因此不进入 AIV-RDMA 分支。

这里的 256 MiB 指 **每个 rank 的输入大小**，不是 8 个 rank 的总输入大小。因而：

```text
每卡 input  = 256 MiB
每卡 output = 8 × 256 MiB = 2048 MiB = 2 GiB
全机 input  = 8 × 256 MiB = 2 GiB
全机 output = 8 × 2 GiB   = 16 GiB
```

数据类型只改变 `len` 的元素个数，不改变本章按字节描述的切片过程。例如：

| 类型 | `sizeof(T)` | 256 MiB 对应 `len` |
|---|---:|---:|
| `int8_t / uint8_t` | 1 | 268,435,456 |
| `half / bfloat16_t / int16_t` | 2 | 134,217,728 |
| `float / int32_t / uint32_t` | 4 | 67,108,864 |

### 19.1 第一步：算法选择为何进入 `AllGatherMeshAivExecutor`

#### 证据 1：AIV 的入口上限和小包阈值

源码定位：[`src/algorithm/pub_inc/hccl_aiv.h:L40-L45`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/pub_inc/hccl_aiv.h#L40-L45)

```cpp
constexpr u64 AIV_ALL_GATHER_SMALL_SIZE = 700 * 1024;
// ...
constexpr u64 AIV_BIG_SIZE = 256 * 1024 * 1024;
```

#### 证据 2：910B AllGather 的 AIV executor 选择

源码定位：[`src/algorithm/impl/operator/all_gather_operator.cc:L129-L150`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/impl/operator/all_gather_operator.cc#L129-L150)

```cpp
HcclResult AllGatherOperator::SelectAlgfor910B(
    const OpParam& param, std::string& algName)
{
    u32 unitSize = SIZE_TABLE[param.DataDes.dataType];
    u64 dataSize = param.DataDes.count * unitSize;
    // ...
    bool isAivMode = topoMatcher_->GetAivModeConfig()
        && isSingleMeshAggregation_
        && IsSupportAIVCopy(param.DataDes.dataType)
        && (dataSize <= AIV_BIG_SIZE || isOnlyAiv);
    if (isAivMode) {
        if (workflowMode_ == HcclWorkflowMode::HCCL_WORKFLOW_MODE_OP_BASE &&
            dataSize <= AIV_ALL_GATHER_SMALL_SIZE) {
            algName = "AllGatherMeshAivSmallCountExecutor";
        } else {
            algName = "AllGatherMeshAivExecutor";
        }
        return HCCL_SUCCESS;
    }
```

对 256 MiB 代入：

```text
dataSize = 256 MiB
256 MiB <= AIV_BIG_SIZE          成立，注意源码是 <=
256 MiB <= 700 KiB               不成立
```

所以，在前述 AIV 配置条件成立时，算法选择结果是：

```text
AllGatherMeshAivExecutor
```

必须强调：**“8 卡全 HCCS”本身不自动保证进入 AIV**。还需要 `GetAivModeConfig()`、单 mesh 聚合和支持的数据类型等条件成立。本章分析的是这些条件已经成立、最终确实流转到 `aiv_all_gather_910b_bigdata` 的路径。

### 19.2 第二步：executor 建立什么内存地址表

#### 证据 3：OP_BASE 使用 CCL input 和 AIV output 资源

源码定位：[`src/algorithm/impl/coll_executor/coll_all_gather/coll_all_gather_mesh_aiv_executor.cc:L39-L52`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/impl/coll_executor/coll_all_gather/coll_all_gather_mesh_aiv_executor.cc#L39-L52)

```cpp
HcclResult CollAllGatherMeshAivExecutor::CalcTransportMemType(
    TransportMemType &inputType, TransportMemType &outputType)
{
    if (workflowMode_ == HcclWorkflowMode::HCCL_WORKFLOW_MODE_OP_BASE) {
        inputType = TransportMemType::CCL_INPUT;
        outputType = TransportMemType::AIV_OUTPUT;
    } else {
        inputType = TransportMemType::PARAM_INPUT;
        outputType = TransportMemType::AIV_OUTPUT;
    }
    return HCCL_SUCCESS;
}
```

同一 executor 对用户地址和资源地址的绑定位于：[`coll_all_gather_mesh_aiv_executor.cc:L93-L114`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/impl/coll_executor/coll_all_gather/coll_all_gather_mesh_aiv_executor.cc#L93-L114)

```cpp
ExecMem execMem;
execMem.count = param.DataDes.count;
execMem.inputPtr = param.inputPtr;
execMem.outputPtr = param.outputPtr;

if (workflowMode_ != HcclWorkflowMode::HCCL_WORKFLOW_MODE_OP_BASE) {
    execMem.inputMem = algRes.paramInputMem;
    execMem.outputMem = algRes.aivOutputMem;
} else {
    execMem.inputMem = algRes.cclInputMem;
    execMem.outputMem = algRes.aivOutputMem;
}
```

这四个地址不要混淆：

| 地址 | 256 MiB 场景中的含义 |
|---|---|
| `inputPtr` | 当前 rank 的用户输入，大小 256 MiB |
| `outputPtr` | 当前 rank 的用户最终输出，大小 2 GiB |
| `cclInputMem` | 当前 rank 用于向其他卡发布数据的可跨卡访问窗口，核内成为 `GM_IN[rank]` |
| `aivOutputMem` | 当前 rank 的 AIV 控制/flag 窗口，核内成为 `GM_OUT[rank]` |

#### 证据 4：收集 8 个 rank 的远端窗口地址，并传递真实 CCL 大小

源码定位：[`coll_all_gather_mesh_aiv_executor.cc:L173-L211`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/impl/coll_executor/coll_all_gather/coll_all_gather_mesh_aiv_executor.cc#L173-L211)

```cpp
for (u32 i = 0; i < localRankSize; i++) {
    if (i != localRank) {
        CHK_RET(level0CommInfo.links[i]->GetRemoteMem(
            UserMemType::INPUT_MEM, &(buffersIn[i])));
        CHK_RET(level0CommInfo.links[i]->GetRemoteMem(
            UserMemType::OUTPUT_MEM, &(buffersOut[i])));
    } else {
        buffersIn[i] = execMem.inputMem.ptr();
        buffersOut[i] = execMem.outputMem.ptr();
    }
}
// ...
AivResourceArgs resourceArgs {
    param.tag, param.stream.ptr(), buffersIn, buffersOut,
    execMem.inputMem.size(), numBlocks_, param.aivTag
};
```

因此每张卡启动 kernel 时，都拿到两张长度至少为 8 的地址表：

```text
buffersIn[0..7]  -> 各 rank 的 CCL input 数据窗口
buffersOut[0..7] -> 各 rank 的 AIV 控制窗口
```

AIV kernel 初始化后对应：

```text
GM_IN[0..7]  = buffersIn[0..7]
GM_OUT[0..7] = buffersOut[0..7]
```

这就是全 HCCS pull 模型的地址基础：当前卡上的 block 可以按 source rank 直接索引远端 `GM_IN[sourceRank]`。

### 19.3 256 MiB 时每张卡的实际内存布局

设当前卡是 rank `r`，用户输入基址为 `I_r`，输出基址为 `O_r`，本卡 CCL input 基址为 `C_r`，AIV 控制窗口基址为 `F_r`。

```text
用户输入：
I_r + 0 MiB  -------------------------------------
            本 rank 原始数据，256 MiB
I_r + 256 MiB ------------------------------------

用户输出：总计 2 GiB
O_r +   0 MiB : rank 0 的 256 MiB
O_r + 256 MiB : rank 1 的 256 MiB
O_r + 512 MiB : rank 2 的 256 MiB
O_r + 768 MiB : rank 3 的 256 MiB
O_r +1024 MiB : rank 4 的 256 MiB
O_r +1280 MiB : rank 5 的 256 MiB
O_r +1536 MiB : rank 6 的 256 MiB
O_r +1792 MiB : rank 7 的 256 MiB
O_r +2048 MiB : 结束

CCL 数据窗口：
C_r + 0 ------------------------------------------
        当前外层轮次的数据，大小不超过 bufferSize
C_r + bufferSize ---------------------------------

AIV 控制窗口：
F_r + 固定偏移：DataSignal、批次进度、N→1 完成计数等
```

关键点是：

1. 最终 2 GiB 输出直接写用户 `outputPtr`；
2. `CCL_INPUT` 只是可复用的通信中转窗口，不是最终输出；
3. 如果 CCL 窗口小于 256 MiB，同一段 `C_r[0, bufferSize)` 会被多轮复用；
4. 每轮通过 `curOutput` 偏移，把数据写入最终 output 中正确的 256 MiB rank 槽位。

### 19.4 第三步：每张卡启动 9 个 block

#### 证据 5：大包 executor 的 block 数计算

源码定位：[`src/algorithm/impl/coll_executor/coll_all_gather/coll_all_gather_mesh_aiv_executor.cc:L64-L74`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/impl/coll_executor/coll_all_gather/coll_all_gather_mesh_aiv_executor.cc#L64-L74)

```cpp
HcclResult CollAllGatherMeshAivExecutor::CalNumBlocks(
    u32& numBlocks, u32 rankSize, u64 dataSize, HcclCMDType cmdType)
{
    numBlocks = rankSize;

    bool isOpBase =
        (GetWorkflowMode() == HcclWorkflowMode::HCCL_WORKFLOW_MODE_OP_BASE);
    if (topoAttr_.deviceType == DevType::DEV_TYPE_910_93 && !isOpBase) {
        // A3 分支
    } else if (isOpBase) {
        numBlocks += 1;
    }
```

代入 `rankSize = 8`：

```text
numBlocks = 8 + 1 = 9
```

#### 证据 6：该数值作为 kernel block 维度下发

源码定位：[`src/algorithm/impl/hccl_aiv.cc:L615-L622`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/impl/hccl_aiv.cc#L615-L622)

```cpp
aclError aclRet = aclrtLaunchKernelWithHostArgs(
    funcHandle,
    resourceArgs.numBlocks,
    resourceArgs.stream,
    &cfg, args, argsSize, nullptr, 0);
```

因此：

```text
每张卡：一次 kernel launch，启动 9 个 AIV block
8 张卡：各自 launch，合计 72 个 block 实例
```

这里不是某一张卡一次启动 72 个 block。`resourceArgs.numBlocks = 9` 是每张卡本地 kernel 的 block 数。

### 19.5 九个 block 的精确含义

#### 证据 7：block 到 target rank 的映射和分支

源码定位：[`src/algorithm/base/alg_aiv_template/aiv_all_gather_910b_bigdata.h:L98-L127`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_all_gather_910b_bigdata.h#L98-L127)

```cpp
uint32_t blockNumPerGroup = rankSize_;
uint32_t targetRank =
    blockIdx_ >= rankSize_ ? blockIdx_ - rankSize_ : blockIdx_;

__gm__ T *inputGm = (__gm__ T *)input;
__gm__ T *outputGm = (__gm__ T *)output;
__gm__ T *cclGmSelf = (__gm__ T *)(GM_IN[rank_]);
__gm__ T *cclGmOther = (__gm__ T *)(GM_IN[targetRank]);

if (blockIdx_ < blockNumPerGroup) {
    int32_t outputOffset = targetRank * totalLen;
    if (blockIdx_ == rank_) {
        CpGM2GMWithFlagWrap(cclGmSelf, inputGm,
            avgLengthPerSlice, rank_, 8, tag);
        PipeBarrier<PIPE_ALL>();
        Wait1vN((rankSize_ - 1) * tag,
            CommPattern::intraRank, true);
    } else {
        MemcpyWithFlagWrap(outputGm + outputOffset,
            cclGmOther, len, targetRank, tag);
        Record(tag, targetRank, AivNotifyType::DataSignal);
        Wait(tag, targetRank, AivNotifyType::DataSignal);
        RecordNv1(tag, rank_);
    }
} else {
    CpGM2GM(outputGm + rank_ * totalLen,
        inputGm, avgLengthPerSlice);
}
```

在 8 rank 下，每张卡上的分工是：

| block | 含义 |
|---:|---|
| `0..7` | 每个 block 逻辑上负责一个 source rank，`targetRank = blockIdx` |
| `blockIdx == localRank` | 本卡的生产/发布 block，不负责写本地 output |
| 其余 7 个 `blockIdx < 8` | 分别从一个远端 source rank 的 CCL 窗口拉取数据 |
| `blockIdx == 8` | 额外本地拷贝 block，专门执行 `input -> output[localRank]` |

以当前卡为 rank 3：

```text
block 0：拉 rank 0 -> output slot 0
block 1：拉 rank 1 -> output slot 1
block 2：拉 rank 2 -> output slot 2
block 3：把 rank 3 input 发布到 rank 3 的 CCL window
block 4：拉 rank 4 -> output slot 4
block 5：拉 rank 5 -> output slot 5
block 6：拉 rank 6 -> output slot 6
block 7：拉 rank 7 -> output slot 7
block 8：rank 3 input -> output slot 3
```

`block 8` 虽然代码先计算出 `targetRank = 0`，但它进入的是 `blockIdx_ >= rankSize_` 的本地拷贝分支，后续并不使用 `cclGmOther`，因此不能把 block 8 解释成“第二个负责 rank 0 的通信 block”。

### 19.6 第四步：kernel 入口确认进入 bigdata 实现

#### 证据 8：设备核入口分流

源码定位：[`src/algorithm/base/alg_aiv_template/aiv_communication.h:L193-L213`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_communication.h#L193-L213)

```cpp
// aiv allgather
#define AIV_ALL_GATHER_KERNEL_BATCH_DEF(type) \
extern "C" __global__ __aicore__ void aiv_all_gather_##type(KERNEL_ARGS_DEF) { \
    if (isOpBase) { \
        if (aivRdmaStep >= 0) { \
            return aiv_all_gather_910b_rdma<type>(KERNEL_ARGS_CALL); \
        } else if (len * sizeof(type) > AIV_ALL_GATHER_SMALL_SIZE) { \
            return aiv_all_gather_910b_bigdata<type>(KERNEL_ARGS_CALL); \
        } else { \
            return aiv_all_gather_910b_smalldata<type>(KERNEL_ARGS_CALL); \
        } \
    } else { \
        /* graph path */ \
    } \
}
```

本场景：

```text
isOpBase = true
aivRdmaStep = -1
len * sizeof(T) = 256 MiB > 700 KiB
```

最终进入：

```cpp
aiv_all_gather_910b_bigdata<T>(KERNEL_ARGS_CALL)
```

### 19.7 第五步：256 MiB 首先按 CCL `bufferSize` 做外层切片

#### 证据 9：外层轮次代码

源码定位：[`src/algorithm/base/alg_aiv_template/aiv_all_gather_910b_bigdata.h:L178-L203`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_all_gather_910b_bigdata.h#L178-L203)

```cpp
template<typename T>
__aicore__ inline void aiv_all_gather_910b_bigdata(KERNEL_ARGS_DEF)
{
    AivAllGatherBig910B op;
    op.Init(KERNEL_CLASS_INIT, true);
    op.HeadCounter();
    uint64_t maxCountPerLoop =
        bufferSize / UB_ALIGN_SIZE * UB_ALIGN_SIZE / sizeof(T);
    uint64_t countLeft = len;

    GM_ADDR curInput = input;
    GM_ADDR curOutput = output;
    int32_t curTag = (tag << TAG_MOVE_LEFT_BITS);
    while (countLeft > 0) {
        uint64_t curCount =
            (countLeft > maxCountPerLoop) ? maxCountPerLoop : countLeft;
        uint64_t curSize = curCount * sizeof(T);

        op.ProcessProxy<T>(curInput, curOutput, curCount, curTag, len);

        countLeft -= curCount;
        curInput += curSize;
        curOutput += curSize;
        curTag += curSize / UB_DB_DATA_BATCH_SIZE + 1;
    }
    op.TailCounter();
}
```

`ProcessProxy` 根据 block 数选择实际实现，定位：[`aiv_all_gather_910b_bigdata.h:L167-L176`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_all_gather_910b_bigdata.h#L167-L176)

```cpp
if (numBlocks_ == rankSize_) {
    ProcessSingleRanksizeCore<T>(input, output, len, tag, totalLen);
} else {
    Process<T>(input, output, len, tag, totalLen);
}
```

因此外层切片大小不是固定写死的 200 MiB，也不是把 256 MiB 平均切给 8 个 block。它由运行时参数决定：

```text
B = floor(bufferSize / 32) × 32
外层轮数 = ceil(256 MiB / B)
```

executor 传入 `execMem.inputMem.size()` 的证据已见 `coll_all_gather_mesh_aiv_executor.cc:L209-L211`。

`AivKernelArgs` 构造函数的 200 MiB 默认值位于：[`src/algorithm/impl/hccl_aiv.cc:L219-L225`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/impl/hccl_aiv.cc#L219-L225)

```cpp
AivKernelArgsDef(...,
    u32 numBlocks, bool isOpBase = true,
    u64 bufferSize = 200 * 1024 * 1024,
    s32 aivRdmaStep = -1, ...)
```

但本 executor 已显式传入 `execMem.inputMem.size()`，所以 **不能仅凭这个默认值断言所有环境一定是 200 MiB**。

#### 情况 A：实际 `bufferSize >= 256 MiB`

只执行一轮：

```text
round 0：input[0, 256 MiB)
         CCL[0, 256 MiB)
         output[source][0, 256 MiB)
```

#### 情况 B：实际 `bufferSize = 200 MiB`

执行两轮：

```text
round 0：200 MiB
round 1： 56 MiB
```

每个 source rank 的最终输出地址是：

```text
round 0：O_r + sourceRank × 256 MiB + 0
round 1：O_r + sourceRank × 256 MiB + 200 MiB
```

而 CCL 数据窗口复用同一基址：

```text
round 0：GM_IN[sourceRank] + [0, 200 MiB)
round 1：GM_IN[sourceRank] + [0,  56 MiB)
```

也就是说，第二轮不是写到 `CCL + 200 MiB`，而是在第一轮确认所有对端已经读取完成后，从 CCL 基址重新覆盖前 56 MiB。

### 19.8 第六步：每个外层轮次再按 95 KiB 做 UB 内层批次

#### 证据 10：UB 大小和双缓冲

常量定位：[`src/algorithm/base/alg_aiv_template/aiv_communication_base.h:L184-L191`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_communication_base.h#L184-L191)

```cpp
constexpr uint64_t UB_ALIGN_SIZE = 32;
// ...
constexpr uint64_t UB_MAX_DATA_SIZE = 190 * 1024;
constexpr uint64_t UB_DB_DATA_BATCH_SIZE = UB_MAX_DATA_SIZE / 2;
constexpr uint32_t MaxBufferSize = 200 * 1024 * 1024;
```

双缓冲初始化定位：[`aiv_communication_base.h:L302-L306`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_communication_base.h#L302-L306)

```cpp
if (useDoubleBuffer) {
    pipe.InitBuffer(inOutQue, DOUBLE,
        UB_DB_DATA_BATCH_SIZE);
} else {
    pipe.InitBuffer(inOutQue, 1, UB_MAX_DATA_SIZE);
}
```

大包调用 `op.Init(..., true)`，因此每个 block 的数据 queue 是：

```text
2 个 UB buffer × 95 KiB
单个搬运批次最大 95 KiB
每个 block 的数据 UB 总容量 190 KiB
```

#### 证据 11：每批 GM -> UB -> GM

源码定位：[`aiv_communication_base.h:L756-L793`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_communication_base.h#L756-L793)

```cpp
template<typename T>
__aicore__ inline void AivCommBase::CpGM2GM(
    __gm__ T *outputGM, __gm__ T *inputGM, uint64_t count,
    bool atomic, uint32_t atomicOp)
{
    // ...
    uint64_t maxCountPerLoop = UB_MAX_DATA_SIZE / sizeof(T);
    if (useDoubleBuffer_) {
        maxCountPerLoop = UB_DB_DATA_BATCH_SIZE / sizeof(T);
    }

    while (count > 0) {
        uint64_t curCount =
            count > maxCountPerLoop ? maxCountPerLoop : count;

        LocalTensor<T> localIn = inOutQue.AllocTensor<T>();
        DataCopyGM2UB(localIn, inputGT[curOffset], curCount);
        inOutQue.EnQue(localIn);
        LocalTensor<T> localOut = inOutQue.DeQue<T>();
        DataCopyUB2GM(outputGT[curOffset], localOut, curCount);
        inOutQue.FreeTensor(localOut);
        // ...
    }
}
```

所以无论是：

```text
用户 input -> 本地 CCL
远端 CCL -> 本地用户 output
用户 input -> 本地 output
```

底层都统一拆成：

```text
源 GM --MTE2--> UB --MTE3--> 目标 GM
```

### 19.9 以 `bufferSize = 200 MiB` 展开精确批次数

单批：

```text
95 KiB = 97,280 bytes
```

#### round 0：200 MiB

```text
200 MiB = 209,715,200 bytes
完整 95 KiB 批次 = 2,155 个
尾批 = 76,800 bytes
总批次数 = 2,156
```

#### round 1：56 MiB

```text
56 MiB = 58,720,256 bytes
完整 95 KiB 批次 = 603 个
尾批 = 60,416 bytes
总批次数 = 604
```

两轮总计：

```text
2,156 + 604 = 2,760 个 UB 搬运批次
```

如果 `bufferSize >= 256 MiB`，则一轮也是 2,760 个批次：

```text
完整批次 = 2,759 个
尾批 = 39,936 bytes
```

区别主要在外层轮次边界、CCL 复用和进度 tag 的切换，而不是总 payload。

### 19.10 第七步：生产 block 每 8 个批次发布一次进度

#### 证据 12：生产者调用和进度发布频率

生产 block 传入 `flushFrequency = 8` 的位置：[`aiv_all_gather_910b_bigdata.h:L107-L113`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_all_gather_910b_bigdata.h#L107-L113)

```cpp
if (blockIdx_ == rank_) {
    CpGM2GMWithFlagWrap(
        cclGmSelf, inputGm, avgLengthPerSlice,
        rank_, 8, tag);
    PipeBarrier<PIPE_ALL>();
    Wait1vN((rankSize_ - 1) * tag,
        CommPattern::intraRank, true);
}
```

公共进度发布实现：[`aiv_communication_base.h:L796-L840`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_communication_base.h#L796-L840)

```cpp
uint64_t maxCountPerLoop = UB_MAX_DATA_SIZE / sizeof(T);
if (useDoubleBuffer_) {
    maxCountPerLoop = UB_DB_DATA_BATCH_SIZE / sizeof(T);
}
// ...
curBatchCount += 1;
if (curBatchCount % flushFrequency == 0 || count == 0) {
    SyncFunc<HardEvent::MTE3_S>();
    CountRecord(tag, curBatchCount, index);
}
```

因此正常进度粒度为：

```text
8 × 95 KiB = 760 KiB
```

`MTE3_S` 确保这 8 批数据已经写入 CCL 后，才把进度值更新为：

```text
progressFlag = roundTag + preparedBatchCount
```

若 `bufferSize = 200 MiB`：

| 外层轮次 | UB 批次 | 进度 flag 写次数 |
|---|---:|---:|
| 200 MiB | 2,156 | 270 次 |
| 56 MiB | 604 | 76 次 |
| 合计 | 2,760 | 346 次 |

两轮比单轮 256 MiB 的 345 次多一次进度发布，是因为两个外层轮次都需要在自己的尾批强制发布进度。

### 19.11 进度 flag 的实际内存位置

#### 证据 13：进度 flag 地址

flag 偏移初始化：[`aiv_communication_base.h:L283-L287`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_communication_base.h#L283-L287)

```cpp
localOffset =
    (rankSize_ * NUM_BLOCKS_FOUR_PER_RANK_A3 * FLAG_BUF_NUM) * FLAG_SIZE;
multiOffset = MAX_NUM_BLOCKS * DOUBLE * FLAG_SIZE + localOffset;
pingpongOffset = multiOffset +
    DOUBLE * DOUBLE * NUM_BLOCKS_FOUR_PER_RANK_A3 * ATOMIC_FLAG_SIZE * DOUBLE;
countOffset = DOUBLE * pingpongOffset;
seperateOffset = countOffset +
    NUM_BLOCKS_FOUR_PER_RANK_A3 * rankSize_ * FLAG_SIZE;
```

生产者写进度：[`aiv_communication_base.h:L918-L923`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_communication_base.h#L918-L923)

```cpp
__aicore__ inline void AivCommBase::CountRecord(
    uint32_t tag, int64_t count, int32_t index)
{
    int32_t OffSet = countOffset;
    __gm__ int32_t *ctrlFlagGM =
        (__gm__ int32_t *)(GM_OUT[rank_] + OffSet + index * FLAG_SIZE);
    SetSignalValue(ctrlFlagGM, localSetTensor, tag + count);
}
```

消费者读进度：[`aiv_communication_base.h:L961-L970`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_communication_base.h#L961-L970)

```cpp
__aicore__ inline int32_t AivCommBase::CountWait(
    int32_t recordRank, int32_t index)
{
    __gm__ int32_t *ctrlFlagGM =
        (__gm__ int32_t *)(GM_OUT[recordRank] +
        countOffset + index * FLAG_SIZE);
    // GM -> UB 后返回 flagValue
}
```

在 `rankSize = 8` 时，各偏移计算为：

```text
localOffset    = 8 × 4 × 3 × 32 = 3,072
multiOffset    = 48 × 2 × 32 + 3,072 = 6,144
pingpongOffset = 6,144 + 2 × 2 × 4 × 512 × 2 = 22,528
countOffset    = 2 × 22,528 = 45,056
```

rank `i` 的生产进度槽位为：

```text
GM_OUT[i] + 45,056 + i × 32
```

例如 rank 3：

```text
GM_OUT[3] + 45,152
```

所有其他卡上负责 source rank 3 的 block 都轮询这个远端 flag，然后从 `GM_IN[3]` 拉取新发布的数据。

### 19.12 第八步：远端拉取 block 如何只搬“新增批次”

#### 证据 14：消费者进度计算

源码定位：[`src/algorithm/base/alg_aiv_template/aiv_all_gather_910b_bigdata.h:L48-L89`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_all_gather_910b_bigdata.h#L48-L89)

```cpp
uint64_t processedBatchCount = 0;
uint64_t avgSizePerSlice = count * sizeof(T);

while (true) {
    if (processedBatchCount >=
        CeilDiv(avgSizePerSlice, UB_DB_DATA_BATCH_SIZE)) {
        break;
    }
    uint64_t localFlagValueX = CountWait(dstRank, dstRank);

    if (localFlagValueX <= tag) {
        continue;
    }

    uint64_t preparedBatchCount = localFlagValueX - tag;
    if (processedBatchCount >= preparedBatchCount) {
        continue;
    }

    uint64_t curSize =
        (preparedBatchCount - processedBatchCount) *
        UB_DB_DATA_BATCH_SIZE;
    if (preparedBatchCount * UB_DB_DATA_BATCH_SIZE > avgSizePerSlice) {
        curSize = avgSizePerSlice -
            processedBatchCount * UB_DB_DATA_BATCH_SIZE;
    }

    uint64_t curProcessedOffset =
        processedBatchCount * UB_DB_DATA_BATCH_SIZE / sizeof(T);
    CpGM2GM(cclGmSelf + curProcessedOffset,
        cclGmOther + curProcessedOffset, curSize / sizeof(T));
    processedBatchCount = preparedBatchCount;
}
```

典型情况下生产者每次进度增加 8，消费者一次看到 760 KiB 新数据；`CpGM2GM` 内部仍会把这 760 KiB 拆成 8 个 95 KiB 双缓冲批次。如果消费者一段时间没有被调度，也可能一次看到超过 8 个新批次，并连续追赶到最新进度。

### 19.13 第九步：每轮九个 block 的完整动作

设当前卡是 rank `r`，当前外层轮次大小为 `S`，当前轮次在 256 MiB 原始数据中的字节偏移为 `R`。

#### block `r`：本地发布者

```text
源：I_r + R
目的：GM_IN[r] + 0
大小：S
```

执行：

1. 按 95 KiB 把 `input` 当前轮次发布到本地 CCL；
2. 每 8 批或尾批写进度 flag；
3. 发布完成后等待本卡 7 个远端拉取 block 的完成聚合；
4. 聚合满足后才允许进入下一外层轮次并覆盖 CCL 基址。

源码证据仍为：[`aiv_all_gather_910b_bigdata.h:L107-L113`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_all_gather_910b_bigdata.h#L107-L113)

```cpp
if (blockIdx_ == rank_) {
    CpGM2GMWithFlagWrap(cclGmSelf, inputGm,
        avgLengthPerSlice, rank_, 8, tag);
    PipeBarrier<PIPE_ALL>();
    Wait1vN((rankSize_ - 1) * tag,
        CommPattern::intraRank, true);
}
```

#### block `i`，其中 `i != r` 且 `i < 8`：远端 source 拉取者

```text
源：GM_IN[i] + 0
目的：O_r + i × 256 MiB + R
大小：S
```

源码定位：[`aiv_all_gather_910b_bigdata.h:L114-L123`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_all_gather_910b_bigdata.h#L114-L123)

```cpp
} else {
    MemcpyWithFlagWrap(outputGm + outputOffset,
        cclGmOther, len, targetRank, tag);
    PipeBarrier<PIPE_ALL>();
    Record(tag, targetRank, AivNotifyType::DataSignal);
    PipeBarrier<PIPE_ALL>();
    Wait(tag, targetRank, AivNotifyType::DataSignal);
    PipeBarrier<PIPE_ALL>();
    RecordNv1(tag, rank_);
}
```

#### block 8：本地 output 拷贝者

```text
源：I_r + R
目的：O_r + r × 256 MiB + R
大小：S
```

源码定位：[`aiv_all_gather_910b_bigdata.h:L125-L127`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_all_gather_910b_bigdata.h#L125-L127)

```cpp
} else {
    CpGM2GM(outputGm + rank_ * totalLen,
        inputGm, avgLengthPerSlice);
}
```

它不访问远端 CCL，不走 HCCS，只负责本 rank 的最终输出槽位。

### 19.14 为什么发布者可以安全复用 CCL 窗口

远端 block 的双向握手和完成累加位于：[`aiv_all_gather_910b_bigdata.h:L114-L123`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_all_gather_910b_bigdata.h#L114-L123)

```cpp
Record(tag, targetRank, AivNotifyType::DataSignal);
Wait(tag, targetRank, AivNotifyType::DataSignal);
RecordNv1(tag, rank_);
```

原子 N→1 写入位置：[`aiv_communication_base.h:L905-L913`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_communication_base.h#L905-L913)

```cpp
__aicore__ inline void AivCommBase::RecordNv1(...)
{
    // 计算本地/远端聚合槽地址
    __gm__ int32_t *ctrlFlagGM =
        (__gm__ int32_t *)(GM_OUT[waitRank] + OffSet + recordOffset);
    AddSignalValue(ctrlFlagGM, localSetTensor, tag);
}
```

发布者等待并清零聚合槽：[`aiv_communication_base.h:L947-L959`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_communication_base.h#L947-L959)

```cpp
__aicore__ inline void AivCommBase::Wait1vN(
    uint32_t tag, CommPattern pattern, bool ifClear, ...)
{
    // 计算聚合槽地址
    WaitSignalValue(ctrlFlagGM, localCheckTensor, tag);
    PipeBarrier<PIPE_ALL>();
    if (ifClear) {
        SetSignalValue(ctrlFlagGM, localSetTensor, 0);
    }
}
```

对于 8 rank，发布 block 的等待目标是：

```text
(rankSize - 1) × roundTag = 7 × roundTag
```

逻辑链条是：

```text
本卡 block i 已拉完 rank i
    -> 与 rank i 的反向 block 完成双向握手
    -> 说明 rank i 也已拉完本卡数据
    -> 本卡完成槽累加 roundTag

7 个远端 block 都完成
    -> 本卡所有 7 个对端都已经读取完本卡 CCL 数据
    -> 发布 block 才能进入下一轮并覆盖 CCL 基址
```

因此即使 256 MiB 被切成“200 MiB + 56 MiB”，第二轮覆盖 CCL 前 56 MiB 时，第一轮的所有远端读取已经结束。

额外 block 8 不参与这个 N→1 计数，因为它不读取、也不决定 CCL 生命周期。它只写不重叠的本地 output 槽。整个 kernel 返回仍需等待所有 9 个 block 结束。

### 19.15 两轮示例的实际地址流转

仍以当前卡 rank 3、`bufferSize = 200 MiB` 为例。

#### round 0：`R = 0`，`S = 200 MiB`

```text
block 3：input3[0,200M) -> CCL3[0,200M)
block 0：CCL0[0,200M) -> output3[0×256M + 0, +200M)
block 1：CCL1[0,200M) -> output3[1×256M + 0, +200M)
block 2：CCL2[0,200M) -> output3[2×256M + 0, +200M)
block 4：CCL4[0,200M) -> output3[4×256M + 0, +200M)
block 5：CCL5[0,200M) -> output3[5×256M + 0, +200M)
block 6：CCL6[0,200M) -> output3[6×256M + 0, +200M)
block 7：CCL7[0,200M) -> output3[7×256M + 0, +200M)
block 8：input3[0,200M) -> output3[3×256M + 0, +200M)
```

#### round 1：`R = 200 MiB`，`S = 56 MiB`

```text
block 3：input3[200M,256M) -> CCL3[0,56M)
block 0：CCL0[0,56M) -> output3[0×256M + 200M, +56M)
block 1：CCL1[0,56M) -> output3[1×256M + 200M, +56M)
block 2：CCL2[0,56M) -> output3[2×256M + 200M, +56M)
block 4：CCL4[0,56M) -> output3[4×256M + 200M, +56M)
block 5：CCL5[0,56M) -> output3[5×256M + 200M, +56M)
block 6：CCL6[0,56M) -> output3[6×256M + 200M, +56M)
block 7：CCL7[0,56M) -> output3[7×256M + 200M, +56M)
block 8：input3[200M,256M) -> output3[3×256M + 200M, +56M)
```

最终 rank 3 的 2 GiB output 中，8 个 256 MiB 槽位全部连续完整。

### 19.16 全 HCCS 上实际形成多少条数据流

每张卡有 7 个远端拉取 block，因此每个外层轮次逻辑上形成：

```text
8 张卡 × 7 个远端 source = 56 条有方向的 pull 数据流
```

每个 source rank 的数据被另外 7 张卡各读取一次。对单 rank 256 MiB：

```text
每卡远端接收量 = 7 × 256 MiB = 1,792 MiB = 1.75 GiB
全机 HCCS payload = 8 × 7 × 256 MiB = 14 GiB
```

此外每张卡还执行：

```text
本地 input -> CCL：256 MiB
本地 input -> output[rank]：256 MiB
```

按逻辑 GM-to-GM payload 统计，每张卡由这些 block 处理：

```text
256 MiB 发布 + 1,792 MiB 远端拉取 + 256 MiB 本地槽
= 2,304 MiB = 2.25 GiB
```

`CpGM2GM` 又会把每一份逻辑 payload 拆成 GM→UB 和 UB→GM 两段 MTE 搬运。这里的 14 GiB 是 HCCS 上的远端有效数据量，不包含本地 UB 中转产生的设备内读写流量。

### 19.17 256 MiB 完整时序图

```mermaid
sequenceDiagram
    participant H as Host / Executor
    participant P as 本卡发布 block r
    participant C as 本卡 CCL_IN[r]
    participant F as 本卡进度 flag
    participant R as 对端负责 r 的拉取 block
    participant O as 对端 output[r]
    participant D as 本卡完成聚合 flag
    participant L as 本卡 block 8

    H->>H: 选择 AllGatherMeshAivExecutor
    H->>H: numBlocks = 8 + 1
    H->>P: launch aiv_all_gather_<type>, 9 blocks
    H->>L: 同一次 launch

    loop 每个外层 CCL 轮次
        par 本地槽拷贝
            L->>L: input round -> output[rank] round
        and 发布与远端拉取
            loop 每个 95 KiB 批次
                P->>C: input -> UB -> CCL
                alt 每 8 批或本轮尾批
                    P->>F: 写 roundTag + preparedBatchCount
                end
                R->>F: 轮询进度
                R->>C: pull 已准备范围
                C-->>O: 远端 GM -> UB -> 本地 output
            end
            R->>R: 双向 DataSignal 完成握手
            R->>D: 原子累加 roundTag
            P->>D: 等待 7 × roundTag
        end
        Note over P,C: 所有对端读完后才能复用 CCL 基址
    end
```

### 19.18 结论汇总

| 问题 | 256 MiB、8 rank、910B OP_BASE AIV 大包结论 |
|---|---|
| 选择哪个 executor | `AllGatherMeshAivExecutor`，前提是 AIV 配置条件成立 |
| 进入哪个 kernel 实现 | `aiv_all_gather_910b_bigdata<T>` |
| 每张卡启动多少 block | 9 个 |
| 全机 block 实例 | 72 个 |
| 前 8 个 block 的含义 | 一个 block 对应一个 source rank |
| 本 rank 对应 block | 发布本地 input 到 CCL，发布进度并等待 CCL 可复用 |
| 其余 7 个通信 block | 各自 pull 一个远端 rank 到最终 output 槽 |
| 第 9 个 block | 本地 `input -> output[rank]` |
| block 是否把 256 MiB 平均分成 8 份 | 否。block 按 source rank 分工，不按消息空间均分 |
| 外层切片 | 按实际 `bufferSize = cclInputMem.size()` |
| 内层切片 | 每批 95 KiB，双缓冲 2 × 95 KiB |
| 进度发布 | 每 8 批，即通常每 760 KiB，尾批强制发布 |
| `bufferSize = 200 MiB` 时 | 两轮：200 MiB + 56 MiB |
| CCL 内存是否每轮换地址 | 否，复用同一 CCL 基址；最终 output 使用轮次偏移 |
| 数据通信模式 | 8 卡全互联 pull，每轮 56 条有方向远端流 |
| 全机 HCCS 有效 payload | 14 GiB |

最容易误解的一点是：

> **9 个 block 不是把 256 MiB 切成 9 份。前 8 个 block 是按 source rank 分工；第 9 个 block 是本地 output 专用。真正的数据空间切片发生在两个嵌套层次：先按 CCL `bufferSize` 做外层轮次，再由每个 block 按 95 KiB UB 批次循环搬运。**

### 19.19 第 19 章源码定位速查

以下行号全部固定到源码快照 `489a83f72b8abfb4beecf63c0ffb77ffd7f2d632`，即文档分析时使用的 `9.0.0` 生产源码版本。点击“源码定位”可以直接跳转到对应行。

| 证据 | 结论 | 源码定位 |
|---:|---|---|
| 1 | 700 KiB 小包阈值、256 MiB AIV 上限 | [`hccl_aiv.h:L40-L45`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/pub_inc/hccl_aiv.h#L40-L45) |
| 2 | 910B AIV executor 选择 | [`all_gather_operator.cc:L129-L150`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/impl/operator/all_gather_operator.cc#L129-L150) |
| 3 | OP_BASE 使用 CCL_INPUT/AIV_OUTPUT | [`coll_all_gather_mesh_aiv_executor.cc:L39-L52`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/impl/coll_executor/coll_all_gather/coll_all_gather_mesh_aiv_executor.cc#L39-L52) |
| 4 | 用户地址与 CCL/AIV 资源绑定 | [`coll_all_gather_mesh_aiv_executor.cc:L93-L114`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/impl/coll_executor/coll_all_gather/coll_all_gather_mesh_aiv_executor.cc#L93-L114) |
| 5 | 远端窗口表与真实 `bufferSize` | [`coll_all_gather_mesh_aiv_executor.cc:L173-L211`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/impl/coll_executor/coll_all_gather/coll_all_gather_mesh_aiv_executor.cc#L173-L211) |
| 6 | 8 rank 大包启动 9 block | [`coll_all_gather_mesh_aiv_executor.cc:L64-L74`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/impl/coll_executor/coll_all_gather/coll_all_gather_mesh_aiv_executor.cc#L64-L74) |
| 7 | `numBlocks` 是 kernel block 维度 | [`hccl_aiv.cc:L615-L622`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/impl/hccl_aiv.cc#L615-L622) |
| 8 | 入口分发到 `910b_bigdata` | [`aiv_communication.h:L193-L213`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_communication.h#L193-L213) |
| 9 | block 与 source rank 映射 | [`aiv_all_gather_910b_bigdata.h:L98-L127`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_all_gather_910b_bigdata.h#L98-L127) |
| 10 | `rankSize+1` 时选择 `Process` | [`aiv_all_gather_910b_bigdata.h:L167-L176`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_all_gather_910b_bigdata.h#L167-L176) |
| 11 | 按 CCL `bufferSize` 做外层轮次 | [`aiv_all_gather_910b_bigdata.h:L178-L203`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_all_gather_910b_bigdata.h#L178-L203) |
| 12 | 95 KiB 批次常量 | [`aiv_communication_base.h:L184-L191`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_communication_base.h#L184-L191) |
| 13 | 双缓冲 queue 初始化 | [`aiv_communication_base.h:L302-L306`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_communication_base.h#L302-L306) |
| 14 | 每批 GM→UB→GM | [`aiv_communication_base.h:L756-L793`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_communication_base.h#L756-L793) |
| 15 | 每 8 批发布一次进度 | [`aiv_communication_base.h:L796-L840`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_communication_base.h#L796-L840) |
| 16 | 消费者只拉取新增批次 | [`aiv_all_gather_910b_bigdata.h:L48-L89`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_all_gather_910b_bigdata.h#L48-L89) |
| 17 | flag 区域偏移计算 | [`aiv_communication_base.h:L283-L287`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_communication_base.h#L283-L287) |
| 18 | 进度 flag 写入 | [`aiv_communication_base.h:L918-L923`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_communication_base.h#L918-L923) |
| 19 | 进度 flag 读取 | [`aiv_communication_base.h:L961-L970`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_communication_base.h#L961-L970) |
| 20 | N→1 原子完成累加 | [`aiv_communication_base.h:L905-L913`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_communication_base.h#L905-L913) |
| 21 | 发布者等待并清零完成槽 | [`aiv_communication_base.h:L947-L959`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/base/alg_aiv_template/aiv_communication_base.h#L947-L959) |
| 22 | 200 MiB 是构造参数默认值 | [`hccl_aiv.cc:L219-L225`](https://github.com/10wvw01/hcomm/blob/489a83f72b8abfb4beecf63c0ffb77ffd7f2d632/src/algorithm/impl/hccl_aiv.cc#L219-L225) |
