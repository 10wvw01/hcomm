# CommAddrType

## 功能说明

通信设备地址类别。

## 定义原型

```c
typedef enum {
    COMM_ADDR_TYPE_RESERVED = -1, /* 保留地址类型 */
    COMM_ADDR_TYPE_IP_V4 = 0,     /* IPv4地址类型 */
    COMM_ADDR_TYPE_IP_V6 = 1,     /* IPv6地址类型 */
    COMM_ADDR_TYPE_ID = 2,        /* ID地址类型 */
    COMM_ADDR_TYPE_EID = 3,       /* EID地址类型 */
} CommAddrType;
```

## 约束说明

- **有效值范围**：COMM_ADDR_TYPE_IP_V4(0)、COMM_ADDR_TYPE_IP_V6(1)、COMM_ADDR_TYPE_ID(2)、COMM_ADDR_TYPE_EID(3)。排除 COMM_ADDR_TYPE_RESERVED(-1)。
- **union 成员对应关系**：
  - COMM_ADDR_TYPE_IP_V4(0) → 使用 [CommAddr](CommAddr.md) 中的 `addr` 成员。
  - COMM_ADDR_TYPE_IP_V6(1) → 使用 [CommAddr](CommAddr.md) 中的 `addr6` 成员。
  - COMM_ADDR_TYPE_ID(2) → 使用 [CommAddr](CommAddr.md) 中的 `id` 成员。
  - COMM_ADDR_TYPE_EID(3) → 使用 [CommAddr](CommAddr.md) 中的 `eid[16]` 成员。
