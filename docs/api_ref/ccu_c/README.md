# CCU 自定义集合通信 C 接口（`hccl_ccu.h`）

本目录提供面向下一代 CCU 集合通信芯片的"自定义集合通信算法开发"C 接口规格说明。
完整设计背景与等价性保证请参见 [RFC 0001](../../rfcs/0001-ccu-c-api.md)。

> 状态：**草案 / 设计阶段**。所有签名以 RFC 0001 落地版本为准；本目录将随实现
> PR 同步补充逐 API 详情页。

## 头文件位置

```
include/hccl/hccl_ccu.h         /* 本文档描述的新增公开头 */
pkg_inc/hcomm/ccu/hccl_ccu_res.h /* 既有 C API，保留不动 */
```

## 设计基线

- 接口为薄壳：所有 op 在内部直接调用 `hcomm::CcuKernel`/`hcomm::CcuRep::*`，与 C++
  用户编写的等价算法生成完全一致的 `CcuRep` 序列、微码 `CcuInstr[]` 与
  `rtCcuTaskInfo_t`。
- 所有资源以不透明 `uint64_t` handle 表达，类型在编码内嵌 type tag，跨 builder
  使用会被识别并报错。
- 所有函数返回 `HcclResult`；handle 出参由最后一个参数返回（与既有 HCCL C API
  一致）。

## 典型使用流程

```c
HcclCcuBuilder b;
HcclCcuBuilderCreate(comm, channels, channelNum, sig, sigLen, &b);

/* 1. 声明资源 */
HcclCcuVar       len, idx;       HcclCcuVarCreate(b, &len); HcclCcuVarCreate(b, &idx);
HcclCcuLocalAddr la;             HcclCcuLocalAddrCreate(b, &la);
HcclCcuRemoteAddr ra;            HcclCcuRemoteAddrGet(b, channels[0], 0, &ra);
HcclCcuEvent     ev;             HcclCcuEventCreate(b, &ev);

/* 2. 加载 task arg → variable */
HcclCcuLoad(b, len);
HcclCcuLoad(b, idx);

/* 3. 控制流 + 数据搬运 */
HcclCcuScope sc;
HcclCcuIfBegin(b, idx, HCCL_CCU_REL_NE, 0, &sc);
    HcclCcuWriteNb(b, channels[0], ra, la, len, ev);
    HcclCcuWaitEvent(b, ev);
HcclCcuIfEnd(b, sc);

/* 4. 注册并发射 */
CcuKernelHandle kh;
HcclCcuBuilderRegister(b, &kh);
HcclCcuRegisterFinish(comm);
HcclCcuBuilderDestroy(b);

uint64_t args[] = { lenValue, idxValue };
HcclCcuLaunch(comm, thread, kh, args, sizeof(args)/sizeof(args[0]));
```

## API 分组

下表为分组与对照表；每条 API 的详细签名、参数、错误码、与等价 C++ 调用的对应
关系将在实现 PR 中以独立 `.md` 页面补齐。完整 C 接口签名见
[RFC 0001 § 2 接口设计](../../rfcs/0001-ccu-c-api.md#2-接口设计)。

### 1. Builder 生命周期

| C 接口 | 等价 C++ 行为 |
| --- | --- |
| `HcclCcuBuilderCreate` | 构造 `CcuKernelArg` 派生类 + `CcuKernelSignature::Append` |
| `HcclCcuBuilderRegister` | 触发 `HcclCcuKernelRegister`（内部录制回放为 `Algorithm()`） |
| `HcclCcuRegisterFinish` | 透传 `HcclCcuKernelRegisterFinish` |
| `HcclCcuBuilderDestroy` | 回收 builder 句柄表 |
| `HcclCcuLaunch` | 构造 `CcuTaskArg` 后调用 `HcclCcuKernelLaunch` |

### 2. 资源声明

| C 接口 | 对应 `CcuKernel` 方法 |
| --- | --- |
| `HcclCcuVarCreate` | `CreateVariable()` |
| `HcclCcuVarCreateContinuous` | `CreateContinuousVariable()` |
| `HcclCcuLocalAddrCreate` | `CreateLocalAddr()` |
| `HcclCcuRemoteAddrCreate` | `CreateRemoteAddr()` |
| `HcclCcuRemoteAddrGet` | `GetRemoteAddr(channel, index)` |
| `HcclCcuLocalNotifyCreate` | `CreateLocalNotify()` |
| `HcclCcuEventCreate` | `CreateCompletedEvent()` |
| `HcclCcuBufCreate` | `CreateCcuBuf()` |
| `HcclCcuExecutorCreate` | `CreateExecutor()` |
| `HcclCcuBufCreateBlock` | `CreateBlockCcuBuf(count, …)` |
| `HcclCcuExecutorCreateBlock` | `CreateBlockExecutor(count, …)` |
| `HcclCcuEventCreateBlock` | `CreateBlockCompletedEvent(count, …)` |

### 3. 数据操作

| C 接口 | 对应 C++ 调用 |
| --- | --- |
| `HcclCcuWriteNb` / `HcclCcuWriteNbBuf` | `CcuKernel::WriteNb(...)` 的两个重载 |
| `HcclCcuReadNb` / `HcclCcuReadNbBuf` | `CcuKernel::ReadNb(...)` 的两个重载 |
| `HcclCcuWriteReduceNb` | `CcuKernel::WriteReduceNb(...)` |
| `HcclCcuReadReduceNb` | `CcuKernel::ReadReduceNb(...)` |
| `HcclCcuLocalCopyNb*` | `CcuKernel::LocalCopyNb(...)` 三个重载 |
| `HcclCcuLocalReduceNb` | `CcuKernel::LocalReduceNb(dst, src, ...)` |
| `HcclCcuLocalReduceMultiNb` | `CcuKernel::LocalReduceNb(bufs, count, ...)` |

### 4. 同步原语

| C 接口 | 对应 C++ 调用 |
| --- | --- |
| `HcclCcuNotifyRecord` | `CcuKernel::NotifyRecord(channel, idx, mask)` |
| `HcclCcuNotifyRecordVar` | `CcuKernel::NotifyRecord(channel, idx, varIdx, var, mask)` |
| `HcclCcuNotifyWait` | `CcuKernel::NotifyWait(channel, idx, mask)` |
| `HcclCcuLocalNotifyRecord` | `CcuKernel::LocalNotifyRecord(coreId, idx, mask)` |
| `HcclCcuLocalNotifyWait` | `CcuKernel::LocalNotifyWait(coreId, idx, mask)` |
| `HcclCcuRecordEvent` | `CcuKernel::RecordEvent(event)` |
| `HcclCcuWaitEvent` | `CcuKernel::WaitEvent(event)` |

### 5. 参数 / 加载

| C 接口 | 对应 C++ 调用 |
| --- | --- |
| `HcclCcuLoad` | `CcuKernel::Load(var)` |
| `HcclCcuLoadVariable` | `CcuKernel::LoadVariable(addr, var)` |
| `HcclCcuLoadVariableN` | `CcuKernel::LoadVariable(addr, var, num)` |
| `HcclCcuStoreVariable` | `CcuKernel::StoreVariable(var, addr)` |
| `HcclCcuLoadVariableFromVar` | `CcuKernel::LoadVariable(srcVar, dstVar)` |

### 6. 算术 / 关系运算

| C 接口 | 等价 C++ 运算符 |
| --- | --- |
| `HcclCcuVarAssignImm` | `Variable::operator=(uint64_t)` |
| `HcclCcuVarAssignVar` | `Variable::operator=(const Variable&)` |
| `HcclCcuVarAddVar` + `HcclCcuVarAssignArith` | `var = a + b` |
| `HcclCcuVarPlusEq` | `Variable::operator+=` |
| `HcclCcuAddrAssign*` | `Address::operator=` 的全部重载 |
| `HcclCcuRel(VAR, OP, IMM)` (内联函数) | `Variable::operator==/!=(uint64_t)` |

### 7. 控制流（无 RAII）

| C 接口 | 等价 C++ 宏 |
| --- | --- |
| `HcclCcuIfBegin` / `HcclCcuIfEnd` | `CCU_IF(rel) { ... }` |
| `HcclCcuWhileBegin` / `HcclCcuWhileEnd` | `CCU_WHILE(rel) { ... }` |
| `HcclCcuWhileBreak` | `CCU_BREAK` |

约束：`*Begin/*End` 必须严格栈式配对；C 接口在 builder 内部维护 scope 栈，违反
配对返回 `HCCL_E_INTERNAL`。

### 8. 函数 / 循环调用

| C 接口序列 | 等价 C++ |
| --- | --- |
| `HcclCcuFuncDeclLabel` + `HcclCcuFuncCallSetIn*…` + `HcclCcuFuncCallEmit` | `Func("label")(a, b, c)` |
| `HcclCcuFuncDeclVar` + … + `HcclCcuFuncCallEmit` | `Func(funcAddrVar)(a, b)` |
| `HcclCcuLoopDecl` + `HcclCcuLoopCallSetIn*…` + `HcclCcuLoopCallEmit` | `Loop("label")(a, b)` |

`SetIn`/`SetOut` 调用顺序即对应 C++ 模板展开顺序，等价性测试中会固化这一约束。

### 9. Profiling / 配置

| C 接口 | 等价 C++ |
| --- | --- |
| `HcclCcuSetDieId` / `HcclCcuSetMissionId` / `HcclCcuSetMissionKey` | 同名 setter |
| `HcclCcuAddCcuProfiling` / `HcclCcuAddCcuProfilingByGroup` | `AddCcuProfiling(...)` 重载 |
| `HcclCcuAddProfilingInfo` | `AddProfilingInfo(...)` |

## 错误码

接口全部使用 `HcclResult`（`include/hccl/hccl_types.h`）。新增校验失败语义：

| 场景 | 返回值 |
| --- | --- |
| handle 为 0 或 type tag 不匹配 | `HCCL_E_PARA` |
| handle 查表未命中（builder 已销毁、跨 builder 使用） | `HCCL_E_PTR` |
| scope 栈失配（多余的 `IfEnd`/嵌套交叉） | `HCCL_E_INTERNAL` |
| `Launch` 时实际 args 数量与录制的 `Load` 次数不一致 | `HCCL_E_INTERNAL`（来自 `CcuKernel::GeneTaskParam` 现有检查） |
| 未实现的 op（实现 PR 分阶段开放） | `HCCL_E_NOT_SUPPORT` |

## 与现有 C 接口的关系

`pkg_inc/hcomm/ccu/hccl_ccu_res.h` 中的 `HcclCcuKernelRegister` /
`HcclCcuKernelRegisterFinish` / `HcclCcuKernelLaunch` 保持不变；新接口
`HcclCcuBuilderRegister` / `HcclCcuRegisterFinish` / `HcclCcuLaunch` 在内部分别
调用它们，是其纯 C 友好封装。已经直接使用老接口（依赖 `void* kernelCreator/
kernelArg`）的内部代码不需要迁移。

## 测试与等价性看护

- 单元测试目录：`test/ut/framework/ccu_c_api/`，每个 op 至少一对"C++ 路径 vs C 路径"
  的等价用例，对比 rep 序列 `Describe()`、`CcuInstr` 字节、`GeneTaskParam`
  字节。
- ST：`test/st/algorithm/testcase/ccu_c_api/`，复用现有 CCU ST 用例的 C 实现版本
  通过 `--ccu_c_api_testcase` ST 标志运行。
- 实现策略：每开放一组 op，等价性 UT 必须在同 PR 内随附，违反者拒绝合入。
