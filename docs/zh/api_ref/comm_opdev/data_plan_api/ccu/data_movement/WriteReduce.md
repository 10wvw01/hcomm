# WriteReduce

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

在CCU kernel内发起跨rank写并对端原地归约操作，通过已建链的`ChannelHandle`将本端HBM数据发送至对端，并与对端HBM现有数据按指定算子合并（`remote = reduce(remote, local, opType)`），硬件完成时自动将`event`的第`mask`位置1。本接口为异步接口。

> [!NOTE]说明
> 参数顺序遵循"目的端在前，源端在后"约定：`WriteReduce(ch, remote, local, ...)`，即`remote`（目的，归约的对端累加端）在第二位，`local`（源，本端）在第三位。

<!-- -->

> [!CAUTION]注意
> 同一kernel内使用的所有`ChannelHandle`必须属于同一die。调用本接口时，框架会校验channel绑定的die与kernel当前die是否一致，不一致则返回`CCU_E_PARA`。

## 函数原型

```cpp
namespace AscendC {
namespace ccu {
CcuResult WriteReduce(ChannelHandle ch, RemoteAddr remote, LocalAddr local,
                      Variable len, HcclDataType dataType, HcclReduceOp opType,
                      Event event, uint16_t mask = 1);
} // namespace ccu
} // namespace AscendC
```

## 参数说明

| 参数名 | 输入/输出 | 描述 |
| --- | --- | --- |
| ch | 输入 | 跨rank通道句柄（`ChannelHandle`）。channel绑定的die须与当前kernel die一致。 |
| remote | 输入 | 对端HBM目标地址（`RemoteAddr`）。对端内存在调用前须已写入有效初值（由对端kernel负责写入）；硬件完成后该地址内容更新为归约结果。 |
| local | 输入 | 本端HBM源地址（`LocalAddr`）。 |
| len | 输入 | 操作字节数，类型为`Variable`（运行期可变长度）。 |
| dataType | 输入 | 数据类型，取值见`HcclDataType`枚举。支持`HCCL_DATA_TYPE_INT8/INT16/INT32/INT64/UINT8/UINT16/UINT32/UINT64/FP16/FP32/FP64/BFP16`等。 |
| opType | 输入 | 归约算子，取值见`HcclReduceOp`枚举：`HCCL_REDUCE_SUM`（求和）、`HCCL_REDUCE_PROD`（乘积）、`HCCL_REDUCE_MAX`（最大值）、`HCCL_REDUCE_MIN`（最小值）。 |
| event | 输入 | 完成事件对象。硬件归约写完成时自动置位`event[mask]`，下游调用`EventWait(event, mask)`等待。 |
| mask | 输入 | 16位事件掩码。默认值为`1`（即bit0）。 |

## 返回值

`CcuResult`：接口成功返回`CCU_SUCCESS`，其他值表示失败。

| 返回值 | 说明 |
| --- | --- |
| `CCU_SUCCESS` | 操作成功。 |
| `CCU_E_PARA` | 参数错误，包括channel的die与当前kernel die不一致。 |

## 约束说明

- 对端`remote`内存须在调用前已写入有效初值（由对端kernel负责），否则归约结果未定义。
- 参数顺序为对端（目的）在前、本端（源）在后：`WriteReduce(ch, remote, local, ...)`。
- 同一kernel内所有`ChannelHandle`须属于同一die，不同die的channel不可混入同一kernel。
- 本接口为异步操作，须通过`EventWait(event, mask)`等待归约完成，方可保证对端数据可见。

## 调用示例

```cpp
using namespace AscendC::ccu;

// 场景：将本端FP16数据写入对端并做SUM归约
CcuResult MyKernel(CcuKernelArg arg) {
    auto *params = static_cast<MyKernelArg *>(arg);  // CcuKernelArg 为 void*，先转型为用户入参结构体
    ChannelHandle ch = params->channelHandle;
    RemoteAddr remote;    // 对端须预先写入初值
    LocalAddr src;
    Variable len;
    Event evt;

    WriteReduce(ch, remote, src, len, HCCL_DATA_TYPE_FP16, HCCL_REDUCE_SUM, evt);
    EventWait(evt);
    return CCU_SUCCESS;
}
```
