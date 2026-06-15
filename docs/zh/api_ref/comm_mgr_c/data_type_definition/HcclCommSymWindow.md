# HcclCommSymWindow

## 功能说明

对称内存窗口资源句柄。

## 定义原型

```c
typedef void *HcclCommSymWindow;
```

## 约束说明

- **有效值**：非 NULL 的有效对称内存窗口句柄；NULL 表示无效句柄。
- **句柄来源**：必须通过 `HcclCommSymWinRegister` 接口获取，不可自行构造。
