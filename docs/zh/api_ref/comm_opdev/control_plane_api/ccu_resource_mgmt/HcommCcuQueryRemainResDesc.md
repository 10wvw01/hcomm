# HcommCcuQueryRemainResDesc

## 产品支持情况

<!-- npu="950" id1 -->
- Ascend 950PR/Ascend 950DT：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 训练系列产品/Atlas A3 推理系列产品：不支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 训练系列产品/Atlas A2 推理系列产品：不支持
<!-- end id3 -->
<!-- npu="910" id4 -->
- Atlas 训练系列产品：不支持
<!-- end id4 -->
<!-- npu="310p" id5 -->
- Atlas 推理系列产品：不支持
<!-- end id5 -->

## 功能说明

查询 CCU 资源描述符对应 IO Die 上的剩余 CCU 资源量。对每种资源类型（loop、buffer、thread），查询硬件总容量和已分配区间，计算**最大连续空闲段**，结果写入该描述符的 `resNum[]` 数组。instruction 类型单独处理，返回指令存储空间的剩余数量。

查询过程中持有描述符锁，防止并发销毁导致的 use-after-free。调用后可直接通过 `HcommCcuInsResDescQueryNum` 查询各类型的剩余数量，也可基于其值调整后用于创建 CCU 实例。

## 函数原型

// ccu_res.h

```c
CcuResult HcommCcuQueryRemainResDesc(HcommCcuResDescHandle handle);
```

## 参数说明

| 参数名 | 输入/输出 | 描述 |
| --- | --- | --- |
| handle | 输入 | 资源描述符句柄，由 `HcommCcuInsResDescCreate` 创建。查询结果直接写入该描述符。 |

## 返回值

[CcuResult](../../datatype_definition/CcuResult.md)：接口成功返回 `CCU_SUCCESS`，其他值表示失败。

| 返回值 | 说明 |
| --- | --- |
| `CCU_SUCCESS` | 查询成功，描述符的 `resNum[]` 已填充各资源类型的最大连续剩余数量。 |
| `CCU_E_PARA` | `handle` 对应的描述符中 die ID 超出合法范围。 |
| `CCU_E_NOT_FOUND` | `handle` 未注册。 |
| `CCU_E_UNAVAIL` | 指定的 IO Die 未使能。 |
| `CCU_E_INTERNAL` | 查询过程中发生内部错误（如资源规格查询失败）。 |

## 约束说明

- 调用本接口前须通过 `HcommCcuInsResDescCreate` 创建资源描述符，且该描述符在调用期间不能被并发销毁。
- 本接口内部的锁保护可以防止调用期间的 use-after-free，但调用方应避免在另一个线程中同时销毁该描述符，以免查询到的数据在调用返回后立即失效。
- 查询结果写入描述符会覆盖已有的资源数量。如需保留原始设置值，调用方应在调用前自行备份。
- 本接口只能在主机侧调用，不能在 Kernel 函数体内调用。

## 依赖关系

- 依赖 `HcommCcuInsResDescCreate` 创建的资源描述符句柄。
- 内部调用 `HcommCcuInsResDescQueryDieId` 获取 die ID。
- 内部调用 `CcuDevMgrImp::QueryRemainRes` 查询每类资源的最大连续剩余量。
- 配合 `HcommCcuInsResDescQueryNum` 使用：查询返回后通过 QueryNum 读取各资源类型的剩余数量。

## 调用示例

```c
uint32_t dieId = 0;
HcommCcuResDescHandle resDesc = 0;
CcuResult ret = HcommCcuInsResDescCreate(dieId, &resDesc);
if (ret != CCU_SUCCESS) {
    return ret;
}

// 查询 dieId 对应 IO Die 上的剩余资源
ret = HcommCcuQueryRemainResDesc(resDesc);
if (ret != CCU_SUCCESS) {
    HcommCcuInsResDescDestroy(resDesc);
    return ret;
}

// 读取各资源类型的剩余数量
uint32_t loopRemain = 0;
HcommCcuInsResDescQueryNum(resDesc, HCOMM_CCU_RES_TYPE_LOOP, &loopRemain);

// 如需设置特定的资源规格，可在剩余量基础上调整
HcommCcuInsResDescSetNum(resDesc, HCOMM_CCU_RES_TYPE_LOOP, loopRemain / 2);

// 基于调整后的描述符创建 CCU 实例（略）

HcommCcuInsResDescDestroy(resDesc);
return ret;
```
