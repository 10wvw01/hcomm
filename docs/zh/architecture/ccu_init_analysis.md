# CCU 初始化流程分析

## 元数据
- **分析日期**：2026-07-15
- **分析版本**：v1.0
- **代码版本**：ff48c7361
- **项目**：hcomm

## 目录
- [1. 概述](#1-概述)
- [2. 入口点分析](#2-入口点分析)
- [3. 执行路径分析](#3-执行路径分析)
- [4. 核心组件详解](#4-核心组件详解)
- [5. 执行模式分析](#5-执行模式分析)
- [6. 资源生命周期](#6-资源生命周期)
- [7. 数据结构分析](#7-数据结构分析)
- [8. 同步机制与错误处理](#8-同步机制与错误处理)
- [9. PlantUML 图表](#9-plantuml-图表)
- [10. 总结](#10-总结)
- [附录 A. 相关文件清单](#附录-a-相关文件清单)

---

## 1. 概述

CCU（Collection Compute Unit，集合计算单元）是 hcomm 中的硬件加速通信引擎。CCU 初始化流程负责完成从驱动拉起到资源就绪的全生命周期，是后续 CCU kernel 注册、翻译和下发的前置条件。

### 1.1 初始化分层架构

CCU 初始化分为两大层次：

| 层次 | 职责 | 关键类 | 触发时机 |
|------|------|--------|----------|
| **驱动级初始化** | 拉起 CCU 驱动、查询硬件能力、创建设备资源管理器 | `CcuDrvHandle` | 首个通信域创建 CCU 实例时 |
| **实例级初始化** | 按通信域申请批量资源、创建资源包 | `CcuInstance`、`CcuResPack` | 每个通信域创建 CCU 实例时 |

### 1.2 核心设计原则

- **单例按设备隔离**：所有管理器类（`CcuComponent`、`CcuResSpecifications`、`CcuResBatchAllocator`、`CcuKernelMgr`）均为按 `devLogicId` 索引的静态数组单例
- **引用计数共享驱动**：`CcuDrvHandle` 通过 `shared_ptr` + 全局 map 管理驱动生命周期，多个通信域共享同一驱动句柄
- **资源预分配策略**：`CcuResBatchAllocator` 在初始化时预分配块资源（LOOP/MS/CKE/Mission），减少运行时分配开销
- **新老通信域混跑**：当前实现复用 legacy 数据结构（`Hccl::CcuComponent` 等），避免反向依赖

---

## 2. 入口点分析

### 2.1 公共 API 入口

CCU 初始化的对外入口为 `HcommCcuInsCreate`：

```
文件：src/base_comm/primitives/api_c_adpt/ccu/ccu_launch.cc:45
签名：CcuResult HcommCcuInsCreate(const void *resDesc, uint32_t descNum, CcuInsHandle *insHandle)
```

**参数说明**：
- `resDesc`：指向 `CcuResDesc` 结构，包含 `dieId`（当前必须为 `CCU_MAX_IODIE_NUM`）和 `insType`（`CCU_SCHED` 或 `CCU_MS`）
- `descNum`：描述符数量，当前必须为 1
- `insHandle`：输出参数，返回 CCU 实例句柄

**关键逻辑**：
1. 校验 `resDesc` 和 `insHandle` 非空
2. 校验 `descNum == 1`
3. 校验 `dieId == CCU_MAX_IODIE_NUM`（当前不支持指定 die 创建实例）
4. 获取线程设备 ID：`HcclGetThreadDeviceId()`
5. 调用 `CcuInstanceMgr::GetInstance(devLogicId).Create(insType, *insHandle)`

### 2.2 CcuInstanceType 枚举

```
文件：src/base_comm/resources/ccu/pub_inc/ccu_device_res.h:20-26
```

| 值 | 名称 | 描述 |
|----|------|------|
| 0 | `CCU_DEFAULT` | 默认模式，等同 SCHED |
| 1 | `CCU_SCHED` | 调度模式，较少 loop 资源 |
| 2 | `CCU_MS` | 内存切片模式，较多 loop 资源 |
| 254 | `CCU_UNUSED` | 无效类型 |
| 255 | `CCU_RESERVED` | 保留 |

---

## 3. 执行路径分析

### 3.1 总体初始化流程

```
HcommCcuInsCreate()                                    [ccu_launch.cc:45]
  └─ CcuInstanceMgr::GetInstance(devLogicId)            [ccu_instance_mgr.cc:28]
  └─ CcuInstanceMgr::Create(insType, insHandle)         [ccu_instance_mgr.cc:63]
       └─ new CcuInstance(insType)                       [ccu_instance.h:29]
       └─ CcuInstance::Init()                            [ccu_instance.cc:44]
            ├─ HcclGetThreadDeviceId()                   获取设备逻辑 ID
            ├─ CcuInitFeature(devLogicId, ccuDrvHandle)  [ccu_dev_mgr_imp.cc:47]
            │    └─ CcuDrvHandle::Init()                  [ccu_drv_handle.cc:71]
            │         ├─ hrtGetDevicePhyIdByIndex()        获取物理设备 ID
            │         ├─ HccpTlvHdcManager::GetTlvHandle() 获取 TLV 句柄
            │         ├─ HccpRaTlvRequest(MSG_TYPE_CCU_INIT) 拉起 CCU 驱动
            │         ├─ CcuResSpecifications::Init()     [ccu_res_specs.cc:214]
            │         ├─ CcuComponent::Init()             [ccu_comp.cc:94]
            │         ├─ CcuResBatchAllocator::Init()     [ccu_res_batch_allocator.cc:46]
            │         ├─ CtxMgrImp::Init()                上下文管理器初始化
            │         └─ CcuKernelMgr::Init()             [ccu_kernel_mgr.cc:55]
            └─ CcuResPack::Init()                        [ccu_res_pack.cc:32]
                 ├─ CcuAllocResHandleByInsType()          [ccu_dev_mgr_imp.cc:156]
                 │    └─ CcuDevMgrImp::AllocResHandle()    批量资源分配
                 └─ CcuCheckResource()                    资源校验/刷新
```

### 3.2 CcuInstanceMgr::Create 详细流程

```
文件：src/base_comm/resources/ccu/ccu_instance/ccu_instance_mgr.cc:63
```

1. 加写锁 `insMapMutex_`（`shared_timed_mutex`）
2. 创建 `CcuInstance` 对象（`make_unique`，异常捕获）
3. 调用 `instance->Init()`
4. 递增 `instanceId_`，存入 `insMap_`
5. 返回 `insHandle`

### 3.3 CcuInstance::Init 详细流程

```
文件：src/base_comm/resources/ccu/ccu_instance/ccu_instance.cc:44
```

1. 校验 `insType_` 有效性（必须小于 `CCU_UNUSED`）
2. 获取设备逻辑 ID：`devLogicId_ = HcclGetThreadDeviceId()`
3. **驱动级初始化**（仅首次）：`CcuInitFeature(devLogicId_, ccuDrvHandle_)`
   - 若已初始化，直接复用已有的 `shared_ptr<CcuDrvHandle>`
   - 若被其他进程占用，返回 `CCU_E_DRV_BUSY`，标记 `ccuDriverInitAgainFlag`
4. **实例级资源初始化**：创建 `CcuResPack` 并调用 `Init()`
   - `CcuResPack::Init()` 根据实例类型申请批量资源
   - 若资源不足返回 `CCU_E_UNAVAIL`（上层可据此回退）

### 3.4 CcuDrvHandle::Init 详细流程

```
文件：src/base_comm/resources/ccu/ccu_device/ccu_drv_handle.cc:71
```

这是 CCU 驱动级初始化的核心，有严格的时序要求：

1. `hrtGetDevicePhyIdByIndex()` — 获取物理设备 ID
2. `HccpTlvHdcManager::GetInstance().GetTlvHandle(devLogicId_)` — 获取 TLV HDC 通道句柄
3. `HccpRaTlvRequest(tlvHandle_, TLV_MODULE_TYPE_CCU, MSG_TYPE_CCU_INIT)` — 通过 TLV 通道拉起 CCU 驱动
   - 返回 `HCCL_E_AGAIN` 表示被其他进程占用 → 返回 `CCU_E_DRV_BUSY`
   - 返回非成功 → 返回 `CCU_E_DRV_INIT_FAILED`
4. **按序初始化平台层组件**：
   - `CcuResSpecifications::Init()` — 查询硬件能力
   - `CcuComponent::Init()` — 设备资源管理初始化
   - `CcuResBatchAllocator::Init()` — 批量资源预分配
   - `CtxMgrImp::Init()` — 上下文管理器初始化
5. `CcuKernelMgr::Init()` — Kernel 管理器初始化（最后执行，依赖前面的资源）

### 3.5 CcuComponent::Init 详细流程

```
文件：src/base_comm/resources/ccu/ccu_device/ccu_comp/ccu_comp.cc:94
```

这是设备级初始化最复杂的部分：

1. **获取物理设备 ID**：`hrtGetDevicePhyIdByIndex(devLogicId_, devPhyId_)`
2. **检查 Die 使能状态**：`CheckDiesEnable()`
   - 获取 CCU 版本（当前仅 `CCU_V1`）
   - 查询驱动可用 Die（`GetDieDrvEnableFlags`）
   - 为每个可用 Die 选择环回 EID（`ChooseLoopEids` → `FindOneUsableEid`）
   - 校验至少有一个 Die 可用
3. **创建 CCU RMA 缓冲区**：`CreateCcuRmaBuffer()`
   - 为每个可用 Die 创建 `LocalUbRmaBuffer`（72MB CCU 资源空间）
4. **创建资源管理器**：`CreateResourceManagers()`
   - 为每个可用 Die 创建 `CcuChannelCtxMgrV1`（通道上下文管理器）
   - 为每个可用 Die 创建 `CcuResAllocator`（资源 ID 分配器）
5. **创建环回通道**：`CreateLoopChannels()`
   - 为每个 Die 创建环回 channel（`CreateLoopChannel`）
   - 分配 jetty 资源（`Alloc` → `CreateAndImportLoopJettys`）
   - 获取环回 TP 信息（`GetLoopTpInfo` → `RequestNewLoopTpInfo`）
   - 配置环回通道（`ConfigLoopChannel`）
6. **配置 MS ID 和 Token**：`ConfigMsIdToken()`
   - 通过 `RaCustomChannel` 设置每个 Die 的 MSID 和 Token
7. **TaskKill 恢复**：`SetTaskKill()` → `SetTaskKillDone()`
   - 清理可能残留的 mission 状态

---

## 4. 核心组件详解

### 4.1 CcuInstanceMgr

```
文件：src/base_comm/resources/ccu/ccu_instance/ccu_instance_mgr.h
```

| 成员 | 类型 | 用途 |
|------|------|------|
| `initializedFlag_` | `bool` | 初始化标志 |
| `devLogicId_` | `int32_t` | 设备逻辑 ID |
| `instanceId_` | `CcuInsHandle` | 实例 ID 自增计数器 |
| `insMapMutex_` | `shared_timed_mutex` | 读写锁，保护 insMap_ |
| `insMap_` | `unordered_map<CcuInsHandle, unique_ptr<CcuInstance>>` | 实例映射表 |

**设计要点**：
- 静态数组单例：`static CcuInstanceMgr instanceMgrs[MAX_MODULE_DEVICE_NUM + 1]`
- `GetInstance(deviceLogicId)` 按 `devLogicId` 索引返回对应单例
- `devLogicId` 越界时使用备份设备索引 `MAX_MODULE_DEVICE_NUM`

### 4.2 CcuInstance

```
文件：src/base_comm/resources/ccu/ccu_instance/ccu_instance.h
```

| 成员 | 类型 | 用途 |
|------|------|------|
| `registerState_` | `RegisterState` | 注册状态（IDLE/REGISTERING） |
| `insType_` | `CcuInstanceType` | 实例类型（SCHED/MS） |
| `devLogicId_` | `int32_t` | 设备逻辑 ID |
| `ccuDrvHandle_` | `shared_ptr<CcuDrvHandle>` | 驱动句柄（共享） |
| `resPack_` | `unique_ptr<CcuResPack>` | 资源包 |
| `kernelHandles_` | `vector<CcuKernelHandle>` | 已注册 kernel 列表 |
| `untranslatedKernelHandles_` | `vector<CcuKernelHandle>` | 待翻译 kernel 列表 |

**析构顺序**（重要，不得随意调整）：
1. 注销所有 kernel handle
2. 释放资源包（`resPack_ = nullptr`）
3. 减少驱动引用计数（`ccuDrvHandle_ = nullptr`）
4. 调用 `CcuDeinitFeature()` 尝试关闭驱动（最后一个通信域时生效）

### 4.3 CcuDrvHandle

```
文件：src/base_comm/resources/ccu/ccu_device/ccu_drv_handle.h
```

| 成员 | 类型 | 用途 |
|------|------|------|
| `devLogicId_` | `int32_t` | 设备逻辑 ID |
| `devPhyId_` | `uint32_t` | 设备物理 ID |
| `tlvHandle_` | `void*` | TLV 通道句柄 |

**全局驱动管理**（`ccu_dev_mgr_imp.cc:42-44`）：
- `ccuDrvHandleMap`：`unordered_map<int32_t, shared_ptr<CcuDrvHandle>>` — 按 `devLogicId` 存储驱动句柄
- `ccuDrvHandleMutex`：全局互斥锁，保护 `ccuDrvHandleMap`
- `ccuDriverInitAgainFlag`：标记进程内 CCU 驱动是否重复拉起失败

**引用计数机制**：
- `CcuInitFeature` 中创建 `shared_ptr<CcuDrvHandle>` 存入 map
- 后续通信域通过 `ccuDrvHandle = iter->second` 共享
- `CcuDeinitFeature` 中检查 `use_count() == 1`，仅最后一个引用时才真正关闭驱动

### 4.4 CcuResSpecifications

```
文件：src/base_comm/resources/ccu/ccu_device/ccu_res_specs.h
```

负责查询和管理 CCU 硬件资源规格。

**Init() 流程**（`ccu_res_specs.cc:214`）：
1. 获取物理设备 ID
2. 检查 ARM+X86 标志（`CheckArmX86Flag` → `CcuGetMainboardId`）
3. 确定 CCU 版本（当前固定为 `CCU_V1`）
4. 遍历每个 Die：
   - `CheckDieEnable(devPhyId, dieId)` — 通过 `CCU_U_OP_GET_DIE_WORKING` 查询 Die 是否工作
   - `CheckResSpecifications(devPhyId, dieId, ccuVersion, resSpecs)` — 通过 `CCU_U_OP_GET_BASIC_INFO` 查询资源规格
   - 解析能力寄存器 caps[0-4]，提取各类资源数量

**资源规格解析**（`ParseOutBuffToResSpecInfo`）：

| Caps 字段 | 位域 | 资源类型 |
|-----------|------|----------|
| cap0[15:0] | instructionNum | 指令数量 |
| cap0[23:16] | missionNum | Mission 数量 |
| cap0[31:24] | loopEngineNum | Loop 引擎数量 |
| cap1[15:0] | gsaNum | GSA 数量 |
| cap1[31:16] | xnNum | XN 数量 |
| cap2[15:0] | ckeNum | CKE 数量 |
| cap2[31:16] | msNum | MS 数量 |
| cap3[15:0] | channelNum | Channel 数量 |
| cap3[31:16] | jettyNum | Jetty 数量 |
| cap4[7:0] | pfeNum | PFE 数量 |

### 4.5 CcuComponent

```
文件：src/base_comm/resources/ccu/ccu_device/ccu_comp/ccu_comp.h
```

CCU 设备组件管理的核心类，管理通道、资源分配器、环回通道等。

| 成员 | 类型 | 用途 |
|------|------|------|
| `devLogicId_` | `int32_t` | 设备逻辑 ID |
| `devPhyId_` | `uint32_t` | 设备物理 ID |
| `ccuVersion_` | `CcuVersion` | CCU 版本 |
| `dieEnableFlags_` | `array<bool, 2>` | Die 使能标志 |
| `loopFeCommAddrMap_` | `unordered_map<uint8_t, pair<uint32_t, CommAddr>>` | 环回 FE/地址映射 |
| `ccuRmaBufferMap_` | `unordered_map<uint8_t, unique_ptr<LocalUbRmaBuffer>>` | CCU RMA 缓冲区 |
| `channelCtxMgrs_` | `array<unique_ptr<CcuChannelCtxMgr>, 2>` | 通道上下文管理器 |
| `resAllocators_` | `array<unique_ptr<CcuResAllocator>, 2>` | 资源分配器 |
| `loopChannelIds_` | `array<uint32_t, 2>` | 环回通道 ID |
| `createdOutParamMap_` | `unordered_map<uint8_t, vector<HrtRaUbJettyCreatedOutParam>>` | 已创建 Jetty 参数 |
| `importedOutParamMap_` | `unordered_map<uint8_t, vector<ImportOutParamPair>>` | 已导入 Jetty 参数 |
| `tpInfoMap_` | `unordered_map<uint8_t, TpInfo>` | TP 信息 |
| `tpAttrInfoMap_` | `unordered_map<uint8_t, TpAttrInfo>` | TP 属性信息 |
| `status` | `CcuTaskKillStatus` | TaskKill 状态机 |

### 4.6 CcuResBatchAllocator

```
文件：src/base_comm/resources/ccu/ccu_device/ccu_res_batch_allocator.h
```

批量资源分配器，采用预分配块策略。

**Init() 流程**（`ccu_res_batch_allocator.cc:46`）：
1. 获取 Die 使能标志
2. `PreAllocBlockRes()` — 预分配块资源（LOOP/MS/CKE）
   - 计算每类资源的最大块数：`GetPreAllocatedMaxBlockNum`
   - 从 `CcuComponent` 批量申请资源
   - 构建块信息列表（`BlockInfo`）
   - A+X 环境下跳过 die0 的 CCUA0 MS 块
3. `missionMgr_.PreAlloc()` — 预分配 Mission 资源
   - 要求双 Die 的 Mission startId 一致（`FUSION_MULTIPLE_DIE` 模式）

**块资源策略**（`CcuBlockResStrategy`）：

| 资源类型 | 块大小 |
|----------|--------|
| Loop | 8 |
| CKE | 8 |
| MS | 64 |
| Mission | 2 |

### 4.7 CcuKernelMgr

```
文件：src/base_comm/resources/ccu/ccu_kernel/ccu_kernel_mgr.h
```

Kernel 管理器，负责 kernel 注册、翻译和指令下发。

**Init() 流程**（`ccu_kernel_mgr.cc:55`）：
1. 遍历每个 Die
2. 查询 Die 使能状态
3. `InstantiationTranslator(dieId)` — 实例化翻译器
   - 获取 Die 内/Die 间环回 channelId
   - 获取 CCU Token 信息
   - 为每个 Die 创建 16 组 `CcuRepReferenceManager` + `CcuRepTranslator`
   - 统计并申请翻译器所需资源

---

## 5. 执行模式分析

### 5.1 CCU 实例类型与资源需求

两种实例类型对应不同的资源请求模板：

**CCU_MS 模式**（`ConfigCcuResReqCcuMs`，`ccu_dev_mgr_imp.cc:125`）：

| 资源类型 | 请求数量 |
|----------|----------|
| blockLoopEngine | 8*8*2 = 128 |
| blockMs | 64*8*2 = 1024 |
| cke | 32 |
| blockCke | 8*8*2 = 128 |
| continuousXn | 400 |
| gsa | 400 |
| mission | 2 |

**CCU_SCHED 模式**（`ConfigCcuResReqCcuSched`，`ccu_dev_mgr_imp.cc:140`）：

| 资源类型 | 请求数量 |
|----------|----------|
| blockLoopEngine | 16 |
| blockMs | 128 |
| cke | 32 |
| blockCke | 16 |
| continuousXn | 400 |
| gsa | 400 |
| mission | 2 |

**关键差异**：CCU_MS 模式请求更多 loop 和 MS 资源，适合计算密集型场景；CCU_SCHED 模式资源较少，适合调度场景。

### 5.2 主板类型限制

```
文件：src/base_comm/resources/ccu/ccu_dev_mgr_imp.cc:189-198
```

- 标卡环境（`MAINBOARD_PCIE_STD`）不支持 `CCU_MS` 模式
- A+X 环境（`MAINBOARD_A_X_SERVER` / `MAINBOARD_PCIE_STD`）下 Die0 的 CCUA0 MS 资源不可用

---

## 6. 资源生命周期

### 6.1 资源分配流程

```
1. CcuInstance::Init()
   └─ CcuInitFeature()           [驱动级，进程内首次]
   │    └─ CcuDrvHandle::Init()
   │         ├─ TLV 通道拉起 CCU 驱动
   │         ├─ CcuResSpecifications::Init()  查询硬件能力
   │         ├─ CcuComponent::Init()          创建设备资源管理器
   │         │    ├─ 创建 RMA Buffer（72MB/Die）
   │         │    ├─ 创建 ChannelCtxMgr + ResAllocator
   │         │    ├─ 创建环回 Channel + Jetty
   │         │    └─ 配置 MSID + Token
   │         ├─ CcuResBatchAllocator::Init()  预分配块资源
   │         │    ├─ 预分配 LOOP/MS/CKE 块
   │         │    └─ 预分配 Mission
   │         └─ CcuKernelMgr::Init()           实例化翻译器
   │
   └─ CcuResPack::Init()         [实例级，每个通信域]
        ├─ CcuAllocResHandleByInsType()
        │    └─ 按实例类型配置资源请求
        │    └─ CcuResBatchAllocator::AllocResHandle()  分配批量资源
        └─ CcuCheckResource()    刷新资源信息到 resRepo_
```

### 6.2 资源释放流程

```
CcuInstance::~CcuInstance()
  ├─ CcuKernelMgr::UnRegister()    释放每个 kernel 的指令资源
  ├─ resPack_ = nullptr             触发 CcuResPack 析构
  │    └─ CcuReleaseResHandle()     释放批量资源句柄
  └─ ccuDrvHandle_ = nullptr        减少驱动引用计数
       └─ CcuDeinitFeature()        最后一个引用时关闭驱动
            └─ CcuDrvHandle::Deinit()
                 ├─ CcuKernelMgr::Deinit()
                 ├─ CtxMgrImp::Deinit()
                 ├─ CcuResBatchAllocator::Deinit()
                 ├─ CcuComponent::Deinit()
                 │    ├─ UnimportAllJettys()
                 │    ├─ ReleaseAllTpInfos()
                 │    └─ DestroyAllJettys()
                 ├─ CcuResSpecifications::Deinit()
                 └─ HccpRaTlvRequest(MSG_TYPE_CCU_UNINIT)
```

### 6.3 资源所有权

| 资源 | 所有者 | 生命周期 |
|------|--------|----------|
| CCU 驱动 | `CcuDrvHandle`（`shared_ptr` 全局 map） | 进程内首个~最后一个通信域 |
| RMA Buffer | `CcuComponent`（`unique_ptr`） | 驱动生命周期 |
| Channel/Jetty | `CcuComponent`（`unique_ptr`） | 驱动生命周期 |
| 块资源池 | `CcuResBatchAllocator` | 驱动生命周期 |
| 批量资源句柄 | `CcuResPack`（`unique_ptr`） | 通信域生命周期 |
| Kernel | `CcuKernelMgr`（`unique_ptr`） | 通信域生命周期 |
| 指令空间 | `CcuKernelMgr`（`hrtMalloc`） | 驱动生命周期 |

---

## 7. 数据结构分析

### 7.1 核心数据结构关系

| 结构 | 用途 | 位置 |
|------|------|------|
| `CcuResDesc` | 实例创建描述符 | `ccu_device_res.h:30` |
| `CcuResSpecInfo` | 硬件资源规格信息 | `ccu_res_specs.h:53` |
| `CcuBlockResStrategy` | 块资源策略 | `ccu_res_specs.h:46` |
| `BlockInfo` | 块资源信息 | `ccu_res_batch_allocator.h:24` |
| `CcuResRepository` | 批量资源仓库 | `ccu_res_repo.h` |
| `CcuResReq` | 资源请求 | `ccu_res_repo.h` |
| `ChannelResInfo` | 通道资源信息 | `ccu_channel_ctx_mgr.h:26` |
| `ChannelCfg` | 通道配置 | `ccu_dev_mgr_imp.h:54` |
| `JettyCfg` | Jetty 配置 | `ccu_dev_mgr_imp.h:43` |
| `ResInfo` | 资源信息（startId, num） | legacy |

### 7.2 CCU 资源空间布局

```
CCU 资源空间（72MB per Die）
┌────────────────────────────────┐ 0x0
│         CCUA 空间               │
├────────────────────────────────┤ 0x800000 (CCU_V1_CCUM_OFFSET)
│         CCUM 空间               │
│  ├─ INS 指令空间 (1MB)          │  0x800000
│  ├─ GSA 空间 (32KB)            │  0x900000
│  ├─ XN 空间                    │  0x908000
│  └─ WQE 基础块                 │  0x1000000
└────────────────────────────────┘
```

### 7.3 CcuOpcodeType 操作码

| 操作码 | 值 | 用途 |
|--------|----|------|
| `CCU_U_OP_GET_VERSION` | 0 | 获取 CCU 版本 |
| `CCU_U_OP_GET_BASIC_INFO` | 11 | 获取基础资源信息 |
| `CCU_U_OP_GET_DIE_WORKING` | 15 | 查询 Die 工作状态 |
| `CCU_U_OP_SET_MSID_TOKEN` | 53 | 设置 MSID 和 Token |
| `CCU_U_OP_SET_TASKKILL` | 54 | 启动 TaskKill |
| `CCU_U_OP_CLEAN_TASKKILL_STATE` | 55 | 清除 TaskKill 状态 |
| `CCU_U_OP_SET_CHANNEL` | 256 | 设置 Channel 数据 |
| `CCU_U_OP_SET_INSTRUCTION` | 251 | 设置指令数据 |
| `CCU_U_OP_SET_CKE` | 254 | 设置 CKE 数据 |

---

## 8. 同步机制与错误处理

### 8.1 线程安全机制

| 组件 | 锁类型 | 保护范围 |
|------|--------|----------|
| `CcuInstanceMgr` | `shared_timed_mutex` | `insMap_` 读写保护 |
| `CcuComponent` | `mutex` (innerMutex_) | 初始化/反初始化串行 |
| `CcuComponent` | `mutex` (taskKillMutex_) | TaskKill 状态机串行 |
| `CcuResBatchAllocator` | `mutex` | 资源分配/释放串行 |
| `CcuKernelMgr` | `mutex` (kernelMapMutex_) | kernel 注册/注销串行 |
| `CcuKernelMgr` | `mutex` (translateMutex_) | 翻译操作串行 |
| `CcuChannelCtxMgrV1` | `mutex` | 通道分配/配置/释放串行 |
| `CcuResIdAllocator` | `mutex` | ID 分配/释放串行 |
| 驱动句柄 map | `mutex` (ccuDrvHandleMutex) | 全局驱动句柄 map 保护 |

### 8.2 错误处理模式

**CCU 错误码**（`ccu_types.h:23`）：

| 错误码 | 值 | 含义 | 处理策略 |
|--------|----|------|----------|
| `CCU_SUCCESS` | 0 | 成功 | - |
| `CCU_E_PARA` | 1 | 参数错误 | 直接返回 |
| `CCU_E_PTR` | 2 | 空指针 | 直接返回 |
| `CCU_E_INTERNAL` | 4 | 内部错误 | 直接返回 |
| `CCU_E_UNAVAIL` | 7 | 资源不足 | 上层可回退 |
| `CCU_E_DRV_BUSY` | 4098 | 驱动被占用 | 标记 flag，后续直接返回 |

**关键宏**：
- `CCU_CHK_RET(expr)` — 检查返回值，非成功则返回
- `CCU_CHK_PTR_NULL(ptr)` — 检查指针非空
- `EXCEPTION_HANDLE_BEGIN/END` / `EXCEPTION_CATCH` — 异常捕获包装

### 8.3 TaskKill 状态机

```
文件：src/base_comm/resources/ccu/ccu_device/ccu_comp/ccu_comp.h:130
```

```
INIT ──SetTaskKill──> TASK_KILL ──SetTaskKillDone──> INIT
                          │
                          └──CleanTaskKillState──> INIT
```

| 状态 | 值 | 说明 |
|------|----|------|
| `INIT` | 0 | 初始状态 |
| `TASK_KILL` | 1 | 已触发 TaskKill |
| `KILL_DONE` | 2 | TaskKill 完成 |
| `CLEAN_TIF` | 3 | 清理 TIF 表 |
| `INVALID` | 4 | 无效状态 |

初始化时执行 `SetTaskKill()` → `SetTaskKillDone()` 清理可能残留的 mission 状态。

### 8.4 环回通道超时控制

- `LOOP_CHANNEL_WAIT_TIMEOUT_MS = 10000`（10秒）— 获取 TP 信息超时
- `ONE_HUNDRED_MICROSEC_OF_USLEEP = 100`（100微秒）— 重试间隔
- 获取 TP 信息失败返回 `HCCL_E_AGAIN` 时重试，直到超时

---

## 9. PlantUML 图表

### 9.1 时序图

@startuml
title CCU 初始化流程时序图

actor 用户
participant "API层" as API
participant "InstanceMgr" as InsMgr
participant "CcuInstance" as Instance
participant "CcuInitFeature" as InitFeature
participant "CcuDrvHandle" as DrvHandle
participant "ResSpecs" as Specs
participant "CcuComponent" as Comp
participant "BatchAllocator" as Batch
participant "KernelMgr" as KrlMgr
participant "ResPack" as ResPack
participant "TLV/驱动" as TLV

用户 -> API: HcommCcuInsCreate(resDesc)
API -> API: 参数校验
API -> InsMgr: GetInstance(devLogicId).Create(insType)

InsMgr -> Instance: new CcuInstance(insType)
InsMgr -> Instance: Init()

== 驱动级初始化（仅首次）==

Instance -> InitFeature: CcuInitFeature(devLogicId, ccuDrvHandle)

alt 驱动已初始化
    InitFeature --> Instance: 复用已有 shared_ptr<CcuDrvHandle>
else 驱动未初始化
    InitFeature -> DrvHandle: new CcuDrvHandle(devLogicId)
    InitFeature -> DrvHandle: Init()

    DrvHandle -> TLV: GetTlvHandle(devLogicId)
    DrvHandle -> TLV: RaTlvRequest(MSG_TYPE_CCU_INIT)

    alt 驱动被其他进程占用
        TLV --> DrvHandle: HCCL_E_AGAIN
        DrvHandle --> InitFeature: CCU_E_DRV_BUSY
        InitFeature -> InitFeature: 设置 ccuDriverInitAgainFlag = true
    else 驱动拉起成功
        TLV --> DrvHandle: SUCCESS

        DrvHandle -> Specs: Init()
        Specs -> TLV: GET_DIE_WORKING / GET_BASIC_INFO
        TLV --> Specs: 硬件能力信息
        Specs --> DrvHandle: SUCCESS

        DrvHandle -> Comp: Init()
        Comp -> Comp: CheckDiesEnable()
        Comp -> Comp: CreateCcuRmaBuffer()
        Comp -> Comp: CreateResourceManagers()
        Comp -> Comp: CreateLoopChannels()
        Comp -> Comp: ConfigMsIdToken()
        Comp -> Comp: SetTaskKill() / SetTaskKillDone()
        Comp --> DrvHandle: SUCCESS

        DrvHandle -> Batch: Init()
        Batch -> Comp: PreAllocBlockRes()
        Batch -> Comp: PreAllocMissionRes()
        Batch --> DrvHandle: SUCCESS

        DrvHandle -> KrlMgr: Init()
        KrlMgr -> KrlMgr: InstantiationTranslator(dieId)
        KrlMgr --> DrvHandle: SUCCESS

        DrvHandle --> InitFeature: SUCCESS
        InitFeature -> InitFeature: 存入 ccuDrvHandleMap
    end
end

InitFeature --> Instance: ccuDrvHandle

== 实例级资源初始化 ==

Instance -> ResPack: new CcuResPack(insType)
Instance -> ResPack: Init()

ResPack -> ResPack: CcuAllocResHandleByInsType()
ResPack -> Batch: AllocResHandle(resReq)

alt 资源充足
    Batch -> Batch: AllocBlockRes()
    Batch -> Batch: AllocConsecutiveRes()
    Batch -> Batch: AllocDiscreteRes()
    Batch --> ResPack: SUCCESS
    ResPack -> ResPack: CcuCheckResource() 刷新资源
    ResPack --> Instance: SUCCESS
else 资源不足
    Batch --> ResPack: CCU_E_UNAVAIL
    ResPack --> Instance: CCU_E_UNAVAIL
end

Instance --> InsMgr: SUCCESS
InsMgr -> InsMgr: 存入 insMap_, 递增 instanceId_
InsMgr --> API: insHandle
API --> 用户: CCU_SUCCESS

@enduml

### 9.2 执行架构图

@startuml
title CCU 初始化架构图

package "API 层" {
    [HcommCcuInsCreate\nccu_launch.cc] as API
}

package "实例管理层" {
    [CcuInstanceMgr\nccu_instance_mgr.h] as InsMgr
    [CcuInstance\nccu_instance.h] as Instance
    [CcuResPack\nccu_res_pack.h] as ResPack
}

package "驱动管理层" {
    [CcuInitFeature\nccu_dev_mgr_imp.cc] as InitFeature
    [CcuDrvHandle\nccu_drv_handle.h] as DrvHandle
}

package "设备资源管理层" {
    [CcuResSpecifications\nccu_res_specs.h] as Specs
    [CcuComponent\nccu_comp.h] as Comp
    [CcuResBatchAllocator\nccu_res_batch_allocator.h] as Batch
    [CcuKernelMgr\nccu_kernel_mgr.h] as KrlMgr
}

package "CcuComponent 子组件" {
    [CcuChannelCtxMgrV1] as ChMgr
    [CcuResAllocator] as ResAlloc
    [LocalUbRmaBuffer] as RmaBuf
    [LoopChannel] as LoopCh
}

package "TLV/驱动层" {
    [HccpTlvHdcManager] as TlvMgr
    [RaCustomChannel] as RaCustom
    [HccpUbCreateJetty] as UbJetty
}

API --> InsMgr : Create()
InsMgr --> Instance : 创建+Init
Instance --> InitFeature : CcuInitFeature
Instance --> ResPack : 创建+Init

InitFeature --> DrvHandle : 创建+Init
DrvHandle --> TlvMgr : GetTlvHandle
DrvHandle --> RaCustom : MSG_TYPE_CCU_INIT

DrvHandle --> Specs : Init
DrvHandle --> Comp : Init
DrvHandle --> Batch : Init
DrvHandle --> KrlMgr : Init

Comp --> ChMgr : 创建 per Die
Comp --> ResAlloc : 创建 per Die
Comp --> RmaBuf : 创建 per Die
Comp --> LoopCh : 创建 per Die
Comp --> UbJetty : Create+Import

Batch --> Comp : PreAlloc 资源
KrlMgr --> Comp : 获取 LoopChannelId

ResPack --> Batch : AllocResHandle

@enduml

### 9.3 数据流图

@startuml
title CCU 初始化数据结构关系

class CcuResDesc {
    + dieId: uint32_t
    + insType: CcuInstanceType
}

class CcuResSpecInfo {
    + msId: uint32_t
    + missionKey: uint32_t
    + resourceAddr: uint64_t
    + loopEngineNum: uint32_t
    + missionNum: uint32_t
    + instructionNum: uint32_t
    + xnNum: uint32_t
    + gsaNum: uint32_t
    + msNum: uint32_t
    + ckeNum: uint32_t
    + jettyNum: uint32_t
    + channelNum: uint32_t
    + pfeNum: uint32_t
}

class CcuResReq {
    + loopEngineReq: array[2]
    + blockLoopEngineReq: array[2]
    + msReq: array[2]
    + blockMsReq: array[2]
    + ckeReq: array[2]
    + blockCkeReq: array[2]
    + continuousXnReq: array[2]
    + xnReq: array[2]
    + gsaReq: array[2]
    + missionReq: MissionReq
}

class CcuResRepository {
    + loopEngine: array[2]
    + blockLoopEngine: array[2]
    + ms: array[2]
    + blockMs: array[2]
    + cke: array[2]
    + blockCke: array[2]
    + continuousXn: array[2]
    + xn: array[2]
    + gsa: array[2]
    + mission: MissionResInfo
}

class BlockInfo {
    + id: uint32_t
    + startId: uint32_t
    + num: uint32_t
    + handle: uintptr_t
    + allocated: bool
}

class CcuBlockResStrategy {
    + loopNum: uint32_t = 8
    + ckeNum: uint32_t = 8
    + msNum: uint32_t = 64
    + missionNum: uint32_t = 2
}

class ChannelCfg {
    + channelId: uint32_t
    + remoteEid: Eid
    + tpn: uint32_t
    + remoteCcuVa: uint64_t
    + memTokenId: uint32_t
    + memTokenValue: uint32_t
    + jettyCfgs: vector<JettyCfg>
}

CcuResDesc "1" --> "1" CcuResReq : insType决定
CcuResSpecInfo "1" --> "*" BlockInfo : 驱动容量
CcuBlockResStrategy "1" --> "*" BlockInfo : 块大小
CcuResReq "1" --> "1" CcuResRepository : 分配结果
BlockInfo "*" --> "1" CcuResRepository : 块资源映射
CcuResRepository "1" --> "1" ChannelCfg : 通道配置

note bottom of CcuResReq
  CCU_MS 和 CCU_SCHED
  使用不同的资源请求模板
end note

note bottom of BlockInfo
  预分配块资源池
  支持 A+X 环境跳过 CCUA0
end note

@enduml

---

## 10. 总结

### 10.1 关键发现

1. **两级初始化架构**：CCU 初始化分为驱动级（进程内首次，通过 `CcuInitFeature`）和实例级（每个通信域，通过 `CcuResPack::Init`），通过 `shared_ptr` 引用计数管理驱动生命周期。

2. **严格的初始化时序**：`CcuDrvHandle::Init()` 内组件必须按序初始化 — `ResSpecs` → `Component` → `BatchAllocator` → `CtxMgrImp` → `KernelMgr`，因为后者依赖前者的资源。

3. **资源预分配策略**：`CcuResBatchAllocator` 在初始化时预分配所有 LOOP/MS/CKE/Mission 块资源，运行时仅从块池中标记分配/释放，避免频繁与驱动交互。

4. **环回通道机制**：每个 Die 在初始化时创建环回 channel（源 EID = 目标 EID），用于 Die 内/Die 间 CCU 通信，使用 RTP 协议避免 link down 阻塞。

5. **新老通信域混跑**：当前实现复用 legacy 的 `Hccl::CcuComponent`、`Hccl::CcuResSpecifications` 等类，通过 `using` 别名映射，避免反向依赖。

6. **多进程驱动隔离**：通过 `ccuDriverInitAgainFlag` 标记防止多进程重复拉起 CCU 驱动，被占用进程直接返回 `CCU_E_DRV_BUSY`。

7. **TaskKill 恢复**：初始化时主动执行 `SetTaskKill()` → `SetTaskKillDone()` 清理可能残留的 mission 状态，确保干净的初始环境。

### 10.2 潜在风险点

- **全局静态变量**：`ccuDrvHandleMap`、`ccuDriverInitAgainFlag` 等全局变量在多线程环境下依赖互斥锁保护，但 `ccuDriverInitAgainFlag` 一旦置位后不可恢复，进程内后续所有 CCU 初始化都会失败。
- **环回 TP 超时**：获取环回 TP 信息有 10 秒超时，网络异常时可能阻塞初始化。
- **资源不足回退**：`CcuResPack::Init()` 返回 `CCU_E_UNAVAIL` 时需要上层正确处理回退逻辑。

### 10.3 建议后续分析

- CCU Kernel 注册与翻译流程（`CcuKernelMgr::Register` / `Translate`）
- CCU Kernel 下发流程（`HcommCcuKernelLaunch`）
- CCU Representation（中间表示）系统
- CCU Transport 层初始化与数据传输

---

## 附录 A. 相关文件清单

### A.1 API 层

| 文件 | 用途 |
|------|------|
| `src/base_comm/primitives/api_c_adpt/ccu/ccu_launch.cc` | CCU 公共 API 实现 |

### A.2 实例管理层

| 文件 | 用途 |
|------|------|
| `src/base_comm/resources/ccu/ccu_instance/ccu_instance_mgr.h` | 实例管理器头文件 |
| `src/base_comm/resources/ccu/ccu_instance/ccu_instance_mgr.cc` | 实例管理器实现 |
| `src/base_comm/resources/ccu/ccu_instance/ccu_instance.h` | 实例头文件 |
| `src/base_comm/resources/ccu/ccu_instance/ccu_instance.cc` | 实例实现 |
| `src/base_comm/resources/ccu/ccu_instance/ccu_res_pack.h` | 资源包头文件 |
| `src/base_comm/resources/ccu/ccu_instance/ccu_res_pack.cc` | 资源包实现 |

### A.3 驱动管理层

| 文件 | 用途 |
|------|------|
| `src/base_comm/resources/ccu/ccu_device/ccu_dev_mgr_imp.h` | 设备管理实现头文件 |
| `src/base_comm/resources/ccu/ccu_device/ccu_dev_mgr_imp.cc` | 设备管理实现（含 `CcuInitFeature`） |
| `src/base_comm/resources/ccu/ccu_device/ccu_drv_handle.h` | 驱动句柄头文件 |
| `src/base_comm/resources/ccu/ccu_device/ccu_drv_handle.cc` | 驱动句柄实现 |

### A.4 设备资源管理层

| 文件 | 用途 |
|------|------|
| `src/base_comm/resources/ccu/ccu_device/ccu_res_specs.h` | 资源规格头文件 |
| `src/base_comm/resources/ccu/ccu_device/ccu_res_specs.cc` | 资源规格实现 |
| `src/base_comm/resources/ccu/ccu_device/ccu_res_batch_allocator.h` | 批量分配器头文件 |
| `src/base_comm/resources/ccu/ccu_device/ccu_res_batch_allocator.cc` | 批量分配器实现 |
| `src/base_comm/resources/ccu/ccu_device/ccu_comp/ccu_comp.h` | CCU 组件头文件 |
| `src/base_comm/resources/ccu/ccu_device/ccu_comp/ccu_comp.cc` | CCU 组件实现 |
| `src/base_comm/resources/ccu/ccu_device/ccu_comp/ccu_res_allocator.h` | 资源分配器头文件 |
| `src/base_comm/resources/ccu/ccu_device/ccu_comp/ccu_res_allocator.cc` | 资源分配器实现 |
| `src/base_comm/resources/ccu/ccu_device/ccu_comp/ccu_channel/ccu_channel_ctx_mgr.h` | 通道上下文管理器基类 |
| `src/base_comm/resources/ccu/ccu_device/ccu_comp/ccu_channel/ccu_channel_ctx_v1/ccu_channel_ctx_mgr_v1.cc` | V1 通道上下文管理器实现 |

### A.5 Kernel 管理层

| 文件 | 用途 |
|------|------|
| `src/base_comm/resources/ccu/ccu_kernel/ccu_kernel_mgr.h` | Kernel 管理器头文件 |
| `src/base_comm/resources/ccu/ccu_kernel/ccu_kernel_mgr.cc` | Kernel 管理器实现 |

### A.6 公共定义

| 文件 | 用途 |
|------|------|
| `include/ccu/ccu_types.h` | CCU 类型定义 |
| `src/base_comm/resources/ccu/pub_inc/ccu_common.h` | CCU 公共常量 |
| `src/base_comm/resources/ccu/pub_inc/ccu_device_pub.h` | CCU 设备公共接口 |
| `src/base_comm/resources/ccu/pub_inc/ccu_device_res.h` | CCU 设备资源定义 |

## 附录 B. 关键常量

| 常量 | 值 | 位置 | 说明 |
|------|----|------|------|
| `CCU_MAX_IODIE_NUM` | 2 | `ccu_common.h:18` | 最大 IO Die 数量 |
| `CCU_RESOURCE_SIZE` | 72MB | `ccu_res_specs.h:18` | CCU 资源空间大小 |
| `CCU_V1_CCUM_OFFSET` | 0x800000 | `ccu_res_specs.h:19` | V1 CCUM 偏移 |
| `CCU_RESOURCE_INS_RESERVE_SIZE` | 1MB | `ccu_res_specs.h:33` | INS 预留空间 |
| `CCU_V1_RESOURCE_GSA_RESERVE_SIZE` | 32KB | `ccu_res_specs.h:34` | GSA 预留空间 |
| `CCU_WQEBB_RESOURCE_NUM` | 4096 | `ccu_res_specs.h:29` | WQEBB 资源数量 |
| `CCU_V1_PER_DIE_PFE_RESERVED_NUM` | 16 | `ccu_res_specs.h:30` | 每 Die PFE 预留数量 |
| `CCU_PER_DIE_JETTY_RESERVED_NUM` | 128 | `ccu_res_specs.h:31` | 每 Die Jetty 预留数量 |
| `LOOP_CHANNEL_WAIT_TIMEOUT_MS` | 10000 | `ccu_comp.cc:56` | 环回 TP 获取超时 |
| `MSID_CONFIG_ARMX86_MAINBOARD` | 6 | `ccu_comp.cc:61` | A+X 环境 MSID 交织粒度 |
