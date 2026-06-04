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

`CCU_IF`是一个预处理器宏，可单独使用，也可紧跟一个可选的`CCU_ELSE`分支。

> [!NOTE]说明
> 必须通过`CCU_IF`宏使用软件条件分支，不要直接调用底层C接口，否则if/else结构无法正确配对，导致kernel注册失败。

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

`CCU_IF`为预处理器宏，本身不返回`CcuResult`；`condExpr`由合法的`ccu::Variable`产生时不会失败。

## 约束说明

- 必须通过`CCU_IF`宏使用，不要直接调用底层C接口。
- `CCU_IF`可以单独使用（无`CCU_ELSE`），也可以配合`CCU_ELSE`使用，两种写法均合法。
- 支持嵌套：`CCU_IF`内部可以再嵌套`CCU_IF`。
- `CCU_IF`可以在硬件Loop（`ccu::Loop`）的body lambda**外部**使用，但**不可在**`ccu::Loop`的body lambda**内部**使用（LoopBlock内不支持软件分支）。
- `condExpr`中比较的立即数（`imm`）必须为`uint64_t`类型，Variable与Variable之间的比较不支持直接用于`CCU_IF`。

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
