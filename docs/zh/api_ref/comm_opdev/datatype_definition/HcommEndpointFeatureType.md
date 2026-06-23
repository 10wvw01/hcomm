# HcommEndpointFeatureType

## 功能说明

底层特性枚举定义，用于[HcommEndpointCheckFeature](../control_plane_api/basic_resource_mgmt/HcommEndpointCheckFeature.md)接口中指定待查询的特性类型。

## 定义原型

```c
typedef enum {
    HCOMM_ENDPOINT_FEATURE_INVALID = -1,       /* 无效特性类型，暂不支持配置 */
    HCOMM_ENDPOINT_FEATURE_NDA = 0,            /* NPU Direct RDMA Async 特性 */
} HcommEndpointFeatureType;
```

## 约束说明

- **有效值范围**：当前有效特性为 HCOMM_ENDPOINT_FEATURE_NDA(0)；HCOMM_ENDPOINT_FEATURE_INVALID(-1) 仅用于初始化占位，不支持配置。
- **产品支持差异**：特性支持情况与产品型号相关，具体可用特性需通过 [HcommEndpointCheckFeature](../control_plane_api/basic_resource_mgmt/HcommEndpointCheckFeature.md) 在运行时查询。
