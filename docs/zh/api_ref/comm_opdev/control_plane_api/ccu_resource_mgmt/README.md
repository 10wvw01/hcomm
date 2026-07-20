# 简介

本节包含CCU资源管理相关接口，支持在创建CCU实例前查询Kernel资源诉求，为资源描述符配置和CCU实例资源规划提供依据。

## 典型流程

1. 调用`HcommCcuInsResDescCreate`创建CCU资源描述符。
2. 如果Kernel使用Channel，通过[HcclChannelAcquire](../comms_domain_resource_mgmt/HcclChannelAcquire.md)提前获取`COMM_ENGINE_CCU`类型的Channel。
3. 调用[HcommCcuKernelQueryResReq](HcommCcuKernelQueryResReq.md)执行Kernel dry-run，将资源诉求写入资源描述符。
4. 根据单个或多个Kernel的资源诉求配置资源描述符，并创建CCU实例。
5. 不再使用资源描述符时，调用`HcommCcuInsResDescDestroy`将其销毁。

## 接口列表

- [HcommCcuKernelQueryResReq](HcommCcuKernelQueryResReq.md)
