# CCU_IF

## 产品支持情况

<!-- npu="950" id1 -->
- Ascend 950PR/Ascend 950DT：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 训练系列产品/Atlas A3 推理系列产品：不支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 训练系列产品/Atlas A2 推理系列产品：不支持
<!-- end id3 -->

## 功能说明

在CCU kernel内开始一个软件条件分支块。条件在运行期由CCU硬件计算，条件不满足时跳转至`CCU_ELSE`分支或if块出口。

`CCU_IF`是一个预处理器宏，可单独使用，也可紧跟一个可选的`CCU_ELSE`分支。`CCU_IF`与`CCU_ELSE`通过宏内部的状态管理自动配对，用户只需按宏语法书写。

## 宏语法

```cpp
CCU_IF(condExpr) {
    // then 分支 body
}

// 可选：紧跟 CCU_ELSE
CCU_IF(condExpr) {
    // then 分支 body
} CCU_ELSE {
    // else 分支 body
}
```

## 参数说明

| 参数名 | 说明 |
| --- | --- |
| condExpr | 条件表达式，类型为`AscendC::ccu::CondExpr`。通过`ccu::Variable`的`operator==(uint64_t)`或`operator!=(uint64_t)`产生，例如`v == 0`或`v != limit`。条件在运行期由CCU硬件计算。 |

### CondExpr

`CondExpr`为条件表达式辅助类型，定义如下：

```cpp
namespace AscendC {
namespace ccu {
struct CondExpr {
    Variable *var;      // 被比较的Variable
    uint64_t imm;       // 比较的立即数
    CcuConditionType cond; // CCU_CONDITION_EQ 或 CCU_CONDITION_NE
};
} // namespace ccu
} // namespace AscendC
```

由`ccu::Variable`运算符生成，不需要手动构造：

```cpp
ccu::Variable v;
v == 0;   // 产生 CondExpr{&v, 0, CCU_CONDITION_EQ}
v != 10;  // 产生 CondExpr{&v, 10, CCU_CONDITION_NE}
```

## 返回值

`CCU_IF`为预处理器宏，本身不返回`CcuResult`。底层 `CcuIfBegin` 可能因内部错误（如 label 重复、句柄无效）返回 `CCU_E_PARA`/`CCU_E_NOT_FOUND`，**宏不抛异常、不阻断注册**：宏内部用 `uid##_rc == CCU_SUCCESS` 控住 body，失败时 body **静默跳过**，注册仍然成功。这与"`CCU_ELSE` 无法配对时 body 静默跳过"是同一类**静默失败**，调试时需留意。

## 约束说明

- `CCU_IF`可以单独使用（无`CCU_ELSE`），也可以配合`CCU_ELSE`使用，两种写法均合法。
- 支持嵌套：`CCU_IF`内部可以再嵌套`CCU_IF`。
- `CCU_IF`不建议在硬件Loop（`ccu::Loop`）的body lambda**内部**使用——LoopBlock 内不支持软件分支；**当前代码不强制校验**（`IfBegin` 不检查 `loopBodyDepth_`），但行为未定义。
- `condExpr`中比较的立即数（`imm`）必须为`uint64_t`类型，Variable与Variable之间的比较不支持直接用于`CCU_IF`。

### 延迟闭合机制（实现细节，理解静默失败必读）

`CCU_IF` 的关闭（`CcuIfEnd`）**不在 `CCU_IF { body }` 闭合花括号时立即触发**，而是采用"延迟闭合"策略：

1. `CCU_IF(cond) { ... }` 展开时只压栈 `IfBegin` + 标记 `BodyDone`；
2. 真正的 `CcuIfEnd` 由以下三者之一触发：
   - 紧跟的 `CCU_ELSE` 调用 `_CcuIfStackPopForElse` 时主动 flush；
   - 后续任何 CCU API 的 `Append` 触发 `FlushClosablePendingIfs` 自动 flush；
   - `HcommCcuKernelRegister` 结束时 `FlushClosablePendingIfs` 兜底 flush。

> **副作用**：在 `CCU_IF { body }` 之后、`CCU_ELSE` 之前如果插入任何 CCU API 调用，IF 会被提前关闭，随后到达的 `CCU_ELSE` 拿不到配对的 IF，其 body 会被**静默跳过**（注册仍然成功）。详见 [CCU_ELSE](CCU_ELSE.md) 的约束说明。

## 调用示例

```cpp
using namespace AscendC::ccu;

// 场景：根据运行期变量值选择不同的数据搬运路径
CcuResult MyKernel(CcuKernelArg arg) {
    Variable flag;
    LoadArg(flag, 0);   // 从 taskArgs[0] 加载运行期标志

    CCU_IF(flag == 0) {
        // flag 为 0 时执行此分支
        Variable a, b;
        a = 10;
        b = 20;
    } CCU_ELSE {
        // flag 非 0 时执行此分支
        Variable c;
        c = 99;
    }

    return CCU_SUCCESS;
}
```
