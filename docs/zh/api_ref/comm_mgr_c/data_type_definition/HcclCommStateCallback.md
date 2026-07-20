# HcclCommStateCallback

## 功能说明

用于快恢过程中要调用的回调函数类型

## 定义原型

```c
typedef HcclResult (*HcclCommStateCallback)(HcclComm comm, HcclCommStatePhase state, void *args);
```

state为[HcclCommStatePhase](HcclCommStatePhase.md)中定义的枚举值。