# HcclSendRecvItem

## 功能说明

用于批量点对点通信操作，定义每一个通信任务的基本信息，包含任务类型、数据地址、数据个数、数据类型、对端rank编号等。

## 定义原型

```c
typedef struct HcclSendRecvItemDef {
    HcclSendRecvType sendRecvType;    /* 标识当前任务类型是发送还是接收 */
    void *buf;        /* 数据发送/接收的buffer地址 */
    uint64_t count;   /* 发送/接收数据的个数 */
    HcclDataType dataType;   /* 发送/接收数据的数据类型 */
    uint32_t remoteRank;     /* 通信域内数据接收/发送端的rank编号 */
} HcclSendRecvItem;
```

## 约束说明

- **成员约束**：
  - `sendRecvType`：必须为 `HCCL_SEND`（0）或 `HCCL_RECV`（1）。
  - `buf`：必须为非 NULL 指针，指向有效的发送/接收数据缓冲区。
  - `count`：必须大于 0，表示发送/接收的数据元素个数。
  - `dataType`：必须为 `HcclDataType` 枚举的有效值（不含 `HCCL_DATA_TYPE_RESERVED`）。
  - `remoteRank`：必须为通信域内有效的 rank ID，取值范围 \[0, worldSize-1\]。
