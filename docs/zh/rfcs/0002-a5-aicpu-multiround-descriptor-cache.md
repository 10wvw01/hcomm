# RFC：A5 AICPU MC2 多轮切片描述符缓存

- 起始日期：2026-07-24
- RFC PR 编号：待关联
- 相关 Issue：待关联
- 作者：待补充
- 状态：草案（编号已预留）

## 概要

本 RFC 为 A5 AICPU 上的 MC2 AllGather、ReduceScatter 多轮切片场景增加算子内描述符缓存。首轮按原路径构造并捕获 SDMA SQE 和 UDMA WQE/doorbell SQE，后续结构一致的轮次在缓存项上原位刷新本轮运行态字段，再单次写入当前 SQ slot；结构不一致或不满足缓存条件时，透明回退原完整构造路径。

缓存命中时不再次调用完整 SQE/WQE builder，也不为缓存额外构造一份描述符。但可变字段不只有地址：为保证硬件执行、profiling 和 Task Exception 正确，还必须刷新 taskId、token、notify、owner、PI 和跨环计数等字段。

## 1. 背景与动机

MC2 算子可通过一个 `HcclMsg` 的 `repeatCnt` 连续执行多轮切片。对 AllGather、ReduceScatter 的常规多轮切片，通信类型、连接、数据量、切片方式、归约类型和 SQE 配置通常不变，主要变化是输入、输出和通知地址。当前每轮仍重复执行切片计算、字段填充、SQE/WQE 构造及安全拷贝，AICPU 侧存在可消除的任务构造开销。

本方案利用“同一消息内任务拓扑稳定”的特点，将首轮真实描述符作为模板缓存。后续轮次先校验任务签名和调用顺序，再执行模板复制与动态字段刷新，从而减少重复构造工作，同时保持原任务提交、profiling 和异常定位语义。

## 2. 目标与范围

### 2.1 目标

1. 优化 A5 AICPU MC2 单算子内多轮切片的描述符构造开销。
2. 首轮只走一次原完整构造路径，后续命中轮不重复执行完整 builder。
3. profiling 开启时仍启用缓存，并保证每轮任务信息可正确关联。
4. 任意缓存失配均不影响算子正确性，当前消息自动回退完整构造。
5. 保持新旧 HCOMM 组合兼容，旧 HCOMM 不提供缓存符号时 MC2 正常执行。

### 2.2 本期范围

| 维度 | 本期范围 |
| --- | --- |
| 芯片与执行侧 | A5（Ascend 950）AICPU |
| 算子 | AllGather、ReduceScatter |
| 通信引擎 | SDMA、UDMA |
| 生命周期 | 单个 `HcclMsg`、单次算子调用内 |
| 缓存方式 | 首轮捕获，后续轮重放 |
| 尾轮 | 允许拆成独立 `HcclMsg`，独立建立缓存会话 |
| DFX | 支持 profiling 开启和 Task Exception |

### 2.3 非目标

- 不覆盖 DPU、RoCE、CCU、AIV 等路径。
- 不覆盖 AllReduce、AllToAll 等其他算子。
- 不做跨算子、跨消息或跨线程的长期缓存。
- 不为缓存命中率、缓存大小增加新的 profiling 上报。
- 不缓存 inline UDMA WQE，也不缓存紧随该 inline WQE 的 doorbell SQE。
- 不在本期处理同一 `HcclMsg` 内任务结构不同的尾轮；该场景由上层拆分独立消息。

## 3. 术语

| 术语 | 含义 |
| --- | --- |
| 描述符 | 本文对 RTSQ SQE 和 UDMA WQE 的统称 |
| 捕获轮 | `roundIndex == 0`，按原路径构造并记录模板 |
| 重放轮 | `roundIndex > 0`，校验签名后复制模板并刷新动态字段 |
| 签名 | 用于判断本轮任务结构是否与首轮一致的非地址字段集合 |
| fail-open | 缓存异常只关闭优化，通信任务继续走原完整构造路径 |

## 4. 总体设计

### 4.1 模块职责

| 仓库/模块 | 职责 |
| --- | --- |
| asc-devkit MC2 server | 判断算子、芯片和重复轮次；通过 dlsym 包装层管理消息级缓存会话与轮次边界 |
| HCOMM `base_comm/common/device` | 提供线程内缓存状态机、模板、签名数据结构和生命周期 C 接口 |
| HCOMM A5 RTSQ 适配 | 捕获/重放 SDMA SQE 和 UDMA doorbell SQE，刷新 taskId、地址或 PI |
| HCOMM A5 UDMA 适配 | 捕获/重放 64 B/128 B WQE，刷新地址、token、notify、owner 和 PI 状态 |

缓存状态机和组件间生命周期接口均放在 `base_comm/common/device`。A5 原始 SQE/WQE builder、描述符类型和
SQ ring 所有权当前只存在于 `legacy/ascend950` 旧流程，因此字段分类、捕获和重放适配必须放在 `RtsqA5` 和
`UbConnLite` 最终描述符写入点。legacy 中不定义生命周期接口、状态机或通用缓存策略。后续 A5 builder 迁入标准目录时，
这部分适配应随 builder 一并迁移。该改动是对“legacy 不持续演进”约束的兼容性能优化例外，需由 Maintainer 在代码评审中明确确认。

### 4.2 启用条件

以下条件同时满足时，MC2 server 尝试开启缓存：

1. `opType` 为 `HCCL_CMD_ALLGATHER` 或 `HCCL_CMD_REDUCE_SCATTER`。
2. `repeatCnt > 1`。
3. 设备类型为 A5/`DEV_TYPE_950`。
4. asc-devkit 通过 dlsym 解析到 HCOMM 提供的全部缓存生命周期符号。

不满足条件时不创建有效缓存会话，原执行路径不增加芯片查询之外的额外工作；非目标算子不会执行 A5 设备查询。

### 4.3 执行时序

```mermaid
sequenceDiagram
    participant M as MC2 Server
    participant C as Descriptor Cache
    participant B as SDMA/UDMA Path

    M->>C: Begin(repeatCnt)
    M->>C: BeginRound(0)
    M->>B: Launch round 0
    B->>B: 完整构造描述符
    B->>C: Capture(signature, template)
    M->>C: EndRound()

    loop round 1..N-1
        M->>C: BeginRound(roundIndex)
        M->>B: Launch current round
        B->>C: TryReplay(signature)
        alt 签名与顺序匹配
            C-->>B: cached template
            B->>B: 复制模板并刷新动态字段
        else 失配或不支持
            C-->>B: miss and disable session
            B->>B: 完整构造描述符
        end
        M->>C: EndRound()
    end
    M->>C: End()
```

`LaunchOpenAicpuKernelServer` 返回失败、函数提前返回或发生异常时，RAII 会话调用 `Abort()` 清理状态。缓存内部失配不作为算子错误上抛，而是进入 `DISABLED` 并由调用方完成原路径构造。

## 5. 接口设计

HCOMM 在 `base_comm/common/device` 导出以下内部 C 符号，asc-devkit 通过 dlsym 函数表管理缓存会话：

```cpp
HcclResult HcommAicpuDescCacheBegin(uint32_t repeatCount);
HcclResult HcommAicpuDescCacheBeginRound(uint32_t roundIndex);
HcclResult HcommAicpuDescCacheEndRound(void);
HcclResult HcommAicpuDescCacheEnd(void);
HcclResult HcommAicpuDescCacheAbort(void);
```

asc-devkit 的 `mc2_kernel_compat` 不声明或直调这些目标符号，而是在初始化时逐个执行 `dlsym`，保存函数指针。目标符号定义在
HCOMM 的 `libccl_kernel.so`中；`libmc2_server.so` 通过 `DT_NEEDED` 加载该库，所以使用 `libmc2_server.so` 句柄查找时可以遍历其依赖链。
只有 5 个符号全部解析成功且 `Begin` 成功时会话才生效；任一符号缺失会清空整组函数表。因此 asc-devkit
可与未实现该能力的旧 HCOMM 组合运行，并保持两仓独立编译。接口是组件间内部 ABI，不作为用户公开 API。

接口语义如下：

| 接口 | 语义 |
| --- | --- |
| `Begin` | 清理旧状态，设置消息总轮数 |
| `BeginRound` | 轮 0 进入捕获态，后续轮进入重放态并重置顺序游标 |
| `EndRound` | 校验本轮捕获/重放是否完整 |
| `End` | 正常结束并清理会话 |
| `Abort` | 异常或提前返回时无条件清理会话 |

## 6. 缓存数据结构与状态机

### 6.1 线程内实例

缓存使用 `thread_local AicpuDescCache`：

- 与执行当前 MC2 消息的 AICPU 线程绑定，无锁访问。
- `Begin` 清空上一消息内容，`End/Abort` 清空当前内容。
- 不允许跨算子复用模板。
- 本期假设描述符构造与生命周期接口运行在同一 AICPU 线程；若后续改为异步跨线程构造，需要重新设计会话传递方式。

### 6.2 状态

| 状态 | 含义 |
| --- | --- |
| `INACTIVE` | 无活动轮次，等待 `BeginRound` |
| `CAPTURE` | 首轮完整构造并记录模板 |
| `REPLAY` | 后续轮按首轮顺序重放 |
| `DISABLED` | 当前消息不再使用缓存，所有任务完整构造 |

以下情况进入 `DISABLED`：

- 轮次索引或生命周期顺序非法。
- 重放签名、任务种类或调用顺序不一致。
- 一轮结束时捕获为空、重放数量不完整，或 UDMA 数据 WQE 没有配对完成 doorbell。
- UDMA SQ 深度为 0、DWQE cache 已锁定、一次操作覆盖超过一圈 SQ。
- 捕获到不支持的 WQE 类型、非法 WQE 大小、地址偏移溢出或安全拷贝失败。

进入 `DISABLED` 后，不再写入或读取模板，但通信调用继续执行完整构造。

### 6.3 缓存项

每个缓存项包含：

- `AicpuDescCacheSignature`：任务类型、资源标识、数据量和结构属性。
- `rtsqSqe[64]`：SDMA 或 UDMA doorbell SQE 模板。
- `udmaWqes[]`：一个 UDMA API 调用生成的一个或多个 64 B/128 B WQE 模板。
- `localOffset/remoteOffset`：每个 WQE 相对本轮首地址的偏移。

UDMA 捕获直接从首轮已写入的 SQ ring 读取 WQE，不再次调用 builder。128 B WQE 跨 ring 尾部时分两段捕获和重放。

## 7. 签名与动态字段

### 7.1 签名原则

签名只包含决定任务结构和静态字段的属性，不包含每轮允许变化且会显式刷新的字段。

| 描述符 | 签名字段 |
| --- | --- |
| SDMA copy/reduce | 类型、`RtsqA5` 资源地址、数据量、opcode |
| UDMA read/write/reduce/with-notify | 类型、`UbConnLite` 资源地址、数据量、最大切片大小、SQE 配置、数据类型、归约操作 |
| UDMA doorbell | 类型、`RtsqA5` 资源地址、jettyId、funcId、dieId |

`resource` 指针保证模板只在同一个 RTSQ 或 UDMA connection 上重放。任务调用顺序通过全局重放游标校验，不能只凭局部签名乱序命中。

### 7.2 字段分类

| 描述符 | 可直接复用的主要静态字段 | 每轮必须刷新的字段 |
| --- | --- | --- |
| SDMA SQE | SQE type、opcode、长度、partId、credit、命名空间等控制位 | 完整 32 位 taskId 编码、源地址高低位、目的地址高低位 |
| UDMA 64 B WQE | opcode、tpn、远端 EID、排序/CQE/fence 配置、reduce 信息、SGE 长度和切片结构 | 本地 tokenId、本地地址、远端 tokenId/tokenValue、远端地址、owner、当前 ring 写入位置和 PI 跨环计数 |
| UDMA 128 B with-notify WQE | 64 B WQE 的静态字段及通知结构布局 | 64 B WQE 动态字段、notify tokenId/tokenValue、notify 地址、notifyData、owner、当前 ring 写入位置和 PI 跨环计数 |
| UDMA doorbell SQE | SQE type、mode、jettyId、funcId、dieId、credit | 完整 32 位 taskId 编码、piValue |

A5 RTSQ 将完整 taskId 分别编码到 header 的低 16 位和高 16 位字段。重放必须调用统一 task 字段刷新逻辑，不能只覆盖 16 位，否则 taskId 跨 `0xffff` 后 profiling 和 Task Exception 会关联到错误任务。

UDMA WQE 的 `owner` 与当前 PI 以及原 builder 的填充时序相关：64 B WQE 在 PI 推进前填充，128 B
with-notify WQE 在 PI 推进后填充。重放必须分别复现这两种时序。PI、`piDetourCount` 和实际写入 slot
同样取决于本轮 ring 位置，这些值即使地址不变也可能变化。因此“只刷新地址”不足以保证等价执行。

### 7.3 命中路径

SDMA 命中路径：

1. 将 64 B 缓存 SQE 复制到当前 RTSQ slot。
2. 刷新完整 taskId、源地址和目的地址。
3. 继续执行原 `RefreshInfo()`，推进 SQ tail 和 taskId。

UDMA 命中路径：

1. 整组校验缓存 WQE 数量、大小、通知参数和地址加法是否安全。
2. 在缓存项上原位刷新本地/远端地址和 token；with-notify 同时刷新通知字段。
3. 根据当前 PI 和 64 B/128 B 原 builder 时序刷新 owner，维护 `piDetourCount`。
4. 将刷新后的 64 B 或 128 B WQE 单次写入当前 ring slot；跨环时按两个 64 B slot 分段写入。
5. 推进 PI，后续 doorbell SQE 刷新 piValue 和 taskId。

命中过程不执行 `ProcessSlices`、`FillCommSqe`、`FillLocalSgeSqe`、`FillNotifySqe` 或完整 RTSQ builder。

## 8. 特殊场景

### 8.1 profiling 与 Task Exception

profiling 开启不关闭本缓存。正确性由以下机制保证：

- SDMA 和 UDMA doorbell 重放后仍执行原 `RefreshInfo()`。
- 每个重放 RTSQ SQE 刷新本轮完整 taskId。
- SQ tail、taskId 申请与 task manager 上报流程不变。
- UDMA 数据 WQE 按当前 PI 写入，doorbell 使用当前 PI。

本期不增加缓存专属 profiling 事件，因此不会引入额外的逐 WQE 上报开销。

### 8.2 inline notify

独立 notify 使用 inline UDMA WQE，inline data 本身可能逐轮变化，且当前缓存模板以本地/远端 buffer 偏移重放，不适用于 inline payload。处理规则为：

1. inline WQE 始终走原完整构造。
2. 发现 inline WQE 后抑制本组 doorbell 的缓存捕获/重放。
3. 同一 doorbell 前已经完成的普通 UDMA 数据 WQE仍可缓存。
4. doorbell 提交后清除抑制状态，后续任务可继续缓存。

### 8.3 尾轮

若尾轮数据量或任务结构与前序轮不同，上层将尾轮拆成独立 `HcclMsg`。每个消息单独执行 `Begin/End`，因此尾轮不会错误命中前一消息模板。若未拆分且签名发生变化，缓存会在失配点自动禁用并回退，但该方式不作为本期约定的性能路径。

### 8.4 异常与提前返回

MC2 server 使用 RAII 管理会话。以下路径都会调用 `Abort`：

- `LaunchOpenAicpuKernelServer` 返回失败。
- 循环中任意 `CHK_RET` 导致提前返回。
- C++ 异常展开离开 `Orchestrate`。

`Abort` 只清理软件缓存，不修改已经构造或提交的硬件任务。

## 9. 兼容性

### 9.1 版本组合

| asc-devkit | HCOMM | 行为 |
| --- | --- | --- |
| 新 | 新 | 满足启用条件时使用缓存 |
| 新 | 旧 | dlsym 函数表不完整，走原路径 |
| 旧 | 新 | 不调用生命周期接口，HCOMM 缓存保持 inactive，走原路径 |

### 9.2 非目标路径

缓存类默认 inactive。即使 SDMA/UDMA 适配代码被其他算子或非 MC2 路径调用，`TryReplay` 返回 miss、`Capture` 不执行，行为与改造前一致。

## 10. 测试方案

### 10.1 单元测试

| 类别 | 用例 |
| --- | --- |
| 状态机 | 首轮捕获、多轮按序重放、结束清理 |
| 回退 | 签名不一致后禁用当前会话并返回 miss |
| inline | inline notify 只抑制对应 doorbell 缓存 |
| SDMA | 重放刷新 64 位源/目的地址，taskId 跨 `0xffff` 后高低位正确 |
| UDMA doorbell | 重放刷新 PI 和完整 taskId |
| UDMA 128 B | with-notify 跨 ring 尾部重放正确 |
| UDMA 动态字段 | 本地/远端地址、token、notify、notifyData、owner、PI 和跨环计数正确 |

### 10.2 构建验证

- HCOMM AICPU 交叉编译：缓存核心、A5 RTSQ、A5 UDMA、标准目录生命周期导出接口。
- asc-devkit device 目标：`mc2_server_decoupler` 和 `mc2_kernel_compat`。
- 检查 HCOMM `libccl_kernel.so` 生成 5 个全局强定义；`libmc2_kernel_compat.so` 不生成对目标符号的未定义引用，并通过 dlsym 包装层调用。
- 分别用包含和不包含 5 个符号的目标 DSO 验证整组函数表启用与兼容回退。

### 10.3 板端功能与性能

功能验证至少覆盖：

1. AllGather、ReduceScatter 各一组 SDMA 和 UDMA 多轮切片。
2. profiling 关闭与开启两种配置。
3. taskId 跨 16 位边界、UDMA PI 跨 ring 边界。
4. 独立 inline notify、尾轮独立消息。
5. 注入签名变化，确认结果正确且自动回退。
6. 新 asc-devkit 搭配旧 HCOMM，确认兼容运行。

性能验证对比改造前后 AICPU 侧每轮任务构造耗时、算子端到端耗时和通信带宽。首轮包含捕获开销，应分别统计首轮和重放轮；验收阈值由板端基线数据确定。

## 11. 风险评估

| 风险 | 应对 |
| --- | --- |
| 漏刷新动态字段导致任务错误 | 明确字段表，针对 taskId、token、notify、owner/PI 增加定向 UT |
| 任务结构变化仍命中 | 签名和全局顺序双重校验，失配即禁用 |
| UDMA 环绕覆盖或 128 B 跨环错误 | 限制单操作 WQEBB 不超过 SQ depth，整组预校验后再写 ring |
| 异常后缓存污染下一算子 | RAII `Abort` 与下一次 `Begin` 双重清理 |
| 新旧组件符号不匹配 | 5 个生命周期接口通过 dlsym 全量解析，任一缺失即清空整组函数表 |
| 缓存本身引入过多开销 | 首轮捕获、后续直接模板复制；不增加逐任务 profiling |

## 12. 替代方案

### 12.1 每轮重新构造

实现最简单、风险最低，但无法消除本需求关注的重复切片和字段填充开销，不采用。

### 12.2 只缓存算法层任务参数

仍需进入 SDMA/UDMA builder 构造最终描述符，收益有限；同时无法直接复用首轮已验证的硬件描述符布局，不采用。

### 12.3 整块 SQ 内存按固定偏移复制，只刷新地址

复制开销低，但无法正确处理 taskId、token、notify、owner、PI、跨环和 inline notify，也难以在任务结构变化时安全回退，不采用。

### 12.4 跨算子长期缓存

可能进一步减少首轮捕获开销，但需要解决资源生命周期、地址注册变化、并发、失效和内存上限，超出本期范围。

## 13. 开放问题

1. 板端性能验收阈值和基准模型待补充。
2. RFC 作者、关联 Requirement Issue 和 PR 编号待补充。
3. 后续是否扩展到其他算子、通信引擎或跨算子缓存，需要基于本期命中率与板端数据单独评审。

---

## 评审记录

评审过程在 PR 评论区进行，详细评审意见请参阅对应 PR 评论。
