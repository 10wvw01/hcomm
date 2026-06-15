# HcclDataType

## 功能说明

定义集合通信相关操作的数据类型。

## 定义原型

```c
typedef enum {
    HCCL_DATA_TYPE_INT8 = 0,     /* int8 */
    HCCL_DATA_TYPE_INT16 = 1,    /* int16 */
    HCCL_DATA_TYPE_INT32 = 2,    /* int32 */
    HCCL_DATA_TYPE_FP16 = 3,     /* float16 */
    HCCL_DATA_TYPE_FP32 = 4,     /* float32 */
    HCCL_DATA_TYPE_INT64 = 5,    /* int64 */
    HCCL_DATA_TYPE_UINT64 = 6,   /* uint64 */
    HCCL_DATA_TYPE_UINT8 = 7,    /* uint8 */
    HCCL_DATA_TYPE_UINT16 = 8,   /* uint16 */
    HCCL_DATA_TYPE_UINT32 = 9,   /* uint32 */
    HCCL_DATA_TYPE_FP64 = 10,    /* fp64 */
    HCCL_DATA_TYPE_BFP16 = 11,   /* bfp16 */
    HCCL_DATA_TYPE_INT128 = 12,  /* int128 */
    HCCL_DATA_TYPE_HIF8 = 14,     /* hif8 */
    HCCL_DATA_TYPE_FP8E4M3 = 15,  /* fp8e4m3 */
    HCCL_DATA_TYPE_FP8E5M2 = 16,  /* fp8e5m2 */
    HCCL_DATA_TYPE_FP8E8M0 = 17,  /* fp8e8m0 */
    HCCL_DATA_TYPE_RESERVED =  255  /* reserved */
} HcclDataType;
```

## 约束说明

- **有效值范围**：0 ~ 17 及 `HCCL_DATA_TYPE_RESERVED`（255），`HCCL_DATA_TYPE_RESERVED` 不应使用。
- **取值说明**：

| 枚举值 | 数值 | 含义 | 数据字节宽度 |
|--------|------|------|-------------|
| `HCCL_DATA_TYPE_INT8` | 0 | 8 位有符号整数 | 1 |
| `HCCL_DATA_TYPE_INT16` | 1 | 16 位有符号整数 | 2 |
| `HCCL_DATA_TYPE_INT32` | 2 | 32 位有符号整数 | 4 |
| `HCCL_DATA_TYPE_FP16` | 3 | 半精度浮点数（float16） | 2 |
| `HCCL_DATA_TYPE_FP32` | 4 | 单精度浮点数（float32） | 4 |
| `HCCL_DATA_TYPE_INT64` | 5 | 64 位有符号整数 | 8 |
| `HCCL_DATA_TYPE_UINT64` | 6 | 64 位无符号整数 | 8 |
| `HCCL_DATA_TYPE_UINT8` | 7 | 8 位无符号整数 | 1 |
| `HCCL_DATA_TYPE_UINT16` | 8 | 16 位无符号整数 | 2 |
| `HCCL_DATA_TYPE_UINT32` | 9 | 32 位无符号整数 | 4 |
| `HCCL_DATA_TYPE_FP64` | 10 | 双精度浮点数（float64） | 8 |
| `HCCL_DATA_TYPE_BFP16` | 11 | BF16 浮点数（bfloat16） | 2 |
| `HCCL_DATA_TYPE_INT128` | 12 | 128 位有符号整数 | 16 |
| `HCCL_DATA_TYPE_HIF8` | 14 | HIF8 数据类型 | 1 |
| `HCCL_DATA_TYPE_FP8E4M3` | 15 | FP8 E4M3 浮点数 | 1 |
| `HCCL_DATA_TYPE_FP8E5M2` | 16 | FP8 E5M2 浮点数 | 1 |
| `HCCL_DATA_TYPE_FP8E8M0` | 17 | FP8 E8M0 浮点数 | 1 |
| `HCCL_DATA_TYPE_RESERVED` | 255 | 保留值 | — |
