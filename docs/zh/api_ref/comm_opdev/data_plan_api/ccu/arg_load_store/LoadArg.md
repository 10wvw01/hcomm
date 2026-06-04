# LoadArg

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

在CCU kernel注册阶段，声明"在运行期将`HcommCcuKernelLaunch`的`taskArgs[argId]`加载到指定Variable"。注册时仅记录该声明，运行期由硬件完成实际加载。

本接口是让同一份已注册kernel**运行期可配置**的核心机制：注册时只写入模板逻辑，由`LoadArg`声明哪些Variable的值在每次Launch时由host注入，从而避免重复注册。

> [!NOTE]说明
> `LoadArg`在注册阶段并不执行实际加载。实际加载发生在`HcommCcuKernelLaunch`后、CCU kernel开始执行前，由硬件自动从`taskArgs[argId]`取值写入Variable对应的硬件寄存器。

## 函数原型

```cpp
namespace AscendC {
namespace ccu {
CcuResult LoadArg(Variable v, uint32_t argId);
} // namespace ccu
} // namespace AscendC
```

## 参数说明

| 参数名 | 输入/输出 | 描述 |
| --- | --- | --- |
| v | 输入 | 目标Variable对象。运行期硬件将`taskArgs[argId]`（`uint64_t`）写入该Variable对应的硬件寄存器。 |
| argId | 输入 | `taskArgs`数组的索引（从0起）。同一kernel内所有`LoadArg`调用的`argId`须全局唯一且从0连续编号。 |

## 返回值

`CcuResult`：接口成功返回`CCU_SUCCESS`，其他值表示失败。

| 返回值 | 说明 |
| --- | --- |
| `CCU_SUCCESS` | 操作成功。 |
| `CCU_E_PARA` | 参数错误。 |

## 约束说明

> [!CAUTION]注意
> 同一kernel内所有`LoadArg`调用使用的不同`argId`总数，必须与`HcommCcuKernelLaunch`的`argSize`参数严格相等，否则Launch时返回`CCU_E_INTERNAL`。

- 同一kernel内不同`LoadArg`调用的`argId`不可重复。
- `argId`须从0连续编号（0、1、2、…），不可跳过或乱序。
- `argSize`的单位是`uint64_t`元素个数，而非字节数。例如有3个`LoadArg`调用（argId为0、1、2），则`HcommCcuKernelLaunch`的`argSize`须传`3`，`taskArgs`须有至少3个元素。
- 注册期通过立即数（`v = 1024;`）或HBM地址（`Load`接口）赋值的Variable，不可再对其调用`LoadArg`。同一Variable的值只由最后一次赋值决定。

## 调用示例

```cpp
using namespace AscendC::ccu;

// 场景：注册时声明循环次数n和起始偏移offset由host在Launch时传入
CcuResult MyKernel(CcuKernelArg arg) {
    Variable n, offset;

    LoadArg(n, 0);        // 运行期 taskArgs[0] → n
    LoadArg(offset, 1);   // 运行期 taskArgs[1] → offset

    // 后续使用n和offset进行循环和地址计算
    // ...
    return CCU_SUCCESS;
}

// host侧对应的Launch调用（示意）：
// uint64_t taskArgs[] = {100, 4096};   // n=100轮，offset=4096字节
// HcommCcuKernelLaunch(..., taskArgs, /*argSize=*/2);
```
