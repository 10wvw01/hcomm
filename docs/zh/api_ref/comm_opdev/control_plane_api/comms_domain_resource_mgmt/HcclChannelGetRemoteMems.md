# HcclChannelGetRemoteMems

## 产品支持情况

- Ascend 950PR/Ascend 950DT：支持
- Atlas A3 训练系列产品/Atlas A3 推理系列产品：不支持
- Atlas A2 训练系列产品/Atlas A2 推理系列产品：不支持

## 功能说明

获取通信通道中交换的远端内存信息。

## 函数原型

```c
HcclResult HcclChannelGetRemoteMems(HcclComm comm, ChannelHandle channel, uint32_t *memNum, CommMem **remoteMems, char ***memTags);
```

## 参数说明

| 参数名 | 输入/输出 | 说明 |
| --- | --- | --- |
| comm | 输入 | 通信域句柄。<br>HcclComm类型的定义如下：<br>typedef void *HcclComm; |
| channel | 输入 | 通信通道句柄。<br>ChannelHandle类型的定义请参见[ChannelHandle](../../datatype_definition/ChannelHandle.md)。 |
| memNum | 输出 | 内存数量。 |
| remoteMems | 输出 | 远端内存列表。<br>CommMem类型的定义请参见[CommMem](../../datatype_definition/CommMem.md)。 |
| memTags | 输出 | 远端内存字符串列表。 |

## 返回值

[HcclResult](../../../comm_mgr_c/data_type_definition/HcclResult.md)：接口成功返回HCCL_SUCCESS，其他失败。

## 约束说明

- **参数约束**：
  - `comm`：须为有效 HcclComm 句柄。
  - `channel`：须为有效 ChannelHandle。
  - `memNum`：输出指针非空。
  - `remoteMems`：输出指针非空。
  - `memTags`：输出指针非空。
- **使用约束**：
  - 仅 Ascend 950PR/Ascend 950DT 的 AIV 引擎支持。
- **内存约束**：
  - 返回的 remoteMems 和 memTags 内存由库管理，调用者不可释放；重复调用可能导致之前返回的指针失效，调用者应立即拷贝数据。

## 调用示例

```c
uint32_t channelNum = 1;
std::vector<HcclChannelDesc> channelDesc(channelNum);
HcclChannelDescInit(channelDesc.data(), channelNum);

// 省略 channelDesc 配置

HcclComm comm;
CommEngine engine = CommEngine::COMM_ENGINE_AIV;
std::vector<ChannelHandle> channels(channelNum);
HcclChannelAcquire(comm, engine, channelDesc.data(), channelNum, channels.data());

uint32_t memNum = 0;
CommMem* remoteMems = nullptr;
char** memTags = nullptr;
HcclChannelGetRemoteMems(comm, channels[0], &memNum, &remoteMems, &memTags);
```
