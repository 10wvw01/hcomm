# RFC 0001 — CCU 自定义集合通信 C 风格对外接口

- 起始日期：2026-05-16
- RFC PR编号：(待补充)
- 相关Issue：(待补充)

---

## 概要

为下一代 CCU（Collective Communication Unit）集合通信专用芯片的"自定义集合通信算法开发"
能力提供一套纯 C 风格的对外接口（`include/hccl/hccl_ccu.h`），覆盖当前内部 C++ 接口
`hcomm::CcuKernel` / `hcomm::CcuRep::*`（位于 `src/framework/next/comms/ccu/`）所支持
的全部能力。

接口实现严格遵循"**薄壳 + 录制回放**"模式，所有最终下板执行的产物（`CcuRep` 序列 →
微码 `CcuInstr[]` → `rtCcuTaskInfo_t` / `CcuTaskParam`）由现有 C++ 翻译器统一生成，
因此 C 接口构造的 kernel 必须与等价 C++ kernel **逐字节一致**，以最小化上板验证成本。

## 背景与动机

### 当前现状

- CCU 的可编程能力以 C++ 类层级形式暴露：
  - 用户继承 `hcomm::CcuKernel`（`pkg_inc/hcomm/ccu/ccu_kernel.h`），重写
    `Algorithm()` 与 `GeneArgs(const CcuTaskArg&)`。
  - 通过成员函数 `WriteNb / ReadNb / WriteReduceNb / ReadReduceNb / LocalCopyNb /
    LocalReduceNb / NotifyRecord / NotifyWait / RecordEvent / WaitEvent / Load /
    LoadVariable / StoreVariable / Func / Loop` 追加操作。
  - 通过运算符重载（`Variable::operator= / + / += / == / !=` 等）表达算术与关系
    逻辑（`pkg_inc/hcomm/ccu/ccu_datatype_v1.h`）。
  - 通过宏 `CCU_IF / CCU_WHILE / CCU_BREAK` 表达控制流，宏依赖 RAII 对象
    （`Condition` / `Repeat`）在析构时追加跳转 label
    （`pkg_inc/hcomm/ccu/ccu_condition_v1.h`、`ccu_repeat_v1.h`）。
  - 通过模板 `FuncCall::operator()(args...) / LoopCall::operator()(args...)`
    完成函数与循环调用的参数绑定。
  - 通过 `CcuKernelArg` 派生类 + `CcuKernelSignature`（`std::ostringstream` 内部）
    标识 kernel。
- 已有的"C 风格"对外接口仅有 `pkg_inc/hcomm/ccu/hccl_ccu_res.h` 中的
  `HcclCcuKernelRegister / HcclCcuKernelRegisterFinish / HcclCcuKernelLaunch`
  三个函数，但其 `kernelCreator` / `kernelArg` / `taskArgs` 形参均为 `void *`，
  实际仍是 C++ 对象指针。**纯 C 调用方无法构造这些对象**。

### 痛点

1. 外部用户被迫依赖 C++14 模板、`std::shared_ptr`、`std::function`、运算符重载与
   宏。某些外部项目（裸 C 运行时、Rust/Go FFI 网关、第三方编译器后端）无法直接消费。
2. 用户每次新增一种自定义算法都需要在真机上验证微码正确性，验证成本高、回归慢。
3. 现存接口对外稳定性差：算法层任何 C++ 改动都可能波及外部用户。

### 目标

- 在不修改现有 C++ 算法编写体验的前提下，新增一套 C 接口 `hccl_ccu.h`，使外部
  用户可以纯 C（或任意 FFI 语言）构造 CCU 自定义算法。
- 通过共用底层 `CcuRep` / `CcuKernelMgr::Translate` 路径，保证下板二进制与等价
  C++ kernel 完全一致，把"算法是否正确"的验证收敛到一次。
- 提供等价性看护测试（UT 等价对比 + ST 复跑），保障后续增量演进不破坏一致性。

### 非目标

- 不重写 / 不替换现有 C++ 接口，C++ 编写路径继续作为内部参考实现。
- 不引入新的微码格式、不修改 `CcuInstr` / `CcuTaskParam` / `rtCcuTaskInfo_t`。
- 不在 C 接口中暴露 `CcuRep` 内部类型；C 调用方只见到不透明 handle。

## 详细设计

### 1. 总体架构

```
+----------------------------------+
| User code (pure C / FFI)         |
+----------------------------------+
        |   hccl_ccu.h
        v
+----------------------------------+
| C API shim                       |  <-- 新增
| src/framework/next/comms/ccu/    |
|   api_c/                         |
|   - 句柄表 (HandleTable)         |
|   - 操作录制 (OpRecord 序列)     |
|   - CRecordedKernel : CcuKernel  |
+----------------------------------+
        |   delegates verbatim
        v
+----------------------------------+
| 既有 C++ 路径（不修改）          |
| - hcomm::CcuKernel               |
| - CcuRep::* (rep tree)           |
| - CcuKernelMgr::Translate        |
| - rtCCULaunch                    |
+----------------------------------+
```

核心思想：**C API 只负责"把 C 调用录制成一个等价的 C++ 调用脚本"**。在
`HcclCcuBuilderRegister` 时间点，一个内部 `CRecordedKernel`（继承自
`hcomm::CcuKernel`）被构造出来，其 `Algorithm()` 顺序回放录制的 op；其
`GeneArgs()` 返回录制的参数槽。从此刻开始走的代码路径与 C++ 用户手写一致，
进入 `CcuKernelMgr::Register → Translate`，产出相同的 `CcuInstr[]`。

### 2. 接口设计

公共头文件 `include/hccl/hccl_ccu.h`，全部 `extern "C"`；返回 `HcclResult`，资源
以不透明 `uint64_t` handle 表达。命名前缀统一为 `HcclCcu`。详细签名见
`docs/api_ref/ccu_c/README.md`，本节只列出接口分组与设计要点：

#### 2.1 Builder 生命周期

```c
HcclResult HcclCcuBuilderCreate(HcclComm comm,
                                const HcclCcuChannelHandle *channels,
                                uint32_t channelNum,
                                const void *signatureBytes,
                                size_t signatureSize,
                                HcclCcuBuilder *builder);
HcclResult HcclCcuBuilderRegister(HcclCcuBuilder builder,
                                  CcuKernelHandle *kernelHandle);
HcclResult HcclCcuBuilderDestroy(HcclCcuBuilder builder);
HcclResult HcclCcuRegisterFinish(HcclComm comm); /* 透传 HcclCcuKernelRegisterFinish */
HcclResult HcclCcuLaunch(HcclComm comm,
                         ThreadHandle threadHandle,
                         CcuKernelHandle kernelHandle,
                         const uint64_t *args, size_t argCount);
```

- `signatureBytes/signatureSize` 在内部通过 `CcuKernelSignature::Append<>` 注入，
  最终生成的签名与同字节序列的 C++ kernel 完全相同。
- `HcclCcuLaunch` 内部用 `args/argCount` 构造 `hcomm::CcuTaskArg`，再调用现存
  `HcclCcuKernelLaunch`。

#### 2.2 资源声明

每个 C++ `Create*` 都对应一个 C 接口，返回 handle：

| C++ 调用 | C 接口 |
| --- | --- |
| `CreateVariable()` | `HcclCcuVarCreate` |
| `CreateContinuousVariable()` | `HcclCcuVarCreateContinuous` |
| `CreateLocalAddr()` | `HcclCcuLocalAddrCreate` |
| `CreateRemoteAddr()` | `HcclCcuRemoteAddrCreate` |
| `GetRemoteAddr(channel, idx)` | `HcclCcuRemoteAddrGet` |
| `CreateLocalNotify()` | `HcclCcuLocalNotifyCreate` |
| `CreateCompletedEvent()` | `HcclCcuEventCreate` |
| `CreateCcuBuf()` | `HcclCcuBufCreate` |
| `CreateExecutor()` | `HcclCcuExecutorCreate` |
| `CreateBlockCcuBuf(n,…)` | `HcclCcuBufCreateBlock` |
| `CreateBlockExecutor(n,…)` | `HcclCcuExecutorCreateBlock` |
| `CreateBlockCompletedEvent(n,…)` | `HcclCcuEventCreateBlock` |

实现策略：所有 `Create*` 直接转发到 builder 内部持有的 C++ kernel
对象，并把返回的 `CcuRep::Variable` / `CompletedEvent` / `CcuBuf` … 存进
builder 句柄表（key 为单调递增 `uint64_t`）。后续 op 调用按 key 取出 C++
对象再调用 C++ 方法，因此底层 rep 完全相同。

#### 2.3 数据 / 同步 / 参数 / 加载操作

按 `ccu_kernel.h` 现有方法一一映射，例如：

```c
HcclResult HcclCcuWriteNb(HcclCcuBuilder b, HcclCcuChannelHandle ch,
                          HcclCcuRemoteAddr rem, HcclCcuLocalAddr loc,
                          HcclCcuVar len, HcclCcuEvent ev);
HcclResult HcclCcuWriteNbBuf(HcclCcuBuilder b, HcclCcuChannelHandle ch,
                             HcclCcuRemoteAddr rem, HcclCcuBuf loc,
                             HcclCcuVar len, HcclCcuEvent ev);
HcclResult HcclCcuWriteReduceNb(...);
HcclResult HcclCcuReadNb(...);
HcclResult HcclCcuLocalCopyNb(...);
HcclResult HcclCcuLocalReduceNb(...);
HcclResult HcclCcuLocalReduceMultiNb(HcclCcuBuilder b,
                                     const HcclCcuBuf *bufs, uint32_t count, ...);
HcclResult HcclCcuNotifyRecord(...);
HcclResult HcclCcuNotifyRecordVar(...);
HcclResult HcclCcuNotifyWait(...);
HcclResult HcclCcuLocalNotifyRecord(uint32_t coreId, uint32_t notifyIdx, uint32_t mask);
HcclResult HcclCcuLocalNotifyWait(uint32_t coreId, uint32_t notifyIdx, uint32_t mask);
HcclResult HcclCcuRecordEvent(HcclCcuBuilder b, HcclCcuEvent ev);
HcclResult HcclCcuWaitEvent(HcclCcuBuilder b, HcclCcuEvent ev);
HcclResult HcclCcuLoad(HcclCcuBuilder b, HcclCcuVar v);
HcclResult HcclCcuLoadVariable(HcclCcuBuilder b, uint64_t addr, HcclCcuVar v);
HcclResult HcclCcuLoadVariableN(HcclCcuBuilder b, uint64_t addr, HcclCcuVar v, uint32_t num);
HcclResult HcclCcuStoreVariable(HcclCcuBuilder b, HcclCcuVar v, uint64_t addr);
HcclResult HcclCcuLoadVariableFromVar(HcclCcuBuilder b, HcclCcuVar src, HcclCcuVar dst);
```

每个 C 函数体格式固定：

```cpp
auto *bld = HandleTable::Resolve(b);
return bld->Record([=](hcomm::CcuKernel &k) -> HcclResult {
    return k.WriteNb(channelHandle,
                     bld->LookupRemote(rem), bld->LookupLocal(loc),
                     bld->LookupVar(len), bld->LookupEvent(ev));
});
```

`Record` 把 lambda 加入操作序列；待 `BuilderRegister` 时由 `CRecordedKernel::Algorithm()`
顺序执行。等价性来自"完全转发到既有 C++ 方法"。

#### 2.4 算术 / 关系运算

C++ 通过运算符重载隐式生成 rep；C 接口需显式化：

```c
HcclResult HcclCcuVarAssignImm(HcclCcuBuilder b, HcclCcuVar dst, uint64_t imm);
HcclResult HcclCcuVarAssignVar(HcclCcuBuilder b, HcclCcuVar dst, HcclCcuVar src);
HcclResult HcclCcuVarAddVar  (HcclCcuBuilder b, HcclCcuVar dst, HcclCcuVar a, HcclCcuVar b2);
HcclResult HcclCcuVarPlusEq  (HcclCcuBuilder b, HcclCcuVar dst, HcclCcuVar src);
HcclResult HcclCcuAddrAssign*(...);   /* 与 Address::operator= 对应的所有重载 */

typedef enum {
    HCCL_CCU_REL_EQ = 0,
    HCCL_CCU_REL_NE = 1,
} HcclCcuRelOp;
```

实现内只是再调用对应 C++ 重载，例如 `HcclCcuVarAddVar` 等价于
`*dstVar = *aVar + *bVar;`，因此追加的是相同的 `CcuRepAdd` / `CcuRepAssign` rep。

#### 2.5 控制流（无 RAII）

C 没有 RAII，因此把宏 `CCU_IF` / `CCU_WHILE` / `CCU_BREAK` 拆为显式 begin/end：

```c
HcclResult HcclCcuIfBegin(HcclCcuBuilder b,
                          HcclCcuVar lhs, HcclCcuRelOp op, uint64_t rhs,
                          HcclCcuScope *scope);
HcclResult HcclCcuIfEnd   (HcclCcuBuilder b, HcclCcuScope scope);

HcclResult HcclCcuWhileBegin(HcclCcuBuilder b,
                             HcclCcuVar lhs, HcclCcuRelOp op, uint64_t rhs,
                             HcclCcuScope *scope);
HcclResult HcclCcuWhileEnd  (HcclCcuBuilder b, HcclCcuScope scope);
HcclResult HcclCcuWhileBreak(HcclCcuBuilder b, HcclCcuScope scope);
```

实现：
- `IfBegin` 在 builder 内部以 `new CcuRep::Condition(this, rel)` 构造对象，把指针
  存入 `scope`；`IfEnd` 调用 `delete` 触发析构，析构内部追加 `endLabel` rep。这
  与 `CCU_IF` 宏的 RAII 路径完全一致 → 同样的 rep 序列。
- `WhileBegin/End/Break` 同理映射到 `CcuRep::Repeat` 的构造、析构与 `Break()`。
- `scope` 是 builder 内的 handle（不暴露指针），保证嵌套与栈式配对（在 builder
  内维护栈，`*End` 时校验栈顶）。

#### 2.6 函数 / 循环调用

```c
HcclResult HcclCcuFuncDeclLabel  (HcclCcuBuilder b, const char *label, HcclCcuFunc *fn);
HcclResult HcclCcuFuncDeclVar    (HcclCcuBuilder b, HcclCcuVar funcAddr, HcclCcuFunc *fn);
HcclResult HcclCcuFuncCallBegin  (HcclCcuBuilder b, HcclCcuFunc fn);
HcclResult HcclCcuFuncCallSetIn  (HcclCcuBuilder b, HcclCcuFunc fn, HcclCcuVar v);
HcclResult HcclCcuFuncCallSetOut (HcclCcuBuilder b, HcclCcuFunc fn, HcclCcuVar v);
HcclResult HcclCcuFuncCallEmit   (HcclCcuBuilder b, HcclCcuFunc fn);

HcclResult HcclCcuLoopDecl       (HcclCcuBuilder b, const char *label, HcclCcuLoop *lp);
HcclResult HcclCcuLoopCallSetIn  (HcclCcuBuilder b, HcclCcuLoop lp, HcclCcuVar v);
HcclResult HcclCcuLoopCallEmit   (HcclCcuBuilder b, HcclCcuLoop lp);
```

`SetIn/SetOut` 一一映射 `FuncCall::SetInArg / SetOutArg`；`Emit` 对应 `operator()`
最终 `AppendToContext()`。展开变长模板的工作交给 C 调用方循环调用 `SetIn`，
最后 `Emit`，因此 rep 列表与 `func(a, b, c)` 完全一致。

#### 2.7 Profiling / Group 配置

`AddProfilingInfo`、`AddCcuProfiling`、`SetMissionId`、`SetDieId`、`SetMissionKey`
等控制类接口同样以 `HcclCcuXxx` 名义透传。

#### 2.8 错误码

复用 `HcclResult`（`include/hccl/hccl_types.h`）；新增的入参校验失败统一返回
`HCCL_E_PARA`；句柄查表失败返回 `HCCL_E_PTR`；scope 栈失配返回
`HCCL_E_INTERNAL`。

### 3. 数据结构

#### 3.1 句柄

```c
typedef uint64_t HcclCcuBuilder;
typedef uint64_t HcclCcuVar;
typedef uint64_t HcclCcuAddr;
typedef uint64_t HcclCcuLocalAddr;
typedef uint64_t HcclCcuRemoteAddr;
typedef uint64_t HcclCcuLocalNotify;
typedef uint64_t HcclCcuEvent;
typedef uint64_t HcclCcuBuf;
typedef uint64_t HcclCcuExecutor;
typedef uint64_t HcclCcuFunc;
typedef uint64_t HcclCcuLoop;
typedef uint64_t HcclCcuScope;
typedef uint64_t HcclCcuChannelHandle; /* 与现有 ChannelHandle 互通 */
```

句柄编码：高 16 位为 type tag（用于错误检查时快速分辨类型），中间 16 位为
builder id，低 32 位为 slot index。0 永远代表 invalid。

#### 3.2 内部 builder

```cpp
namespace hcomm::ccu_c {

class Builder {
public:
    HcclResult Initialize(HcclComm comm, const void *sigBytes, size_t sigLen,
                          const ChannelHandle *chs, uint32_t chNum);
    template <class Fn> HcclResult Record(Fn &&fn);   // 入序列
    HcclResult MaterializeAndRegister(CcuKernelHandle &out);

    /* Slot tables */
    Slot<CcuRep::Variable>     vars_;
    Slot<CcuRep::Address>      addrs_;
    Slot<CcuRep::LocalAddr>    locals_;
    Slot<CcuRep::RemoteAddr>   remotes_;
    Slot<CcuRep::LocalNotify>  localNotifies_;
    Slot<CcuRep::CompletedEvent> events_;
    Slot<CcuRep::CcuBuf>       bufs_;
    Slot<CcuRep::Executor>     execs_;
    Slot<std::shared_ptr<CcuRep::FuncCall>> funcs_;
    Slot<std::shared_ptr<CcuRep::LoopCall>> loops_;
    Slot<ScopeFrame>           scopes_;
    std::vector<std::function<HcclResult(CcuKernel&)>> ops_;
    HcclComm comm_{nullptr};
    CcuKernelSignature sig_{};
    std::vector<ChannelHandle> channels_{};
};

class CRecordedKernel : public CcuKernel {
public:
    CRecordedKernel(const CcuKernelArg &arg, Builder *bld);
    HcclResult Algorithm() override {            // 录制回放
        for (auto &op : bld_->ops_) {
            HcclResult r = op(*this);
            if (r != HCCL_SUCCESS) return r;
        }
        return HCCL_SUCCESS;
    }
    std::vector<uint64_t> GeneArgs(const CcuTaskArg &arg) override;
private:
    Builder *bld_;
};

} // namespace hcomm::ccu_c
```

`MaterializeAndRegister`：
1. 用 `bld_->sig_/channels_` 构造一个 `CcuKernelArg` 派生类。
2. 把 `[bld]() { return std::make_unique<CRecordedKernel>(arg, bld); }` 作为
   `KernelCreator` 传给已有 `HcclCcuKernelRegister`。
3. 后续 `HcclCcuKernelRegisterFinish` 触发翻译；C++ 路径 0 修改。

#### 3.3 全局表

`HandleTable` 使用 RWLock + slot vector，按 builder id 隔离，析构 builder 时
整批回收。绝不持有 `CcuRep` 内部对象的裸指针 ── 所有 rep 通过 `CcuKernel`
接口创建，由其 `CcuRepResource` 拥有。

### 4. 关键逻辑：等价性证明

下板二进制由翻译器（`CcuKernelMgr::Translate` → `CcuRepBase::Translate`）从
`CcuRep` 序列产生。等价性当且仅当满足以下条件成立：

1. **rep 序列相同**（按 shared_ptr 指向的具体派生类型 + 字段值序列对比）。
2. **资源分配序相同**（`CcuRepResource` 的 `variable / address / cke / ms / …`
   插入顺序）。
3. **签名相同**（影响 kernel 在 mgr 中的去重/复用）。
4. **`CcuKernelArg.channels` 顺序相同**。
5. **`GeneArgs(arg)` 返回的 `std::vector<uint64_t>` 相同**。

C 接口逐字转发即可保证 1～4；条件 5 由"C 调用方决定 LoadArg 的顺序与
`HcclCcuLaunch` 传入的 `args` 顺序"保证 ── 与 C++ 用户必须自行保证的约束一致。

由于翻译器、`GeneTaskParam`、`rtCcuTaskInfo_t` 装填路径完全复用，因此只要 1～5
成立，最终下板 `CcuInstr[]` 与 `rtCCULaunch` 入参字节相同。

### 5. 兼容性考虑

- 纯增量：不修改 `pkg_inc/hcomm/ccu/*.h`、`ccu_kernel.cc`、`ccu_kernel_mgr.*`、
  翻译器、微码与现有 C++ 用例。
- `hccl_ccu_res.h` 的三个老 C 函数继续保留，新接口与之并列，不替换。
- 仅在 `BUILD_OPEN_PROJECT` 与闭源构建中同时启用；不依赖 `DEVICE_MODE` 特殊化。
- 二进制兼容性：句柄类型固定为 `uint64_t`，未来扩展只能新增 API、不可重排
  或重定义已发布的 enum 值。

### 6. 测试方案

#### 6.1 等价性 UT（必须，护栏）

新增目录 `test/ut/framework/ccu_c_api/`，每个 op 一个 GoogleTest 用例：

1. 用 C++ `CcuKernel` 子类构造一个最小算法 → `Translate()` → 取出 rep 序列与
   `CcuInstr` 向量，序列化为参考结果。
2. 用 C 接口构造**同一个**算法 → 同样 `Translate()` → 序列化。
3. 对比：
   - `ctx.GetRepSequence()` 长度相同；逐个 rep `Describe()` 字符串相同。
   - 翻译后的 `instrInfo_.instrVec` 逐元素 `memcmp == 0`。
   - `GetResourceRequest()` 字段相同。
   - 多组 `CcuTaskArg` 输入下 `GeneTaskParam()` 产出的 `CcuTaskParam` 数组
     `memcmp == 0`（覆盖 `args > CCU_SQE_ARGS_LEN` 的多 SQE 切分路径）。

参考目标二进制 `hccl_utest_framework_ccu_c_equivalence`，挂入 `--ut` 默认套件。

#### 6.2 控制流 / 嵌套 UT

针对 `If / While / Func / Loop / Repeat` 与多层嵌套的等价性，单独一组用例。

#### 6.3 错误用例 UT

- scope 不匹配的 `HcclCcuIfEnd`。
- 跨 builder 使用 handle。
- handle type tag 与实际类型不符。
- `BuilderRegister` 未配对 `RegisterFinish` 即 `Launch`。

#### 6.4 ST 复跑

新增 `test/st/algorithm/testcase/ccu_c_api/`，复用 `legacy_ccu_*` 套件中的
现有 CCU 算法用例（AllReduce/AllGather/ReduceScatter 的 1D / 2D 变体），
将其内部用 `CcuKernel` 直接构造的部分改为通过 C 接口构造，断言 ST 结果
（数据正确性 + 性能阈值）与既有用例一致。新增 `--ccu_c_api_testcase` ST
快捷标志。

#### 6.5 持续集成

- `--ut` 默认套件包含 `ccu_c_equivalence` 目标。
- `--ut --cov` 中的 `ccu_c_api/` 路径需进入 `lcov -e` 白名单
  （扩展 `build.sh` 中的 `lcov ... -e` 行）。

## 风险评估

| 风险 | 影响 | 应对 |
| --- | --- | --- |
| C++ 算法侧后续修改 rep 行为，C/C++ 同步更新但等价性 UT 缺失新 op | 中 | 等价性 UT 与 C 接口同 PR 提交（pacing rule，写入 AGENTS.md） |
| 句柄表退化为热点锁 | 中 | builder 级别表，避免全局表；`Launch` 路径完全无锁 |
| 录制 lambda 持有对其它 builder handle 的引用，导致跨 builder 串扰 | 中 | handle 高 16 位 type + 中 16 位 builder id 校验，错配返回 `HCCL_E_PARA` |
| 字节级等价被未来翻译器随机化（如 hash map 遍历序）破坏 | 高 | 等价性 UT 同时锁住翻译器的输出顺序；如果未来翻译器引入非确定性，必须先提供"deterministic mode" |
| 变长模板 `FuncCall::operator()(args...)` 与 C 的 `SetIn + Emit` 在内部 rep 中追加顺序不一致 | 中 | 在 RFC 阶段固定"`SetIn` 调用顺序 = 模板展开顺序"；UT 用例覆盖 ≥ 4 个参数 |

## 替代方案

1. **生成器：用 schema 文件描述算法，编译期产出 C++ kernel。** 放弃，因为
   外部用户的诉求是运行时构造（动态 shape / 动态 channel 拓扑）。
2. **暴露 IR 字节码：用户提交一段中立 IR，由 hcomm 翻译。** 工作量大，且需
   定义并稳定一种新格式，与"二进制等价"目标冲突。
3. **直接把 C++ 头公开为对外 SDK。** 现状即此，已经被外部反馈无法消费。

## 开放问题

- `Func` / `Loop` 在 C++ 侧通过模板 `operator()` 一次性追加；C 侧采用
  `SetIn + Emit`。需要确认 `repFuncCall->SetInArg()` 的调用顺序是否就是模板
  展开顺序（已在 `pkg_inc/hcomm/ccu/ccu_funccall_v1.h:53` `SetArgHelper` 看到
  确为顺序展开，待实现 PR 中加单测固化）。
- `AddCcuProfiling` 接口是否对外暴露：当前内部用例都是算法内主动调用，
  外部用户大概率也需要；初版纳入。
- 是否需要 deterministic 序列化辅助 API（用于 dump rep / 微码到磁盘以便
  diff），初版仅在 UT 内做，不进对外头文件。

---

## 评审记录

评审过程在 PR 评论区进行，详细评审意见请参阅对应的 PR 评论。
