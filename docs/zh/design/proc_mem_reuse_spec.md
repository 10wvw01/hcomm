# 进程级内存复用 SPEC

## 1. 背景与目标

### 1.1 现状

当前 `HcommMemReg` 内存注册流程: 每个 Endpoint 独立 `make_unique` 一个 `RegedMemMgr` 派生类实例, 内部用 `RmaBufferMgr` interval tree 按 `{addr, size}` 去重。

**Endpoint 实例内**: 同一 Endpoint 多次注册同一内存 (同 `{addr, size}`), tree 命中走 alias 复用, 跳过 `RaRegisterMr`。buffer 复用域 = 单个 Endpoint 实例内。

**跨 Endpoint 实例**: 同网卡 (同 rdmaHandle) 下多个 Endpoint 各自持独立 `RegedMemMgr` 实例 + 独立 tree, tree 不共享。同一内存被两 EP 注册时, 各自 tree 未命中 -> 各调一次 `RaRegisterMr` -> 冗余硬件注册。

即: 现状支持 Endpoint 实例内 buffer 复用, 但跨 Endpoint 实例无法复用。

### 1.2 目标

进程级内存复用: 同一网卡 (同 rdmaHandle) 下, 跨 Endpoint 的重复内存注册直接查表复用, 跳过 `RaRegisterMr` 硬件调用。

### 1.3 约束

- 硬件 MR (mrHandle) 绑定 rdmaHandle (RDMA ctx), 跨 rdmaHandle 不可复用
- rdmaHandle 由 `RdmaHandleManager` 进程级单例管理, 按 `{devPhyId, LinkProtoType, ipAddr, PortDeploymentType}` 复用
- 父 buffer (isAlias\_=false) 析构调 `RaDeregisterMr`, 子 buffer (isAlias\_=true) 不析构
- 不改动 `LocalRdmaRmaBuffer` / `LocalUbRmaBuffer` / `LocalIpcRmaBuffer` 类的构造/析构逻辑
- 不改动 `RmaBufferMgr` 模板类
- 不改动 `RegedMemMgr::RegisterMemoryImpl` / `UnregisterMemoryImpl` 基类模板逻辑
- 不与 `RdmaHandleManager` (unified\_platform 层) 耦合

## 2. 核心设计

### 2.1 复用域

复用边界 = 同 rdmaHandle (同网卡 = 同 {devPhyId, protocol, ip, portType})。

跨 IP / 跨协议 / 跨 devPhyId = 不同 rdmaHandle = 不复用 (硬件约束)。

### 2.2 复用 key

```
key = {devPhyId, protocol, ip, portType}
```

- `devPhyId`: 设备物理 ID (u32)
- `protocol`: `Hccl::LinkProtoType` (RDMA / UB)
- `ip`: `Hccl::IpAddress`
- `portType`: `Hccl::PortDeploymentType` (HOST_NET / DEV_NET)

key 字段与 `RdmaHandleManager::GetByAddr` 入参同构 -> 同 key 必同 rdmaHandle, 硬件 MR 复用安全。

### 2.3 复用 value

```
value = {shared_ptr<RegedMemMgr>, refCount}
```

- `shared_ptr<RegedMemMgr>`: 整个 `RegedMemMgr` 派生类实例 (含 `RmaBufferMgr` tree + `allBuffers` vector + `rdmaHandle_`)
- `refCount`: 持有该实例的 Endpoint 数

**共享整个 RegedMemMgr 实例** (而非仅共享 tree 或父 buffer shared_ptr):
- tree 跨 EP 共享 -> `RmaBufferMgr::Find/Add/Del` 同构机制直接复用, 无需改 `RegisterMemoryImpl` 逻辑
- `allBuffers` 跨 EP 共享 -> alias buffer 也跨 EP 可见, `ResolveAliasParent` 遍历不变
- `rdmaHandle_` 同 key 必同值, 共享安全

### 2.4 容器选择

`cacheMap_` 用 `std::unordered_map<CacheKey, CacheEntry, CacheKeyHash>`:

- 精确 key 查询, 不需范围/区间语义
- O(1) 平均查找/插入/删除 (vs std::map 的 O(log n))
- CacheKey 需自定义 hash + operator==

### 2.5 引用计数机制

两层引用计数:

**EP 层 (单例 refCount)**:
- EP `Init` 时 `GetOrCreate(key, creator)` -> hit 则 refCount++, miss 则 creator() 建实例并 insert refCount=1
- EP 析构时 `Release(key)` -> refCount--, 归 0 则 erase cacheMap 条目 -> shared_ptr 释放 -> RegedMemMgr 析构

**Buffer 层 (RmaBufferMgr tree ref, 不变)**:
- `RegisterMemoryImpl` 命中 -> `AddBuffer(parent)` -> tree 内 buffer ref++
- `UnregisterMemoryImpl` -> `Del(tempKey)` -> tree 内 buffer ref--, 归 0 tree erase -> buffer 析构 -> `RaDeregisterMr`

两层独立: EP refCount 管 RegedMemMgr 实例生命周期, tree ref 管 buffer 生命周期。

## 3. 模块设计

### 3.1 类图

```mermaid
classDiagram
    class ProcRegedMemMgrCache {
        <<singleton>>
        -static ProcRegedMemMgrCache* instance_
        -mutex mtx_
        -unordered_map~CacheKey, CacheEntry, CacheKeyHash~ cacheMap_
        +static GetInstance() ProcRegedMemMgrCache&
        +GetOrCreate(key, creator) shared_ptr~RegedMemMgr~
        +Release(key) void
    }

    class CacheKey {
        +u32 devPhyId
        +LinkProtoType protocol
        +IpAddress ip
        +PortDeploymentType portType
        +operator==(const CacheKey&) bool
    }

    class CacheKeyHash {
        +operator()(const CacheKey&) size_t
    }

    class CacheEntry {
        +shared_ptr~RegedMemMgr~ mgrPtr
        +u64 refCount
    }

    class RegedMemMgr {
        <<abstract>>
        #rdmaHandle_ RdmaHandle
        #mutable mutex memMtx_
        +RegisterMemory(mem, memTag, memHandle)* HcclResult
        +UnregisterMemory(memHandle)* HcclResult
        +static RegisterMemoryImpl(...) HcclResult
        +static UnregisterMemoryImpl(...) HcclResult
    }

    class RoceRegedMemMgr {
        -localRdmaRmaBufferMgr_ unique_ptr
        -allRegisteredBuffers_ vector
        +RegisterMemory(mem, memTag, memHandle) HcclResult
        +UnregisterMemory(memHandle) HcclResult
    }

    class UbRegedMemMgr {
        -localIpcRmaBufferMgr_ unique_ptr
        -allRegisteredBuffers_ vector
        +RegisterMemory(mem, memTag, memHandle) HcclResult
        +UnregisterMemory(memHandle) HcclResult
    }

    class Endpoint {
        #shared_ptr~RegedMemMgr~ regedMemMgr_
        #CacheKey cacheKey_
        +Init()*
        ~Endpoint()
    }

    ProcRegedMemMgrCache --> CacheKey : key
    ProcRegedMemMgrCache --> CacheEntry : value
    ProcRegedMemMgrCache ..> CacheKeyHash : hash
    Endpoint --> ProcRegedMemMgrCache : GetOrCreate/Release
    Endpoint o--> RegedMemMgr : shared_ptr
    RegedMemMgr <|-- RoceRegedMemMgr
    RegedMemMgr <|-- UbRegedMemMgr
```

### 3.2 ProcRegedMemMgrCache 接口

| 接口 | 签名 | 说明 |
|------|------|------|
| `GetInstance` | `static ProcRegedMemMgrCache& GetInstance()` | 进程级单例 |
| `GetOrCreate` | `shared_ptr<RegedMemMgr> GetOrCreate(const CacheKey&, function<shared_ptr<RegedMemMgr>()> creator)` | hit: refCount++ 返已有 shared_ptr; miss: 调 `creator()` 建实例 insert refCount=1 |
| `Release` | `void Release(const CacheKey&)` | refCount--, 归 0 则 erase cacheMap 条目 |

`GetOrCreate` 用 CreatorFn lambda 模式: 单例层不感知派生类 (`RoceRegedMemMgr` / `UbRegedMemMgr`), 由 EP 侧 lambda 决定构造哪个派生类。基类 `RegedMemMgr` 抽象, 单例不耦合具体后端。

### 3.3 RegedMemMgr 改造 (最小)

**基类 `reged_mem_mgr.h`**:
- 新增 `mutable std::mutex memMtx_` 保护成员 (跨 EP 并发访问 tree + allBuffers)
- `RegisterMemoryImpl` / `UnregisterMemoryImpl` static 模板逻辑**不改**

**派生类 `roce_mem.cc` / `urma_mem.cc` / `ub_mem.cc`**:
- `RegisterMemory` / `UnregisterMemory` fn 开头加 `std::lock_guard<std::mutex> lock(memMtx_)`
- fn 内部调用 `RegisterMemoryImpl` / `UnregisterMemoryImpl` 的参数**不变**

加锁原因: 原设计 per-EP 实例, 单 EP 内 Register/Unreg 串行, tree 无锁安全。改共享后多 EP 并发改 `std::map` (RmaBufferMgr 内部) + `std::vector` (allBuffers) -> data race。`AicpuTsRoceRegedMemMgr` 已有先例用 `std::lock_guard` 保护共享 tree。

### 3.4 Endpoint 改造

#### Init (以 CpuRoceEndpoint 为例)

```
[原] regedMemMgr_ = std::make_unique<RoceRegedMemMgr>();
     regedMemMgr_->rdmaHandle_ = ctxHandle_;

[新] auto& cache = ProcRegedMemMgrCache::GetInstance();
     cacheKey_ = {devPhyId, Hccl::LinkProtoType::RDMA, ipAddr, Hccl::PortDeploymentType::HOST_NET};
     regedMemMgr_ = cache.GetOrCreate(cacheKey_, [this](){
         auto m = std::make_shared<RoceRegedMemMgr>();
         m->rdmaHandle_ = ctxHandle_;
         return m;
     });
```

#### 析构

```
[新增] ~Endpoint() { ProcRegedMemMgrCache::GetInstance().Release(cacheKey_); }
```

#### 成员

- `regedMemMgr_` 类型已为 `shared_ptr<RegedMemMgr>` (基类 endpoint.h 既是), 无需改类型, 仅改构造方式 `make_unique` -> `GetOrCreate` 返 shared_ptr
- 新增 `CacheKey cacheKey_` 成员 (各 EP header)

## 4. 时序图

### 4.1 Endpoint Init 取 RegedMemMgr

```mermaid
sequenceDiagram
    participant EP as Endpoint
    participant Cache as ProcRegedMemMgrCache
    participant Creator as CreatorFn lambda
    participant RMM as RegedMemMgr

    EP->>EP: 计算 cacheKey = {devPhyId, protocol, ip, portType}
    EP->>Cache: GetOrCreate(cacheKey, creator)
    Cache->>Cache: 查 cacheMap_

    alt 命中 (同网卡已有 EP 建过)
        Cache-->>EP: 返回已有 shared_ptr<RegedMemMgr>, refCount++
        Note over EP,RMM: 复用现有 RegedMemMgr (含 tree + allBuffers + rdmaHandle_)
    else 未命中 (首次)
        Cache->>Creator: 调 creator()
        Creator->>RMM: make_shared<RoceRegedMemMgr>() + 设 rdmaHandle_
        Creator-->>Cache: 返回 shared_ptr
        Cache->>Cache: insert {key, {mgrPtr, refCount=1}}
        Cache-->>EP: 返回 shared_ptr
    end
    EP->>EP: regedMemMgr_ = shared_ptr, cacheKey_ = key
```

### 4.2 注册时序 (共享 RegedMemMgr 实例上, 内部逻辑不变)

前提: EP 已通过 4.1 取得共享 `RegedMemMgr` 实例 (`regedMemMgr_` 指向单例 cache 中的实例)。多 EP 并发调用时, `lock_guard(memMtx_)` 保护共享 tree + allBuffers。`RegisterMemoryImpl` 逻辑不变, tree 命中走 alias 复用, 未命中调 `RaRegisterMr`。

```mermaid
sequenceDiagram
    participant Caller as 调用方
    participant HMR as HcommMemReg
    participant EP as Endpoint
    participant RMM as RegedMemMgr (共享实例)
    participant HW as 硬件 (RaRegisterMr)

    Caller->>HMR: HcommMemReg(endpointHandle, memTag, mem)
    HMR->>EP: RegisterMemory(mem, memTag, memHandle)
    EP->>RMM: regedMemMgr_->RegisterMemory(mem, memTag, memHandle)
    RMM->>RMM: lock_guard(memMtx_)
    RMM->>RMM: RegisterMemoryImpl(mem, ..., localRdmaRmaBufferMgr_, allBuffers, ...)
    RMM->>RMM: tree.Find({addr, size})

    alt tree 命中 (已注册, 复用)
        RMM->>RMM: makeAlias(localBufferPtr, parent)
        Note over RMM: isAlias_=true, 不调 RaRegisterMr
        RMM->>RMM: tree.AddBuffer(parent) ref++
    else tree 未命中 (首次)
        RMM->>RMM: makeNew(localBufferPtr) 构造主 buffer
        RMM->>HW: RaRegisterMr(rdmaHandle, info, mrHandle)
        HW-->>RMM: lkey, rkey, mrHandle
        Note over RMM: isAlias_=false
        RMM->>RMM: tree.AddBuffer(buffer) ref=1
    end

    RMM->>RMM: *memHandle = buffer.get()
    RMM->>RMM: allBuffers.push_back
    RMM-->>EP: HCCL_SUCCESS
    EP-->>HMR: HCCL_SUCCESS
    HMR-->>Caller: HCCL_SUCCESS
```

### 4.3 注销时序 (共享 RegedMemMgr 实例上, 内部逻辑不变)

前提: 同 4.2, EP 调用共享实例的 `UnregisterMemory`。`UnregisterMemoryImpl` 逻辑不变, tree ref 归 0 才析构父 buffer -> `RaDeregisterMr`。

```mermaid
sequenceDiagram
    participant Caller as 调用方
    participant HMU as HcommMemUnreg
    participant EP as Endpoint
    participant RMM as RegedMemMgr (共享实例)
    participant HW as 硬件 (RaDeregisterMr)

    Caller->>HMU: HcommMemUnreg(endpointHandle, memHandle)
    HMU->>EP: UnregisterMemory(memHandle)
    EP->>RMM: regedMemMgr_->UnregisterMemory(memHandle)
    RMM->>RMM: lock_guard(memMtx_)
    RMM->>RMM: UnregisterMemoryImpl(memHandle, ..., allBuffers, ...)
    RMM->>RMM: IsAlias? -> ResolveAliasParent -> refBuffer
    RMM->>RMM: tree.Del(refBufferKey)

    alt tree ref > 0 (引用未归零)
        Note over RMM,HW: 不调 RaDeregisterMr, 父 buffer 仍在 tree
    else tree ref == 0 (最后引用)
        RMM->>RMM: tree erase
        Note over RMM: shared_ptr 释放 -> 父析构
        RMM->>HW: ~LocalRdmaRmaBuffer() 析构
        HW->>HW: RaDeregisterMr(rdmaHandle, mrHandle)
    end

    RMM->>RMM: allBuffers.erase(buffer)
    RMM-->>EP: HCCL_SUCCESS
    EP-->>HMU: HCCL_SUCCESS
    HMU-->>Caller: HCCL_SUCCESS
```

### 4.4 Endpoint 析构释放 RegedMemMgr

```mermaid
sequenceDiagram
    participant EP as Endpoint
    participant Cache as ProcRegedMemMgrCache
    participant RMM as RegedMemMgr

    EP->>Cache: Release(cacheKey_)
    Cache->>Cache: refCount--
    alt refCount > 0 (其他 EP 仍持有)
        Note over Cache: 条目保留
    else refCount == 0 (最后 EP)
        Cache->>Cache: cacheMap_.erase(key)
        Cache->>RMM: shared_ptr 释放
        RMM->>RMM: ~RegedMemMgr() -> tree 清空 -> buffer 析构
    end
    EP->>EP: regedMemMgr_.reset()
```

## 5. 改动清单与改动量评估

### 5.1 改动总览

| 分类 | 文件数 | 总改动量 (估) |
|------|--------|--------------|
| 新增 (单例) | 2 | ~150 行 |
| 基类加 mutex | 1 | ~2 行 |
| 派生类加 lock_guard | 3 (6 文件) | ~6 行 |
| EP Init/析构改造 | 5 (10 文件) | ~35 行 |
| EP header 加 cacheKey_ | 5 | ~5 行 |
| 构建 | 1 | ~2 行 |
| **合计** | **12 文件** | **~200 行** |

### 5.2 详细改动评估

| 文件 | 文件行数 | 改动类型 | 改动量 | 改动说明 | 难度 |
|------|---------|---------|-------|---------|------|
| `proc_reged_mem_mgr_cache.h` | 新增 | 新增 | ~60 行 | ProcRegedMemMgrCache 单例声明, CacheKey/CacheEntry/CacheKeyHash | 中 |
| `proc_reged_mem_mgr_cache.cc` | 新增 | 新增 | ~90 行 | GetOrCreate/Release 实现, 线程安全 | 中 |
| `reged_mem_mgr.h` | 189 | 修改 | ~2 行 | 加 `mutable std::mutex memMtx_` protected 成员 | 低 |
| `roce_mem.cc` | 218 | 修改 | ~2 行 | Register/Unreg fn 加 `lock_guard(memMtx_)` | 低 |
| `roce_mem.h` | 53 | 修改 | 0 | 不改 (localRdmaRmaBufferMgr_ 保留) | - |
| `urma_mem.cc` | ~50 | 修改 | ~2 行 | 同 roce_mem.cc | 低 |
| `ub_mem.cc` | 72 | 修改 | ~2 行 | 同 roce_mem.cc | 低 |
| `cpu_roce_endpoint.cc` | ~130 | 修改 | ~8 行 | Init 改 GetOrCreate + 析构加 Release | 低 |
| `cpu_urma_endpoint.cc` | ~70 | 修改 | ~8 行 | 同上 | 低 |
| `uboe_endpoint.cc` | ~103 | 修改 | ~8 行 | 同上 (key proto=UB, ip=eid) | 低 |
| `urma_endpoint.cc` | ~90 | 修改 | ~8 行 | 同上 | 低 |
| `ub_mem_endpoint.cc` | ~17 | 修改 | ~8 行 | 同上 (UbMemRegedMemMgr) | 低 |
| 5 个 EP header | - | 修改 | ~5 行 | 加 `CacheKey cacheKey_` 成员 | 低 |
| `CMakeLists.txt` | - | 修改 | ~2 行 | 加 proc_reged_mem_mgr_cache.cc | 低 |

### 5.3 改动量分布

```
新增 (cache h/cc)            ████████████ 150 行 (75%)
基类+派生类加锁 (3 文件)      ▏ 8 行 (4%)
EP 改造 (5 EP + 5 header)    ███ 40 行 (20%)
构建                          ▏ 2 行 (1%)
```

### 5.4 各后端类型差异与改动范围说明

#### 差异点矩阵

| 维度 | roce/urma/ub/uboe (ascend950) | aicpu_ts_roce (ascend910) | hccs |
|------|--------------------------|---------------------------|------|
| RegedMemMgr 构造 | EP `make_unique` (per-EP) | EP `make_shared` (per-EP 实例, 但 tree 进程级) | EP `make_shared` (per-EP 实例, 但 tree 进程级) |
| tree 归属 | RegedMemMgr 成员 (per-endpoint) | 进程级单例 map (按 devicePhyId) | NetDevContext (进程级, 按 netDevCtx) |
| tree 共享粒度 | per-endpoint (不共享) | per-devicePhyId (跨 endpoint 共享) | per-netDevCtx (跨 endpoint 共享) |
| mr 注册函数 | `RaRegisterMr(rdmaHandle, ...)` | `hrtRaRegGlobalMr(rdmaHandle, ...)` | IPC 语义 (非 RDMA MR) |
| 需改动 | **是** (改走单例共享实例) | **否** (已进程级) | **否** (已进程级) |

#### 为何只改 ascend950 后端

**roce/urma/ub/uboe (ascend950)**:
- RegedMemMgr 是 per-EP 实例, tree 是实例成员
- 同 rdmaHandle 下多 EP 各自持实例, tree 不共享
- **需改: EP 从单例取共享 RegedMemMgr 实例**

**aicpu_ts_roce (ascend910)**:
- tree 从 `g_phyIdToLocalBufferMgrCtx` 进程级 map 取, 按 devicePhyId 共享
- EP 已 `make_shared` 但 tree 本身进程级共享
- **不改**

**hccs**:
- tree 从 `netDevCtx->GetlocalIpcRmaBufferMgr()` 取, 属 NetDevContext (进程级)
- **不改**

#### 改动的 5 个 EP

| EP | 文件 | RegedMemMgr 派生类 | rdmaHandle 来源 | CacheKey |
|----|------|---------------------|-----------------|----------|
| CpuRoceEndpoint | cpu_roce_endpoint.cc | RoceRegedMemMgr | ctxHandle_ (GetByAddr RDMA) | {phyId, RDMA, ip, HOST_NET} |
| CpuUrmaEndpoint | cpu_urma_endpoint.cc | UbRegedMemMgr | ctxHandle_ (GetByAddr UB) | {phyId, UB, ip, HOST_NET} |
| UboeEndpoint | uboe_endpoint.cc | UbRegedMemMgr | ctxHandle_ (GetByIp eid) | {phyId, UB, eid, HOST_NET} |
| UrmaEndpoint | urma_endpoint.cc | UbRegedMemMgr | ctxHandle_ (GetByIp) | {phyId, UB, ip, HOST_NET} |
| UbMemEndpoint | ub_mem_endpoint.cc | UbMemRegedMemMgr | 无 rdmaHandle_ | {phyId, UB, ip, HOST_NET} |

注: `portType` 由 EP 硬编码 (与现有 `rdmaHandleMgr.GetByAddr` 调用点一致), `EndpointDesc` 不含 portType 字段。

### 5.5 风险点

| 位置 | 风险 |
|------|------|
| `reged_mem_mgr.h` | 加 mutex 成员, 派生类需 include `<mutex>` (已传递依赖) |
| 派生类 fn | 加 lock_guard, 需确认无死锁 (Register/Unreg 不互调, 不回调 EP) |
| 全局 | ProcRegedMemMgrCache 需 mutex 保护 cacheMap\_ |

## 6. 不改动项

- `LocalRdmaRmaBuffer` / `LocalUbRmaBuffer` / `LocalIpcRmaBuffer` 类 (构造/析构不变)
- `RdmaHandleManager` (无耦合)
- `HcommMemReg` / `HcommMemUnreg` C 接口层 (透明)
- `RmaBufferMgr` 模板类 (本身不改)
- `RegedMemMgr::RegisterMemoryImpl` / `UnregisterMemoryImpl` static 模板逻辑 (不改)
- `hccs_reged_mem_mgr` (tree 已进程级共享, 无需改)
- `aicpu_ts_roce_mem` (tree 已进程级共享, 无需改)
- `AicpuTsRoceEndpoint` / `HccsEndpoint` (不改)

## 7. 关键设计决策

| 决策点 | 选择 | 理由 |
|--------|------|------|
| 复用域 | 同 rdmaHandle (同 {devPhyId, protocol, ip, portType}) | 硬件 MR 绑定 rdmaHandle, 跨 ctx 不可复用 |
| 共享粒度 | 整个 RegedMemMgr 实例 | tree+allBuffers 跨 EP 共享, RegisterMemoryImpl 逻辑不变, 改动最小 |
| cache 层级 | base\_comm 层 `reged_mems/` 新单例 | 不与 unified\_platform 层 RdmaHandleManager 耦合 |
| 复用 key | `{devPhyId, protocol, ip, portType}` | 与 RdmaHandleManager GetByAddr 入参同构, 同 key 必同 rdmaHandle |
| 构造责任 | EP 传 CreatorFn lambda | 单例不感知派生类, 基类不耦合具体后端 |
| 释放策略 | EP 显式调 Release(key) | 与 GetOrCreate 对称, O(1) 查找 |
| EP 成员类型 | shared_ptr (基类已是) + 新增 cacheKey_ | 无需改类型, 仅改构造方式 |
| 线程安全 | RegedMemMgr 加 mutable mutex, 派生类 fn 加 lock_guard | 跨 EP 并发改 tree+allBuffers 需锁, 基类 static fn 不改 |
| RegedMemMgr 逻辑 | 不改 RegisterMemoryImpl/UnregisterMemoryImpl | 复用原 tree 机制, 避免霰弹式修改 |

## 8. 风险与注意事项

1. **线程安全 (RegedMemMgr 内)**: 跨 EP 并发访问共享 tree + allBuffers, 派生类 Register/Unreg fn 必须加 `lock_guard(memMtx_)`。RmaBufferMgr 内部 `std::map` 非线程安全。
2. **线程安全 (单例)**: ProcRegedMemMgrCache 需 mutex 保护 cacheMap\_ (多 EP 并发 Init/析构)。
3. **死锁**: Register/Unreg fn 持 memMtx_ 期间不得回调 EP 或互调, 需确认调用链无环。
4. **生命周期**: EP 析构 Release(key) -> refCount 归 0 -> RegedMemMgr 析构 -> tree 清空 -> buffer 析构 -> `RaDeregisterMr`。shared_ptr 引用链自洽。
5. **rdmaHandle_ 一致性**: 同 key 的两 EP 必同 rdmaHandle (RdmaHandleManager 按 key 复用)。CreatorFn lambda 在 miss 时设 rdmaHandle_, hit 时复用已有值, 两者必相等。
6. **UbMemEndpoint 无 rdmaHandle\_**: UbMemRegedMemMgr 不依赖 rdmaHandle_, 共享安全 (IPC 语义)。
7. **向后兼容**: EP `make_unique` -> `GetOrCreate` 返 shared_ptr, `regedMemMgr_` 类型不变, 现有测试 `ep.regedMemMgr_ = std::make_shared<FakeRegedMemMgr>()` 仍兼容。
