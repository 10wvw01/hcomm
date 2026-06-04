# HcommCcuKernelRegister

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

注册一个CCU Kernel函数。本接口在主机侧执行一次用户提供的Kernel函数，该函数体内所有`Ccu*`接口不执行实际硬件操作，仅记录该Kernel的完整操作序列。注册成功后返回Kernel句柄，供后续[HcommCcuKernelLaunch](HcommCcuKernelLaunch.md)使用。

注册失败时框架自动回滚当前Kernel，已注册的其他Kernel不受影响。Kernel函数体内的`CCU_IF`分支若未显式配对`CCU_ELSE`，会在本次`HcommCcuKernelRegister`调用结束时自动关闭。

## 函数原型

```c
CcuResult HcommCcuKernelRegister(CcuInsHandle insHandle,
    const char *kernelFuncName, const void *kernelFunc,
    const void *kernelArg, CcuKernelHandle *kernelHandle);
```

## 参数说明

| 参数名 | 输入/输出 | 描述 |
| --- | --- | --- |
| insHandle | 输入 | CCU实例句柄，须是通过[HcommCcuInsCreate](HcommCcuInsCreate.md)获取的有效句柄。有效句柄从1开始；传入0或未注册的句柄将返回`CCU_E_PTR`。 |
| kernelFuncName | 输入 | Kernel名称字符串，用于性能分析与调试标识，不能为空指针。该字符串可与Kernel函数的符号名不一致。 |
| kernelFunc | 输入 | 指向Kernel函数的指针，函数签名须符合`CcuResult (*)(CcuKernelArg)`。不能为空指针。 |
| kernelArg | 输入 | Kernel函数的入参指针，注册阶段原样传入Kernel函数体，不能为空指针。Kernel函数体内通过该参数读取的标量值会在注册阶段固化为立即数；运行期需要变化的标量须通过`taskArgs`与`CcuLoadArg`传入。 |
| kernelHandle | 输出 | 出参，注册成功时回填Kernel句柄。不能为空指针。 |

### CcuKernelFunc

Kernel函数签名定义如下：

```c
typedef CcuResult (*CcuKernelFunc)(CcuKernelArg arg);
```

其中`CcuKernelArg`定义为`typedef void *CcuKernelArg`，即`kernelArg`参数透传到Kernel函数体内后，由用户自行转型为实际结构体指针。

## 返回值

`CcuResult`：接口成功返回`CCU_SUCCESS`，其他值表示失败。

| 返回值 | 说明 |
| --- | --- |
| `CCU_SUCCESS` | 操作成功。 |
| `CCU_E_PTR` | `insHandle`为0或无效，或`kernelFuncName`/`kernelFunc`/`kernelArg`/`kernelHandle`中任一为空指针。 |
| `CCU_E_UNAVAIL` | 硬件资源不足，本Kernel申请的资源超出CCU实例的可用配额。 |
| `CCU_E_INTERNAL` | 内部错误，或Kernel函数抛出未捕获异常。 |

## 约束说明

- 必须在[HcommCcuKernelRegisterStart](HcommCcuKernelRegisterStart.md)之后、[HcommCcuKernelRegisterEnd](HcommCcuKernelRegisterEnd.md)之前调用。
- 同一实例的同一轮注册内可多次调用本接口，每次调用注册一个独立的Kernel。
- `kernelArg`指向的标量在注册阶段即被读取，并固化为立即数。若某个标量的值需在每次启动时动态指定，须通过`taskArgs`数组与Kernel内的`CcuLoadArg`接口传入，而不是通过`kernelArg`。
- 本接口只能在主机侧调用，不能嵌套调用（即Kernel函数体内不能再次调用本接口）。

## 调用示例

```c
// 用户自定义 Kernel 入参结构体
typedef struct {
    uint32_t loopCount;
} MyKernelArg;

// 用户自定义 Kernel 函数，函数体内调用 Ccu* 系列接口
CcuResult MyKernel(CcuKernelArg arg)
{
    MyKernelArg *myArg = (MyKernelArg *)arg;
    // 在此调用 Ccu* 接口，例如 CcuVariableAlloc、CcuLoadArg 等
    // ...
    return CCU_SUCCESS;
}

// insHandle 由 HcommCcuInsCreate 返回，且已调用 HcommCcuKernelRegisterStart
CcuInsHandle insHandle = 0;
MyKernelArg arg = { .loopCount = 10 };
CcuKernelHandle kernelHandle = 0;

CcuResult ret = HcommCcuKernelRegister(
    insHandle,
    "MyKernel",                     // Kernel 名称，用于调试
    (const void *)MyKernel,         // Kernel 函数指针
    (const void *)&arg,             // Kernel 入参
    &kernelHandle);
if (ret != CCU_SUCCESS) {
    printf("HcommCcuKernelRegister failed, ret = %d\n", ret);
    return ret;
}
```
