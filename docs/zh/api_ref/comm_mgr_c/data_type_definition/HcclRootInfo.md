# HcclRootInfo

## 功能说明

root节点的rank信息，主要包含root节点的host ip、host port以及root节点唯一标识（由device id和时间戳等信息拼接获得）。

## 定义原型

```c
const uint32_t HCCL_ROOT_INFO_BYTES =  4108; // 4108: root info length
typedef struct HcclRootInfoDef {
    char internal[HCCL_ROOT_INFO_BYTES];
} HcclRootInfo;
```

## 约束说明

- **成员约束**：
  - `internal`：固定大小 `HCCL_ROOT_INFO_BYTES`（4108）字节；内部字段为不透明数据，调用者不得修改其内容，仅用于在 `HcclGetRootInfo` 与 `HcclCommInitClusterInfo` 等接口之间传递。
