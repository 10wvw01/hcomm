# HcclRankGraphGetTopoInstsByLayer

## 产品支持情况

- Ascend 950PR/Ascend 950DT：支持
- Atlas A3 训练系列产品/Atlas A3 推理系列产品：不支持
- Atlas A2 训练系列产品/Atlas A2 推理系列产品：不支持

## 功能说明

给定通信域和拓扑层级编号，查询当前rank所在的拓扑实例集合。

## 函数原型

```c
HcclResult HcclRankGraphGetTopoInstsByLayer(HcclComm comm, uint32_t netLayer, uint32_t **topoInsts, uint32_t *topoInstNum)
```

## 参数说明

| 参数名 | 输入/输出 | 描述 |
| --- | --- | --- |
| comm | 输入 | 通信域。<br>HcclComm类型的定义如下：<br>typedef void *HcclComm; |
| netLayer | 输入 | 拓扑层级编号。 |
| topoInsts | 输出 | 拓扑实例列表。 |
| topoInstNum | 输出 | 拓扑实例数量。 |

## 返回值

[HcclResult](../../../comm_mgr_c/data_type_definition/HcclResult.md)：接口成功返回HCCL_SUCCESS，其他失败。

## 约束说明

- **参数约束**：
  - `comm`：须为有效 HcclComm 句柄。
  - `netLayer`：须为有效的网络层级索引。
  - `topoInsts`：输出指针非空。
  - `topoInstNum`：输出指针非空。
- **内存约束**：
  - 返回的 `topoInsts` 内存由库管理。
- **使用约束**：
  - 实验性 API，未来版本可能不兼容。

## 调用示例

```c
HcclComm comm;
uint32_t netLayer = 0;
uint32_t *topoInsts = nullptr;
uint32_t topoInstNum = 0;
// topo文件中不配置topoInstanceId时默认为0
HcclRankGraphGetTopoInstsByLayer(comm, netLayer, &topoInsts, &topoInstNum); 
// topoInsts = [0], topoInstNum = 1
```
