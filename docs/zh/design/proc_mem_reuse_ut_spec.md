# 进程级内存复用 UT SPEC

## 1. 目标

针对 [进程级内存复用 SPEC](./proc_mem_reuse_spec.md) 描述的"同一段 buffer 多次注册"场景, 设计 C API 层 (`HcommMemReg` / `HcommMemUnreg`) 的 UT 用例, 覆盖:

- 单 EP 内同 buffer 多次注册 (alias 复用, 基线)
- 跨 EP 不共享 RegedMemMgr (原架构, 冗余硬件注册)
- 跨 EP 共享 RegedMemMgr (SPEC 改造后, alias 跨 EP 复用)
- 注销引用计数归零
- 父子 buffer 跨 EP 共享
- 原架构硬件失败模拟 (冗余注册第二次被硬件拒绝)

## 2. 测试层与注入方式

### 2.1 测试层

C API 层: `HcommMemReg` / `HcommMemUnreg` (定义于 `src/base_comm/primitives/api_c_adpt/hcomm_c_adpt.cc`)。

调用链:
```
HcommMemReg(handle, tag, mem, &memHandle)
  -> g_EndpointMap.GetEndpoint(handle)
  -> RefreshEndpointContext(endpointDesc)   // HOST locType 直接返 SUCCESS
  -> endpoint->RegisterMemory(mem, tag, &memHandle)
```

### 2.2 注入方式: FakeEndpoint + HcommEndpointMap::AddEndpoint

不走过 `HcommEndpointCreate` 全链路 (需 `hrtGetDevice` / `RdmaHandleManager::GetByAddr` 等硬件 init)。改为:

1. 构造 `shared_ptr<RoceRegedMemMgr>` (共享实例) 或各自独立实例
2. 构造 `FakeEndpoint` (继承 `hcomm::Endpoint`), 持有 mgr, 纯虚方法委托 mgr
3. 用 `HcommEndpointMap::AddEndpoint(handle, unique_ptr<Endpoint>)` 注入全局 map
4. 调 `HcommMemReg` / `HcommMemUnreg`

### 2.3 FakeEndpoint 设计

```cpp
class FakeEndpoint : public hcomm::Endpoint {
public:
    FakeEndpoint(const EndpointDesc &desc, std::shared_ptr<hcomm::RegedMemMgr> mgr)
        : hcomm::Endpoint(desc), mgr_(std::move(mgr)) {}

    HcclResult Init() override { return HCCL_SUCCESS; }
    HcclResult ServerSocketListen(uint32_t port) override { return HCCL_SUCCESS; }

    HcclResult RegisterMemory(HcommMem mem, const char *tag, void **h) override
    { return mgr_->RegisterMemory(mem, tag, h); }
    HcclResult UnregisterMemory(void *h) override { return mgr_->UnregisterMemory(h); }

    HcclResult MemoryExport(void *, void **, uint32_t *) override { return HCCL_E_NOT_SUPPORT; }
    HcclResult MemoryImport(const void *, uint32_t, HcommMem *) override { return HCCL_E_NOT_SUPPORT; }
    HcclResult MemoryUnimport(const void *, uint32_t) override { return HCCL_E_NOT_SUPPORT; }
    HcclResult GetAllMemHandles(void **, uint32_t *) override { return HCCL_E_NOT_SUPPORT; }

private:
    std::shared_ptr<hcomm::RegedMemMgr> mgr_;
};
```

### 2.4 共享 vs 不共享

| 场景 | EP1 mgr | EP2 mgr | 行为 |
|------|---------|---------|------|
| 不共享 (原架构) | `mgr1` (独立) | `mgr2` (独立) | 各自 tree, 各调 `RaRegisterMr` |
| 共享 (SPEC 后) | `mgr` | `mgr` (同一 shared_ptr) | 共享 tree, EP2 Find 命中走 alias |

## 3. Mock 策略

### 3.1 mock 函数

| 函数 | mock 行为 | 说明 |
|------|----------|------|
| `RaRegisterMr(handle, mrInfo, &mrHandle)` | `will(returnValue(0))` + `outBoundP(&fakeMrHandle, sizeof)` | 返成功, 设 mrHandle 非空 |
| `RaRegisterMr` (场景6 第二次) | `will(returnValue(0)).then(returnValue(-1))` | 第一次成功, 第二次失败 |
| `RaDeregisterMr(handle, mrHandle)` | `will(returnValue(0))` | 返成功 |

### 3.2 不验证调用次数

仅验证 API 返回值 + `memHandle` 非空/不同。不查 tree ref, 不 `expects(exactly(N))`。

### 3.3 fixture

复用 `TestHcommCAdptBase` (继承 `BaseInit`), `TearDown` 调 `GlobalMockObject::verify()`。

## 4. 用例矩阵

### 4.1 用例总览

| # | 用例名 | EP1 | EP2 | 共享 | 期望 |
|---|--------|-----|-----|------|------|
| 1 | `MemReg_When_SingleEP_SameBufferTwice_Expect_BothSuccessAndHandlesDiffer` | reg | reg (同 EP) | N/A | 两次 SUCCESS, handle1 != handle2, 都非空 |
| 2 | `MemReg_When_CrossEP_NotShared_Expect_BothSuccess` | reg | reg | 否 (各 mgr) | 两 EP SUCCESS (冗余但不验证次数) |
| 3 | `MemReg_When_CrossEP_Shared_Expect_BothSuccessAndHandlesDiffer` | reg | reg | 是 (共享 mgr) | 两 EP SUCCESS, handle1 != handle2 |
| 4 | `MemUnreg_When_CrossEP_Shared_Expect_BothSuccess` | unreg | unreg | 是 | 两 EP Unreg SUCCESS |
| 5 | `MemReg_When_CrossEP_Shared_ParentChild_Expect_BothSuccess` | reg 父 (0x1000, 4096) | reg 子 (0x1000, 1024) | 是 | 两 EP SUCCESS, child alias |
| 6 | `MemReg_When_CrossEP_NotShared_HardwareRejectsSecond_Expect_Ep2Fail` | reg (ok) | reg (RaRegisterMr 第二次返 -1) | 否 | EP1 SUCCESS, EP2 !SUCCESS |

### 4.2 详细用例

#### 用例 1: 单 EP 同 buffer 多次注册

**前置**: 单 FakeEndpoint, 持独立 `RoceRegedMemMgr`。`rdmaHandle_` 设非空。

**步骤**:
1. `CommMem mem{type=COMM_MEM_TYPE_DEVICE, addr=(void*)0x1000, size=4096}`
2. `HcommMemReg(ep1Handle, "tag1", &mem, &h1)`
3. `HcommMemReg(ep1Handle, "tag2", &mem, &h2)`

**期望**:
- 步骤2 返 `HCCL_SUCCESS`, `h1 != nullptr`
- 步骤3 返 `HCCL_SUCCESS`, `h2 != nullptr`
- `h1 != h2` (alias 是新 buffer 对象)

**覆盖**: 单 EP 内 alias 复用基线 (现有 `ut_roce_mem_test` 已有类似, C API 层补充)。

#### 用例 2: 跨 EP 不共享 (原架构)

**前置**: 两 FakeEndpoint, 各持独立 `RoceRegedMemMgr` (mgr1, mgr2), 同一裸 `rdmaHandle_`。mock `RaRegisterMr` 返 0。

**步骤**:
1. `mem{addr=0x5000, size=2048}`
2. `HcommMemReg(ep1Handle, "t1", &mem, &h1)`
3. `HcommMemReg(ep2Handle, "t2", &mem, &h2)`

**期望**:
- 步骤2 返 `HCCL_SUCCESS`, `h1 != nullptr`
- 步骤3 返 `HCCL_SUCCESS`, `h2 != nullptr`
- `h1 != h2`

**说明**: 原架构两 EP tree 不共享, EP2 Find 未命中 -> 各调 `RaRegisterMr` (冗余)。stub 下都成功, 仅作基线对照。不验证调用次数。

#### 用例 3: 跨 EP 共享 (SPEC 改造后)

**前置**: 两 FakeEndpoint, 共享同一 `shared_ptr<RoceRegedMemMgr>` (mgr)。`rdmaHandle_` 同值。mock `RaRegisterMr` 返 0。

**步骤**:
1. `mem{addr=0x5000, size=2048}`
2. `HcommMemReg(ep1Handle, "t1", &mem, &h1)`
3. `HcommMemReg(ep2Handle, "t2", &mem, &h2)`

**期望**:
- 步骤2 返 `HCCL_SUCCESS`, `h1 != nullptr`
- 步骤3 返 `HCCL_SUCCESS`, `h2 != nullptr`
- `h1 != h2`

**覆盖**: SPEC 核心 — 跨 EP 共享后, EP2 走 alias 复用, `HcommMemReg` 仍 SUCCESS。区别于用例2 在于 mgr 共享 (SPEC 后), 因不验证 `RaRegisterMr` 次数, 行为期望与用例2 相同 (都 SUCCESS)。此用例确保共享实例下 C API 仍正常工作。

#### 用例 4: 跨 EP 共享后各注销

**前置**: 同用例3, 共享 mgr。先完成两 EP 各 reg (得 h1, h2)。

**步骤**:
1. (沿用用例3 结果 h1, h2)
2. `HcommMemUnreg(ep1Handle, h1)`
3. `HcommMemUnreg(ep2Handle, h2)`

**期望**:
- 步骤2 返 `HCCL_SUCCESS`
- 步骤3 返 `HCCL_SUCCESS`

**覆盖**: 共享实例下, 两 EP 各 Unreg, tree ref 递减, 都 SUCCESS。

#### 用例 5: 跨 EP 共享父子 buffer

**前置**: 同用例3, 共享 mgr。

**步骤**:
1. `memParent{addr=0x1000, size=4096}`
2. `memChild{addr=0x1000, size=1024}` (子集)
3. `HcommMemReg(ep1Handle, "parent", &memParent, &hParent)`
4. `HcommMemReg(ep2Handle, "child", &memChild, &hChild)`

**期望**:
- 步骤3 返 `HCCL_SUCCESS`, `hParent != nullptr`
- 步骤4 返 `HCCL_SUCCESS`, `hChild != nullptr`
- `hParent != hChild`

**覆盖**: 跨 EP 共享实例上, 子集注册走 alias (复用父 buffer 的 MR), 不调 `RaRegisterMr`。

#### 用例 6: 原架构硬件失败模拟

**前置**: 同用例2, 不共享 (各 mgr)。mock `RaRegisterMr`:
```
.will(returnValue(0))      // EP1 首次注册成功
.then(returnValue(-1))     // EP2 冗余注册被硬件拒绝
```

**步骤**:
1. `mem{addr=0x6000, size=2048}`
2. `HcommMemReg(ep1Handle, "t1", &mem, &h1)`  // EP1 走 makeNew -> RaRegisterMr 返 0 -> 成功
3. `HcommMemReg(ep2Handle, "t2", &mem, &h2)`  // EP2 tree 不共享 -> Find 未命中 -> makeNew -> RaRegisterMr 返 -1 -> LocalRdmaRmaBuffer 构造抛 InternalException

**期望**:
- 步骤2 返 `HCCL_SUCCESS`, `h1 != nullptr`
- 步骤3 返 `!= HCCL_SUCCESS` (`EXPECT_NE(HCCL_SUCCESS, ret)`), `h2 == nullptr`

**覆盖**: 原架构"同 buffer 多次注册导致注册失败"场景。SPEC 改造后 (共享 mgr) 此场景消失 (EP2 走 alias 不调 `RaRegisterMr`)。此用例锁定原架构缺陷, 间接证明 SPEC 改造价值。

## 5. 实现约束

### 5.1 文件位置

追加到 `test/ut/framework/next/comms/api_c_adpt/ut_hcomm_mem_test.cc` (不新增文件)。

`FakeEndpoint` 类定义在同文件内 (static / 匿名 namespace)。

### 5.2 头文件

```cpp
#include "../../ut_hcomm_base.h"
#include "endpoint.h"          // hcomm::Endpoint
#include "endpoint_map.h"      // HcommEndpointMap
#include "roce_mem.h"          // RoceRegedMemMgr
#include "rma_buffer_mgr.h"    // RmaBufferMgr (Begin/End for GetRef, 可选)
#include "buffer_key.h"

#define private public
#define protected public
#include "roce_mem.h"          // 访问 localRdmaRmaBufferMgr_ (可选, 不验证 ref 则不需)
#undef protected
#undef private
```

### 5.3 EndpointDesc 构造

```cpp
EndpointDesc MakeHostRoceDesc()
{
    EndpointDesc desc{};
    desc.protocol = COMM_PROTOCOL_ROCE;
    desc.loc.locType = ENDPOINT_LOC_TYPE_HOST;  // 避开 RefreshEndpointContext 设备调用
    // commAddr / host 留默认
    return desc;
}
```

### 5.4 handle 分配

`EndpointHandle` = `void*`。用自增裸地址作 handle:
```cpp
static EndpointHandle MakeHandle() {
    static uintptr_t counter = 0x10000;
    return reinterpret_cast<EndpointHandle>(counter++);
}
```

注入:
```cpp
HcommEndpointMap map;  // 或用全局 g_EndpointMap (需 friend / extern)
// 注意: g_EndpointMap 是 endpoint_map.cc 的 static, 需通过 HcommEndpointMap 实例访问
```

**关键**: `HcommEndpointMap` 方法操作的是 `endpoint_map.cc` 内的 file-static `g_EndpointMap`。`HcommEndpointMap` 实例只是接口, 所有实例共享同一底层 map。所以直接 `HcommEndpointMap map; map.AddEndpoint(...)` 即可注入全局。

### 5.5 清理

每用例 `TearDown` (或用例末尾) 调 `HcommEndpointMap::RemoveEndpoint(handle)` 清理, 避免跨用例污染。

### 5.6 RdmaHandle 与 RaRegisterMr mock

```cpp
RdmaHandle fakeRdmaHandle = reinterpret_cast<RdmaHandle>(0xABCD);
MrHandle fakeMrHandle = reinterpret_cast<MrHandle>(0x1234);

// 每用例 SetUp 或用例内:
MOCKER(RaRegisterMr)
    .stubs()
    .with(mockcpp::any(), mockcpp::any(), outBoundP(&fakeMrHandle, sizeof(fakeMrHandle)))
    .will(returnValue(0));
MOCKER(RaDeregisterMr)
    .stubs()
    .with(mockcpp::any(), mockcpp::any())
    .will(returnValue(0));
```

`RoceRegedMemMgr` 构造后设 `mgr->rdmaHandle_ = fakeRdmaHandle` (protected 成员, 需 `#define protected public` 或通过 FakeEndpoint 暴露)。

### 5.7 RoceRegedMemMgr 构造

```cpp
auto mgr = std::make_shared<hcomm::RoceRegedMemMgr>();
mgr->rdmaHandle_ = fakeRdmaHandle;  // 需访问 protected, 见 5.6
```

## 6. 验证维度

仅以下两项:

1. **API 返回值**: `EXPECT_EQ(HCCL_SUCCESS, ret)` 或 `EXPECT_NE(HCCL_SUCCESS, ret)`
2. **memHandle**: `EXPECT_NE(nullptr, h)`, `EXPECT_NE(h1, h2)`

不验证:
- `RaRegisterMr` 调用次数 (不 `expects(exactly(N))`)
- tree ref 计数 (不查 `GetRef`)
- 具体 `memHandle` 内容

## 7. 风险与注意事项

1. **`g_EndpointMap` 跨用例污染**: 必须每用例清理注入的 handle。
2. **mock 作用域**: `MOCKER(RaRegisterMr)` 在 `GlobalMockObject::verify()` (TearDown) 时校验。场景6 用 `.then()` 序列, 若调用次数不符会 verify 失败。
3. **`RefreshEndpointContext`**: 用 `ENDPOINT_LOC_TYPE_HOST` 避开设备调用, 直接返 SUCCESS。
4. **`HcommResMgrInit`**: `HcommMemReg` 首行调 `(void)HcommResMgrInit()`。BaseInit::SetUp 已初始化足够环境。若返非 SUCCESS 被忽略 (void)。
5. **`EXCEPTION_HANDLE_BEGIN/END`**: `HcommMemReg` 用异常边界。场景6 的 `InternalException` 在 boundary 被捕获, 映射为非 SUCCESS 返回。用 `EXPECT_NE(HCCL_SUCCESS)` 避免绑死具体错误码。
6. **`RoceRegedMemMgr` protected `rdmaHandle_`**: 需 `#define protected public` 或 FakeEndpoint 暴露 setter。建议后者 (避免宏污染)。
7. **FakeEndpoint 析构**: `Endpoint` 析构 `default`。FakeEndpoint 持 `shared_ptr<RegedMemMgr>`, 析构时 shared_ptr 释放。若 ref 归 0, `RoceRegedMemMgr` 析构 -> tree 清空 -> buffer 析构 -> `RaDeregisterMr` (已 mock)。
8. **多 EP handle 唯一**: `MakeHandle()` 自增计数器保证唯一。
