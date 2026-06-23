# CommAddr

## 功能说明

通信设备地址描述结构体。

## 定义原型

```c
constexpr uint32_t COMM_ADDR_EID_LEN = 16;
typedef struct {
    CommAddrType type;         /* 通信地址类别 */
    union {
        uint8_t raws[36];      /* 通用数据 */
        struct in_addr addr;   /* IPv4地址结构 */
        struct in6_addr addr6; /* IPv6地址结构 */
        uint32_t id;           /* 标识 */
        uint8_t eid[COMM_ADDR_EID_LEN];  /* EID地址类型 */
    };
} CommAddr;
```

## 约束说明

- **成员约束**：
  - `type`：决定使用 union 中的哪个成员，参见 [CommAddrType](CommAddrType.md)。
- **union 约束**：`type` 字段决定使用哪个 union 成员，COMM_ADDR_TYPE_IP_V4 使用 `addr`，COMM_ADDR_TYPE_IP_V6 使用 `addr6`，COMM_ADDR_TYPE_ID 使用 `id`，COMM_ADDR_TYPE_EID 使用 `eid`。
- **EID 地址长度**：COMM_ADDR_TYPE_EID 类型时，`eid` 数组长度为 COMM_ADDR_EID_LEN(16)。
