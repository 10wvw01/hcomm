# LoopGroup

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

## 功能说明

CCU kernel内的硬件LoopGroup类，将多个`ccu::Loop`对象组织为一组，共享同一份LoopEngine资源池，避免多个独立`Loop`各自独占LoopEngine导致资源耗尽。

构造`ccu::LoopGroup`时，自动将传入的`loops`列表中的每个`Loop`加入该Group。

## 类定义

```cpp
namespace AscendC {
namespace ccu {

class LoopGroup {
public:
    // 构造方式1：config-based（Group参数在注册期已知）
    LoopGroup(const CcuLoopGroupConfig &loopGroupCfg, uint32_t maxLoopNum,
              const std::vector<Loop> &loops);

    // 构造方式2：var-based（Group参数在运行期由Variable决定）
    LoopGroup(Variable &parallelCfg, Variable &offsetCfg, uint32_t maxLoopNum,
              const std::vector<Loop> &loops);
};

} // namespace ccu
} // namespace AscendC
```

## 参数说明

### 构造方式1：config-based

| 参数名 | 输入/输出 | 描述 |
| --- | --- | --- |
| loopGroupCfg | 输入 | LoopGroup配置，类型为`CcuLoopGroupConfig`，字段含义见下表。 |
| maxLoopNum | 输入 | 本Group最多容纳的Loop数量，框架据此预留LoopEngine资源池容量。 |
| loops | 输入 | 要加入本Group的`ccu::Loop`对象列表。列表中每个Loop会在`LoopGroup`构造函数内自动被注册到Group。 |

### 构造方式2：var-based

| 参数名 | 输入/输出 | 描述 |
| --- | --- | --- |
| parallelCfg | 输入 | 并行配置Variable，运行期决定并行参数。 |
| offsetCfg | 输入 | 偏移配置Variable，运行期决定偏移参数。 |
| maxLoopNum | 输入 | 同构造方式1。 |
| loops | 输入 | 同构造方式1。 |

### CcuLoopGroupConfig

config-based构造使用的参数结构，字段如下：

| 字段 | 类型 | 说明 |
| --- | --- | --- |
| `cloneNum` | `uint32_t` | 并行克隆数量，指定Group内并发执行的实例数。 |
| `cloneLoopOffset` | `uint32_t` | 克隆实例间Loop的偏移量。 |
| `addrOffset` | `uint32_t` | 克隆实例间`Address`的偏移字节数。 |
| `ccuBufferOffset` | `uint32_t` | 克隆实例间`CcuBuffer`切片的偏移片数。 |
| `eventOffset` | `uint32_t` | 克隆实例间`Event`槽位的偏移位数。 |

## 异常

`ccu::LoopGroup`构造失败时抛出`AscendC::ccu::detail::CcuException`（包含`CcuResult`错误码）。常见原因：

| 原因 | 错误码 |
| --- | --- |
| `maxLoopNum == 0`（`EnsureLoopEnginePool` 拒绝） | `CCU_E_PARA` |
| var-based Loop 的运行期配置 Variable 为空 | `CCU_E_PARA` |
| **LoopEngine 池容量耗尽**（`loopIdx >= loopEnginePool.size()`，即 `loops.size()` 实际超过 `maxLoopNum`） | `CCU_E_PARA`（注意**不是** `CCU_E_UNAVAIL`） |
| 物理资源（XN/GSA/CKE/MS 等）不足 | `CCU_E_UNAVAIL` 等 |

## 约束说明

- `ccu::LoopGroup`构造时会立即遍历`loops`列表，将每个Loop注册到Group，注册后不可再修改Group成员。
- `loops`列表中的`ccu::Loop`对象必须已在`ccu::LoopGroup`构造前完成构造（即body已记录）。
- 同一个`ccu::Loop`对象不应被加入多个`ccu::LoopGroup`。
- Group内各Loop的body约束与独立`ccu::Loop`相同（参见[Loop](Loop.md)的约束说明）。
- `maxLoopNum` 必须 **大于 0**（为 0 时 `EnsureLoopEnginePool` 返回 `CCU_E_PARA`，构造直接失败）。
- `maxLoopNum` 应 ≥ `loops` 列表实际大小（即真正会 AddLoop 的次数，含展开复用）；偏小会让后续 `AddLoop` 触发 "loopEngine pool exhausted" 错误，返回 `CCU_E_PARA`。

## 调用示例

```cpp
using namespace AscendC::ccu;

// 场景：两个Loop共享LoopEngine资源池
CcuResult MyKernel(CcuKernelArg arg) {
    Variable r1, r2, numA, numB;
    numA = 10; numB = 20;

    Func body1([&] { r1 = numA + numB; });
    Func body2([&] { r2 = numA + numA; });

    CcuLoopConfig cfg1;
    cfg1.addrOffset = 0;
    cfg1.iterNum = 2;
    Loop l1(cfg1, body1);

    CcuLoopConfig cfg2;
    cfg2.addrOffset = 0;
    cfg2.iterNum = 3;
    Loop l2(cfg2, body2);

    // 将 l1, l2 组织成 LoopGroup，共享 LoopEngine 资源池
    CcuLoopGroupConfig grpCfg;
    grpCfg.cloneNum = 0;
    grpCfg.cloneLoopOffset = 0;
    grpCfg.addrOffset = 0;
    grpCfg.ccuBufferOffset = 0;
    grpCfg.eventOffset = 0;
    LoopGroup g(grpCfg, /*maxLoopNum=*/2, {l1, l2});

    return CCU_SUCCESS;
}
```
