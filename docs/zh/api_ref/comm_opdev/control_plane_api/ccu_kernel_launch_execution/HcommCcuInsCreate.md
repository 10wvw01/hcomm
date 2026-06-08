# HcommCcuInsCreate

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

创建一个CCU实例，按`CcuResDesc`配置申请CCU硬件资源池，包括标量寄存器（XN）、地址寄存器（GSA）、完成事件位（CKE）和内存切片（MS）。创建成功后返回实例句柄，后续所有Kernel注册与启动操作均基于该句柄进行。

## 函数原型

```c
CcuResult HcommCcuInsCreate(const void *resDesc, uint32_t descNum, CcuInsHandle *insHandle);
```

## 参数说明

| 参数名 | 输入/输出 | 描述 |
| --- | --- | --- |
| resDesc | 输入 | 指向`CcuResDesc`结构体的指针，描述CCU实例的die配置与实例类型。`CcuResDesc`的定义如下：<br>`struct CcuResDesc { uint32_t dieId; CcuInstanceType insType; };`<br>其中`dieId`当前**必须**设置为`hcomm::CCU_MAX_IODIE_NUM`（该常量值为`2`，语义为"由框架自动选择die"，当前暂不支持指定具体die编号），传入其他值将返回`CCU_E_PARA`；`insType`为实例类型，取值参见[CcuInstanceType](#ccuinstancetype)。<br>该参数不能为空指针。<br>**说明**：`hcomm::CCU_MAX_IODIE_NUM`是定义在C++命名空间`hcomm`中的常量（非C宏），C语言场景无法直接引用，需以其字面值`2`传入；`CcuResDesc`当前在平台头文件中标注为"内部使用、暂未对外"，且公开接口形参类型为`const void *`（而非`const CcuResDesc *`）。 |
| descNum | 输入 | `CcuResDesc`数组的元素个数，当前仅支持取值为1。 |
| insHandle | 输出 | 出参，成功时回填新建CCU实例的句柄。不能为空指针。 |

### CcuInstanceType

`CcuInstanceType`枚举定义如下：

| 枚举值 | 说明 |
| --- | --- |
| `CCU_DEFAULT` | 默认模式，当前等同于`CCU_SCHED`。 |
| `CCU_SCHED` | 调度器模式，占用较少的Loop引擎资源。 |
| `CCU_MS` | 内存切片模式，以4KB为单位进行内存切片，支持更多Loop引擎资源。 |

## 返回值

`CcuResult`：接口成功返回`CCU_SUCCESS`，其他值表示失败。

| 返回值 | 说明 |
| --- | --- |
| `CCU_SUCCESS` | 操作成功。 |
| `CCU_E_PARA` | 参数错误，`descNum`不等于1，或`resDesc->dieId`不等于`hcomm::CCU_MAX_IODIE_NUM`（值为`2`）。 |
| `CCU_E_PTR` | 空指针错误，`resDesc`或`insHandle`为空指针。 |
| `CCU_E_UNAVAIL` | 硬件资源不足。 |
| `CCU_E_DRV_*` | 驱动层错误，错误码范围为[4097, 4224]。 |

## 约束说明

- `descNum`当前仅支持取值为1，预留为后续多`CcuResDesc`扩展。
- `resDesc->dieId`当前必须为`hcomm::CCU_MAX_IODIE_NUM`（值为`2`，表示由框架自动选择die），暂不支持指定具体die编号创建实例，传入其他值返回`CCU_E_PARA`。
- 每个CCU实例对应独立的硬件资源池，创建后须在全部Kernel执行完成后方可销毁。
- 本接口只能在主机侧调用，不能在Kernel函数体内调用。

## 调用示例

```cpp
// 创建CCU实例，使用内存切片模式，由框架自动选择die
// 注：dieId 须取 hcomm::CCU_MAX_IODIE_NUM（C++ 常量，值为 2）；纯 C 场景请直接传字面值 2
CcuResDesc desc;
desc.dieId = hcomm::CCU_MAX_IODIE_NUM;  // 框架自动选择die
desc.insType = CCU_MS;

CcuInsHandle insHandle = 0;
CcuResult ret = HcommCcuInsCreate(&desc, 1, &insHandle);
if (ret != CCU_SUCCESS) {
    printf("HcommCcuInsCreate failed, ret = %d\n", ret);
    return ret;
}
```
