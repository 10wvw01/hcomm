# HCCL AllGather 代码串讲：910B 单机 8 卡 HCCS 全互联场景

> 源码基线：`10wvw01/hcomm`，tag：`v9.0.0`
>
> 本文所有“文件行号”均以 **v9.0.0 tag** 为准，不是当前默认分支 `9.1.0-beta.2` 的行号。
>
> 目标问题：`HcclAllGatherInner` 在 **910B、单机 8 卡、8 卡之间 HCCS 全互联**场景下，传统 HCCL CollAlg 路径最终到底走 Ring 还是 Mesh？

---

## 0. 开场先给结论

这次串讲最核心的结论是：

**在 910B、单机 8 卡、卡间 HCCS 全互联条件下，传统 HCCL CollAlg 路径的 Level0 最终是 `ALG_LEVEL0_NP_MESH`，不是 Ring。**

普通 `OP_BASE` 且没有命中 AIV 优化时，AllGather 进一步选择：

```text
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
CalcMeshTransportReq
    ↓
TEMPLATE_ALL_GATHER_MESH_DIRECT
```

这里最容易看错的一点是：

```text
8 卡
 ↓
代码先赋值 ALG_LEVEL0_8P_RING
 ↓
继续检查 910B + HCCS 全连接
 ↓
条件成立
 ↓
后一次赋值覆盖前一次
 ↓
ALG_LEVEL0_NP_MESH
```

所以串讲时一定不能看到 `ALG_LEVEL0_8P_RING` 就停下来。

---

# 1. 先把完整调用链画出来

先不要陷进每个函数的细节，先让大家知道我们接下来要沿着哪条链路找证据：

```text
HcclAllGatherInner
    │
    ├─ HCCLV2_FUNC_RUN(HcclAllGatherV2(...))
    │      └─ V2 是独立实现路径，后文单独说明边界
    │
    └─ 继续执行传统 hcclComm / CollAlg 路径
           │
           ▼
    hcclComm->AllGatherOutPlace
           │
           ▼
    HcclCommunicator::AllGatherOutPlace
           │
           ├─ 构造 OpParam
           ├─ opType = HCCL_CMD_ALLGATHER
           │
           ▼
         ExecOp
           │
           ▼
    AllGatherOperator::SelectAlg
           │
           └─ deviceType == DEV_TYPE_910B
                    │
                    ▼
    AllGatherOperator::SelectAlgfor910B
                    │
                    ▼
          根据 topoType_ 选 Executor
```

但 `topoType_` 从哪来？

它不是 `SelectAlgfor910B` 临时猜出来的，而是在通信域初始化和算法配置阶段已经确定：

```text
rank table / runtime link type
        ↓
GetServerInnerLinkInfo
        ↓
pairLinkCounter[HCCS_TYPE]
        ↓
AlgConfigurator::GetDefaultAlgoLevel0Module
        ↓
ALG_LEVEL0_NP_MESH
        ↓
GetTopoTypeByAlgType
        ↓
TOPO_TYPE_NP_MESH
```

整个串讲的核心，就是把这两条链最后接起来。

---

# 2. 第一站：HcclAllGatherInner

## 2.1 源码位置

- **文件**：`src/framework/op_base/src/op_base.cc`
- **函数**：`HcclAllGatherInner`
- **函数范围**：`v9.0.0 L2501-L2601`
- **重点行号**：
  - V2 分叉：`L2543-L2545`
  - 设置 `OP_BASE`：`L2578`
  - 调用 `AllGatherOutPlace`：`L2584`

## 2.2 关键代码

```cpp
HcclResult HcclAllGatherInner(void *sendBuf, void *recvBuf, uint64_t sendCount,
    HcclDataType dataType, HcclComm comm, aclrtStream stream)
{
    ...

#if (!defined (HCCD)) && (!defined (CCL_KERNEL_AICPU))
    HCCLV2_FUNC_RUN(HcclAllGatherV2(sendBuf, recvBuf, sendCount, dataType, comm, stream));
#endif

    hccl::hcclComm* hcclComm = static_cast<hccl::hcclComm *>(comm);
    ...

    CHK_RET_AND_PRINT_IDE(
        SetWorkflowMode(HcclWorkflowMode::HCCL_WORKFLOW_MODE_OP_BASE),
        tag.c_str());

    ...

    CHK_RET_AND_PRINT_IDE(
        hcclComm->AllGatherOutPlace(tag, sendBuf, recvBuf,
            sendCount, dataType, stream),
        tag.c_str());
    ...
}
```

## 2.3 这里怎么讲

这一层不要讲 Ring 或 Mesh，因为这里根本还没有做算法选择。

这一层只需要说清楚三件事：

1. `HcclAllGatherInner` 完成参数检查、profiling/capture 等入口处理；
2. 它明确把传统路径设置为 `HCCL_WORKFLOW_MODE_OP_BASE`；
3. 传统路径随后进入 `hcclComm->AllGatherOutPlace(...)`。

所以：

> `HcclAllGatherInner` 是 AllGather API 的入口，但 Ring/Mesh 不是在这里决定的。

---

# 3. 必须提前解释：HCCLV2_FUNC_RUN 分叉

这个点建议主动讲，不要等别人追问。

`HcclAllGatherInner` 在传统 `hcclComm` 路径之前存在：

```cpp
HCCLV2_FUNC_RUN(HcclAllGatherV2(...));
```

对应 V2 实现源码为：

- **文件**：`src/legacy/framework/entrance/op_base/op_base_v2.cc`
- **函数**：`HcclAllGatherV2`
- **函数范围**：`v9.0.0 L1913-L1970`

其核心是：

```cpp
Hccl::HcclCommunicator *communicator =
    static_cast<Hccl::HcclCommunicator *>(comm);

static thread_local Hccl::CollOpParams opParams;
opParams.opType = Hccl::OpType::ALLGATHER;
opParams.dataType = HcclDataTypeToDataType(dataType);
opParams.sendBuf = sendBuf;
opParams.recvBuf = recvBuf;
opParams.count = sendCount;
opParams.opTag = tag;

communicator->LoadOpbasedCollOp(opParams, static_cast<void*>(stream));
```

这里要明确区分两套对象：

```text
传统路径：hccl::hcclComm
V2 路径： Hccl::HcclCommunicator
```

本文后面的 `ALG_LEVEL0_NP_MESH → AllGatherMeshOpbaseExecutor → MeshDirect` 证据链，讲的是 **`HcclAllGatherInner` 没有在 V2 宏处结束、继续进入 `hcclComm->AllGatherOutPlace` 的传统 CollAlg 路径**。

不要在没有额外运行时证据的情况下，把这套传统 CollAlg Executor 结论直接套到 V2 内部实现上。

对于本次 910B 串讲，建议现场先把这条边界说出来，然后继续沿源码中明确可闭环的 `hcclComm` 路径往下讲。

---

# 4. 第二站：AllGatherOutPlace 把 API 参数变成统一 OpParam

## 4.1 源码位置

- **文件**：`src/framework/communicator/impl/hccl_communicator_host.cc`
- **函数**：`HcclCommunicator::AllGatherOutPlace`
- **函数范围**：`v9.0.0 L2683-L2730`
- **重点行号**：
  - 计算总输出大小：`L2707-L2708`
  - 构造 `OpParam`：`L2710-L2725`
  - `opType = HCCL_CMD_ALLGATHER`：`L2725`
  - `ExecOp`：`L2727`

## 4.2 关键代码

```cpp
u32 perDataSize = SIZE_TABLE[dataType];
u64 totalSize = inputCount * perDataSize * userRankSize_;

OpParam opParam;
opParam.tag = tag;
opParam.inputPtr = inputPtr;
opParam.inputSize = inputCount * perDataSize;
opParam.outputPtr = outputPtr;
opParam.outputSize = totalSize;
opParam.DataDes.count = inputCount;
opParam.DataDes.dataType = dataType;
...
opParam.opType = HcclCMDType::HCCL_CMD_ALLGATHER;

CHK_RET(ExecOp(HcclCMDType::HCCL_CMD_ALLGATHER, opParam));
```

## 4.3 这里怎么讲

到这里 AllGather 已经被转换成算法框架统一认识的：

```text
HCCL_CMD_ALLGATHER + OpParam
```

后面 Executor 选择需要依赖拓扑属性，所以接下来不要直接跳去 `AllGatherOperator`，先把 **910B 8 卡 HCCS 全互联到底被识别成什么拓扑**讲清楚。

---

# 5. 第三站：先证明 deviceNumPerAggregation = 8

## 5.1 源码位置

- **文件**：`src/framework/communicator/impl/hccl_communicator_attrs_host.cc`
- **函数**：`HcclCommunicatorAttrs::SetInnerServerAverageDevice(const RankTable_t &rankTable)`
- **函数范围**：`v9.0.0 L230-L266`
- **重点行号**：`L232-L265`

## 5.2 关键代码

```cpp
deviceNumPerServer_ = 0;
bool isConnectedWithHCCS = true;

for (u32 i = 0; i < rankTable.rankList.size(); i++) {
    ...
    if (serverId_ == rankTable.rankList[i].serverId &&
        rankTable.rankList[i].deviceInfo.devicePhyId != HOST_DEVICE_ID) {
        deviceNumPerServer_++;
    }
    ...
    CHK_RET(GetPairDeviceLinkType(
        rankTable, i, isConnectedWithHCCS, linkType));
}

if (deviceType_ == DevType::DEV_TYPE_910B && !isConnectedWithHCCS) {
    deviceNumPerAggregation_ = deviceNumPerServer_ / FACTOR_NUM_TWO;
} else {
    deviceNumPerAggregation_ = deviceNumPerServer_;
}
```

## 5.3 代入当前场景

当前条件是：

```text
单机 8 卡
所有卡都在同一个 server
所有卡之间 HCCS 互联
```

因此：

```text
deviceNumPerServer_ = 8
isConnectedWithHCCS = true
```

`!isConnectedWithHCCS` 为 false，所以不会除 2：

```text
deviceNumPerAggregation_ = deviceNumPerServer_ = 8
```

这个 `8` 后面会直接进入 Level0 算法选择。

---

# 6. 第四站：通信域初始化时收集 HCCS pair

## 6.1 InitTopoInfo 从哪里调用拓扑解析

- **文件**：`src/framework/communicator/impl/hccl_communicator_attrs.cc`
- **函数**：`HcclCommunicatorAttrs::InitTopoInfo(const RankTable_t &rankTable)`
- **函数范围**：`v9.0.0 L122-L143`
- **重点行号**：
  - `GetServerInnerLinkInfo`：`L130`
  - `IsSingleMeshAggregation`：`L133`
  - `isStandardCard_ = IsStandardCard()`：`L135`

关键代码：

```cpp
topoInfoParse_.reset(new (std::nothrow) TopoInfoParse());
CHK_RET(topoInfoParse_->Init(rankTable, serverId_, deviceNumPerServer_));

if (isDiffDeviceType_) {
    CHK_RET(GetMixInnerLinkInfo(pairLinkCounter_, pairLinkInfo_));
} else {
    CHK_RET(topoInfoParse_->GetServerInnerLinkInfo(
        pairLinkCounter_, pairLinkInfo_));
}

CHK_RET(topoInfoParse_->IsSingleMeshAggregation(
    isSingleMeshAggregation_));

CHK_RET(topoInfoParse_->IsAllRankSamePlane(isAllRankSamePlane_));

isStandardCard_ = IsStandardCard();
```

对于同构 910B 场景，关注的是：

```text
GetServerInnerLinkInfo
```

---

# 7. 第五站：为什么 8 卡全互联会得到 56 个 HCCS pair

## 7.1 源码位置

- **文件**：`src/framework/common/src/topo/topoinfo_parse.cc`
- **函数**：`TopoInfoParse::GetServerInnerLinkInfo`
- **函数范围**：`v9.0.0 L105-L140`
- **重点行号**：`L121-L130`

## 7.2 关键代码

```cpp
pairLinkCounter[static_cast<u32>(LinkTypeInServer::HCCS_TYPE)] = 0;
...

for (auto &it_local : serverInnerInfo) {
    for (auto &it_dest : serverInnerInfo) {
        if (it_local.devicePhyId == it_dest.devicePhyId ||
            it_local.devicePhyId == HOST_DEVICE_ID ||
            it_dest.devicePhyId == HOST_DEVICE_ID) {
            continue;
        }

        LinkTypeInServer linkType;
        CHK_RET(hrtGetPairDeviceLinkType(
            it_local.devicePhyId,
            it_dest.devicePhyId,
            linkType));

        pairLinkInfo[static_cast<u32>(linkType)]
            [it_local.devicePhyId]
            .push_back(it_dest.devicePhyId);

        pairLinkCounter[static_cast<u32>(linkType)]++;
    }
}
```

## 7.3 为什么是 56，不是 28

注意这里是双层循环：

```text
local → dest
```

并且只过滤：

```text
local == dest
```

所以它统计的是**有向 pair**。

对于 8 卡全互联：

```text
每张卡有 7 个不同的目标卡
8 × 7 = 56
```

因此当前场景下：

```text
pairLinkCounter[HCCS_TYPE] = 56
```

不是：

```text
C(8, 2) = 28
```

这一步非常关键，因为后面的 Mesh 覆盖条件正好就是：

```text
N × (N - 1)
```

---

# 8. 第六站：为什么这不是 StandardCard 分支

## 8.1 源码位置

- **文件**：`src/framework/communicator/impl/hccl_communicator_attrs_host.cc`
- **函数**：`HcclCommunicatorAttrs::IsStandardCard`
- **函数范围**：`v9.0.0 L57-L67`

## 8.2 关键代码

```cpp
bool HcclCommunicatorAttrs::IsStandardCard()
{
    if (Is310P3Common()) {
        return true;
    }

    return (
        pairLinkInfo_[static_cast<u32>(LinkTypeInServer::HCCS_TYPE)].size() == 0 &&
        pairLinkInfo_[static_cast<u32>(LinkTypeInServer::HCCS_SW_TYPE)].size() == 0 &&
        pairLinkInfo_[static_cast<u32>(LinkTypeInServer::SIO_TYPE)].size() == 0);
}
```

## 8.3 代入当前场景

910B 8 卡 HCCS 全互联：

```text
pairLinkInfo_[HCCS_TYPE] 不为空
```

所以：

```text
isStandardCard_ = false
```

这一步是为了排除另一个很容易造成误解的代码：

```text
GetDefaultAlgoLevel0StandardCard
```

StandardCard 对 2~8 卡可能会选择 `NP_SINGLE_RING`，但当前 HCCS 全互联场景根本不走 StandardCard 分支。

---

# 9. 第七站：isSingleMeshAggregation_ 为什么为 true

## 9.1 源码位置

- **文件**：`src/framework/common/src/topo/topoinfo_parse.cc`
- **函数**：`TopoInfoParse::IsSingleMeshAggregation`
- **函数范围**：`v9.0.0 L341-L351`
- **继续调用**：`TopoInfoParse::IsAllRankConnectedWithHCCS`
- **函数范围**：`v9.0.0 L353-L369`

## 9.2 关键代码

```cpp
HcclResult TopoInfoParse::IsSingleMeshAggregation(
    bool &isSingleMeshAggregation)
{
    if (deviceNumPerServer_ == deviceNum_) {
        // rank间都是hccs链接，则表明在同一个mesh cube中
        CHK_RET(IsAllRankConnectedWithHCCS(
            isSingleMeshAggregation));
    } else {
        isSingleMeshAggregation = false;
    }
    return HCCL_SUCCESS;
}
```

继续看：

```cpp
for (u32 i = 0; i < rankList_.size(); i++) {
    for (u32 j = i + 1; j < rankList_.size(); j++) {
        LinkTypeInServer linkType =
            LinkTypeInServer::RESERVED_LINK_TYPE;

        CHK_RET(hrtGetPairDeviceLinkType(
            rankList_[i].devicePhyId,
            rankList_[j].devicePhyId,
            linkType));

        if (linkType == LinkTypeInServer::PXI_TYPE) {
            isAllRankConnectedWithHCCS = false;
            return HCCL_SUCCESS;
        }
    }
}

isAllRankConnectedWithHCCS = true;
```

当前单机 8 卡：

```text
deviceNumPerServer_ = deviceNum_ = 8
```

同时任意两卡都是 HCCS，没有 PXI pair，因此：

```text
isAllRankConnectedWithHCCS = true
        ↓
isSingleMeshAggregation_ = true
```

这个属性后面直接决定普通 OP_BASE 是否选择 `AllGatherMeshOpbaseExecutor`。

---

# 10. 第八站：算法配置到底选 Ring 还是 Mesh

这是整个串讲最关键的源码。

## 10.1 先确认走 Module，而不是 StandardCard

- **文件**：`src/algorithm/impl/alg_configurator.cc`
- **函数**：`AlgConfigurator::SetAlgoLevel0`
- **函数范围**：`v9.0.0 L173-L180`

```cpp
HcclResult AlgConfigurator::SetAlgoLevel0(
    HcclAlgoType algoConfig,
    AlgTypeLevel0 &algType)
{
    if (topoAttr_.isStandardCard) {
        CHK_RET(SetAlgoLevel0StandardCard(algoConfig, algType));
    } else {
        CHK_RET(SetAlgoLevel0Module(algoConfig, algType));
    }
    return HCCL_SUCCESS;
}
```

前面已经证明：

```text
isStandardCard = false
```

所以这里走：

```text
SetAlgoLevel0Module
    ↓
GetDefaultAlgoLevel0Module
```

---

# 11. 第九站：8 卡先被赋成 8P_RING，但后面被覆盖

## 11.1 源码位置

- **文件**：`src/algorithm/impl/alg_configurator.cc`
- **函数**：`AlgConfigurator::GetDefaultAlgoLevel0Module`
- **函数范围**：`v9.0.0 L370-L403`
- **重点行号**：
  - 8 卡先选 `ALG_LEVEL0_8P_RING`：`L373-L375`
  - 910B HCCS 全连接覆盖判断：`L385-L392`

## 11.2 第一段：先根据卡数赋值

```cpp
u32 deviceNumPerAggregation = topoAttr_.deviceNumPerAggregation;

if (deviceNumPerAggregation == DEVICE_EIGHT) {
    algType = AlgTypeLevel0::ALG_LEVEL0_8P_RING;
} else if (deviceNumPerAggregation == DEVICE_FOUR) {
    algType = AlgTypeLevel0::ALG_LEVEL0_4P_MESH;
} else if (deviceNumPerAggregation == DEVICE_TWO) {
    algType = AlgTypeLevel0::ALG_LEVEL0_NP_SINGLE_RING;
} ...
```

当前：

```text
deviceNumPerAggregation = 8
```

所以执行到这里时，中间结果确实是：

```text
algType = ALG_LEVEL0_8P_RING
```

**但函数还没有结束。**

---

# 12. 第十站：910B + HCCS 全连接把 8P_RING 改成 NP_MESH

同一个函数紧接着判断：

```cpp
if ((
        topoAttr_.pairLinkCounter[
            static_cast<u32>(LinkTypeInServer::HCCS_TYPE)] ==
            deviceNumPerAggregation *
            (deviceNumPerAggregation - 1)
        ||
        topoAttr_.pairLinkCounter[
            static_cast<u32>(LinkTypeInServer::HCCS_TYPE)] ==
            FACTOR_NUM_TWO *
            deviceNumPerAggregation *
            (deviceNumPerAggregation - 1)
    ) &&
    topoAttr_.deviceType == DevType::DEV_TYPE_910B) {

    algType = AlgTypeLevel0::ALG_LEVEL0_NP_MESH;
}
```

现在把前面已经从源码证明的值代入：

```text
deviceNumPerAggregation = 8
pairLinkCounter[HCCS_TYPE] = 56
deviceType = DEV_TYPE_910B
```

计算：

```text
8 × (8 - 1)
= 8 × 7
= 56
```

因此：

```text
pairLinkCounter[HCCS_TYPE]
== deviceNumPerAggregation × (deviceNumPerAggregation - 1)
```

条件成立。

于是后面的赋值覆盖前面：

```text
ALG_LEVEL0_8P_RING
        ↓ override
ALG_LEVEL0_NP_MESH
```

所以最终返回的 Level0 算法不是 Ring，而是：

```text
ALG_LEVEL0_NP_MESH
```

这一段建议作为整场串讲的重点。

---

# 13. 第十一站：AlgType 被转换成 TOPO_TYPE_NP_MESH

## 13.1 源码位置

- **文件**：`src/algorithm/impl/alg_configurator.cc`
- **函数**：`AlgConfigurator::GetTopoTypeByAlgType`
- **函数范围**：`v9.0.0 L442-L490`
- **NP_MESH case**：`L470-L472`

## 13.2 关键代码

```cpp
case AlgTypeLevel0::ALG_LEVEL0_NP_MESH:
    topoType = TopoType::TOPO_TYPE_NP_MESH;
    break;
```

所以现在得到第二个明确的软件状态：

```text
ALG_LEVEL0_NP_MESH
        ↓
TOPO_TYPE_NP_MESH
```

从这里开始，后面的 AllGather selector 不需要再推断物理链路，它直接读取已经确定好的 `topoType_`。

---

# 14. 第十二站：AllGather 确认进入 910B selector

## 14.1 源码位置

- **文件**：`src/algorithm/impl/operator/all_gather_operator.cc`
- **函数**：`AllGatherOperator::SelectAlg`
- **函数范围**：`v9.0.0 L38-L80`
- **910B 分支**：`L53-L54`

## 14.2 关键代码

```cpp
if (isDiffDeviceType_) {
    ret = SelectAlgforMix(param, algName);
} else if (deviceType_ == DevType::DEV_TYPE_310P3) {
    ...
} else if (deviceType_ == DevType::DEV_TYPE_910) {
    ...
} else if (deviceType_ == DevType::DEV_TYPE_910B) {
    ret = SelectAlgfor910B(param, algName);
} else if (deviceType_ == DevType::DEV_TYPE_910_93) {
    ...
}
```

当前设备是 910B，所以明确进入：

```text
AllGatherOperator::SelectAlgfor910B
```

---

# 15. 第十三站：SelectAlgfor910B 明确把 NP_MESH 和 Ring 分开

## 15.1 源码位置

- **文件**：`src/algorithm/impl/operator/all_gather_operator.cc`
- **函数**：`AllGatherOperator::SelectAlgfor910B`
- **函数范围**：`v9.0.0 L130-L244`
- **重点行号**：
  - `isMeshTopo`：`L134-L135`
  - `isRingTopo`：`L136`
  - AIV Mesh 分支：`L138-L150`
  - 普通 Mesh Executor 分支：`L202-L222`
  - Ring Executor：`L223-L224`

## 15.2 最关键的两个布尔值

```cpp
bool isMeshTopo =
    topoType_ == TopoType::TOPO_TYPE_NP_MESH ||
    topoType_ == TopoType::TOPO_TYPE_4P_MESH ||
    topoType_ == TopoType::TOPO_TYPE_2P_MESH ||
    topoType_ == TopoType::TOPO_TYPE_1P_MESH;

bool isRingTopo =
    topoType_ == TopoType::TOPO_TYPE_NP_SINGLE_RING;
```

前面已经证明：

```text
topoType_ = TOPO_TYPE_NP_MESH
```

因此：

```text
isMeshTopo = true
isRingTopo = false
```

这已经从 selector 层再次排除了：

```text
AllGatherRingExecutor
```

---

# 16. AIV 是具体 Executor 分叉，不改变“Mesh 算法族”结论

`SelectAlgfor910B` 前面先判断 AIV：

```cpp
bool isAivMode =
    topoMatcher_->GetAivModeConfig()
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

所以只知道“910B + 8 卡 + HCCS 全互联”，我们能够确定的是：

```text
Level0 = NP_MESH
```

但具体 Executor 还受到：

```text
AIV 配置
数据类型
数据大小
workflow mode
```

影响。

AIV 命中时仍然是：

```text
AllGatherMeshAiv*
```

仍属于 Mesh family。

---

# 17. 普通 OP_BASE 下为什么是 AllGatherMeshOpbaseExecutor

继续看 `SelectAlgfor910B` 的 Mesh 分支：

```cpp
if (isAivRdmaMode) {
    algName = "AllGatherAivRdmaExecutor";
} else if (isMeshTopo) {
    if (workflowMode_ == HcclWorkflowMode::HCCL_WORKFLOW_MODE_OP_BASE) {
        if (isSingleMeshAggregation_) {
            algName = "AllGatherMeshOpbaseExecutor";
        } else if (algType_.algoLevel1 ==
                   AlgTypeLevel1::ALG_LEVEL1_PIPELINE) {
            algName = "AllGatherMeshOpbasePipelineExecutor";
        }
    }
    ...
} else if (isRingTopo) {
    algName = "AllGatherRingExecutor";
}
```

我们前面已经证明：

```text
workflowMode_ = OP_BASE
isMeshTopo = true
isSingleMeshAggregation_ = true
isRingTopo = false
```

因此在普通非 AIV 优化的 OP_BASE 路径：

```text
algName = AllGatherMeshOpbaseExecutor
```

而 Ring 只有：

```text
isRingTopo == true
```

才能进入。

本场景不满足 Ring 条件。

---

# 18. 第十四站：Executor 自己再次声明 COMM_TAG_MESH

## 18.1 源码位置

- **文件**：`src/algorithm/impl/coll_executor/coll_all_gather/coll_all_gather_mesh_opbase_executor.cc`
- **类**：`CollAllGatherMeshOpbaseExecutor`

关键函数：

1. `CalcStreamNum`：`v9.0.0 L23-L30`
2. `CalcLevel0CommInfo`：`v9.0.0 L56-L63`
3. `KernelRun`：`v9.0.0 L84-L128`

---

# 19. 8 卡为什么会有 7 个 slave stream

`CalcStreamNum`：

```cpp
u32 totalStreamNum = topoAttr_.deviceNumPerAggregation;
streamNum = totalStreamNum - 1U;
```

当前：

```text
deviceNumPerAggregation = 8
```

因此：

```text
streamNum = 8 - 1 = 7
```

也就是每个 rank 对应另外 7 个 peer，分配 7 个 slave stream。

这个特征和后面 Direct Mesh 枚举其他 7 个 rank 是对应的。

---

# 20. Executor 的通信类型不是 Ring，而是 COMM_TAG_MESH

`CalcLevel0CommInfo`：

```cpp
CommParaInfo commParaLevel0(
    COMM_LEVEL0,
    CommType::COMM_TAG_MESH);

CHK_RET(CalcCommPlaneInfo(
    tag_,
    commParaLevel0,
    opTransport[COMM_LEVEL0],
    inputType,
    outputType));
```

这里已经是非常直接的证据：

```text
COMM_TAG_MESH
```

不是：

```text
COMM_TAG_RING_INNER
COMM_TAG_RING_COMBINED
```

---

# 21. 第十五站：TopoMatcher 把 COMM_TAG_MESH 变成 CalcMeshTransportReq

## 21.1 源码位置

- **文件**：`src/algorithm/impl/topo_matcher.cc`
- **函数**：`TopoMatcher::CalcCommPlaneInfo`
- **函数范围**：约 `v9.0.0 L35-L152`
- **Ring case**：`L59-L64`
- **Mesh case**：`L110-L114`

## 21.2 Ring 和 Mesh 在这里被明确分开

Ring：

```cpp
case CommType::COMM_TAG_RING_INNER:
case CommType::COMM_TAG_RING_COMBINED: {
    calcTransportReq.reset(
        new (std::nothrow) CalcRingTransportReq(...));
    break;
}
```

Mesh：

```cpp
case CommType::COMM_TAG_MESH: {
    calcTransportReq.reset(
        new (std::nothrow) CalcMeshTransportReq(...));
    break;
}
```

所以执行链是：

```text
AllGatherMeshOpbaseExecutor
        ↓
COMM_TAG_MESH
        ↓
TopoMatcher::CalcCommPlaneInfo
        ↓
CalcMeshTransportReq
```

并没有进入：

```text
CalcRingTransportReq
```

---

# 22. 第十六站：KernelRun 最终实例化的算法模板也是 Mesh Direct

还是回到：

- **文件**：`src/algorithm/impl/coll_executor/coll_all_gather/coll_all_gather_mesh_opbase_executor.cc`
- **函数**：`CollAllGatherMeshOpbaseExecutor::KernelRun`
- **行号**：`v9.0.0 L84-L128`
- **模板选择关键行**：`L111-L112`
- **RunTemplate**：`L124`

关键代码：

```cpp
std::unique_ptr<AlgTemplateBase> level0TempAlg =
    AlgTemplateRegistry::Instance().GetAlgTemplate(
        TemplateType::TEMPLATE_ALL_GATHER_MESH_DIRECT,
        dispatcher_);

...

CHK_RET(RunTemplate(level0TempAlg, level0CommInfo));

HCCL_INFO("AllGather mesh level0 run success");
```

所以 Executor 层又给出了第三重证据：

```text
TEMPLATE_ALL_GATHER_MESH_DIRECT
```

---

# 23. 第十七站：AllGatherMeshDirect 实际怎么搬数据

## 23.1 源码位置

- **文件**：`src/algorithm/base/alg_template/temp_all_gather/all_gather_mesh_direct.cc`
- **函数**：`AllgatherMeshDirect::RunAsync`
- **函数范围**：`v9.0.0 L73-L177`

重点代码：

- Slice 构造：`L100-L118`
- 本地输入先复制到本地通信输出区：`L126-L131`
- 遍历其他 rank 做 Ack：`L136-L141`
- 遍历其他 rank，直接获取远端内存并搬到本端输出：`L156-L170`

---

# 24. Slice 怎么组织

```cpp
if (slices_.size() == 0) {
    slices_.resize(interRankSize_);
    inputSlices.resize(interRankSize_);

    for (u32 i = 0; i < interRankSize_; i++) {
        slices_[i].size = curSize;
        slices_[i].offset = i * sliceSize;

        inputSlices[i].size = curSize;
        inputSlices[i].offset =
            (inputMem_.size() < outputMem_.size())
                ? 0
                : sliceSize * i;
    }
}
```

8 卡时最终输出逻辑上可以看成：

```text
slice[0] = Rank0 数据
slice[1] = Rank1 数据
slice[2] = Rank2 数据
...
slice[7] = Rank7 数据
```

每个 Rank 最后都要得到：

```text
[D0][D1][D2][D3][D4][D5][D6][D7]
```

---

# 25. 本 rank 先把自己的数据放到通信区

代码：

```cpp
src = DeviceMem::create(
    curUerMemInPtr,
    inputSlices[rank].size);

u64 localOffsetByte =
    inputSlices[rank].offset % HCCL_MIN_SLICE_ALIGN_910B;

dst = DeviceMem::create(
    curCommMemOutPtr + localOffsetByte,
    inputSlices[rank].size);

CHK_RET(HcclD2DMemcpyAsync(
    dispatcher_, dst, src, stream_));
```

以 Rank0 为例：

```text
Rank0 user input D0
       │
       │ local D2D
       ▼
Rank0 communication output area
```

---

# 26. 每个 Rank 枚举另外 7 个 peer

代码：

```cpp
for (u32 round = 1; round < rankSize; round++) {
    u32 dstRank = BackwardRank(rank, rankSize, round);
    Stream& subStream = meshStreams_[round - 1];

    CHK_RET(links[dstRank]->TxAck(subStream));
    CHK_RET(links[dstRank]->RxAck(subStream));
}
```

8 卡：

```text
round = 1 ... 7
```

所以每个 rank 会枚举另外 7 个 peer。

注意这里出现了 `BackwardRank()`，但不要因此误判为 Ring。

判断 Ring/Mesh 要看**通信连接和数据是否只在邻居之间逐 hop 传播**，不能只看 peer 枚举顺序函数的名字。

---

# 27. 最关键的数据路径：直接从每个远端 peer 取数据

代码：

```cpp
for (u32 round = 1; round < rankSize; round++) {
    u32 dstRank = BackwardRank(rank, rankSize, round);
    Stream& subStream = meshStreams_[round - 1];

    void *remMemPtr = nullptr;

    CHK_RET(links[dstRank]->GetRemoteMem(
        UserMemType::OUTPUT_MEM,
        &remMemPtr));

    u64 remoteOffsetByte =
        inputSlices[dstRank].offset % HCCL_MIN_SLICE_ALIGN_910B;

    src = DeviceMem::create(
        static_cast<char *>(remMemPtr) + remoteOffsetByte,
        inputSlices[dstRank].size);

    dst = DeviceMem::create(
        curUerMemOutPtr + slices_[dstRank].offset,
        slices_[dstRank].size);

    CHK_RET(HcclD2DMemcpyAsync(
        dispatcher_,
        dst,
        src,
        subStream,
        links[dstRank]->GetRemoteRank(),
        links[dstRank]->GetLinkType()));

    CHK_RET(links[dstRank]->TxDataSignal(subStream));
    CHK_RET(links[dstRank]->RxDataSignal(subStream));
}
```

以 Rank0 为例，它面对的是：

```text
Rank1 ─────┐
Rank2 ─────┤
Rank3 ─────┤
Rank4 ─────┼──→ Rank0 user output
Rank5 ─────┤
Rank6 ─────┤
Rank7 ─────┘
```

也就是：

```text
links[Rank1]
links[Rank2]
...
links[Rank7]
```

直接访问其他 peer 的远端内存。

这才是判断 `Mesh Direct` 数据面的关键证据。

---

# 28. 为什么这和 Ring 本质不同

典型 Ring AllGather 的数据传播模型是：

```text
Rank0 → Rank1 → Rank2 → Rank3 → ... → Rank7 → Rank0
```

特点是：

```text
每个 rank 主要和 ring 邻居通信
数据需要经过多个 round / hop 逐步传播
```

这里的 MeshDirect 则是：

```text
Rank0 ↔ Rank1
Rank0 ↔ Rank2
Rank0 ↔ Rank3
...
Rank0 ↔ Rank7
```

对每个 rank 都是同样的结构。

因此它的本质是：

```text
peer-direct full mesh
```

而不是：

```text
neighbor-forwarding ring
```

---

# 29. 一张图串完全部源码

```text
HcclAllGatherInner
src/framework/op_base/src/op_base.cc
L2501-L2601
        │
        ├─ HCCLV2_FUNC_RUN(HcclAllGatherV2)
        │
        └─ SetWorkflowMode(OP_BASE)
                │
                ▼
        hcclComm->AllGatherOutPlace
                │
                ▼
HcclCommunicator::AllGatherOutPlace
src/framework/communicator/impl/hccl_communicator_host.cc
L2683-L2730
                │
                ├─ OpParam.opType = HCCL_CMD_ALLGATHER
                │
                ▼
              ExecOp
                │
                │
                │    拓扑/算法配置阶段
                │
                ├─────────────────────────────────────┐
                │                                     │
                │  SetInnerServerAverageDevice        │
                │       ↓                             │
                │  deviceNumPerAggregation = 8        │
                │                                     │
                │  GetServerInnerLinkInfo             │
                │       ↓                             │
                │  HCCS pair = 8 × 7 = 56             │
                │                                     │
                │  IsStandardCard = false             │
                │                                     │
                │  IsSingleMeshAggregation = true     │
                │                                     │
                │  GetDefaultAlgoLevel0Module         │
                │       ↓                             │
                │  先：ALG_LEVEL0_8P_RING             │
                │       ↓                             │
                │  910B + 56 HCCS pair                │
                │       ↓ override                    │
                │  ALG_LEVEL0_NP_MESH                 │
                │       ↓                             │
                │  TOPO_TYPE_NP_MESH                  │
                │                                     │
                └─────────────────────────────────────┘
                                │
                                ▼
                AllGatherOperator::SelectAlgfor910B
                                │
                                ├─ isMeshTopo = true
                                └─ isRingTopo = false
                                │
                    ┌───────────┴─────────────┐
                    │                         │
                  AIV                      普通 OP_BASE
                    │                         │
                    ▼                         ▼
        AllGatherMeshAiv*         AllGatherMeshOpbaseExecutor
                                              │
                                              ▼
                                         COMM_TAG_MESH
                                              │
                                              ▼
                                      CalcMeshTransportReq
                                              │
                                              ▼
                                TEMPLATE_ALL_GATHER_MESH_DIRECT
                                              │
                                              ▼
                                每个 rank 直接访问另外 7 个 peer
```

---

# 30. 现场最容易被追问的问题

## Q1：源码明明有 `ALG_LEVEL0_8P_RING`，为什么你说不是 Ring？

回答：

因为它只是 `GetDefaultAlgoLevel0Module()` 前半段的中间赋值。

同一个函数后面还有 910B HCCS 全连接覆盖逻辑：

```text
L373-L375：8 卡 → ALG_LEVEL0_8P_RING

L385-L392：
如果 HCCS pair == N × (N - 1)
并且 deviceType == 910B
→ ALG_LEVEL0_NP_MESH
```

当前：

```text
N = 8
HCCS pair = 56
8 × 7 = 56
```

所以后面的赋值必然覆盖前面的 `8P_RING`。

---

## Q2：为什么 HCCS pair 是 56，不是 28？

回答：

`GetServerInnerLinkInfo()` 是：

```cpp
for (local)
    for (dest)
```

只跳过 `local == dest`，所以统计有向 pair：

```text
8 × 7 = 56
```

不是无向组合数 `C(8,2)`。

---

## Q3：StandardCard 不是会走 NP_SINGLE_RING 吗？

回答：

会，但当前场景不是 StandardCard。

`IsStandardCard()` 明确要求 HCCS/HCCS_SW/SIO 都为空。

8 卡 HCCS 全互联显然 `pairLinkInfo_[HCCS_TYPE]` 非空，因此：

```text
isStandardCard = false
```

实际进入 `SetAlgoLevel0Module()`。

---

## Q4：`AllgatherMeshDirect` 里用了 `BackwardRank()`，这不是 Ring 吗？

回答：

不是。

`BackwardRank()` 在这里用于给其他 peer 一个固定枚举顺序。

真正的数据访问是：

```cpp
links[dstRank]->GetRemoteMem(...)
HcclD2DMemcpyAsync(... links[dstRank] ...)
```

并且：

```text
round = 1 ... rankSize - 1
```

即遍历全部其他 peer。

更上层的通信类型也明确是：

```text
COMM_TAG_MESH
    ↓
CalcMeshTransportReq
```

所以不能因为一个 rank 排序函数名就把算法判成 Ring。

---

## Q5：AIV 打开以后是不是就不是 Mesh 了？

回答：

不是。

910B selector 的 AIV 分支名称本身就是：

```text
AllGatherMeshAivSmallCountExecutor
AllGatherMeshAivExecutor
```

硬件拓扑/Level0 仍然是 `NP_MESH`。

AIV 影响的是具体执行实现，不改变这组条件下的软件拓扑结论。

---

## Q6：那能不能无条件说一定是 `AllGatherMeshOpbaseExecutor`？

不能。

严谨说法应该分两层：

第一层，硬件条件可以确定：

```text
910B + 8P + HCCS 全互联
→ ALG_LEVEL0_NP_MESH
→ TOPO_TYPE_NP_MESH
```

第二层，具体 Executor 还受 AIV、数据大小、workflow 等条件影响。

普通 OP_BASE、未命中 AIV 时：

```text
AllGatherMeshOpbaseExecutor
```

命中 AIV 时：

```text
AllGatherMeshAiv*
```

两者都不是 Ring family。

---

# 31. 建议现场用日志做最终验证

代码里已经有可以直接对照的日志，建议源码串讲结束后再给一张实际 plog 作为验证。

重点搜这些关键字：

```text
GetDefaultAlgoLevel0Module
ALG_LEVEL0_NP_MESH

SelectAlgfor910B
AllGather SelectAlgfor910B is algName

CollAllGatherMeshOpbaseExecutor
AllGather KernelRun

AllGather mesh level0 run success

AllGatherMeshDirect run
AllGatherMeshDirect finished
```

如果是普通 OP_BASE Mesh 路径，预期最关键的是看到：

```text
algName [AllGatherMeshOpbaseExecutor]
```

和：

```text
AllGather mesh level0 run success
```

如果 AIV 被启用，则具体 Executor 日志可能变成 `AllGatherMeshAiv*`，这时不要因为没看到 `MeshOpbaseExecutor` 就判断成 Ring。

---

# 32. 最终总结话术

最后可以用下面这段收尾：

> 我们从 `HcclAllGatherInner` 开始，沿着传统 HCCL CollAlg 调用链一直追到了最底层模板。
>
> 对 910B 单机 8 卡 HCCS 全互联，初始化阶段先得到 `deviceNumPerAggregation = 8`；`GetServerInnerLinkInfo` 对有向设备 pair 计数，因此 HCCS pair 数是 `8 × 7 = 56`。
>
> `GetDefaultAlgoLevel0Module` 虽然先因为 8 卡把 Level0 赋成 `ALG_LEVEL0_8P_RING`，但同一个函数紧接着检查到 `56 == 8 × 7` 且芯片类型为 910B，于是用 `ALG_LEVEL0_NP_MESH` 覆盖掉前面的 Ring 值。
>
> 随后 `GetTopoTypeByAlgType` 把它转换成 `TOPO_TYPE_NP_MESH`；`AllGatherOperator::SelectAlgfor910B` 因此得到 `isMeshTopo=true、isRingTopo=false`。
>
> 普通 OP_BASE 下进一步选择 `AllGatherMeshOpbaseExecutor`；该 Executor 明确创建 `COMM_TAG_MESH`，`TopoMatcher` 对应实例化 `CalcMeshTransportReq`，而 `KernelRun` 最终使用 `TEMPLATE_ALL_GATHER_MESH_DIRECT`。
>
> 最底层 `AllgatherMeshDirect::RunAsync` 会为当前 rank 枚举其余全部 peer，并通过 `links[dstRank]` 直接取得远端输出内存，把各 peer 的 slice 搬到本端 user output；这不是 Ring 的邻居逐 hop 转发模型。
>
> 所以，从 AlgType、TopoType、Executor、Transport 到最终 Algorithm Template 五层源码证据都一致：**910B 单机 8 卡 HCCS 全互联的这条传统 AllGather CollAlg 路径属于 Mesh，不是 Ring。**

---

# 33. 本文涉及的主要源码位置速查表

| 顺序 | 文件 | 函数 | v9.0.0 行号 | 作用 |
|---|---|---|---:|---|
| 1 | `src/framework/op_base/src/op_base.cc` | `HcclAllGatherInner` | `L2501-L2601` | AllGather API 入口，设置 OP_BASE 并进入 AllGatherOutPlace |
| 2 | `src/legacy/framework/entrance/op_base/op_base_v2.cc` | `HcclAllGatherV2` | `L1913-L1970` | HCCLV2_FUNC_RUN 对应的另一套 V2 AllGather 入口 |
| 3 | `src/framework/communicator/impl/hccl_communicator_host.cc` | `HcclCommunicator::AllGatherOutPlace` | `L2683-L2730` | 构造 `OpParam` 并进入 `ExecOp` |
| 4 | `src/framework/communicator/impl/hccl_communicator_attrs_host.cc` | `SetInnerServerAverageDevice` | `L230-L266` | 得到 `deviceNumPerAggregation=8` |
| 5 | `src/framework/communicator/impl/hccl_communicator_attrs.cc` | `InitTopoInfo` | `L122-L143` | 获取 pair link、single mesh、standard card 属性 |
| 6 | `src/framework/common/src/topo/topoinfo_parse.cc` | `GetServerInnerLinkInfo` | `L105-L140` | 统计 HCCS/PXI/SIO pair，8 卡全互联得到 56 个 HCCS pair |
| 7 | `src/framework/communicator/impl/hccl_communicator_attrs_host.cc` | `IsStandardCard` | `L57-L67` | 证明 HCCS 全互联不是 StandardCard |
| 8 | `src/framework/common/src/topo/topoinfo_parse.cc` | `IsSingleMeshAggregation` | `L341-L351` | 判断是否单 Mesh aggregation |
| 9 | `src/framework/common/src/topo/topoinfo_parse.cc` | `IsAllRankConnectedWithHCCS` | `L353-L369` | 验证所有 rank pair 是否为 HCCS |
| 10 | `src/algorithm/impl/alg_configurator.cc` | `SetAlgoLevel0` | `L173-L180` | StandardCard/Module 两条 Level0 路径分叉 |
| 11 | `src/algorithm/impl/alg_configurator.cc` | `GetDefaultAlgoLevel0Module` | `L370-L403` | 先 8P_RING，后 910B Full-HCCS 覆盖成 NP_MESH |
| 12 | `src/algorithm/impl/alg_configurator.cc` | `GetTopoTypeByAlgType` | `L442-L490` | `ALG_LEVEL0_NP_MESH → TOPO_TYPE_NP_MESH` |
| 13 | `src/algorithm/impl/operator/all_gather_operator.cc` | `AllGatherOperator::SelectAlg` | `L38-L80` | 根据设备类型进入 910B selector |
| 14 | `src/algorithm/impl/operator/all_gather_operator.cc` | `AllGatherOperator::SelectAlgfor910B` | `L130-L244` | Mesh/Ring 判断及具体 Executor 选择 |
| 15 | `src/algorithm/impl/coll_executor/coll_all_gather/coll_all_gather_mesh_opbase_executor.cc` | `CalcStreamNum` | `L23-L30` | 8 卡得到 7 个 slave stream |
| 16 | 同上 | `CalcLevel0CommInfo` | `L56-L63` | 明确指定 `COMM_TAG_MESH` |
| 17 | 同上 | `KernelRun` | `L84-L128` | 选择 `TEMPLATE_ALL_GATHER_MESH_DIRECT` |
| 18 | `src/algorithm/impl/topo_matcher.cc` | `TopoMatcher::CalcCommPlaneInfo` | `L35-L152` 左右 | `COMM_TAG_MESH → CalcMeshTransportReq`，与 Ring Transport 分开 |
| 19 | `src/algorithm/base/alg_template/temp_all_gather/all_gather_mesh_direct.cc` | `AllgatherMeshDirect::RunAsync` | `L73-L177` | 最终 Direct Mesh 数据搬运实现 |

---

# 34. 一句话结论

```text
910B + 单机8卡 + HCCS全互联

不是：
8P Ring

而是：
ALG_LEVEL0_NP_MESH
→ TOPO_TYPE_NP_MESH
→ Mesh Executor
→ COMM_TAG_MESH
→ CalcMeshTransportReq
→ TEMPLATE_ALL_GATHER_MESH_DIRECT
```

**源码最终结论：Mesh。**
