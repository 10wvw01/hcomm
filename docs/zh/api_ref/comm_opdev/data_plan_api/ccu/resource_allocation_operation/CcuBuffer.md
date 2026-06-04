# CcuBuffer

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

`ccu::CcuBuffer`是CCU kernel内片上Memory Slice（MS）的C++包装类，每个MS切片固定大小为4096字节。

- **构造即分配**：默认构造函数自动调用`CcuBufferAlloc`，申请1块MS虚拟句柄。
- **析构不释放**：析构函数不释放硬件资源，资源在`HcommCcuKernelRegisterEnd`阶段统一回收。

MS切片是CCU die内的片上高速暂存区，用于在HBM与对端之间中转数据，或作为多Buffer树形归约的操作数。

> [!NOTE]说明
> C++类名保留`Ccu`前缀（类名为`CcuBuffer`而非`Buffer`），与命名空间合写为`ccu::CcuBuffer`。

## 类声明

```cpp
namespace AscendC {
namespace ccu {
class CcuBuffer final {
public:
    CcuBuffer();                      // 构造即Alloc
    CcuBufferHandle handle{0};       // 虚拟句柄
};
} // namespace ccu
} // namespace AscendC
```

## 构造函数说明

| 构造形式 | 底层C API | 说明 |
| --- | --- | --- |
| `CcuBuffer buf;` | `CcuBufferAlloc` | 申请1块4KB MS虚拟句柄。只能在kernel注册阶段（`HcommCcuKernelRegister`执行的kernel函数体内）调用。 |

构造失败时抛出`AscendC::ccu::detail::CcuException`（继承自`std::exception`，包含`CcuResult`错误码）。

## 约束说明

- 只能在kernel注册阶段构造CcuBuffer。
- 析构不释放硬件资源，**不应**在kernel之外保存或比较`handle`值，翻译完成后句柄即失效。
- 每个CcuBuffer固定代表4096字节的片上切片，大小不可配置。
- 操作CcuBuffer的接口（如`LocalCopy`、`LocalReduce`）传入的`len`不可超过4096字节。
- `MS`资源有限，耗尽时构造抛出`CcuException(CCU_E_UNAVAIL)`。如需多Buffer树形归约，可使用[`Array<CcuBuffer>`](Array.md)批量申请物理连续的多个Buffer。

## 调用示例

```cpp
using namespace AscendC::ccu;

CcuResult MyKernel(CcuKernelArg arg) {
    CcuBuffer buf;    // 申请1块4KB MS切片
    LocalAddr src;
    Variable len;
    Event evt;

    // 将HBM数据拷贝到MS Buffer
    LocalCopy(buf, src, len, evt);
    EventWait(evt);

    return CCU_SUCCESS;
}
```
