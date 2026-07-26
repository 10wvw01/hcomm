# HCCL AllGather 代码串讲（核心内容）

> 源码基线：`10wvw01/hcomm`，tag：`v9.0.0`
>
> 场景：**910B、单机 8 卡、8 卡之间 HCCS 全互联**。
>
> 本文只保留能回答一个问题的核心源码：**HcclAllGatherInner 最终为什么走 Mesh，而不是 Ring？**
>
> 所有源码行号均以 `v9.0.0` tag 为准。

---

# 1. 开场直接给结论

在 **910B、单机 8 卡、HCCS 全互联**条件下，传统 HCCL CollAlg 路径的 Level0 最终选择：

```text
ALG_LEVEL0_NP_MESH
```

不是 Ring。

普通 `OP_BASE` 且没有命中 AIV 优化时，最终调用链为：

```text
HcclAllGatherInner
    ↓
AllGatherOutPlace
    ↓
ALG_LEVEL0_NP_MESH
    ↓
TOPO_TYPE_NP_MESH
    ↓
AllGatherOperator::SelectAlgfor910B
    ↓
AllGatherMeshOpbaseExecutor
    ↓
COMM_TAG_MESH
    ↓
TEMPLATE_ALL_GATHER_MESH_DIRECT
    ↓
每个 Rank 直接从其他 7 个 peer 获取对应数据
```

整个串讲最关键的一句话是：

> **8 卡时源码确实会先把 Level0 临时赋成 `ALG_LEVEL0_8P_RING`，但 910B + HCCS 全互联条件随后成立，又把它覆盖成 `ALG_LEVEL0_NP_MESH`。所以最终结果是 Mesh。**

---

# 2. 第一处：HcclAllGatherInner 只是入口，算法不在这里决定

**文件**：`src/framework/op_base/src/op_base.cc`  
**函数**：`HcclAllGatherInner`  
**范围**：`v9.0.0 L2501-L2601`  
**重点**：`L2578` 设置 OP_BASE，`L2584` 调用 `AllGatherOutPlace`

```cpp
CHK_RET_AND_PRINT_IDE(
    SetWorkflowMode(HcclWorkflowMode::HCCL_WORKFLOW_MODE_OP_BASE),
    tag.c_str());

...

CHK_RET_AND_PRINT_IDE(
    hcclComm->AllGatherOutPlace(
        tag, sendBuf, recvBuf, sendCount, dataType, stream),
    tag.c_str());
```

这里现场只需要讲：

> `HcclAllGatherInner` 把传统路径设置成 OP_BASE，然后进入 `AllGatherOutPlace`。这里还没有决定 Ring 或 Mesh。

`HcclAllGatherInner` 前面还存在：

```cpp
HCCLV2_FUNC_RUN(HcclAllGatherV2(...));
```

所以本文下面闭环证明的是 **继续进入 `hcclComm->AllGatherOutPlace` 的传统 CollAlg 路径**。不要把该结论未经验证直接套到 V2 内部实现。

---

# 3. 第二处：单机 8 卡 HCCS 全互联，会被统计成 56 个 HCCS pair

## 3.1 每个 aggregation 有 8 张卡

**文件**：`src/framework/communicator/impl/hccl_communicator_attrs_host.cc`  
**函数**：`HcclCommunicatorAttrs::SetInnerServerAverageDevice`  
**范围**：`v9.0.0 L230-L266`

关键代码：

```cpp
if (deviceType_ == DevType::DEV_TYPE_910B && !isConnectedWithHCCS) {
    deviceNumPerAggregation_ = deviceNumPerServer_ / FACTOR_NUM_TWO;
} else {
    deviceNumPerAggregation_ = deviceNumPerServer_;
}
```

当前是 8 卡且全部 HCCS 互联：

```text
deviceNumPerServer_ = 8
isConnectedWithHCCS = true

=> deviceNumPerAggregation_ = 8
```

## 3.2 HCCS pair 数量是 56，不是 28

**文件**：`src/framework/common/src/topo/topoinfo_parse.cc`  
**函数**：`TopoInfoParse::GetServerInnerLinkInfo`  
**范围**：`v9.0.0 L105-L140`  
**重点**：`L121-L130`

```cpp
for (auto &it_local : serverInnerInfo) {
    for (auto &it_dest : serverInnerInfo) {
        if (it_local.devicePhyId == it_dest.devicePhyId) {
            continue;
        }

        LinkTypeInServer linkType;
        CHK_RET(hrtGetPairDeviceLinkType(
            it_local.devicePhyId,
            it_dest.devicePhyId,
            linkType));

        pairLinkCounter[static_cast<u32>(linkType)]++;
    }
}
```

这里统计的是有方向的：

```text
Rank0 → Rank1
Rank1 → Rank0
```

都会分别计数。

所以 8 卡 HCCS 全互联：

```text
pairLinkCounter[HCCS_TYPE]
= 8 × (8 - 1)
= 56
```

这就是后面 Mesh 判断条件需要的关键输入。

---

# 4. 第三处，也是最关键的一处：8P_RING 被 NP_MESH 覆盖

**文件**：`src/algorithm/impl/alg_configurator.cc`  
**函数**：`AlgConfigurator::GetDefaultAlgoLevel0Module`  
**范围**：`v9.0.0 L370-L403`  
**重点**：

- `L373-L375`：8 卡先赋值 `ALG_LEVEL0_8P_RING`
- `L385-L392`：910B HCCS 全连接再覆盖成 `ALG_LEVEL0_NP_MESH`

先看第一段：

```cpp
u32 deviceNumPerAggregation = topoAttr_.deviceNumPerAggregation;

if (deviceNumPerAggregation == DEVICE_EIGHT) {
    algType = AlgTypeLevel0::ALG_LEVEL0_8P_RING;
}
```

当前 `deviceNumPerAggregation = 8`，所以执行到这里时：

```text
algType = ALG_LEVEL0_8P_RING
```

但是函数没有结束，紧接着还有：

```cpp
if ((topoAttr_.pairLinkCounter[
        static_cast<u32>(LinkTypeInServer::HCCS_TYPE)] ==
        deviceNumPerAggregation * (deviceNumPerAggregation - 1)
     ||
     topoAttr_.pairLinkCounter[
        static_cast<u32>(LinkTypeInServer::HCCS_TYPE)] ==
        FACTOR_NUM_TWO * deviceNumPerAggregation *
        (deviceNumPerAggregation - 1))
    && topoAttr_.deviceType == DevType::DEV_TYPE_910B) {

    algType = AlgTypeLevel0::ALG_LEVEL0_NP_MESH;
}
```

把当前场景代进去：

```text
deviceNumPerAggregation = 8
pairLinkCounter[HCCS_TYPE] = 56
deviceType = DEV_TYPE_910B

8 × (8 - 1) = 56
```

条件完全成立，因此发生覆盖：

```text
ALG_LEVEL0_8P_RING
        ↓ override
ALG_LEVEL0_NP_MESH
```

**这就是证明“最终不是 Ring，而是 Mesh”的决定性源码。**

串讲时这一段一定重点讲，不要看到前面的 `8P_RING` 就停止分析。

---

# 5. 第四处：NP_MESH 进入 910B AllGather 的 Mesh Executor

## 5.1 AlgType 转成 TopoType

**文件**：`src/algorithm/impl/alg_configurator.cc`  
**函数**：`AlgConfigurator::GetTopoTypeByAlgType`  
**范围**：`v9.0.0 L442-L490`  
**重点**：`L470-L472`

```cpp
case AlgTypeLevel0::ALG_LEVEL0_NP_MESH:
    topoType = TopoType::TOPO_TYPE_NP_MESH;
    break;
```

所以：

```text
ALG_LEVEL0_NP_MESH
    ↓
TOPO_TYPE_NP_MESH
```

## 5.2 910B selector 明确区分 Mesh 和 Ring

**文件**：`src/algorithm/impl/operator/all_gather_operator.cc`  
**函数**：`AllGatherOperator::SelectAlgfor910B`  
**范围**：`v9.0.0 L130-L244`  
**重点**：`L134-L136`、`L202-L224`

```cpp
bool isMeshTopo =
    topoType_ == TopoType::TOPO_TYPE_NP_MESH ||
    topoType_ == TopoType::TOPO_TYPE_4P_MESH ||
    topoType_ == TopoType::TOPO_TYPE_2P_MESH ||
    topoType_ == TopoType::TOPO_TYPE_1P_MESH;

bool isRingTopo =
    topoType_ == TopoType::TOPO_TYPE_NP_SINGLE_RING;
```

当前：

```text
topoType_ = TOPO_TYPE_NP_MESH

=> isMeshTopo = true
=> isRingTopo = false
```

普通非 AIV 的 OP_BASE + 单 Mesh 场景继续进入：

```cpp
} else if (isMeshTopo) {
    if (workflowMode_ == HcclWorkflowMode::HCCL_WORKFLOW_MODE_OP_BASE) {
        if (isSingleMeshAggregation_) {
            algName = "AllGatherMeshOpbaseExecutor";
        }
    }
    ...
} else if (isRingTopo) {
    algName = "AllGatherRingExecutor";
}
```

因此普通路径最终是：

```text
AllGatherMeshOpbaseExecutor
```

而不是：

```text
AllGatherRingExecutor
```

> 补充：如果开启 AIV 且满足数据类型/大小条件，可能选择 `AllGatherMeshAivSmallCountExecutor` 或 `AllGatherMeshAivExecutor`。这会改变具体 Executor，但不改变当前 Level0 属于 Mesh family 的结论。

---

# 6. 第五处：最终执行的确实是 Mesh Direct，不是只改了个名字

## 6.1 Executor 明确声明 COMM_TAG_MESH

**文件**：`src/algorithm/impl/coll_executor/coll_all_gather/coll_all_gather_mesh_opbase_executor.cc`  
**函数**：`CollAllGatherMeshOpbaseExecutor::CalcLevel0CommInfo`  
**范围**：`v9.0.0 L56-L63`

```cpp
CommParaInfo commParaLevel0(
    COMM_LEVEL0,
    CommType::COMM_TAG_MESH);
```

这里已经明确是：

```text
COMM_TAG_MESH
```

## 6.2 KernelRun 使用 Mesh Direct 模板

同一文件：  
**函数**：`CollAllGatherMeshOpbaseExecutor::KernelRun`  
**范围**：`v9.0.0 L84-L128`  
**重点**：`L111-L112`、`L124`

```cpp
std::unique_ptr<AlgTemplateBase> level0TempAlg =
    AlgTemplateRegistry::Instance().GetAlgTemplate(
        TemplateType::TEMPLATE_ALL_GATHER_MESH_DIRECT,
        dispatcher_);

...

CHK_RET(RunTemplate(level0TempAlg, level0CommInfo));
```

最终模板就是：

```text
TEMPLATE_ALL_GATHER_MESH_DIRECT
```

---

# 7. 最后一处：Mesh Direct 的真实数据路径

**文件**：`src/algorithm/base/alg_template/temp_all_gather/all_gather_mesh_direct.cc`  
**函数**：`AllgatherMeshDirect::RunAsync`  
**范围**：`v9.0.0 L73-L177`  
**最关键代码**：`L156-L170`

```cpp
for (u32 round = 1; round < rankSize; round++) {
    u32 dstRank = BackwardRank(rank, rankSize, round);
    Stream& subStream = meshStreams_[round - 1];

    void *remMemPtr = nullptr;
    CHK_RET(links[dstRank]->GetRemoteMem(
        UserMemType::OUTPUT_MEM, &remMemPtr));

    src = DeviceMem::create(
        static_cast<char *>(remMemPtr) + remoteOffsetByte,
        inputSlices[dstRank].size);

    dst = DeviceMem::create(
        curUerMemOutPtr + slices_[dstRank].offset,
        slices_[dstRank].size);

    CHK_RET(HcclD2DMemcpyAsync(
        dispatcher_, dst, src, subStream,
        links[dstRank]->GetRemoteRank(),
        links[dstRank]->GetLinkType()));
}
```

8 卡时，每个 Rank 的循环次数是：

```text
round = 1 ... 7
```

也就是说，每个 Rank 都会枚举另外 7 个 peer，取得对应的远端内存地址，再把各 peer 的数据直接搬到自己的 AllGather 输出位置。

可以把 Rank0 理解成：

```text
Rank1 ─────┐
Rank2 ─────┤
Rank3 ─────┤
Rank4 ─────┤
Rank5 ─────┤──→ Rank0 输出 [D0 D1 D2 D3 D4 D5 D6 D7]
Rank6 ─────┤
Rank7 ─────┘
```

这和 Ring 的“数据只先给相邻节点，再逐 hop 转发”不是同一种数据组织方式。

注意源码里虽然使用了 `BackwardRank()` 来决定遍历 peer 的顺序，但不能因为看到 `BackwardRank` 就判断成 Ring。真正决定算法类型的是前面的：

```text
ALG_LEVEL0_NP_MESH
COMM_TAG_MESH
TEMPLATE_ALL_GATHER_MESH_DIRECT
```

以及这里直接访问每个 `links[dstRank]` 的数据路径。

---

# 8. 最后用一张图收尾

```text
HcclAllGatherInner
        │
        │ OP_BASE
        ▼
AllGatherOutPlace
        │
        ▼
910B / 8 卡 / HCCS 全互联
        │
        ├─ deviceNumPerAggregation = 8
        └─ HCCS pair = 8 × 7 = 56
        │
        ▼
GetDefaultAlgoLevel0Module
        │
        ├─ 先：ALG_LEVEL0_8P_RING
        │
        └─ 910B + 56 HCCS pair 条件成立
                │
                ▼
        ALG_LEVEL0_NP_MESH
                │
                ▼
        TOPO_TYPE_NP_MESH
                │
                ▼
       SelectAlgfor910B
                │
                ▼
   AllGatherMeshOpbaseExecutor
                │
                ├─ COMM_TAG_MESH
                │
                ▼
 TEMPLATE_ALL_GATHER_MESH_DIRECT
                │
                ▼
    每个 Rank 直接访问其他 7 个 peer
```

---

# 9. 现场总结话术

最后可以直接这样总结：

> 我们判断 910B 单机 8 卡 HCCS 全互联的 AllGather 到底是 Ring 还是 Mesh，不能只看卡数。
>
> 源码里 8 卡确实会先进入 `ALG_LEVEL0_8P_RING` 的赋值，但是同一个 `GetDefaultAlgoLevel0Module` 函数随后检查 HCCS 拓扑。8 卡全互联会统计出 56 个 HCCS 有向 pair，正好等于 `8 × (8 - 1)`，同时设备类型又是 910B，因此后面的代码会把 `8P_RING` 覆盖成 `ALG_LEVEL0_NP_MESH`。
>
> 后续 `ALG_LEVEL0_NP_MESH` 转成 `TOPO_TYPE_NP_MESH`，AllGather 的 910B selector 进入 Mesh 分支，普通 OP_BASE 下选择 `AllGatherMeshOpbaseExecutor`。Executor 又明确使用 `COMM_TAG_MESH` 和 `TEMPLATE_ALL_GATHER_MESH_DIRECT`。
>
> 最终 `AllgatherMeshDirect::RunAsync` 会枚举另外 7 个 peer，通过各自的 `links[dstRank]` 获取远端内存并搬到本地输出。因此从算法选择、Executor、通信类型到最终数据搬运，证据链都是 Mesh，而不是 Ring。

一句话收尾：

> **910B 单机 8 卡 HCCS 全互联：8P_RING 只是中间赋值，最终 Level0 是 NP_MESH；普通 OP_BASE 非 AIV 路径执行的是 AllGather Mesh Direct。**
