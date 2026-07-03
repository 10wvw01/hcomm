# 进程级内存复用 SPEC

## 1. 背景与目标

### 1.1 现状

当前 `HcommMemReg` 内存注册流程: 每个 Endpoint 独立维护 `RegedMemMgr`, 内部用 `RmaBufferMgr` interval tree 按 `{addr, size}` 去重。去重作用域 = 单个 Endpoint 内。

跨 Endpoint (同网卡、同 rdmaHandle) 的多次注册同一内存, 会重复调用 `RaRegisterMr`, 造成冗余硬件注册开销。

### 1.2 目标

进程级内存复用: 同一网卡 (同 rdmaHandle) 下, 跨 Endpoint 的重复内存注册直接查表复用, 跳过 `RaRegisterMr` 硬件调用。

### 1.3 约束

- 硬件 MR (mrHandle) 绑定 rdmaHandle (RDMA ctx), 跨 rdmaHandle 不可复用
- rdmaHandle 由 `RdmaHandleManager` 进程级单例管理, 按 `{devPhyId, LinkProtoType, ipAddr, PortDeploymentType}` 复用
- 父 buffer (isAlias\_=false) 析构调 `RaDeregisterMr`, 子 buffer (isAlias\_=true) 不析构
- 不改动 `LocalRdmaRmaBuffer` / `LocalUbRmaBuffer` / `LocalIpcRmaBuffer` 类的构造/析构逻辑
- 不与 `RdmaHandleManager` (unified\_platform 层) 耦合

## 2. 核心设计

### 2.1 复用域

复用边界 = 同 rdmaHandle (同网卡 = 同 {devPhyId, protocol, ip, portType})。

跨 IP / 跨协议 / 跨 devPhyId = 不同 rdmaHandle = 不复用 (硬件约束)。

### 2.2 复用 key

```
key = {rdmaHandle, addr, size}
```

- `rdmaHandle`: 网卡唯一标识 (进程级单例)
- `addr` / `size`: 内存地址与大小

### 2.3 复用 value

```
value = {shared_ptr<void>, refCount}
```

- `shared_ptr<void>`: 持父 buffer (主 buffer, isAlias_=false) 的 shared_ptr, 类型擦除
- `refCount`: 引用计数

shared_ptr 类型擦除但析构安全: shared_ptr 构造时捕获 deleter, 析构时调正确类型析构函数 (含 `RaDeregisterMr`)。

### 2.4 容器选择

`cacheMap_` 用 `std::unordered_map<CacheKey, CacheEntry, CacheKeyHash>`:

- 精确 key 查询, 不需范围/区间语义
- O(1) 平均查找/插入/删除 (vs std::map 的 O(log n))
- CacheKey 需自定义 hash + operator==

### 2.5 引用计数机制

复用现有 `RmaBufferMgr` 同构机制:

- cache 持父 buffer shared\_ptr + refCount
- 子 buffer (alias) 共享父 mrHandle, 不持父 shared\_ptr
- refCount 归 0 -> cache erase -> shared\_ptr 释放 -> 父析构 -> `RaDeregisterMr`
- refCount > 0 -> 父不析构, mrHandle 有效

只有父 buffer 有权 dereg, 子 buffer 无权。与现有机制一致。

## 3. 模块设计

### 3.1 类图

```mermaid
classDiagram
    class ProcMemCache {
        <<singleton>>
        -static ProcMemCache* instance_
        -mutex cacheMtx_
        -unordered_map~CacheKey, CacheEntry, CacheKeyHash~ cacheMap_
        +static GetInstance() ProcMemCache&
        +Find(key) pair~bool, shared_ptr~void~~
        +Insert(key, shared_ptr~void~) void
        +AddRef(key) void
        +Del(key) bool
        +Erase(key) void
    }

    class CacheKey {
        +void* rdmaHandle
        +uintptr_t addr
        +u64 size
        +operator==(const CacheKey&) bool
    }

    class CacheKeyHash {
        +operator()(const CacheKey&) size_t
    }

    class CacheEntry {
        +shared_ptr~void~ bufferPtr
        +u64 refCount
    }

    class RegedMemMgr {
        <<abstract>>
        #rdmaHandle_ RdmaHandle
        +RegisterMemory(mem, memTag, memHandle)* HcclResult
        +UnregisterMemory(memHandle)* HcclResult
        +static RegisterMemoryImpl(mem, memTag, memHandle, rdmaHandle, allBuffers, logTag, makeAlias, makeNew) HcclResult
        +static UnregisterMemoryImpl(memHandle, rdmaHandle, allBuffers) HcclResult
    }

    class RoceRegedMemMgr {
        -allRegisteredBuffers_ vector
        +RegisterMemory(mem, memTag, memHandle) HcclResult
        +UnregisterMemory(memHandle) HcclResult
    }

    class UbRegedMemMgr {
        -allRegisteredBuffers_ vector
        +RegisterMemory(mem, memTag, memHandle) HcclResult
        +UnregisterMemory(memHandle) HcclResult
    }

    class AicpuTsRoceRegedMemMgr {
        -allRegisteredBuffers_ vector
        +RegisterMemory(mem, memTag, memHandle) HcclResult
        +UnregisterMemory(memHandle) HcclResult
    }

    ProcMemCache --> CacheKey : key
    ProcMemCache --> CacheEntry : value
    ProcMemCache ..> CacheKeyHash : hash
    RegedMemMgr --> ProcMemCache : 调用
    RoceRegedMemMgr --|> RegedMemMgr
    UbRegedMemMgr --|> RegedMemMgr
    AicpuTsRoceRegedMemMgr --|> RegedMemMgr
```

### 3.2 ProcMemCache 接口

| 接口            | 签名                                                   | 说明                                                            |
| ------------- | ---------------------------------------------------- | ------------------------------------------------------------- |
| `GetInstance` | `static ProcMemCache& GetInstance()`                 | 进程级单例                                                         |
| `Find`        | `pair<bool, shared_ptr<void>> Find(const CacheKey&)` | 查询, 返回命中标志 + 父 buffer                                         |
| `Insert`      | `void Insert(const CacheKey&, shared_ptr<void>)`     | 插入新条目, refCount=1                                             |
| `AddRef`      | `void AddRef(const CacheKey&)`                       | 命中复用时 refCount++                                              |
| `Del`         | `bool Del(const CacheKey&)`                          | unreg 时 refCount--, 归 0 返回 true (调用方负责释放 shared\_ptr 后 Erase) |
| `Erase`       | `void Erase(const CacheKey&)`                        | 显式删除条目                                                        |

### 3.3 RegedMemMgr 改造

#### RegisterMemoryImpl

```
[新增] 参数: RdmaHandle rdmaHandle

流程:
  1. ValidateMemParams(mem, memHandle)                                    [保留]
  2. 构造 BufferKey localBufferPtr                                        [保留]
  3. cacheKey = {rdmaHandle, mem.addr, mem.size}                          [新增]
  4. cached = ProcMemCache::Find(cacheKey)                                [新增]
  5. if cached.first (命中):                                              [新增分支]
       parent = static_pointer_cast<RmaBuffer>(cached.second)            [新增]
       rmaBuffer = makeAlias(localBufferPtr, parent)                     [保留, 但 parent 来源改为 cache]
       ProcMemCache::AddRef(cacheKey)                                    [新增]
  6. else (未命中):                                                       [新增分支]
       rmaBuffer = makeNew(localBufferPtr)                               [保留]
       ProcMemCache::Insert(cacheKey, static_pointer_cast<void>(rmaBuffer)) [新增]
  7. *memHandle = rmaBuffer.get()                                         [保留]
  8. allBuffers.push_back(rmaBuffer)                                      [保留]
```

#### UnregisterMemoryImpl

```
[新增] 参数: RdmaHandle rdmaHandle

流程:
  1. CHK_PTR_NULL(memHandle)                                              [保留]
  2. buffer = static_cast<RmaBuffer*>(memHandle)                          [保留]
  3. bufferInfo = buffer->GetBufferInfo()                                 [保留]
  4. cacheKey = {rdmaHandle, bufferInfo.first, bufferInfo.second}         [新增]
  5. if ProcMemCache::Del(cacheKey) (refCount 归 0):                      [新增, 替换原 mgr->Del]
       ProcMemCache::Erase(cacheKey)                                      [新增]
  6. allBuffers.erase(buffer)                                             [保留]

  [删除] ResolveAliasParent 逻辑 (原 L162-169: alias 找父遍历 allBuffers)
  [删除] mgr->Del(tempKey) (原 L174: per-endpoint tree 减引用)
```

移除 `ResolveAliasParent`: alias 与父 buffer 共享同一 cache key (`{rdmaHandle, addr, size}`), 注销时直接用当前 buffer 信息构造 key 调 `Del` 即可减父引用计数, 无需遍历 allBuffers 查找父 buffer。

## 4. 时序图

### 4.1 注册时序

```mermaid
sequenceDiagram
    participant Caller as 调用方
    participant HMR as HcommMemReg
    participant EP as Endpoint
    participant RMM as RegedMemMgr
    participant PMC as ProcMemCache
    participant HW as 硬件 (RaRegisterMr)

    Caller->>HMR: HcommMemReg(endpointHandle, memTag, mem)
    HMR->>HMR: 入参校验 + HcommResMgrInit()
    HMR->>EP: GetEndpoint + RefreshEndpointContext
    HMR->>EP: RegisterMemory(mem, memTag, memHandle)
    EP->>RMM: RegisterMemoryImpl(mem, rdmaHandle, ...)
    RMM->>RMM: 构造 cacheKey = {rdmaHandle, addr, size}
    RMM->>PMC: Find(cacheKey)
    PMC-->>RMM: 返回查找结果

    alt 命中 (已注册, 复用)
        PMC-->>RMM: 命中, cached.shared_ptr<void>
        RMM->>RMM: static_pointer_cast<RmaBuffer>(cached)
        RMM->>RMM: makeAlias(localBufferPtr, parent)
        Note over RMM: isAlias_=true, 不调 RaRegisterMr
        RMM->>PMC: AddRef(cacheKey)
        PMC-->>RMM: refCount++
    else 未命中 (首次注册)
        PMC-->>RMM: 未命中
        RMM->>RMM: makeNew(localBufferPtr) 构造主 buffer
        RMM->>HW: RaRegisterMr(rdmaHandle, info, mrHandle)
        HW-->>RMM: lkey, rkey, mrHandle
        Note over RMM: isAlias_=false
        RMM->>PMC: Insert(cacheKey, static_pointer_cast<void>(buffer))
        PMC-->>RMM: refCount=1
    end

    RMM->>RMM: *memHandle = buffer.get()
    RMM->>RMM: allBuffers.push_back
    RMM-->>EP: HCCL_SUCCESS
    EP-->>HMR: HCCL_SUCCESS
    HMR-->>Caller: HCCL_SUCCESS
```

### 4.2 注销时序

```mermaid
sequenceDiagram
    participant Caller as 调用方
    participant HMU as HcommMemUnreg
    participant EP as Endpoint
    participant RMM as RegedMemMgr
    participant PMC as ProcMemCache
    participant HW as 硬件 (RaDeregisterMr)

    Caller->>HMU: HcommMemUnreg(endpointHandle, memHandle)
    HMU->>EP: UnregisterMemory(memHandle)
    EP->>RMM: UnregisterMemoryImpl(memHandle, rdmaHandle, ...)
    RMM->>RMM: 取 bufferInfo {addr, size}
    RMM->>PMC: Del({rdmaHandle, addr, size})
    PMC->>PMC: refCount--

    alt refCount > 0 (引用未归零)
        PMC-->>RMM: false
        Note over RMM,HW: 不调 RaDeregisterMr, 父 buffer 仍在 cache
    else refCount == 0 (最后引用, 析构 dereg)
        PMC-->>RMM: true
        RMM->>PMC: Erase({rdmaHandle, addr, size})
        PMC->>PMC: cacheMap_.erase
        Note over PMC: 释放 shared_ptr<void> -> 引用计数归 0
        PMC->>HW: ~LocalRdmaRmaBuffer() 析构
        HW->>HW: RaDeregisterMr(rdmaHandle, mrHandle)
    end

    RMM->>RMM: allBuffers.erase(buffer)
    RMM-->>EP: HCCL_SUCCESS
    EP-->>HMU: HCCL_SUCCESS
    HMU-->>Caller: HCCL_SUCCESS
```

## 5. 改动清单与改动量评估

### 5.1 改动总览

| 分类 | 文件数 | 总改动量 (估) |
|------|--------|--------------|
| 新增 | 2 | ~200 行 |
| 基类核心改造 | 1 | ~80 行改动 |
| 派生类适配 (用基类模板) | 3 (6 文件) | ~30 行改动 |
| 构建 | 1 | ~2 行 |
| **合计** | **10 文件** | **~310 行** |

### 5.2 详细改动评估

| 文件 | 文件行数 | 改动类型 | 改动量 | 改动说明 | 难度 |
|------|---------|---------|-------|---------|------|
| `proc_mem_cache.h` | 新增 | 新增 | ~80 行 | ProcMemCache 单例类声明, CacheKey/CacheEntry/CacheKeyHash 结构体, mutex 保护 | 中 |
| `proc_mem_cache.cc` | 新增 | 新增 | ~120 行 | Find/Insert/AddRef/Del/Erase 实现, 线程安全 | 中 |
| `reged_mem_mgr.h` | 189 | 修改 | ~80 行 | `RegisterMemoryImpl`: 加 rdmaHandle 参数, Find 改查 cache, makeNew 后 Insert cache, 命中走 makeAlias + AddRef; `UnregisterMemoryImpl`: 加 rdmaHandle 参数, Del/Erase cache, 移除 ResolveAliasParent; 删 AddBuffer/RegisterOrAlias (或保留兼容) | 高 |
| `roce_mem.cc` | ~50 | 修改 | ~5 行 | RegisterMemoryImpl/UnregisterMemoryImpl 调用加传 rdmaHandle_ 参数, 移除 localRdmaRmaBufferMgr_ 参数 | 低 |
| `roce_mem.h` | 53 | 修改 | ~3 行 | 移除 localRdmaRmaBufferMgr_ 成员声明 + using | 低 |
| `urma_mem.cc` | ~50 | 修改 | ~5 行 | 同 roce_mem.cc | 低 |
| `urma_mem.h` | ~53 | 修改 | ~3 行 | 同 roce_mem.h | 低 |
| `ub_mem.cc` | ~50 | 修改 | ~5 行 | 同 roce_mem.cc (用 LocalIpcRmaBufferMgr) | 低 |
| `ub_mem.h` | ~43 | 修改 | ~3 行 | 同 roce_mem.h | 低 |
| `CMakeLists.txt` | - | 修改 | ~2 行 | 加 proc_mem_cache.cc 到源文件列表 | 低 |

### 5.3 改动量分布

```
新增 (proc_mem_cache.h/.cc)     ████████████████████ 200 行 (65%)
基类核心 (reged_mem_mgr.h)      ██████████ 80 行 (26%)
派生类适配 (roce/urma/ub)       ███ 30 行 (9%)
构建 (CMakeLists)               ▏ 2 行 (<1%)
```

### 5.4 各后端类型差异与改动范围说明

#### 差异点矩阵

| 维度 | roce/urma/ub (ascend950) | aicpu_ts_roce (ascend910) | hccs |
|------|--------------------------|---------------------------|------|
| 基类模板 | 用 RegisterMemoryImpl/UnregisterMemoryImpl | 不用, 自实现 | 不用, 自实现 |
| tree 归属 | RegedMemMgr 成员 (per-endpoint) | 进程级单例 map (按 devicePhyId) | NetDevContext (进程级, 按 netDevCtx) |
| tree 共享粒度 | per-endpoint (不共享) | per-devicePhyId (跨 endpoint 共享) | per-netDevCtx (跨 endpoint 共享) |
| mr 注册函数 | `RaRegisterMr(rdmaHandle, ...)` | `hrtRaRegGlobalMr(rdmaHandle, ...)` | IPC 语义 (非 RDMA MR) |
| mr 绑定 | rdmaHandle (per-ctx) | rdmaHandle (per-ctx, "Global" 可能跨 ctx) | netDevCtx (IPC 句柄) |
| 复用 key | `{addr, size}` (per-endpoint) | `{addr, size}` (per-phyId) | `{addr, size}` (per-netDevCtx) |
| 现有复用粒度 | per-endpoint | per-devicePhyId (已进程级) | per-netDevCtx (已进程级) |
| 需改动 | **是** (加 cache 提升 per-rdmaHandle) | **否** (已进程级复用) | **否** (已进程级复用) |

#### 为何只改 roce/urma/ub

**roce/urma/ub (ascend950)**:
- tree 是 RegedMemMgr 成员 (per-endpoint 实例)
- 同 rdmaHandle 下多 endpoint 各自持 tree, 不共享
- mr 用 `RaRegisterMr(rdmaHandle, ...)`, 绑定 rdmaHandle
- 同 rdmaHandle (同网卡) 下跨 endpoint 复用安全, 但 tree 不共享 -> 无法复用
- **需新增进程级 cache 提升复用域**

**aicpu_ts_roce (ascend910)**:
- tree 从 `g_phyIdToLocalBufferMgrCtx` 进程级 map 取, 按 devicePhyId 共享
- 同 devicePhyId 下多 endpoint 共享同一 tree
- mr 用 `hrtRaRegGlobalMr(rdmaHandle, ...)`, "Global" 可能跨 ctx 可用
- **现有已进程级复用, 不改**

**hccs**:
- tree 从 `netDevCtx->GetlocalIpcRmaBufferMgr()` 取, 属 NetDevContext (进程级)
- 同 netDevCtx 下多 endpoint 共享同一 tree
- 用 IPC 语义 (非 RDMA MR), 无 rdmaHandle 绑定问题
- **现有已进程级复用, 不改**

#### 风险提示

aicpu_ts_roce 按 devicePhyId 共享 tree, 但 mr 绑定 rdmaHandle (按 localIp)。同 phyId 不同 localIp 的 endpoint 共享 tree 时, alias 可能复用不同 rdmaHandle 的父 buffer mrHandle。这是**现有行为**, 依赖 `hrtRaRegGlobalMr` 的 "Global" 语义, 不在本次改动范围内。

### 5.5 风险点

| 文件 | 风险 |
|------|------|
| `reged_mem_mgr.h` | 基类模板改动影响 roce/urma/ub 派生类, 需保证接口兼容 |
| 全局 | 线程安全: ProcMemCache 需 mutex, 多 endpoint 并发注册场景 |

## 6. 不改动项

- `LocalRdmaRmaBuffer` / `LocalUbRmaBuffer` / `LocalIpcRmaBuffer` 类 (构造/析构不变)
- `RdmaHandleManager` (无耦合)
- `HcommMemReg` / `HcommMemUnreg` C 接口层 (透明)
- `RmaBufferMgr` 模板类 (可能被 cache 复用, 本身不改)
- `hccs_reged_mem_mgr` (tree 已进程级共享, 无需改)
- `aicpu_ts_roce_mem` (tree 已进程级共享, 无需改)

## 7. 关键设计决策

| 决策点               | 选择                                         | 理由                                          |
| ----------------- | ------------------------------------------ | ------------------------------------------- |
| 复用域               | 同 rdmaHandle (同网卡)                         | 硬件 MR 绑定 rdmaHandle, 跨 ctx 不可复用             |
| cache 层级          | base\_comm 层新单例                            | 不与 unified\_platform 层 RdmaHandleManager 耦合 |
| 复用 key            | `{rdmaHandle, addr, size}`                 | rdmaHandle 已封装网卡标识, makeNew lambda 可拿       |
| value 类型          | shared\_ptr<void> 类型擦除                     | 单例适配多 buffer 类型, 析构安全                       |
| 引用计数              | cache 持 shared\_ptr + refCount             | 复用现有 RmaBufferMgr 同构机制, 无析构冲突               |
| 改动层               | 基类 RegisterMemoryImpl/UnregisterMemoryImpl | 集中改动, 防霰弹式修改                                |
| per-endpoint tree | 删除                                         | 退化为容器, allBuffers 保留; 移除 ResolveAliasParent |

## 8. 风险与注意事项

1. **线程安全**: ProcMemCache 需加锁保护 cacheMap\_ (多 endpoint 并发注册)
2. **生命周期**: rdmaHandle 销毁时需清理对应 cache 条目 (或依赖 rdmaHandle 销毁后 cache 条目自然失效, 但需确认 shared\_ptr 引用是否阻止 rdmaHandle 销毁)
3. **跨后端类型**: shared\_ptr<void> 析构安全, 但 Find 返回后需 `static_pointer_cast` 转正确类型, 依赖 rdmaHandle 区分后端类型
4. **向后兼容**: per-endpoint RmaBufferMgr 移除后, 现有测试可能需更新

