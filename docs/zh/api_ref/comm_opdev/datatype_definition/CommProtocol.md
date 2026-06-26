# CommProtocol

## 功能说明

定义通信协议类型枚举。

## 定义原型

```c
typedef enum {
    COMM_PROTOCOL_RESERVED = -1,  /* 保留协议类型 */
    COMM_PROTOCOL_HCCS = 0,       /* HCCS协议 */
    COMM_PROTOCOL_ROCE = 1,       /* RDMA over Converged Ethernet */
    COMM_PROTOCOL_PCIE = 2,       /* PCIe协议 */
    COMM_PROTOCOL_SIO = 3,        /* SIO协议 */
    COMM_PROTOCOL_UBC_CTP = 4,    /* 华为统一总线UBC_CTP */
    COMM_PROTOCOL_UBC_TP = 5,     /* 华为统一总线UBC_TP */
    COMM_PROTOCOL_UB_MEM = 6,     /* UB_MEM协议 */
    COMM_PROTOCOL_UBOE = 7,       /* UBoE协议 */
    COMM_PROTOCOL_HCCS_ONLY = 8,  /* 一卡双DIE使用HCCS */
    COMM_PROTOCOL_UBG = 9,        /* UBG协议 */
} CommProtocol;
```

## 成员说明

| 成员名 | 说明 |
| --- | --- |
| COMM_PROTOCOL_RESERVED | 保留协议类型。 |
| COMM_PROTOCOL_HCCS | HCCS协议。 |
| COMM_PROTOCOL_ROCE | RDMA over Converged Ethernet协议。 |
| COMM_PROTOCOL_PCIE | PCIe协议。 |
| COMM_PROTOCOL_SIO | SIO协议。 |
| COMM_PROTOCOL_UBC_CTP | 华为统一总线UBC_CTP协议。 |
| COMM_PROTOCOL_UBC_TP | 华为统一总线UBC_TP协议。 |
| COMM_PROTOCOL_UB_MEM | UB_MEM协议。 |
| COMM_PROTOCOL_UBOE | UBoE协议。 |
| COMM_PROTOCOL_HCCS_ONLY | 一卡双DIE使用HCCS。 |
| COMM_PROTOCOL_UBG | UBG协议。 |
