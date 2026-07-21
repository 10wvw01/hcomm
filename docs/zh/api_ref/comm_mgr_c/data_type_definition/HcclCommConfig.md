# HcclCommConfig

## 功能说明

初始化具有特定配置的通信域时，此数据类型用于定义通信域配置信息，包含缓存区大小、确定性计算开关、通信域名称、通信算子展开模式、通信算法、对称内存预留等多个配置项。

## 定义原型

```c
const uint32_t HCCL_COMM_CONFIG_INFO_BYTES = 24;
const uint32_t COMM_NAME_MAX_LENGTH = 128;
const uint32_t BUFFER_NAME_MAX_LENGTH = 128;
const uint32_t UDI_MAX_LENGTH = 128;
const uint32_t HCCL_COMM_ALGO_MAX_LENGTH = 1600;
const uint32_t HCCL_COMM_RETRY_ENABLE_MAX_LENGTH = 50;
const uint32_t HCCL_COMM_RETRY_PARAMS_MAX_LENGTH = 128;
typedef struct HcclCommConfigDef {
    char reserved[HCCL_COMM_CONFIG_INFO_BYTES];    /* 保留字段，不可修改 */
    uint32_t hcclBufferSize;
    uint32_t hcclDeterministic;
    char hcclCommName[COMM_NAME_MAX_LENGTH];
    char hcclUdi[UDI_MAX_LENGTH];
    uint32_t hcclOpExpansionMode;
    uint32_t hcclRdmaTrafficClass;
    uint32_t hcclRdmaServiceLevel;
    uint32_t hcclWorldRankID;
    uint64_t hcclJobID;
    uint8_t aclGraphZeroCopyEnable;
    int32_t hcclExecTimeOut;
    char hcclAlgo[HCCL_COMM_ALGO_MAX_LENGTH];
    char hcclRetryEnable[HCCL_COMM_RETRY_ENABLE_MAX_LENGTH];
    char hcclRetryParams[HCCL_COMM_RETRY_PARAMS_MAX_LENGTH];
    char hcclBufferName[BUFFER_NAME_MAX_LENGTH];
    uint32_t hcclQos;
    uint64_t hcclSymWinMaxMemSizePerRank;
} HcclCommConfig;
```

## 参数说明

- **hcclBufferSize**：共享数据的缓存区大小，需要配置为整数，取值需大于等于1，单位为MB。

  取值范围和针对不同产品类型的使用约束请参见环境变量[HCCL_BUFFSIZE](https://gitcode.com/cann/hccl/blob/master/docs/zh/user_guide/hccl_env/HCCL_BUFFSIZE.md)。

  **注意事项：**

  - 该配置项为通信域粒度，优先级高于HCCL_BUFFSIZE环境变量全局配置。
  - 该配置项申请的内存为HCCL独占，不可与其他业务内存复用。
  - 基于该配置项创建的通信域，会独占“2\*hcclBufferSize”大小的内存，保证多通信域并发算子互不影响。
  - 针对集合通信算子，当数据量超过该配置值时，可能会出现性能下降的情况，建议hcclBufferSize配置值大于数据量。

- **hcclDeterministic**：确定性计算开关，配置归约类通信算子是否开启确定性计算或保序功能，其中归约类通信算子包括AllReduce、ReduceScatter、ReduceScatterV、Reduce，开启归约算子的确定性计算或保序功能后，算子在相同的硬件和输入下，多次执行将产生相同的输出。归约保序是指严格的确定性计算，在确定性的基础上保证归约顺序一致。

  取值范围和针对不同产品类型的使用约束请参见环境变量[HCCL_DETERMINISTIC](https://gitcode.com/cann/hccl/blob/master/docs/zh/user_guide/hccl_env/HCCL_DETERMINISTIC.md)。

  **注意事项：**

  - 该配置项为通信域粒度，优先级高于HCCL_DETERMINISTIC环境变量全局配置。

  > [!NOTE]说明：
  > 在不开启确定性计算的场景下，多次执行的结果可能不同。这个差异的来源，一般是因为在算子实现中存在异步的多线程执行，会导致浮点数累加的顺序变化。当开启确定性计算后，算子在相同的硬件和输入下，多次执行将产生相同的输出。
  > 默认情况下，无需开启确定性计算，但当发现模型执行多次结果不同或者精度调优时，可以开启确定性计算辅助进行调试调优，但开启后，算子执行时间会变慢，导致性能下降。

- **hcclCommName**：通信域名称，最大长度为128。

  指定的通信域名称需确保与其他通信域中的名称不重复；不指定时由HCCL自动生成。

- **hcclUdi**：用户自定义信息，最大长度为128，默认为空。

- **hcclOpExpansionMode**：配置通信算子的展开模式，为通信域粒度配置。

  取值范围和针对不同产品类型的使用约束请参见环境变量[HCCL_OP_EXPANSION_MODE](https://gitcode.com/cann/hccl/blob/master/docs/zh/user_guide/hccl_env/HCCL_OP_EXPANSION_MODE.md)。

  **注意事项：**

  - 该配置项为通信域粒度，优先级高于HCCL_OP_EXPANSION_MODE环境变量全局配置。

- **hcclRdmaTrafficClass**：配置RDMA网卡的traffic class，取值范围为\[0,255\]，需要配置为4的整数倍。

  在RoCE V2协议中，该值对应IP报文头中ToS（Type of Service）域段。共8个bit，其中，bit\[0,1\]固定为0，bit\[2,7\]为DSCP，因此，该值除以4即为DSCP的值。

  **注意事项：**

  - 0xFFFFFFFF被用作优先级判断标识，当配置为0xFFFFFFFF时，此通信域配置无效，会按照优先级取环境变量配置或默认值132。

- **hcclRdmaServiceLevel**：配置RDMA网卡的service level，取值需要和网卡配置的PFC优先级保持一致，若配置不一致可能导致性能劣化。

  需要配置为无符号整数，取值范围\[0,7\]。

  **注意事项：**

  - 0xFFFFFFFF被用作优先级判断标识，当配置为0xFFFFFFFF时，此通信域配置无效，会按照优先级取环境变量配置或默认值4。

- **hcclWorldRankID**：NSLB-DP（Network Scale Load Balance-Data Plane：数据面网络级负载均衡）场景使用字段，代表当前进程在AI框架（如Pytorch）中的全局rank ID。

- **hcclJobID**：NSLB-DP场景使用字段，代表当前分布式业务的唯一标识，由AI框架生成。

- **aclGraphZeroCopyEnable**：该参数仅在图捕获模式（aclgraph）下对Reduce类算子生效，用于控制其是否开启零拷贝功能。
  - 0（默认值）：关闭零拷贝功能。
  - 1：开启零拷贝功能。

  **注意事项：**

  - Ascend 950PR/Ascend 950DT不支持此配置。

- **hcclExecTimeOut**：不同设备进程在分布式训练或推理过程中存在卡间执行任务不一致的场景（如仅特定进程会保存checkpoint数据），通过该参数可控制设备间执行时同步等待的时间，在该配置时间内各设备进程等待其他设备执行通信同步。单位为s，取值范围和针对不同产品类型的使用约束请参见环境变量[HCCL_EXEC_TIMEOUT](https://gitcode.com/cann/hccl/blob/master/docs/zh/user_guide/hccl_env/HCCL_EXEC_TIMEOUT.md)。

  **配置示例：**

    ```text
    # 整数秒配置，配置为1800s
    hcclExecTimeOut = 1800
    # 十毫秒级精度配置，配置为50ms
    hcclExecTimeOut = 0.05
    ```

  **注意事项：**

  - 该配置项为通信域粒度，优先级高于HCCL_EXEC_TIMEOUT环境变量全局配置。
  - 0xFFFFFFFF被用作优先级判断标识，当配置为0xFFFFFFFF时，此通信域配置无效，会按照优先级取环境变量配置或其默认值。
  - Ascend 950PR/Ascend 950DT不支持此配置，可通过HCCL_EXEC_TIMEOUT环境变量配置全局超时时间。

- **hcclAlgo**：用于配置集合通信Server间通信算法以及超节点间通信算法，支持全局配置算法类型与按算子配置算法类型两种配置方式。需注意，HCCL提供自适应算法选择功能，默认会根据产品形态、数据量和Server个数选择合适的算法，一般情况下用户无需手工指定。若通过此参数指定了Server间通信算法，则自适应算法选择功能不再生效。

  配置方式的参数信息及针对不同产品类型支持的算法类型请参见环境变量[HCCL_ALGO](https://gitcode.com/cann/hccl/blob/master/docs/zh/user_guide/hccl_env/HCCL_ALGO.md)。

  **注意事项：**

  - 该配置项为通信域粒度，优先级高于HCCL_OP_EXPANSION_MODE环境变量全局配置。
  - Ascend 950PR/Ascend 950DT不支持此配置，可通过HCCL_ALGO环境变量配置全局通信算法。

- **hcclRetryEnable**：用于配置是否开启HCCL算子的重执行特性。重执行是指当通信算子执行报SDMA或者RDMA CQE类型的错误时，HCCL会尝试重新执行此通信算子。通过此参数，开发者可以在Server间、超节点间两个物理层级的通信域中配置是否开启重执行特性，每个层级支持配置两种状态：开启或关闭。

  使用约束请参见环境变量[HCCL_OP_RETRY_ENABLE](https://gitcode.com/cann/hccl/blob/master/docs/zh/user_guide/hccl_env/HCCL_OP_RETRY_ENABLE.md)，配置方式为：`hcclRetryEnable = "L1:1, L2:0"`，参数取值如下。

  - L1代表通信域的物理范围为Server间通信域，取值为0表示通信域内Server间通信task不开启重执行，取值为1表示通信域内Server间通信task开启重执行，默认值为0。
  - L2代表通信域的物理范围为超节点间通信域，取值为0表示通信域内超节点间通信task不开启重执行，取值为1表示通信域内超节点间通信task开启重执行，默认值为0。

  **注意事项：**

  - 该配置项为通信域粒度，优先级高于HCCL_OP_RETRY_ENABLE环境变量全局配置。
  - 仅支持Atlas A3 训练系列产品/Atlas A3 推理系列产品。

- **hcclRetryParams**：只有当开发者通过参数**hcclRetryEnable**开启了HCCL的算子重执行特性时，可通过本参数配置第一次重执行的等待时间、最大重执行的次数以及两次重执行的间隔时间。

  使用约束请参见环境变量[HCCL_OP_RETRY_PARAMS](https://gitcode.com/cann/hccl/blob/master/docs/zh/user_guide/hccl_env/HCCL_OP_RETRY_PARAMS.md)。配置方式为`hcclRetryParams = "MaxCnt:3, HoldTime:5000, IntervalTime:1000"`，参数取值如下：

  - MaxCnt：最大重传次数，uint32类型，取值范围为\[1,10\]，默认值为1，单位次。
  - HoldTime：从检测到通信算子执行失败到开始第一次重新执行的等待时间，uint32类型，取值范围\[0,60000\]，默认值为5000，单位ms。
  - IntervalTime：同一个通信算子两次重执行的间隔时间，uint32类型，取值范围\[0,60000\]，默认值为1000，单位ms。

  **注意事项：**

  - 该配置项为通信域粒度，优先级高于HCCL_OP_RETRY_PARAMS环境变量全局配置。
  - 仅支持Atlas A3 训练系列产品/Atlas A3 推理系列产品。

- **hcclBufferName**：CCLBuffer名称，多通信域使用同一Buffer名称，共享同一片CCLBuffer，不指定时默认不共享，最大长度为128。需注意，传入同一CCLBuffer名称的通信域，需将算子下发到同一条Stream上。

  **注意事项：**

  - Ascend 950PR/Ascend 950DT不支持此配置。

- **hcclQos**：用于配置超平面QoS的级别，取值范围：0\~7，默认值6。

- **hcclSymWinMaxMemSizePerRank**：Atlas A3 训练系列产品/Atlas A3 推理系列产品的HCCS场景下，为当前通信域中每个rank预留的对称内存大小，单位GB，取值范围：\[1, 当前环境中允许分配的物理内存最大值\]，默认值16。

  **注意事项：**

  - 针对Atlas A3 训练系列产品/Atlas A3 推理系列产品，仅支持HCCS场景。
  - 针对Ascend 950PR/Ascend 950DT，URMA场景中使用的是已申请的Device内存注册对称内存窗口，不依赖该参数配置预留的对称内存大小。

## 配置优先级说明

以上配置为通信域级别的配置，对于部分参数，HCCL提供了全局级别的环境变量配置，优先级如下：

- 通信域级别（HcclCommConfig）高于环境变量。

  若在HcclCommConfig中配置了某参数，则以该配置值为准。

- 环境变量优先级次之。

  若未在HcclCommConfig中配置对应参数，但设置了环境变量，则使用环境变量的值。

- 默认值最后生效。

  若HcclCommConfig和环境变量均未配置，则使用下列表格中列出的默认值。

**表1**  配置优先级说明详表

| 配置项 | 配置优先级 |
| --- | --- |
| hcclBufferSize | 配置项hcclBufferSize（通信域粒度配置）> 环境变量[HCCL_BUFFSIZE](https://gitcode.com/cann/hccl/blob/master/docs/zh/user_guide/hccl_env/HCCL_BUFFSIZE.md)（全局配置）> 环境变量默认值。 |
| hcclDeterministic | 配置项hcclDeterministic（通信域粒度配置）> 环境变量[HCCL_DETERMINISTIC](https://gitcode.com/cann/hccl/blob/master/docs/zh/user_guide/hccl_env/HCCL_DETERMINISTIC.md)（全局配置）> 环境变量默认值。 |
| hcclOpExpansionMode | 配置项hcclOpExpansionMode（通信域粒度配置）> 环境变量[HCCL_OP_EXPANSION_MODE](https://gitcode.com/cann/hccl/blob/master/docs/zh/user_guide/hccl_env/HCCL_OP_EXPANSION_MODE.md)（全局配置）> 环境变量默认值。|
| hcclRdmaTrafficClass | 配置项hcclRdmaTrafficClass（通信域粒度配置） > 环境变量[HCCL_RDMA_TC](https://gitcode.com/cann/hccl/blob/master/docs/zh/user_guide/hccl_env/HCCL_RDMA_TC.md)（全局配置）> 环境变量默认值。 |
| hcclRdmaServiceLevel | 配置项hcclRdmaServiceLevel（通信域粒度配置）> 环境变量[HCCL_RDMA_SL](https://gitcode.com/cann/hccl/blob/master/docs/zh/user_guide/hccl_env/HCCL_RDMA_SL.md)（全局配置）> 环境变量默认值。 |
| hcclExecTimeOut | 配置项hcclExecTimeOut（通信域粒度配置）> 环境变量[HCCL_EXEC_TIMEOUT](https://gitcode.com/cann/hccl/blob/master/docs/zh/user_guide/hccl_env/HCCL_EXEC_TIMEOUT.md)（全局配置）> 环境变量默认值。 |
| hcclAlgo | 配置项hcclAlgo（通信域粒度配置）> 环境变量[HCCL_ALGO](https://gitcode.com/cann/hccl/blob/master/docs/zh/user_guide/hccl_env/HCCL_ALGO.md)（全局配置）> 环境变量默认值。 |
| hcclRetryEnable | 配置项hcclRetryEnable（通信域粒度配置）> 环境变量[HCCL_OP_RETRY_ENABLE](https://gitcode.com/cann/hccl/blob/master/docs/zh/user_guide/hccl_env/HCCL_OP_RETRY_ENABLE.md)（全局配置）> 环境变量默认值。 |
| hcclRetryParams | 配置项hcclRetryParams（通信域粒度配置）> 环境变量[HCCL_OP_RETRY_PARAMS](https://gitcode.com/cann/hccl/blob/master/docs/zh/user_guide/hccl_env/HCCL_OP_RETRY_PARAMS.md)（全局配置）> 环境变量默认值。 |
