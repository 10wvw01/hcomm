# CcuKernelArg

## 功能说明

Kernel函数入参类型，为无类型指针。用户注册Kernel时通过[HcommCcuKernelRegister](../control_plane_api/ccu_kernel_launch_execution/HcommCcuKernelRegister.md)传入的实参，经此指针透传到Kernel函数体内，由用户自行转型为实际结构体指针。

## 定义原型

```c
typedef void *CcuKernelArg;
```
