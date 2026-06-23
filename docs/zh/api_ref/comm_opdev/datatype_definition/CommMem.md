# CommMem

## 功能说明

内存段元数据描述结构体。

## 定义原型

```c
typedef struct {
    CommMemType type; /* 内存物理位置类型 */
    void *addr;       /* 内存地址 */
    uint64_t size;    /* 内存区域字节数 */
} CommMem;
```

## 约束说明

- **成员约束**：
  - `addr`：必须为非空指针。
  - `size`：必须大于 0。
  - `type`：决定内存物理位置类型，参见 [CommMemType](CommMemType.md)。
