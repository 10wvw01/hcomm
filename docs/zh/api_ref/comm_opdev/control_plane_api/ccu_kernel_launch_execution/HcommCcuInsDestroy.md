# HcommCcuInsDestroy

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

销毁由[HcommCcuInsCreate](HcommCcuInsCreate.md)创建的CCU实例，释放该实例占用的全部硬件资源池，包括标量寄存器（XN）、地址寄存器（GSA）、完成事件位（CKE）和内存切片（MS）。销毁后，该实例句柄立即失效，不可再使用。

## 函数原型

```c
CcuResult HcommCcuInsDestroy(CcuInsHandle insHandle);
```

## 参数说明

| 参数名 | 输入/输出 | 描述 |
| --- | --- | --- |
| insHandle | 输入 | 待销毁的CCU实例句柄，须是通过[HcommCcuInsCreate](HcommCcuInsCreate.md)获取的有效句柄。有效句柄从1开始；传入0或未注册的句柄将返回`CCU_E_NOT_FOUND`。 |

## 返回值

[CcuResult](../../datatype_definition/CcuResult.md)：接口成功返回`CCU_SUCCESS`，其他值表示失败。

| 返回值 | 说明 |
| --- | --- |
| `CCU_SUCCESS` | 操作成功。 |
| `CCU_E_NOT_FOUND` | 未找到对应实例，包括`insHandle`为0、句柄无效或实例已被销毁。 |

## 约束说明

- 必须在该实例上所有[HcommCcuKernelLaunch](HcommCcuKernelLaunch.md)操作执行完成后，才能调用本接口。在Kernel仍在执行期间销毁实例会导致未定义行为。
- 本接口只能在主机侧调用，不能在Kernel函数体内调用。

## 调用示例

```c
// insHandle 由 HcommCcuInsCreate 返回
CcuInsHandle insHandle = 0;
// ... 此处省略 HcommCcuInsCreate、注册与启动流程 ...

// 确保所有 Kernel 执行完成后销毁实例
CcuResult ret = HcommCcuInsDestroy(insHandle);
if (ret != CCU_SUCCESS) {
    printf("HcommCcuInsDestroy failed, ret = %d\n", ret);
    return ret;
}
```
