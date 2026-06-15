# CommAbiHeader

## 功能说明

兼容Abi字段结构体。

## 定义原型

```c
typedef struct {
    uint32_t version;
    uint32_t magicWord;
    uint32_t size;
    uint32_t reserved;
} CommAbiHeader;
```

## 约束说明

- **成员约束**：
  - `version`：必须匹配 HCOMM_CHANNEL_VERSION(2)。
  - `magicWord`：必须匹配 HCOMM_CHANNEL_MAGIC_WORD(0x0fcf0f0f)。
  - `size`：必须等于包含此头部的结构体的 sizeof 值。
