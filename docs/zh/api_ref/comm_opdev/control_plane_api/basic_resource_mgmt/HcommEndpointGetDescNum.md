# HcommEndpointGetDescNum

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

查询指定NPU Device上的网络语义Endpoint数量。调用方可根据返回的数量申请Endpoint描述数组，再调用[HcommEndpointGetDescs](HcommEndpointGetDescs.md)获取Endpoint描述。

## 函数原型

```c
HcommResult HcommEndpointGetDescNum(int32_t deviceLogicId, uint32_t *descNum)
```

## 参数说明

| 参数名 | 输入/输出 | 描述 |
| --- | --- | --- |
| deviceLogicId | 输入 | NPU设备逻辑ID。 |
| descNum | 输出 | 返回网络语义Endpoint的数量。该参数不能为空指针。 |

## 返回值

HcommResult：接口返回0表示成功，其他失败。

## 约束说明

- 当前仅支持Ascend 950PR/Ascend 950DT。
- 查询范围仅包含网络语义Endpoint，支持的通信协议包括UBC_CTP、UBG和UBoE，不返回UB_MEM、HCCS等内存语义Endpoint。
- deviceLogicId必须是有效且在位的NPU设备逻辑ID。
- Device未配置EID时，接口返回失败。

## 调用示例

```c
const int32_t deviceLogicId = 0;
uint32_t descNum = 0;
HcommResult result = HcommEndpointGetDescNum(deviceLogicId, &descNum);
```
