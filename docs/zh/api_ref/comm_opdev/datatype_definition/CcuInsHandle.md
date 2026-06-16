# CcuInsHandle

## 功能说明

CCU实例句柄，由[HcommCcuInsCreate](../control_plane_api/ccu_kernel_launch_execution/HcommCcuInsCreate.md)创建并返回，用于标识一个CCU实例。后续的Kernel注册、翻译、启动和实例销毁操作均通过此句柄进行。

## 定义原型

```c
typedef uint64_t CcuInsHandle;
```
