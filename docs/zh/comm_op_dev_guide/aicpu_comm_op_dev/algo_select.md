# 算法选择

## 总体介绍

当前代码使用“**按算子类型注册选择器，再由选择器根据执行条件匹配具体算法**”的方式完成算法选择，不再按少量固定拓扑标签进行简单分支。

算法选择统一进入 `Selector`，然后按照通信引擎分别调用 CCU、AIV 或 AICPU 的算法选择接口。每个算子在对应接口中根据 `topo level` 层数和 `dataSize` 选择具体算法；CCU 和 AIV 未匹配到算法时回退到 AICPU。

```mermaid
flowchart TD
    S[Selector] --> C[CCU<br/>SelectCcuMsAlgo / SelectCcuScheduleAlgo<br/>根据 topo level 和 dataSize 选择算法]
    S --> V[AIV<br/>SelectAivAlgo<br/>根据 topo level 和 dataSize 选择算法]
    S --> A[AICPU<br/>SelectAicpuAlgo<br/>根据 topo level 和 dataSize 选择算法]

    C -- 未匹配 --> A
    V -- 未匹配 --> A

    C -- 匹配 --> R[返回算法名称]
    V -- 匹配 --> R
    A -- 匹配 --> R
    A -- 未匹配 --> X[返回不支持]
```

## 主要选择条件

不同算子的选择细节由各自的 `AutoSelector` 实现，但总体会考虑以下信息：

- **算子类型**：AllGather、AllReduce、Broadcast、ReduceScatter 等算子分别注册自己的选择器，选择结果仅在该算子的实现集合内产生。
- **执行模式与引擎能力**：CCU 和 AIV 未匹配到算法时回退到 AICPU。`AIV_ONLY` 是例外，未匹配时直接返回不支持。
- **拓扑层数和拓扑类型**：各算子的 `SelectCcuMsAlgo`、`SelectCcuScheduleAlgo`、`SelectAivAlgo` 和 `SelectAicpuAlgo` 接口根据 `topo level` 层数及各层拓扑类型选择候选算法。
- **数据规模**：上述选择接口同时根据单 rank `dataSize`、总数据量和 rank 数选择适合不同数据规模的算法。
- **数据类型和归约类型**：部分引擎或算法不支持特定数据类型、原地操作或归约类型，选择器会跳过不满足约束的实现。
- **外部配置**：选择器会读取算法和执行模式相关配置，但配置仍需满足当前算子、拓扑和硬件能力的约束。

## 选择结果

选择器返回的是已注册的具体算法名称，例如基于 Mesh1D、NHR、并行、串行或多层拓扑组合的实现名称，而不是笼统的拓扑标签。后续流程根据该名称完成以下操作：

1. 确定实际通信引擎。
2. 生成以“算子 + 算法”为粒度的资源 Tag。
3. 从执行器注册表中获取对应执行器。
4. 由执行器计算拓扑层级、Thread、Notify、Channel 和通信内存等资源需求。

如果开发的是只有一种固定算法的自定义算子，可以不引入完整的选择器框架，直接进入资源计算和 Kernel 下发流程；如果同一算子需要适配多种拓扑或数据规模，则应将判断逻辑放入对应的选择器中。

> 特殊场景：MC2 只执行指定优先级的 CCU 选择器，未匹配时直接返回不支持，不进入上述通用回退流程。另外，部分特定 AllToAll 拓扑会强制尝试 `AIV_ONLY`，未匹配时同样不回退到 AICPU。
