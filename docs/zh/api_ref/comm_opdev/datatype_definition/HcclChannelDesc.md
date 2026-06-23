# HcclChannelDesc

## 功能说明

定义通信通道参数。

## 定义原型

```c
typedef struct {
    CommAbiHeader header;
    uint32_t remoteRank;              /* 远端rankId */
    CommProtocol channelProtocol;     /* 通信协议 */
    EndpointDesc localEndpoint;       /* 本地网络设备端侧描述，仅Ascend 950PR/Ascend 950DT支持 */
    EndpointDesc remoteEndpoint;      /* 远端网络设备端侧描述，仅Ascend 950PR/Ascend 950DT支持 */
    uint32_t notifyNum;               /* channel上使用的同步信号数量，范围为0~64，默认为0 */
    HcclMemHandle *memHandles;        /* 注册到通信域的待交换内存句柄，仅Ascend 950PR/Ascend 950DT的AIV引擎支持 */
    uint32_t memHandleNum;            /* 注册到通信域的待交换内存句柄数量，仅Ascend 950PR/Ascend 950DT的AIV引擎支持 */
    union {
        uint8_t raws[128];            /* 通用缓存 */
        struct {
            uint32_t queueNum;        /* QP数量，当前仅支持一个QP */
            uint32_t retryCnt;        /* 最大重传次数，范围为0~7，默认为7 */
            uint32_t retryInterval;   /* 重传间隔，范围为5~24，默认为20(对应时间4.096*2^20us) */
            uint8_t tc;               /* 流量类别(QoS)，范围为0~255，默认为132 */
            uint8_t sl;               /* 服务等级(QoS)，范围为0~7，默认为4 */
        } roceAttr;
    };
} HcclChannelDesc;
```

## 约束说明

- **成员约束**：
  - `header.version`：必须为 HCCL_CHANNEL_VERSION(1)。
  - `notifyNum`：channel 上使用的通知消息数量，取值范围为 0~64。
  - `memHandles`：当 `memHandleNum` 大于 0 时，`memHandles` 必须指向长度不少于 `memHandleNum` 的有效 [HcclMemHandle](HcclMemHandle.md) 数组；`memHandleNum` 为 0 时 `memHandles` 可为空。
  - `remoteRank`：须为通信域内有效的远端 rankId。
  - `channelProtocol`：须为有效的 [CommProtocol](CommProtocol.md) 枚举值。
  - `localEndpoint`/`remoteEndpoint`：须为合法的 [EndpointDesc](EndpointDesc.md)，仅 Ascend 950PR/Ascend 950DT 支持。
- **ABI 兼容性**：`header` 中的 `version` 与 `size` 用于结构体布局兼容性识别，结构体末尾扩展需要自增版本号；union 内扩展可不自增版本号但需增加双向兼容处理逻辑，且 union 总内存不得超过 128 字节。
