# HcclCommMemReg

## 产品支持情况

- Ascend 950PR/Ascend 950DT：支持
- Atlas A3 训练系列产品/Atlas A3 推理系列产品：不支持
- Atlas A2 训练系列产品/Atlas A2 推理系列产品：不支持

## 功能说明

向通信域注册已申请的内存，并获取对应的注册句柄。

## 函数原型

```c
HcclResult HcclCommMemReg(HcclComm comm, const char *memTag, const CommMem *mem, HcclMemHandle *memHandle)
```

## 参数说明

| 参数名 | 输入/输出 | 说明 |
| --- | --- | --- |
| comm | 输入 | 通信域句柄。<br>HcclComm类型的定义如下：<br>typedef void *HcclComm; |
| memTag | 输入 | 内存字符串标签，最大字符长度为HCCL_OP_TAG_LEN_MAX。<br>const uint32_t HCCL_OP_TAG_LEN_MAX = 255; |
| mem | 输入 | 内存信息，CommMem类型的定义可参见[CommMem](../../datatype_definition/CommMem.md)。 |
| memHandle | 输出 | 内存句柄。<br>HcclMemHandle类型的定义如下：<br>typedef void *HcclMemHandle; |

## 返回值

[HcclResult](../../../comm_mgr_c/data_type_definition/HcclResult.md)：接口成功返回HCCL_SUCCESS，其他失败。

## 约束说明

- **参数约束**：
  - `comm`：须为有效 HcclComm 句柄。
  - `memTag`：非空且长度不超过 HCCL_RES_TAG_MAX_LEN(255)。
  - `mem`：非空，`mem->addr` 非空，`mem->size` > 0。
  - `memHandle`：输出指针非空。
- **使用约束**：
  - 一个通信域内，同一个 memTag，只允许注册一块内存。
  - 一个通信域内，相同 memTag 和 mem 重复注册，会复用已有的注册内存句柄。
  - 一个通信域内，内存注册不允许有交集。

## 调用示例

```c
HcclComm comm; // 通信域句柄，省略获取
char* memTag = "memTag"; // 内存标签
CommMem memInfo; // 内存信息
memInfo.addr = 0x00; // 配置已申请的内存地址     
memInfo.size = 1024; // 配置已申请的内存大小
memInfo.type = COMM_MEM_TYPE_DEVICE; // 配置已申请的内存类型
HcclMemHandle memHandle; // 内存句柄
HcclCommMemReg(comm, memTag, &memInfo, &memHandle);
```
