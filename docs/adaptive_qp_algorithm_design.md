# 自适应 QP 数算法方案设计文档

## 一、问题背景

### 1.1 核心问题

`host_cpu_roce_channel.cc` 中 RDMA 多 QP 机制，在以下场景带宽不如单 QP：
- 数据量小 + QP 数配置大
- 数据量大 + QP 阈值配置小

根因：当前 `CalcQpTile` 仅基于静态阈值 `multiQpThreshold`，三个根本缺陷：
1. 仅基于数据量阈值，不考虑 QP 开销
2. 阈值是静态配置，不适应不同网络环境
3. 均分策略，不考虑 QP 间带宽差异

### 1.2 当前代码关键位置

| 文件 | 关键代码 | 说明 |
|------|---------|------|
| `host_cpu_roce_channel.cc` | `CalcQpTile` (L1066) | 当前自适应 QP 数算法 |
| `host_cpu_roce_channel.cc` | `WriteWithNotify` (L1109) | 调用 CalcQpTile 的入口 |
| `host_cpu_roce_channel.cc` | `PostRdmaOp` (L1228) | 调用 CalcQpTile 的另一个入口 |
| `host_cpu_roce_channel.cc` | `WaitForFenceCompletion` (L1383) | fence 完成轮询 |
| `host_cpu_roce_channel.cc` | `ChannelFence` (L1443) | fence 入口 |
| `host_cpu_roce_channel.cc` | `NotifyWait` (L929) | 通知等待 |
| `host_cpu_roce_channel.cc` | `BuildConnection` (L191) | QP 创建（初始化阶段固定） |
| `host_cpu_roce_channel.h` | `dfxCallback_` (L170) | 性能数据回调 |
| `task_param.h` | `TaskParam` (L118) | 性能数据结构（beginTime/endTime） |
| `task_profiling.cc` | `DURATION_RDMA_BANDWIDTH_MB` | RDMA 带宽估算 12 GB/s |
| `task_profiling.cc` | `DURATION_RDMA_FIXED` | RDMA 固定开销 7 μs |

### 1.3 当前 CalcQpTile 逻辑

```cpp
HcclResult HostCpuRoceChannel::CalcQpTile(const uint64_t len, const uint32_t qpCount,
    uint32_t &actualQpCount, uint64_t &tileLen, uint64_t &tileLenTail)
{
    actualQpCount = qpCount;
    tileLen = len / qpCount;
    tileLenTail = len - (qpCount - 1) * tileLen;
    if ((qpCount > 1) && (tileLen < channelDesc_.roceAttr.multiQpThreshold)) {
        uint32_t adaptiveQpNum = (len - 1) / channelDesc_.roceAttr.multiQpThreshold + 1;
        actualQpCount = std::min(adaptiveQpNum, qpCount);
        tileLen = len / actualQpCount;
        tileLenTail = len - (actualQpCount - 1) * tileLen;
    }
    return HCCL_SUCCESS;
}
```

### 1.4 当前空转 QP 问题

当前代码中，actualQpCount < qpCount 时，空转 QP 发送 wrLen=0 的 RDMA_WRITE_WITH_IMM：

```cpp
for (uint32_t i = 0; i < qpInfo.size(); i++) {
    if (i < actualQpCount - 1) { wrLen = tileLen; }
    else if (i == actualQpCount - 1) { wrLen = tileLenTail; }
    else { wrLen = 0; }  // 空转 QP！仍然调用 PostAndCheckSend
    CHK_RET(PostAndCheckSend(qpInfo[i].qp, i, __func__, writeWithNotifyWr));
}
```

空转 QP 开销估算（每个空转 QP ≈ 2~3 μs）：

| 场景 | 数据传输时间 | 空转 QP 数 | 空转开销 | 占比 |
|------|-------------|-----------|---------|------|
| 4KB, N=8, actual=2 | ~0.3 μs | 6 | ~15 μs | **50倍** |
| 64KB, N=8, actual=2 | ~5 μs | 6 | ~15 μs | **3倍** |
| 1MB, N=8, actual=4 | ~83 μs | 4 | ~10 μs | ~12% |
| 4MB, N=8, actual=8 | ~333 μs | 0 | 0 | 0% |

---

## 二、方案设计决策汇总

| # | 问题 | 决策 | 备注 |
|---|------|------|------|
| 1 | 核心问题 | 静态阈值导致 QP 数不是最优值，带宽低于单 QP | |
| 2 | 优化目标 | 最大化有效带宽 | |
| 3 | 决策时机 | 混合方案：冷启动用解析模型，运行时用查表 | |
| 4a | 带宽测量 | `len / fence_time`，自然捕捉双向竞争 | fence_time = ChannelFence 的耗时 |
| 5 | 滑动窗口 | 可配置长度，默认待实测确定 | |
| 6 | 在线学习方法 | 直接查表法，后续可延展到 LS 回归或梯度下降 | |
| 7 | lenRange 分段 | 等比分段（×4），7~8 个分段 | `lenRangeIdx = floor(log4(len))` |
| 8 | 冷启动参数 | 硬编码默认值 | BW_peak=12GB/s, t_fixed=7μs, t_qp_overhead≈1μs, β≈1.0 |
| 9 | 探索策略 | 不需要主动探索，保守调整 | |
| 10 | 时延建模 | `T(n,len) = t_fixed + n×t_qp_overhead + len×(n+β)/(BW_peak×n)` | |
| 11 | 带宽模型 | 饱和曲线 `BW(n) = BW_peak × n/(n+β)` | β 与 NIC lbValue 负载均衡机制关联 |
| 11a | 最优 QP 数公式 | `n* = sqrt(β × len / (BW_peak × t_qp_overhead))` | |
| 12 | 参数开销 | 2 硬编码 + 8 段查表，<1KB 内存，<1μs 计算 | |
| 12a | 查表更新策略 | 加权平均更新（weight=0.7） | |
| 13a | 多次 WriteWithNotify | 累加总 len / fenceTime，记录主导 QP 数 | |
| 15 | QP 数固定架构 | 修正方案 A：消除空转 + 1个IMM | 见下文详细设计 |

---

## 三、时延模型

### 3.1 端到端时延分解

```
WriteWithNotify(len) 端到端流程：

① 软件准备阶段（CPU 侧）  T_sw_prepare
   ├─ FindLocalBuffer / FindRemoteBuffer  → 查找 MR 索引
   ├─ CalcQpTile                           → 计算 QP 数和数据切分
   ├─ PrepareWriteWrResource               → 构造 WR 结构体
   └─ for loop: ibv_post_send × n          → 提交 n 个 WR

② 网卡处理阶段（NIC 侧）  T_nic
   ├─ WR → WQE 转换（doorbell 写入）
   ├─ n 个 QP 的 WQE 排队调度
   └─ RDMA WRITE 数据传输（PCIe → NIC → 网络 → 对端 NIC）

③ 完成确认阶段（CPU 侧）  T_cqe_poll
   ├─ WaitForFenceCompletion → 轮询 n 个 sendCq
   └─ ibv_poll_cq × n         → 等待所有 CQE 返回

总时延 = T_sw_prepare + T_nic + T_cqe_poll
```

### 3.2 参数化时延模型

```
T_total(n, len) = t_fixed + n × t_qp_overhead + len × (n + β) / (BW_peak × n)

参数含义：
  t_fixed       = 软件固定准备时间（≈7 μs，代码仓参考值）
  t_qp_overhead = 每个额外 QP 的开销（≈1 μs，含 ibv_post_send + CQE 轮询）
  BW_peak       = NIC 峰值带宽（≈12 GB/s，代码仓参考值）
  β             = 饱和系数（≈1.0，与 NIC lbValue 负载均衡机制关联）
```

### 3.3 有效带宽模型

```
BW_eff(n, len) = len / T_total(n, len)
               = len × BW_peak × n / (t_fixed × BW_peak × n + n² × t_qp_overhead × BW_peak + len × (n + β))
```

### 3.4 最优 QP 数推导

```
∂BW_eff/∂n = 0 → n* = sqrt(β × len / (BW_peak × t_qp_overhead))

约束：1 ≤ n* ≤ maxQpCount
```

物理含义：
- 最优 QP 数与数据量 len 的平方根成正比（数据越大，需要更多 QP）
- 最优 QP 数与饱和系数 β 的平方根成正比（β 越大，需要更多 QP 来克服饱和）
- 最优 QP 数与 QP 开销 t_qp_overhead 的平方根成反比（开销越大，越少 QP）

---

## 四、带宽饱和曲线模型

### 4.1 模型形式

```
BW_total(n) = BW_peak × n / (n + β)
```

- n=1: BW = BW_peak / (1+β) ≈ BW_peak/2（β=1 时）
- n=2: BW = BW_peak × 2/3
- n→∞: BW → BW_peak（饱和）

### 4.2 β 的物理意义

β 与 NIC 内部负载均衡机制（lbValue）关联：

```
BuildConnection 中：
  qpInfo.lbValue = i % loadBalancingMax_

lbValue 将 QP 映射到 NIC 内部不同物理发送路径
β 代表路径调度竞争系数：
  - lbMax 很大（很多物理路径）→ β 较小 → 少量 QP 就能获得高带宽
  - lbMax 很小（少量物理路径）→ β 较大 → 需要更多 QP 但收益递减更快
```

### 4.3 业界研究对比

| 方向 | 代表工作 | 与我们的区别 |
|------|---------|-------------|
| QP 可扩展性 | StaR (ICNP'21)、ERD | 我们关注同一连接内多 QP 的最优数量 |
| QP 多路复用 | 北邮 LQP→PQP 专利 | 我们关注物理 QP 数对带宽的影响 |
| 多路径传输 | 子 QP 多路径专利、腾讯 TRMT/DeepEP | 他们关注网络层多路径，我们关注 NIC 内部多路径 |
| NIC 内部流水线负载均衡 | 云豹智能 RDMA 引擎专利 | 他们只做负载均衡，没有建模最优 QP 数 |
| RDMA 拥塞控制 | DCQCN-p | 我们关注单连接内多 QP 的带宽优化 |

**创新性确认**：业界没有建立"多 QP 带宽饱和曲线模型"或推导"最优 QP 数解析公式"的研究。

---

## 五、双层决策架构

### 5.1 冷启动阶段（查表为空）

```
CalcQpTile_Adaptive(len, maxQpCount):
  n_star = sqrt(β × len / (BW_peak × t_qp_overhead))
  actualQpCount = clamp(round(n_star), 1, maxQpCount)
```

### 5.2 稳定运行阶段（查表有数据）

```
CalcQpTile_Adaptive(len, maxQpCount):
  lenRangeIdx = floor(log4(len))
  if lookupTable[lenRangeIdx].samples >= MIN_SAMPLES:
    actualQpCount = lookupTable[lenRangeIdx].bestQpCount
  else:
    // 回退到解析模型
    n_star = sqrt(β × len / (BW_peak × t_qp_overhead))
    actualQpCount = clamp(round(n_star), 1, maxQpCount)
```

### 5.3 查表结构

```
8段等比分段（×4）：
  0~4KB, 4KB~16KB, 16KB~64KB, 64KB~256KB,
  256KB~1MB, 1MB~4MB, 4MB~16MB, 16MB~∞

每段3字段：bestQpCount, bestBW, samples
总内存：~192 字节
```

### 5.4 查表更新流程（ChannelFence 完成后）

```
UpdateLookupTable(totalLen, dominantQpCount, fenceTime):
  measuredBW = totalLen / fenceTime
  lenRangeIdx = floor(log4(totalLen))
  entry = lookupTable[lenRangeIdx]

  if entry.samples == 0:
    entry.bestQpCount = dominantQpCount
    entry.bestBW = measuredBW
  else:
    if measuredBW > entry.bestBW:
      entry.bestBW = measuredBW × 0.7 + entry.bestBW × 0.3
      entry.bestQpCount = dominantQpCount
    else:
      entry.bestBW = entry.bestBW × 0.7 + measuredBW × 0.3
      // bestQpCount 不变
  entry.samples += 1
```

---

## 六、通知机制改造（修正方案 A）

### 6.1 核心思路

将"发通知"从 WriteWithNotify 移到 ChannelFence，消除空转 QP 开销：

```
当前：
  WriteWithNotify = 提交数据 + 提交 N 个 IMM（含空转）
  ChannelFence    = 等完成
  NotifyWait      = 等 N 个 IMM

修正方案 A：
  WriteWithNotify = 只提交 actualQpCount 个 RDMA_WRITE（无 IMM，无空转）
  ChannelFence    = 等完成 + 发1个 RDMA_WRITE_WITH_IMM(0字节)
  NotifyWait      = 等1个 IMM
```

### 6.2 上层调用方式不变

```
上层调用顺序完全不变：
  WriteWithNotify(len) → ChannelFence() → NotifyWait()

变化只在三个函数的内部实现，对上层完全透明。
```

### 6.3 数据完整性保证

```
ChannelFence 内部：
  1. WaitForFenceCompletion()
     → 确认所有 RDMA_WRITE 的 sendCQE 已返回
     → 所有数据已写入对端内存 ✓

  2. 发1个 RDMA_WRITE_WITH_IMM(0字节)
     → IMM 到达对端时，数据早已写入 ✓
     → 接收端收到 IMM = "所有数据已就绪" ✓
```

### 6.4 为什么1个 IMM 足够

每个 QP 的 RDMA_WRITE_WITH_IMM 保证**该 QP 上的数据已写入对端内存**后才产生 IMM 通知。但跨 QP 无排序保证，所以不能只发 actualQpCount 个 IMM（最后一个 QP 的 IMM 到达时，其他 QP 的数据可能还没写入）。

解决方案：先 WaitForFenceCompletion（确认所有数据写入），再发1个纯通知 IMM。

### 6.5 性能对比

| 场景 | 当前方案 | 修正方案 A | 提升 |
|------|---------|-----------|------|
| 4KB, N=8, actual=2 | ~12 μs | ~3.5 μs | **71%** |
| 64KB, N=8, actual=2 | ~20 μs | ~7 μs | **65%** |
| 1MB, N=8, actual=4 | ~97 μs | ~87 μs | ~10% |
| 4MB, N=8, actual=8 | ~333 μs | ~333 μs | 0% |

### 6.6 流水线化保持

修正方案 A 保持非阻塞语义，不破坏流水线化：

```
WWN1: 提交 data WR ≈ 2 μs       ← 非阻塞
WWN2: 提交 data WR ≈ 2 μs       ← 非阻塞，NIC 流水线化
WWN3: 提交 data WR ≈ 2 μs       ← 非阻塞，NIC 流水线化
CF:   fence + IMM ≈ 83 + 1 = 84 μs ← 阻塞，但只1次
总耗时 ≈ 90 μs ← 与当前几乎相同！
```

---

## 七、性能开销评估

| 指标 | 冷启动阶段 | 稳定运行阶段 |
|------|-----------|-------------|
| 计算耗时 | ~1 μs（1次 sqrt） | ~0.1 μs（1次查表） |
| 内存 | ~192 字节 | ~192 字节 |
| 与当前方案对比 | 多 1 μs | 几乎相同 |

---

## 八、延展方向

1. 查表法 → LS 回归（在线学习 β 和 t_qp_overhead）
2. LS 回归 → 梯度下降（增量式参数更新）
3. 均分切分 → 非均分切分（基于 QP 带宽差异）
4. 单连接优化 → 跨连接协同（全局 QP 数分配）

---

## 九、待解决问题

### 9.1 上层调用代码验证

需要查看上层调用代码确认修正方案 A 的可行性：
- 文件：`M:\Users\y00648341\Desktop\codehub\hccl-ccu\src\ops\op_common\template\wrapper\dpu_alg_data_trans_wrapper.cc`
- 需确认：WriteWithNotify → ChannelFence → NotifyWait 的调用顺序是否固定

### 9.2 实现细节（编码阶段处理）

- 线程安全：lookupTable 可能被多线程并发读写
- 降级策略：在线学习导致带宽下降时回退到原始方案
- 非均分切分：当前均分 tileLen = len / n，是否需要非均分
- 环境变量配置：β、t_qp_overhead、窗口长度等是否需要环境变量

### 9.3 实测标定

- β 的实际值需要实测标定（不同 NIC 型号可能不同）
- t_qp_overhead 的实际值需要实测标定
- 查表窗口长度的最优值需要实测确定
- 加权平均的 weight 参数需要实测调优

---

## 十、创新点总结

| 创新点 | 业界现状 | 我们的贡献 |
|--------|---------|-----------|
| 多 QP 带宽饱和曲线模型 | 无 | `BW(n) = BW_peak × n/(n+β)`，β 与 lbValue 关联 |
| 最优 QP 数解析公式 | 无 | `n* = sqrt(β × len / (BW_peak × t_qp_overhead))` |
| 双层决策架构（解析模型+在线学习） | 无 | 冷启动用解析模型，运行时用查表法校正 |
| NIC 负载均衡纳入带宽模型 | 云豹智能只做负载均衡，未建模 | lbValue → β 参数化 |
| 通知机制改造（消除空转 + 1个IMM） | 无 | WriteWithNotify 只发数据，ChannelFence 发1个IMM |