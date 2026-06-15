# EndpointAttr

## 功能说明

定义Endpoint属性。

## 定义原型

```c
typedef  enum {
    ENDPOINT_ATTR_INVALID = -1, /*不合法的属性*/
    ENDPOINT_ATTR_BW_COEFF =  0, /* 带宽属性*/
    ENDPOINT_ATTR_DIE_ID = 1,   /* DIE ID */
    ENDPOINT_ATTR_LOCATION = 2, /* Endpoint的位置*/
} EndpointAttr;
```

## 约束说明

- **有效值范围**：ENDPOINT_ATTR_BW_COEFF(0)、ENDPOINT_ATTR_DIE_ID(1)、ENDPOINT_ATTR_LOCATION(2)。排除 ENDPOINT_ATTR_INVALID(-1)。
- **infoLen 约束**：调用 [HcommEndpointGetAttr](../control_plane_api/topo_info_query/HcommEndpointGetAttr.md) 时，`infoLen` 必须与属性类型的大小匹配：ENDPOINT_ATTR_BW_COEFF 对应 sizeof([EndpointAttrBwCoeff](EndpointAttrBwCoeff.md))，ENDPOINT_ATTR_DIE_ID 对应 sizeof([EndpointAttrDieId](EndpointAttrDieId.md))，ENDPOINT_ATTR_LOCATION 对应 sizeof([EndpointAttrLocation](EndpointAttrLocation.md))。
