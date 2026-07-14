# CCU接口简介

本节提供CCU（Communication Compute Unit）kernel内的数据面接口，用于在算子kernel函数体内描述通信与同步逻辑。

CCU采用"Host注册+Device执行"两阶段模型：用户在kernel函数体内调用本节接口描述逻辑，框架在注册阶段先记录这些调用，结束注册时统一翻译为CCU设备指令，最终由CCU硬件执行。

按功能分为以下几类：

- [资源创建与操作](./resource_allocation_operation/README.md)
- [参数加载/存储](./arg_load_store/README.md)
- [数据搬运](./data_movement/README.md)
- [同步](./synchronization/README.md)
- [流程控制](./execution_control/README.md)

# CCU资源说明

## 硬件规格

| 资源（每 die） | 值 |
|------------------------|-----|
| Loop | 200 |
| CcuBuffer | 1536 |
| Event | 1024 |
| Variable | 3072 |
| Address | 3072 |

## 资源配置策略

通信域间资源隔离，通信域在初始化时，根据不同模式会分配不同规格的资源

**CCU_MS 模式**：

| 资源（每 die） | 值 |
|------------------------|-----|
| Loop | 128 |
| CcuBuffer | 1024 |
| Event | 160 |
| Variable | 400 |
| Address | 400 |

**CCU_SCHED 模式**：

| 资源（每 die） | 值 |
|------------------------|-----|
| Loop | 16 |
| CcuBuffer | 128 |
| Event | 48 |
| Variable | 400 |
| Address | 400 |

> CCU_MS 的 Loop/CcuBuffer 均为 CCU_SCHED 的 **8 倍**。CCU_MS 能承载更多并发 Loop/CcuBuffer，适合高吞吐场景；CCU_SCHED 资源占用少，单设备可容纳更多通信域。