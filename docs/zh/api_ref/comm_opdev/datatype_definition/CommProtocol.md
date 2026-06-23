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
} CommProtocol;
```

## 约束说明

- **有效值范围**：COMM_PROTOCOL_HCCS(0)、COMM_PROTOCOL_ROCE(1)、COMM_PROTOCOL_PCIE(2)、COMM_PROTOCOL_SIO(3)、COMM_PROTOCOL_UBC_CTP(4)、COMM_PROTOCOL_UBC_TP(5)、COMM_PROTOCOL_UB_MEM(6)、COMM_PROTOCOL_UBOE(7)、COMM_PROTOCOL_HCCS_ONLY(8)。排除 COMM_PROTOCOL_RESERVED(-1)。
- **产品支持差异**：
  - HOST 侧支持：COMM_PROTOCOL_ROCE(1)、COMM_PROTOCOL_UBC_TP(5)、COMM_PROTOCOL_UBC_CTP(4)。
  - DEVICE 侧在 HOST 侧基础上额外支持：COMM_PROTOCOL_UB_MEM(6)、COMM_PROTOCOL_PCIE(2)、COMM_PROTOCOL_UBOE(7)、COMM_PROTOCOL_HCCS(0)。
