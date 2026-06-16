# CcuConditionType

## 功能说明

CCU条件跳转类型，用于`CCU_IF`和`CCU_WHILE`等条件控制流宏中指定比较条件。

## 定义原型

```c
typedef enum {
    CCU_CONDITION_EQ = 0,
    CCU_CONDITION_NE = 1,
} CcuConditionType;
```

## 枚举值说明

| 枚举值 | 数值 | 说明 |
| --- | --- | --- |
| `CCU_CONDITION_EQ` | 0 | 等于。 |
| `CCU_CONDITION_NE` | 1 | 不等于。 |
