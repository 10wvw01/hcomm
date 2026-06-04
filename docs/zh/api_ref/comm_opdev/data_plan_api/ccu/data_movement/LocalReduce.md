# LocalReduce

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

在CCU kernel内发起本地归约操作（异步），将源数据与目标内存或多个MS Buffer按指定算子合并，硬件完成时自动将`event`的第`mask`位置1。支持以下两种通路：

| 重载 | 数据通路 | 归约方式 | 底层C API |
| --- | --- | --- | --- |
| 重载1 | 本端HBM（`src`）→本端HBM（`dst`） | `dst = reduce(dst, src, opType)`，输入输出类型相同 | `CcuLocalMemReduce` |
| 重载2 | N个本端MS Buffer→`buffers[0]` | 树形归约，支持输入与输出使用不同数据类型 | `CcuLocalBufferReduce` |

> [!NOTE]说明
> 本接口为异步接口，调用后须通过`EventWait(event, mask)`等待归约完成，否则目标内存数据不确定。归约为原地操作，调用前`dst`（重载1）或`buffers[0]`（重载2）须已写入有效初值（如0或负无穷）。

## 函数原型

```cpp
namespace AscendC {
namespace ccu {
// 重载1：本端HBM→本端HBM归约
CcuResult LocalReduce(LocalAddr dst, LocalAddr src, Variable len,
                      HcclDataType dataType, HcclReduceOp opType,
                      Event event, uint16_t mask = 1);
// 重载2：N个本端MS Buffer树形归约到buffers[0]
CcuResult LocalReduce(CcuBuffer* buffers, uint32_t count,
                      HcclDataType dataType, HcclDataType outputDataType,
                      HcclReduceOp opType,
                      Variable len, Event event, uint16_t mask = 1);
} // namespace ccu
} // namespace AscendC
```

## 参数说明

### 重载1参数

| 参数名 | 输入/输出 | 描述 |
| --- | --- | --- |
| dst | 输入/输出 | 目标HBM地址（`LocalAddr`）。调用前须写入有效初值；硬件完成后更新为归约结果。 |
| src | 输入 | 源HBM地址（`LocalAddr`）。 |
| len | 输入 | 操作字节数，类型为`Variable`（运行期可变长度）。 |
| dataType | 输入 | 数据类型，取值见`HcclDataType`枚举。支持`HCCL_DATA_TYPE_INT8/INT16/INT32/INT64/UINT8/UINT16/UINT32/UINT64/FP16/FP32/FP64/BFP16`等。 |
| opType | 输入 | 归约算子，取值见`HcclReduceOp`枚举：`HCCL_REDUCE_SUM`（求和）、`HCCL_REDUCE_PROD`（乘积）、`HCCL_REDUCE_MAX`（最大值）、`HCCL_REDUCE_MIN`（最小值）。 |
| event | 输入 | 完成事件对象。硬件归约完成时自动置位`event[mask]`。 |
| mask | 输入 | 16位事件掩码。默认值为`1`（即bit0）。 |

### 重载2参数

| 参数名 | 输入/输出 | 描述 |
| --- | --- | --- |
| buffers | 输入/输出 | MS Buffer数组首地址（`CcuBuffer*`），不可为`nullptr`。推荐通过`ccu::Array<CcuBuffer>`申请以保证物理连续。`buffers[0]`为归约结果的输出位置，调用前须写入有效初值。 |
| count | 输入 | Buffer数量，须大于0。 |
| dataType | 输入 | 输入数据类型，取值同重载1`dataType`。 |
| outputDataType | 输入 | 输出数据类型，取值同`dataType`。可与`dataType`不同（例如输入为`FP16`，输出为`FP32`）。 |
| opType | 输入 | 归约算子，取值同重载1`opType`。 |
| len | 输入 | 每个Buffer参与归约的字节数，类型为`Variable`，不可超过单片大小（4096字节）。 |
| event | 输入 | 完成事件对象。 |
| mask | 输入 | 16位事件掩码。默认值为`1`（即bit0）。 |

## 返回值

`CcuResult`：接口成功返回`CCU_SUCCESS`，其他值表示失败。

| 返回值 | 说明 |
| --- | --- |
| `CCU_SUCCESS` | 操作成功。 |
| `CCU_E_PARA` | 参数错误，包括`buffers`为`nullptr`或`count`为0。 |

## 约束说明

- 归约为原地操作，调用前`dst`（重载1）或`buffers[0]`（重载2）须已写入有效初值，否则归约结果未定义。
- 重载2的`buffers`须指向物理连续的`CcuBuffer`数组，推荐使用`ccu::Array<CcuBuffer>`申请。
- 涉及`CcuBuffer`时（重载2），`len`不可超过`CcuBuffer`单片大小（4096字节）。
- 本接口为异步操作，须通过`EventWait(event, mask)`等待归约完成后再读取结果。

## 调用示例

```cpp
using namespace AscendC::ccu;

// 场景1：本端HBM→本端HBM归约（FP16 SUM）
CcuResult MyKernel(CcuKernelArg arg) {
    LocalAddr dst, src;
    Variable len;
    Event evt;

    // dst须预先写入初值（如0.0）
    LocalReduce(dst, src, len, HCCL_DATA_TYPE_FP16, HCCL_REDUCE_SUM, evt);
    EventWait(evt);
    return CCU_SUCCESS;
}

// 场景2：4个MS Buffer树形归约到buffers[0]，输入FP16输出FP32
CcuResult MyKernel2(CcuKernelArg arg) {
    Array<CcuBuffer> bufs(4);    // 4个物理连续Buffer
    Variable len;
    Event evt;

    // bufs[0]须预先写入初值
    LocalReduce(bufs.data(), 4,
                HCCL_DATA_TYPE_FP16, HCCL_DATA_TYPE_FP32,
                HCCL_REDUCE_SUM, len, evt);
    EventWait(evt);
    return CCU_SUCCESS;
}
```
