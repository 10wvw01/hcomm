# HcommEndpointGetDescs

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
<!-- npu="910" id4 -->
- Atlas 训练系列产品：不支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas 推理系列产品：不支持
<!-- end id5 -->

## 功能说明

查询指定NPU Device上的网络语义Endpoint描述，包括Endpoint的通信协议、通信地址和所在位置。

## 函数原型

```c
HcommResult HcommEndpointGetDescs(
    int32_t deviceLogicId, uint32_t *descNum, EndpointDesc *endpointDescs)
```

## 参数说明

| 参数名 | 输入/输出 | 描述 |
| --- | --- | --- |
| deviceLogicId | 输入 | NPU设备逻辑ID。 |
| descNum | 输入/输出 | 输入时表示endpointDescs数组实际可容纳的EndpointDesc元素数量，输出时表示实际返回的Endpoint数量。该参数不能为空指针。 |
| endpointDescs | 输出 | 返回Endpoint描述数组，内存由调用方申请和释放。实际分配的元素数量必须不小于descNum输入值。<br>EndpointDesc类型的定义请参见[EndpointDesc](../../datatype_definition/EndpointDesc.md)。 |

> **注意：** descNum输入值必须与endpointDescs数组的真实可用容量一致，不得大于实际已分配的EndpointDesc元素数量。接口只能根据descNum输入值进行边界检查；如果传入值大于真实容量，可能导致越界访问和未定义行为。

## 返回值

HcommResult：接口返回0表示成功，其他失败。

## 约束说明

- 当前仅支持Ascend 950PR/Ascend 950DT。
- 查询范围仅包含网络语义Endpoint，返回的通信协议包括UBC_CTP、UBG和UBoE，不返回UB_MEM、HCCS等内存语义Endpoint。
- deviceLogicId必须是有效且在位的NPU设备逻辑ID。
- endpointDescs必须由调用方提前申请，建议先调用[HcommEndpointGetDescNum](HcommEndpointGetDescNum.md)查询数组容量。
- descNum输入值不得大于endpointDescs数组实际分配的元素数量。
- endpointDescs数组容量小于实际Endpoint数量时，接口返回失败。
- Device未配置EID时，接口返回失败。

## 调用示例

```c
const int32_t deviceLogicId = 0;
uint32_t descNum = 0;
HcommResult result = HcommEndpointGetDescNum(deviceLogicId, &descNum);
if (result != 0 || descNum == 0) {
    return result;
}

EndpointDesc *endpointDescs = (EndpointDesc *)calloc(descNum, sizeof(EndpointDesc));
if (endpointDescs == NULL) {
    return -1;
}

result = HcommEndpointGetDescs(deviceLogicId, &descNum, endpointDescs);
free(endpointDescs);
```
