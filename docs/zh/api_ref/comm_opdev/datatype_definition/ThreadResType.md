# ThreadResType

## 功能说明

支持获取的底层资源类型。

## 定义原型

```c
typedef enum {
    THREAD_RES_TYPE_INVALID = -1,
    THREAD_RES_TYPE_STREAM = 0,   // 获取的资源类型为stream
} ThreadResType;
```

## 约束说明

- **有效值范围**：THREAD_RES_TYPE_STREAM(0)。排除 THREAD_RES_TYPE_INVALID(-1)。
- **infoLen 约束**：当 resType 为 THREAD_RES_TYPE_STREAM 时，infoLen 必须等于 sizeof([ThreadResTypeStream](ThreadResTypeStream.md))。
