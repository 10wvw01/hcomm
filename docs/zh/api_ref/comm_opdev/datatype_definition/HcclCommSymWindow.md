# HcclCommSymWindow

## 功能说明

对称内存窗口资源句柄

## 定义原型

```c
typedef void *HcclCommSymWindow;
```

## 约束说明

- **有效值**：必须为非空指针，NULL 表示无效句柄。
- **句柄来源**：通过 [HcclCommSymWinRegister](../comm_mgr_c/HcclCommSymWinRegister.md) 接口获取。
