# HcclCommRegCommStateCallback

## 功能说明

注册进程级通信状态回调函数。当通信域状态发生变化时，会调用注册的回调函数通知调用者。

## 函数原型

```c
HcclResult HcclCommRegCommStateCallback(const char *regName, HcclCommStateCallback cb, void *args)
```

> 声明于 `<hccl/hccl_comm.h>`

## 参数说明

| 参数名 | 输入/输出 | 描述 |
| --- | --- | --- |
| regName | 输入 | 通信服务名称，如 "HCCL" 或 "MC2"。 |
| cb | 输入 | 回调函数指针，类型为 `HcclCommStateCallback`。当通信域状态变化时被调用。 |
| args | 输入 | 传递给回调函数的用户数据指针。 |

### 回调函数类型

```c
typedef HcclResult (*HcclCommStateCallback)(HcclComm comm, HcclCommStatePhase state, void *args);
```

| 参数名 | 描述 |
| --- | --- |
| comm | 通信域句柄。 |
| state | 通信状态阶段。 |
| args | 注册时传入的用户数据指针。 |

## 返回值

[HcclResult](./data_type_definition/HcclResult.md)：接口成功返回 HCCL_SUCCESS，其他失败。

## 约束说明

- 调用前需确保通信域已正确初始化。
- 回调函数内不应执行阻塞操作，以免影响通信正常进行。
